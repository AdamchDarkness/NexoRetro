#include "PcGames.hpp"

#include "Json.hpp"
#include "Library.hpp"
#include "Utf8.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>
#include <cstdlib>
#include <system_error>
#include <tuple>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h> // ShellExecuteW
#include <shlobj.h>   // SHGetKnownFolderPath
#include <tlhelp32.h> // la liste des programmes ouverts
#endif

namespace fs = std::filesystem;

namespace pcgames {

namespace {

fs::path g_testRoot; // (tests : voir setTestRoot)

std::string readText(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

std::string lower(std::string text)
{
    for (char& c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

// Le format texte de Valve (VDF) : des "clés" "valeurs" entre guillemets et
// des { } pour les blocs. Pour ce qu'on y cherche, une liste de mots suffit :
// la valeur d'une clé est le mot qui la suit (s'il n'est pas une accolade).
std::vector<std::string> vdfTokens(const std::string& text)
{
    std::vector<std::string> tokens;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '{' || c == '}') {
            tokens.emplace_back(1, c);
        } else if (c == '"') {
            std::string word;
            for (++i; i < text.size() && text[i] != '"'; ++i) {
                if (text[i] == '\\' && i + 1 < text.size())
                    ++i; // \\ -> \ ; \" -> "
                word += text[i];
            }
            tokens.push_back(std::move(word));
        }
    }
    return tokens;
}

// Toutes les valeurs d'une clé (sans tenir compte des majuscules).
std::vector<std::string> vdfValues(const std::vector<std::string>& tokens, std::string_view key)
{
    std::vector<std::string> values;
    for (size_t i = 0; i + 1 < tokens.size(); ++i)
        if (lower(tokens[i]) == key && tokens[i + 1] != "{" && tokens[i + 1] != "}")
            values.push_back(tokens[++i]);
    return values;
}

std::string vdfValue(const std::vector<std::string>& tokens, std::string_view key)
{
    const std::vector<std::string> v = vdfValues(tokens, key);
    return v.empty() ? std::string() : v.front();
}

#ifdef _WIN32
std::wstring widen(const std::string& text)
{
    if (text.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
    return out;
}

// Une valeur texte du registre (vide si absente).
std::wstring regText(HKEY root, const std::wstring& subKey, const wchar_t* name)
{
    DWORD bytes = 0;
    if (RegGetValueW(root, subKey.c_str(), name, RRF_RT_REG_SZ, nullptr, nullptr, &bytes) != ERROR_SUCCESS || bytes == 0)
        return {};
    std::wstring value(bytes / sizeof(wchar_t), L'\0');
    if (RegGetValueW(root, subKey.c_str(), name, RRF_RT_REG_SZ, nullptr, value.data(), &bytes) != ERROR_SUCCESS)
        return {};
    value.resize(wcsnlen(value.c_str(), value.size()));
    return value;
}

fs::path knownFolder(REFKNOWNFOLDERID id)
{
    PWSTR raw = nullptr;
    fs::path result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &raw)))
        result = raw;
    CoTaskMemFree(raw);
    return result;
}
#endif

// Les "applications" Steam qui ne sont pas des jeux.
bool steamTool(const std::string& appId, const std::string& name)
{
    static const std::set<std::string> ids = {"228980", "1070560", "1391110", "1628350", "250820", "1493710", "1826330"};
    if (ids.count(appId))
        return true;
    const std::string n = lower(name);
    for (const char* word : {"redistributable", "steamworks", "proton ", "steam linux runtime", "steamvr", "dedicated server"})
        if (n.find(word) != std::string::npos)
            return true;
    return n.rfind("proton", 0) == 0;
}

void detectSteam(std::vector<Found>& out)
{
    const fs::path steam = steamDir();
    if (steam.empty())
        return;
    std::error_code ec;
    // Les bibliothèques : celle de Steam, puis une par disque choisie par l'utilisateur.
    std::vector<fs::path> libraries = {steam};
    for (const std::string& path : vdfValues(vdfTokens(readText(steam / "steamapps" / "libraryfolders.vdf")), "path")) {
        const fs::path lib = fromUtf8(path);
        if (std::none_of(libraries.begin(), libraries.end(), [&](const fs::path& l) { return fs::equivalent(l, lib, ec); }))
            libraries.push_back(lib);
    }
    for (const fs::path& lib : libraries) {
        const fs::path apps = lib / "steamapps";
        for (auto it = fs::directory_iterator(apps, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            const std::string file = toUtf8(it->path().filename());
            if (!file.starts_with("appmanifest_") || !file.ends_with(".acf"))
                continue;
            const std::vector<std::string> tokens = vdfTokens(readText(it->path()));
            const std::string appId = vdfValue(tokens, "appid");
            const std::string name = vdfValue(tokens, "name");
            const std::string dir = vdfValue(tokens, "installdir");
            // StateFlags : 4 = entièrement installé (sinon téléchargement en cours).
            const int state = std::atoi(vdfValue(tokens, "stateflags").c_str());
            if (appId.empty() || name.empty() || dir.empty() || !(state & 4) || steamTool(appId, name))
                continue;
            Found f;
            f.installDir = apps / "common" / fromUtf8(dir);
            if (!fs::is_directory(f.installDir, ec))
                continue;
            f.title = name;
            f.store = "Steam";
            f.launch = "steam://rungameid/" + appId;
            f.steamAppId = appId;
            f.size = std::strtoull(vdfValue(tokens, "sizeondisk").c_str(), nullptr, 10);
            out.push_back(std::move(f));
        }
    }
}

void detectEpic(std::vector<Found>& out)
{
#ifdef _WIN32
    const fs::path manifests = !g_testRoot.empty() ? g_testRoot / "Epic"
                               : knownFolder(FOLDERID_ProgramData) / "Epic" / "EpicGamesLauncher" / "Data" / "Manifests";
    std::error_code ec;
    for (auto it = fs::directory_iterator(manifests, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        if (lower(toUtf8(it->path().extension())) != ".item")
            continue;
        json::Value root;
        const std::string text = readText(it->path());
        if (!json::Parser(text).parse(root) || root.type != json::Value::Type::Object)
            continue;
        const std::string app = root.string("AppName");
        const std::string main = root.string("MainGameAppName");
        const json::Value* incomplete = root.get("bIsIncompleteInstall");
        if (app.empty() || (!main.empty() && main != app) || (incomplete && incomplete->text == "true"))
            continue; // (un contenu additionnel, ou une installation pas finie)
        // Seulement les jeux (pas Unreal Engine ni les outils).
        if (const json::Value* categories = root.get("AppCategories")) {
            const bool game = std::any_of(categories->items.begin(), categories->items.end(),
                                          [](const json::Value& c) { return c.text == "games"; });
            if (!game)
                continue;
        }
        Found f;
        f.title = root.string("DisplayName");
        f.installDir = fromUtf8(root.string("InstallLocation"));
        if (f.title.empty() || f.installDir.empty() || !fs::is_directory(f.installDir, ec))
            continue;
        f.store = "Epic Games";
        // Lancer par le lanceur d'Epic (connexion, mises à jour, sauvegardes en ligne).
        f.launch = "com.epicgames.launcher://apps/" + root.string("CatalogNamespace") + "%3A" +
                   root.string("CatalogItemId") + "%3A" + app + "?action=launch&silent=true";
        if (const std::string exe = root.string("LaunchExecutable"); !exe.empty())
            f.exe = f.installDir / fromUtf8(exe);
        if (const json::Value* size = root.get("InstallSize"))
            f.size = std::strtoull(size->text.c_str(), nullptr, 10);
        out.push_back(std::move(f));
    }
#else
    (void)out;
#endif
}

void detectGog(std::vector<Found>& out)
{
#ifdef _WIN32
    if (!g_testRoot.empty())
        return;
    for (const wchar_t* base : {L"SOFTWARE\\WOW6432Node\\GOG.com\\Games", L"SOFTWARE\\GOG.com\\Games"}) {
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, base, 0, KEY_READ, &key) != ERROR_SUCCESS)
            continue;
        wchar_t name[256];
        for (DWORD i = 0;; ++i) {
            DWORD length = static_cast<DWORD>(std::size(name));
            if (RegEnumKeyExW(key, i, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                break;
            const std::wstring sub = std::wstring(base) + L"\\" + name;
            if (!regText(HKEY_LOCAL_MACHINE, sub, L"dependsOn").empty())
                continue; // un contenu additionnel
            Found f;
            f.title = toUtf8(fs::path(regText(HKEY_LOCAL_MACHINE, sub, L"gameName")));
            f.installDir = regText(HKEY_LOCAL_MACHINE, sub, L"path");
            f.exe = regText(HKEY_LOCAL_MACHINE, sub, L"exe");
            f.args = toUtf8(fs::path(regText(HKEY_LOCAL_MACHINE, sub, L"launchParam")));
            f.workDir = regText(HKEY_LOCAL_MACHINE, sub, L"workingDir");
            std::error_code ec;
            if (f.title.empty() || f.installDir.empty() || f.exe.empty() || !fs::is_regular_file(f.exe, ec))
                continue;
            if (f.workDir.empty())
                f.workDir = f.exe.parent_path();
            f.store = "GOG";
            out.push_back(std::move(f));
        }
        RegCloseKey(key);
        if (!out.empty())
            break; // (la même liste, vue par les deux chemins)
    }
#else
    (void)out;
#endif
}

// Ubisoft Connect : Launcher\Installs\<numéro> donne le dossier du jeu ; son
// nom est dans la liste des programmes installés ("Uplay Install <numéro>").
// Le lanceur d'Ubisoft le démarre par son adresse uplay://launch/<numéro>/0.
void detectUbisoft(std::vector<Found>& out)
{
#ifdef _WIN32
    if (!g_testRoot.empty())
        return;
    const std::wstring base = L"SOFTWARE\\WOW6432Node\\Ubisoft\\Launcher\\Installs";
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, base.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS)
        return;
    wchar_t id[64];
    for (DWORD i = 0;; ++i) {
        DWORD length = static_cast<DWORD>(std::size(id));
        if (RegEnumKeyExW(key, i, id, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        Found f;
        f.installDir = fs::path(regText(HKEY_LOCAL_MACHINE, base + L"\\" + id, L"InstallDir")).make_preferred();
        std::error_code ec;
        if (f.installDir.empty() || !fs::is_directory(f.installDir, ec))
            continue;
        // (InstallDir finit par "/" : sans lui, filename() donne le nom du dossier.)
        if (f.installDir.filename().empty())
            f.installDir = f.installDir.parent_path();
        const std::wstring uninstall =
            std::wstring(L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Uplay Install ") + id;
        f.title = toUtf8(fs::path(regText(HKEY_LOCAL_MACHINE, uninstall, L"DisplayName")));
        if (f.title.empty())
            f.title = toUtf8(f.installDir.filename()); // (à défaut : le nom de son dossier)
        f.store = "Ubisoft Connect";
        f.launch = "uplay://launch/" + toUtf8(fs::path(id)) + "/0";
        out.push_back(std::move(f));
    }
    RegCloseKey(key);
#else
    (void)out;
#endif
}

} // namespace

void setTestRoot(fs::path root)
{
    g_testRoot = std::move(root);
}

fs::path steamDir()
{
    std::error_code ec;
    if (!g_testRoot.empty())
        return fs::is_directory(g_testRoot / "Steam" / "steamapps", ec) ? g_testRoot / "Steam" : fs::path();
#ifdef _WIN32
    for (const auto& [root, key, value] :
         {std::tuple{HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath"},
          std::tuple{HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath"}}) {
        const fs::path dir = fs::path(regText(root, key, value)).make_preferred();
        if (!dir.empty() && fs::is_directory(dir / "steamapps", ec))
            return dir;
    }
#endif
    return {};
}

std::vector<Found> detect(const Stores& stores)
{
    std::vector<Found> games;
    const Uint64 start = SDL_GetTicks();
    if (stores.steam)
        detectSteam(games);
    if (stores.epic)
        detectEpic(games);
    if (stores.gog)
        detectGog(games);
    if (stores.ubisoft)
        detectUbisoft(games);
    SDL_Log("Jeux PC : %zu trouvés (%llu ms)", games.size(), static_cast<unsigned long long>(SDL_GetTicks() - start));
    return games;
}

bool steamRunning()
{
    if (!g_testRoot.empty())
        return false; // (tests : le faux Steam n'est jamais ouvert)
#ifdef _WIN32
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return false;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    for (BOOL ok = Process32FirstW(snapshot, &entry); ok && !found; ok = Process32NextW(snapshot, &entry))
        found = _wcsicmp(entry.szExeFile, L"steam.exe") == 0;
    CloseHandle(snapshot);
    return found;
#else
    return false;
#endif
}

bool launch(const Game& game, std::string& error)
{
#ifdef _WIN32
    // ShellExecute : comme un double-clic. Une adresse steam:// ouvre Steam,
    // qui lance le jeu ; un programme démarre dans son dossier de travail.
    const bool direct = game.launch.empty();
    const std::wstring target = direct ? game.exe.wstring() : widen(game.launch);
    const std::wstring args = widen(game.args);
    const std::wstring dir = (game.workDir.empty() ? game.exe.parent_path() : game.workDir).wstring();
    const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", target.c_str(),
                                                                direct && !args.empty() ? args.c_str() : nullptr,
                                                                direct && !dir.empty() ? dir.c_str() : nullptr, SW_SHOWNORMAL));
    if (result > 32)
        return true;
    error = result == SE_ERR_NOASSOC ? game.store + " n'est pas installé" : "lancement impossible (code " + std::to_string(result) + ")";
    return false;
#else
    (void)game;
    error = "les jeux PC ne se lancent que sous Windows";
    return false;
#endif
}

bool runningFrom(const fs::path& dir)
{
#ifdef _WIN32
    if (dir.empty())
        return false;
    // Jeu ajouté à la main : on a son programme, on surveille son dossier.
    std::error_code ec;
    if (fs::is_regular_file(dir, ec))
        return runningFrom(dir.parent_path());
    // Comparaison sans majuscules, dossier terminé par "\" (pour que
    // "C:\Jeux\Doom" ne corresponde pas à "C:\Jeux\Doom 2").
    std::wstring prefix = fs::path(dir).make_preferred().wstring();
    if (!prefix.empty() && prefix.back() != L'\\')
        prefix += L'\\';
    CharLowerBuffW(prefix.data(), static_cast<DWORD>(prefix.size()));
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return false;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    for (BOOL ok = Process32FirstW(snapshot, &entry); ok && !found; ok = Process32NextW(snapshot, &entry)) {
        const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        if (!process)
            continue;
        wchar_t path[MAX_PATH * 2];
        DWORD size = static_cast<DWORD>(std::size(path));
        if (QueryFullProcessImageNameW(process, 0, path, &size)) {
            CharLowerBuffW(path, size);
            found = std::wstring_view(path, size).starts_with(prefix);
        }
        CloseHandle(process);
    }
    CloseHandle(snapshot);
    return found;
#else
    (void)dir;
    return false;
#endif
}

} // namespace pcgames
