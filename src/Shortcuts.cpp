#include "Shortcuts.hpp"

#include "Hash.hpp"
#include "PcGames.hpp"
#include "Utf8.hpp"

#include <stb_image.h> // (l'implémentation est dans ui/Covers.cpp)

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <system_error>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>   // IShellLinkW, SHGetKnownFolderPath
#include <shobjidl.h>
#endif

namespace fs = std::filesystem;

namespace shortcuts {

namespace {

fs::path g_testDesktop;

std::string readFile(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

bool writeFile(const fs::path& file, const std::string& bytes)
{
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}

// Un nom de fichier sans les caractères interdits par Windows.
std::string safeName(const std::string& title)
{
    std::string name;
    for (const char c : title) {
        if (std::strchr("<>:\"/\\|?*", c) || static_cast<unsigned char>(c) < 32)
            name += c == ':' ? " -" : " ";
        else
            name += c;
    }
    while (!name.empty() && (name.back() == ' ' || name.back() == '.'))
        name.pop_back();
    return name.empty() ? "Jeu" : name;
}

void put16(std::string& out, uint16_t v)
{
    out += static_cast<char>(v & 0xFF);
    out += static_cast<char>(v >> 8);
}
void put32(std::string& out, uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        out += static_cast<char>((v >> (8 * i)) & 0xFF);
}

// --- shortcuts.vdf : le format binaire de Valve ----------------------------
// Une suite de champs : un octet de type, le nom (texte terminé par 0), puis
// la valeur. 0x00 = bloc (d'autres champs, jusqu'à 0x08), 0x01 = texte,
// 0x02 = entier 32 bits, 0x07 = entier 64 bits, 0x08 = fin du bloc.
struct VdfReader {
    const std::string& data;
    size_t i = 0;
    bool ok = true;

    std::string text()
    {
        const size_t end = data.find('\0', i);
        if (end == std::string::npos) {
            ok = false;
            return {};
        }
        std::string s = data.substr(i, end - i);
        i = end + 1;
        return s;
    }
    // Lit un bloc (après son nom) jusqu'à son 0x08 ; fields reçoit les
    // textes de premier niveau.
    void block(std::vector<std::pair<std::string, std::string>>* fields)
    {
        while (ok && i < data.size()) {
            const auto type = static_cast<unsigned char>(data[i++]);
            if (type == 0x08)
                return;
            const std::string name = text();
            switch (type) {
            case 0x00: block(nullptr); break;
            case 0x01: {
                std::string value = text();
                if (fields)
                    fields->emplace_back(name, std::move(value));
                break;
            }
            case 0x02:
            case 0x03: i += 4; break;
            case 0x07: i += 8; break;
            default: ok = false; return;
            }
        }
        ok = false; // fin du fichier avant la fin du bloc
    }
};

void vdfText(std::string& out, const char* name, const std::string& value)
{
    out += '\x01';
    out += name;
    out += '\0';
    out += value;
    out += '\0';
}
void vdfInt(std::string& out, const char* name, uint32_t value)
{
    out += '\x02';
    out += name;
    out += '\0';
    put32(out, value);
}

std::string lowerAscii(std::string s)
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return s;
}

// Les dossiers userdata/<compte> où écrire : le dernier compte connecté
// (loginusers.vdf, MostRecent), sinon tous.
std::vector<fs::path> steamAccounts(const fs::path& steam)
{
    std::vector<fs::path> accounts;
    std::error_code ec;
    const std::string login = readFile(steam / "config" / "loginusers.vdf");
    // Liste de mots entre guillemets, et accolades.
    std::vector<std::string> tokens;
    for (size_t i = 0; i < login.size(); ++i) {
        if (login[i] == '{' || login[i] == '}') {
            tokens.emplace_back(1, login[i]);
        } else if (login[i] == '"') {
            const size_t end = login.find('"', i + 1);
            if (end == std::string::npos)
                break;
            tokens.push_back(login.substr(i + 1, end - i - 1));
            i = end;
        }
    }
    std::string current;
    for (size_t i = 0; i + 1 < tokens.size(); ++i) {
        if (tokens[i + 1] == "{" && tokens[i].size() == 17 && std::all_of(tokens[i].begin(), tokens[i].end(), ::isdigit))
            current = tokens[i];
        else if (lowerAscii(tokens[i]) == "mostrecent" && tokens[i + 1] == "1" && !current.empty()) {
            // SteamID64 -> numéro de compte (le nom du dossier userdata).
            const unsigned long long id = std::strtoull(current.c_str(), nullptr, 10) - 76561197960265728ull;
            const fs::path dir = steam / "userdata" / std::to_string(id);
            if (fs::is_directory(dir, ec))
                return {dir};
        }
    }
    for (auto it = fs::directory_iterator(steam / "userdata", ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        const std::string name = toUtf8(it->path().filename());
        if (it->is_directory(ec) && name != "0" && std::all_of(name.begin(), name.end(), ::isdigit))
            accounts.push_back(it->path());
    }
    return accounts;
}

std::string quoted(const fs::path& p)
{
    return "\"" + toUtf8(p) + "\"";
}

} // namespace

fs::path currentProgram()
{
#ifdef _WIN32
    wchar_t path[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    return fs::path(std::wstring(path, n));
#else
    return {};
#endif
}

void setDesktopForTests(fs::path dir)
{
    g_testDesktop = std::move(dir);
}

fs::path explorerProgram()
{
#ifdef _WIN32
    wchar_t windows[MAX_PATH] = L"C:\\Windows";
    GetWindowsDirectoryW(windows, MAX_PATH);
    return fs::path(windows) / "explorer.exe";
#else
    return {};
#endif
}

bool makeIcon(const fs::path& image, const fs::path& ico)
{
    const std::string bytes = readFile(image);
    int w = 0, h = 0, channels = 0;
    unsigned char* pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()),
                                                  static_cast<int>(bytes.size()), &w, &h, &channels, 4);
    if (!pixels)
        return false;
    // L'image entière dans un carré de 256, centrée (fond transparent).
    constexpr int S = 256;
    const float scale = std::min(float(S) / w, float(S) / h);
    const int dw = std::max(1, int(std::lround(w * scale)));
    const int dh = std::max(1, int(std::lround(h * scale)));
    const int ox = (S - dw) / 2, oy = (S - dh) / 2;
    std::vector<uint8_t> out(S * S * 4, 0); // BGRA
    const float radius = 18.0f;
    for (int y = 0; y < dh; ++y) {
        for (int x = 0; x < dw; ++x) {
            // Moyenne des pixels de l'image couverts par ce pixel (réduction nette).
            const int x0 = int(x / scale), x1 = std::max(x0 + 1, std::min(w, int((x + 1) / scale)));
            const int y0 = int(y / scale), y1 = std::max(y0 + 1, std::min(h, int((y + 1) / scale)));
            unsigned sum[4] = {};
            unsigned count = 0;
            for (int sy = y0; sy < y1 && sy < h; ++sy)
                for (int sx = x0; sx < x1 && sx < w; ++sx) {
                    const unsigned char* p = pixels + (size_t(sy) * w + sx) * 4;
                    for (int c = 0; c < 4; ++c)
                        sum[c] += p[c];
                    ++count;
                }
            if (!count)
                continue;
            // Coins arrondis.
            float alpha = 1.0f;
            const float cx = std::clamp(float(x) + 0.5f, radius, dw - radius);
            const float cy = std::clamp(float(y) + 0.5f, radius, dh - radius);
            const float dist = std::hypot(float(x) + 0.5f - cx, float(y) + 0.5f - cy);
            alpha = std::clamp(radius - dist + 0.5f, 0.0f, 1.0f);
            uint8_t* o = &out[(size_t(oy + y) * S + (ox + x)) * 4];
            o[0] = uint8_t(sum[2] / count);
            o[1] = uint8_t(sum[1] / count);
            o[2] = uint8_t(sum[0] / count);
            o[3] = uint8_t(float(sum[3] / count) * alpha);
        }
    }
    stbi_image_free(pixels);

    // Le fichier .ico : un en-tête, une entrée, puis l'image au format BMP
    // (hauteur doublée, lignes de bas en haut, suivies d'un masque).
    constexpr uint32_t maskBytes = S * S / 8;
    constexpr uint32_t imageBytes = 40 + S * S * 4 + maskBytes;
    std::string file;
    put16(file, 0);
    put16(file, 1); // icône
    put16(file, 1); // une image
    file += '\0';   // largeur 256 (0 = 256)
    file += '\0';   // hauteur 256
    file += '\0';   // pas de palette
    file += '\0';
    put16(file, 1);  // plans
    put16(file, 32); // bits par pixel
    put32(file, imageBytes);
    put32(file, 6 + 16); // où commence l'image
    put32(file, 40);     // BITMAPINFOHEADER
    put32(file, S);
    put32(file, S * 2);
    put16(file, 1);
    put16(file, 32);
    put32(file, 0); // pas de compression
    put32(file, S * S * 4 + maskBytes);
    put32(file, 0);
    put32(file, 0);
    put32(file, 0);
    put32(file, 0);
    for (int y = S - 1; y >= 0; --y)
        file.append(reinterpret_cast<const char*>(&out[size_t(y) * S * 4]), S * 4);
    file.append(maskBytes, '\0'); // (la transparence est dans le canal alpha)
    std::error_code ec;
    fs::create_directories(ico.parent_path(), ec);
    return writeFile(ico, file);
}

bool createDesktop(const Target& target, std::string& error, fs::path* created)
{
#ifdef _WIN32
    fs::path desktop = g_testDesktop;
    if (desktop.empty()) {
        PWSTR raw = nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &raw))) {
            CoTaskMemFree(raw);
            error = "Bureau introuvable";
            return false;
        }
        desktop = raw;
        CoTaskMemFree(raw);
    }
    const fs::path file = desktop / fromUtf8(safeName(target.title) + ".lnk");

    // [Windows] Les raccourcis se créent par COM : un objet ShellLink, qu'on
    // remplit puis qu'on enregistre (IPersistFile).
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool ok = false;
    IShellLinkW* link = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                   reinterpret_cast<void**>(&link)))) {
        link->SetPath(target.program.c_str());
        link->SetArguments(fromUtf8(target.args).c_str());
        link->SetWorkingDirectory((target.workDir.empty() ? target.program.parent_path() : target.workDir).c_str());
        link->SetDescription(fromUtf8(target.title).c_str());
        if (!target.icon.empty())
            link->SetIconLocation(target.icon.c_str(), 0);
        IPersistFile* persist = nullptr;
        if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&persist)))) {
            ok = SUCCEEDED(persist->Save(file.c_str(), TRUE));
            persist->Release();
        }
        link->Release();
    }
    if (SUCCEEDED(init))
        CoUninitialize();
    if (!ok) {
        error = "impossible d'écrire le raccourci sur le Bureau";
        return false;
    }
    if (created)
        *created = file;
    SDL_Log("Raccourci créé : %s", toUtf8(file).c_str());
    return true;
#else
    (void)target;
    (void)created;
    error = "seulement sous Windows";
    return false;
#endif
}

bool addToSteam(const Target& target, const fs::path& cover, const fs::path& hero, std::string& error)
{
    const fs::path steam = pcgames::steamDir();
    if (steam.empty()) {
        error = "Steam n'est pas installé";
        return false;
    }
    if (pcgames::steamRunning()) {
        error = "fermez d'abord Steam (menu Steam > Quitter), puis recommencez";
        return false;
    }
    const std::vector<fs::path> accounts = steamAccounts(steam);
    if (accounts.empty()) {
        error = "aucun compte Steam sur ce PC (connectez-vous une fois à Steam)";
        return false;
    }

    const std::string exe = quoted(target.program);
    const std::string startDir = quoted(target.workDir.empty() ? target.program.parent_path() : target.workDir);
    // Le numéro que Steam donne à un jeu non-Steam : CRC32 du programme et
    // du nom, bit de poids fort mis. Il nomme aussi les images (grid/).
    const std::string seed = exe + target.title;
    const uint32_t appId = crc32(0, seed.data(), seed.size()) | 0x80000000u;

    bool added = false, already = false;
    for (const fs::path& account : accounts) {
        std::error_code ec;
        const fs::path config = account / "config";
        fs::create_directories(config / "grid", ec);
        const fs::path vdf = config / "shortcuts.vdf";
        std::string data = readFile(vdf);
        if (data.empty())
            data = std::string("\0shortcuts\0\x08\x08", 13);

        // Lecture : vérifier le fichier, compter les raccourcis, repérer un doublon.
        VdfReader reader{data};
        int next = 0;
        bool duplicate = false;
        size_t end = 0; // position du 0x08 qui ferme "shortcuts"
        if (static_cast<unsigned char>(data[0]) == 0x00) {
            reader.i = 1;
            if (lowerAscii(reader.text()) != "shortcuts")
                reader.ok = false;
            while (reader.ok && reader.i < data.size()) {
                const auto type = static_cast<unsigned char>(data[reader.i]);
                if (type == 0x08) {
                    end = reader.i;
                    break;
                }
                ++reader.i;
                const std::string key = reader.text();
                if (type != 0x00) {
                    reader.ok = false;
                    break;
                }
                std::vector<std::pair<std::string, std::string>> fields;
                reader.block(&fields);
                next = std::max(next, std::atoi(key.c_str()) + 1);
                std::string otherExe, otherArgs;
                for (const auto& [name, value] : fields) {
                    if (lowerAscii(name) == "exe")
                        otherExe = value;
                    else if (lowerAscii(name) == "launchoptions")
                        otherArgs = value;
                }
                duplicate = duplicate || (otherExe == exe && otherArgs == target.args);
            }
        } else {
            reader.ok = false;
        }
        if (!reader.ok || end == 0) {
            error = "le fichier des raccourcis Steam est illisible";
            continue;
        }

        // Les images, même si le jeu y était déjà (elles ont pu changer).
        auto copyImage = [&](const fs::path& image, const std::string& suffix) {
            if (image.empty() || !fs::is_regular_file(image, ec))
                return;
            fs::copy_file(image, config / "grid" / fromUtf8(std::to_string(appId) + suffix + toUtf8(image.extension())),
                          fs::copy_options::overwrite_existing, ec);
        };
        copyImage(cover, "p");     // jaquette (portrait)
        copyImage(hero, "_hero");  // grande image en haut de la fiche
        copyImage(hero.empty() ? cover : hero, ""); // vignette horizontale

        if (duplicate) {
            already = true;
            continue;
        }

        std::string entry;
        entry += '\x00';
        entry += std::to_string(next);
        entry += '\0';
        vdfInt(entry, "appid", appId);
        vdfText(entry, "AppName", target.title);
        vdfText(entry, "Exe", exe);
        vdfText(entry, "StartDir", startDir);
        vdfText(entry, "icon", target.icon.empty() ? std::string() : toUtf8(target.icon));
        vdfText(entry, "ShortcutPath", "");
        vdfText(entry, "LaunchOptions", target.args);
        vdfInt(entry, "IsHidden", 0);
        vdfInt(entry, "AllowDesktopConfig", 1);
        vdfInt(entry, "AllowOverlay", 1);
        vdfInt(entry, "OpenVR", 0);
        vdfInt(entry, "Devkit", 0);
        vdfText(entry, "DevkitGameID", "");
        vdfInt(entry, "DevkitOverrideAppID", 0);
        vdfInt(entry, "LastPlayTime", 0);
        vdfText(entry, "FlatpakAppID", "");
        entry += '\x00';
        entry += "tags";
        entry += '\0';
        entry += '\x08'; // fin de "tags"
        entry += '\x08'; // fin du raccourci

        // Une copie de l'ancien fichier, une fois (au cas où).
        if (fs::exists(vdf, ec) && !fs::exists(config / "shortcuts.vdf.nexoretro-backup", ec))
            fs::copy_file(vdf, config / "shortcuts.vdf.nexoretro-backup", ec);
        const std::string updated = data.substr(0, end) + entry + data.substr(end);
        if (!writeFile(vdf, updated)) {
            error = "impossible d'écrire dans le dossier de Steam";
            continue;
        }
        added = true;
        SDL_Log("Ajouté à Steam (%s) : %s", toUtf8(account.filename()).c_str(), target.title.c_str());
    }
    if (!added && already) {
        error = "ce jeu est déjà dans Steam";
        return false;
    }
    return added;
}

} // namespace shortcuts
