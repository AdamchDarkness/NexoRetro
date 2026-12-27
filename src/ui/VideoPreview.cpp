#include "VideoPreview.hpp"

#include "../GlFunctions.hpp"
#include "../Json.hpp"
#include "../Library.hpp"
#include "../UserData.hpp"
#include "../Utf8.hpp"
#include "../net/Http.hpp"
#include "Covers.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <system_error>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#endif

namespace fs = std::filesystem;

namespace {

// Les formats que Windows sait lire sans rien installer.
constexpr const char* kVideoExtensions[] = {".mp4", ".m4v", ".wmv", ".mov"};

// Attente avant de lancer la vidéo du jeu montré (secondes).
constexpr double kDelay = 0.8;

// Largeur maximale gardée (une vidéo 1080p est réduite : c'est un aperçu).
constexpr int kMaxWidth = 960;

double seconds()
{
    return static_cast<double>(SDL_GetTicks()) / 1000.0;
}

} // namespace

VideoPreview::VideoPreview(fs::path cacheDir) : m_cacheDir(std::move(cacheDir))
{
    m_resolver = std::thread(&VideoPreview::resolver, this);
}

VideoPreview::~VideoPreview()
{
    stopDecoder();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_quit = true;
    }
    m_wake.notify_all();
    if (m_resolver.joinable())
        m_resolver.join();
    // (La texture est libérée par releaseTexture, avant le contexte OpenGL.)
}

void VideoPreview::configure(bool enabled, bool offline)
{
    m_enabled = enabled;
    m_offline = offline;
    if (!enabled) {
        stopDecoder();
        m_key.clear();
        m_hasImage = false;
    }
}

fs::path VideoPreview::localVideo(const Game& game) const
{
    // Le nom cherché : celui du fichier du jeu ; pour un jeu de boutique
    // (son "chemin" est son dossier), son titre.
    const bool storeGame = game.system->pc && !game.store.empty();
    const fs::path stem = storeGame ? fromUtf8(game.title) : game.path.stem();
    std::vector<fs::path> candidates;
    for (const char* ext : kVideoExtensions) {
        if (!storeGame) {
            fs::path beside = game.path;
            candidates.push_back(beside.replace_extension(ext));
        }
        candidates.push_back(m_cacheDir / game.system->id / fs::path(stem).concat(ext));
        candidates.push_back(m_cacheDir / fs::path(stem).concat(ext));
    }
    std::error_code ec;
    for (const fs::path& c : candidates)
        if (fs::is_regular_file(c, ec))
            return c;
    return {};
}

void VideoPreview::show(const Game* game)
{
    m_requested = true;
    if (!m_enabled || !game)
        return;
    const std::string key = UserData::keyOf(game->path);
    if (key != m_key) {
        stopDecoder();
        m_key = key;
        m_since = seconds();
        m_asked = false;
        m_playing.clear();
        m_hasImage = false;
        m_failed = false;
    }
    if (!m_asked && seconds() - m_since >= kDelay) {
        m_asked = true;
        // La vidéo à vous d'abord (cherchée tout de suite : quelques
        // fichiers à tester), sinon la bande-annonce Steam (en arrière-plan).
        if (const fs::path local = localVideo(*game); !local.empty()) {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_found[key] = local;
        } else if (!game->steamAppId.empty()) {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_jobs.push_front({key, game->steamAppId, true}); // (avant les téléchargements d'avance)
            }
            m_wake.notify_all();
        }
    }
    if (m_asked && m_playing.empty() && !m_failed) {
        fs::path file;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (const auto it = m_found.find(key); it != m_found.end())
                file = it->second;
        }
        if (!file.empty()) {
            m_playing = file;
            const unsigned generation = ++m_generation;
            m_decoder = std::thread(&VideoPreview::decoder, this, file, generation);
        }
    }
}

void VideoPreview::newFrame()
{
    // Personne n'a montré de jeu à l'image précédente : on arrête.
    if (!m_requested && !m_key.empty()) {
        stopDecoder();
        m_key.clear();
        m_playing.clear();
        m_hasImage = false;
    }
    m_requested = false;
}

void VideoPreview::stopDecoder()
{
    ++m_generation; // (le thread le voit et s'arrête)
    if (m_decoder.joinable())
        m_decoder.join();
    std::lock_guard<std::mutex> lock(m_frameMutex);
    m_frameNew = false;
}

void VideoPreview::releaseTexture()
{
    // (Appelé au lancement d'un jeu : la lecture s'arrête aussi.)
    stopDecoder();
    m_key.clear();
    m_playing.clear();
    if (m_texture)
        Covers::deleteTexture(m_texture);
    m_texture = 0;
    m_texW = m_texH = 0;
    m_hasImage = false;
}

bool VideoPreview::draw(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding)
{
    if (m_playing.empty())
        return false;
    // Une nouvelle image : envoyée à la carte graphique.
    {
        std::lock_guard<std::mutex> lock(m_frameMutex);
        if (m_frameNew && m_frameW > 0 && m_frameH > 0) {
            if (m_texture && m_texW == m_frameW && m_texH == m_frameH) {
                glBindTexture(GL_TEXTURE_2D, m_texture);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, m_frameW, m_frameH, GL_RGBA, GL_UNSIGNED_BYTE, m_frame.data());
            } else {
                if (m_texture)
                    Covers::deleteTexture(m_texture);
                m_texture = Covers::createTexture(m_frame.data(), m_frameW, m_frameH);
                m_texW = m_frameW;
                m_texH = m_frameH;
            }
            m_frameNew = false;
            m_hasImage = true;
        }
    }
    if (!m_hasImage || !m_texture)
        return false;
    // Recadrée pour remplir le rectangle sans être déformée (comme Covers::drawImage).
    const float boxAspect = (max.x - min.x) / (max.y - min.y);
    const float imgAspect = static_cast<float>(m_texW) / static_cast<float>(m_texH);
    ImVec2 uv0(0, 0), uv1(1, 1);
    if (imgAspect > boxAspect) {
        const float keep = boxAspect / imgAspect;
        uv0.x = (1 - keep) / 2;
        uv1.x = 1 - uv0.x;
    } else {
        const float keep = imgAspect / boxAspect;
        uv0.y = (1 - keep) / 2;
        uv1.y = 1 - uv0.y;
    }
    dl->AddImageRounded(static_cast<ImTextureID>(m_texture), min, max, uv0, uv1, IM_COL32_WHITE, rounding);
    return true;
}

// --- Bandes-annonces Steam -------------------------------------------------------

void VideoPreview::prefetch(const std::vector<Game>& games)
{
    std::error_code ec;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (const Game& g : games)
            if (!g.steamAppId.empty() && !fs::exists(steamFile(g.steamAppId), ec) &&
                !fs::exists(steamMissing(g.steamAppId), ec))
                m_jobs.push_back({UserData::keyOf(g.path), g.steamAppId, false});
    }
    m_wake.notify_all();
}

int VideoPreview::pending() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return static_cast<int>(m_jobs.size());
}

// Les bandes-annonces récentes de Steam sont en HLS : une liste de listes
// (une par qualité), chacune donnant un en-tête ("init") puis des morceaux de
// 3 secondes au format MP4 fragmenté. Collés bout à bout, en-tête puis
// morceaux, ils forment un MP4 que Windows sait lire. On garde la qualité
// 480p (un aperçu) et les 30 premières secondes (la vidéo est en boucle).
std::string VideoPreview::downloadHls(net::HttpClient& http, const std::string& masterUrl)
{
    // "https://.../hls_264_master.m3u8?t=123" -> "https://.../"
    auto folderOf = [](const std::string& url) {
        const std::string clean = url.substr(0, url.find('?'));
        return clean.substr(0, clean.rfind('/') + 1);
    };
    auto lines = [](const std::string& text) {
        std::vector<std::string> out;
        size_t start = 0;
        while (start < text.size()) {
            size_t end = text.find('\n', start);
            if (end == std::string::npos)
                end = text.size();
            std::string line = text.substr(start, end - start);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            out.push_back(std::move(line));
            start = end + 1;
        }
        return out;
    };
    const net::HttpResponse master = http.get(masterUrl, &m_quit);
    if (!master.ok())
        return {};
    // La qualité : 480p si elle existe, sinon la dernière (la plus légère).
    std::string variant;
    const std::vector<std::string> list = lines(master.body);
    for (size_t i = 0; i + 1 < list.size(); ++i)
        if (list[i].starts_with("#EXT-X-STREAM-INF")) {
            variant = list[i + 1];
            if (list[i].find("x480") != std::string::npos)
                break;
        }
    if (variant.empty())
        return {};
    const std::string variantUrl = folderOf(masterUrl) + variant;
    const net::HttpResponse playlist = http.get(variantUrl, &m_quit);
    if (!playlist.ok())
        return {};
    std::string init;
    std::vector<std::string> chunks;
    for (const std::string& line : lines(playlist.body)) {
        if (line.starts_with("#EXT-X-MAP:")) {
            const size_t a = line.find("URI=\"");
            const size_t b = a == std::string::npos ? a : line.find('"', a + 5);
            if (b != std::string::npos)
                init = line.substr(a + 5, b - a - 5);
        } else if (!line.empty() && line[0] != '#' && chunks.size() < 10) {
            chunks.push_back(line);
        }
    }
    if (init.empty() || chunks.empty())
        return {};
    const std::string folder = folderOf(variantUrl);
    net::HttpResponse part = http.get(folder + init, &m_quit);
    if (!part.ok())
        return {};
    std::string video = std::move(part.body);
    for (const std::string& chunk : chunks) {
        part = http.get(folder + chunk, &m_quit);
        if (!part.ok())
            break; // (ce qu'on a déjà suffit)
        video += part.body;
    }
    return video;
}

void VideoPreview::resolver()
{
    net::HttpClient http("NexoRetro");
    std::error_code ec;
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_wake.wait(lock, [&] { return m_quit || !m_jobs.empty(); });
            if (m_quit)
                return;
            job = std::move(m_jobs.front());
            m_jobs.pop_front();
        }
        const fs::path file = steamFile(job.steamId);
        if (!fs::exists(file, ec) && !fs::exists(steamMissing(job.steamId), ec) && !m_offline) {
            // Le magasin de Steam donne les vidéos d'un jeu :
            // {"<id>": {"success": true, "data": {"movies": [{"mp4": {"480": "https://..."}}]}}}
            const net::HttpResponse page =
                http.get("https://store.steampowered.com/api/appdetails?appids=" + job.steamId + "&filters=movies", &m_quit);
            std::string url, hls;
            json::Value root;
            if (page.ok() && json::Parser(page.body).parse(root))
                if (const json::Value* app = root.get(job.steamId))
                    if (const json::Value* data = app->get("data"))
                        if (const json::Value* movies = data->get("movies"); movies && !movies->items.empty()) {
                            const json::Value& movie = movies->items.front();
                            if (const json::Value* mp4 = movie.get("mp4")) {
                                url = mp4->string("480");
                                if (url.empty())
                                    url = mp4->string("max");
                            }
                            hls = movie.string("hls_h264");
                        }
            fs::create_directories(m_cacheDir, ec);
            std::string video;
            if (!url.empty()) {
                // Les anciennes bandes-annonces : un fichier MP4 entier.
                if (const net::HttpResponse r = http.get(url, &m_quit); r.ok())
                    video = r.body;
            } else if (!hls.empty()) {
                video = downloadHls(http, hls);
            }
            if (!video.empty()) {
                // Écrite à côté puis renommée : jamais de vidéo à moitié écrite.
                const fs::path part = fs::path(file).concat(".part");
                {
                    std::ofstream out(part, std::ios::binary);
                    out.write(video.data(), static_cast<std::streamsize>(video.size()));
                }
                fs::rename(part, file, ec);
                SDL_Log("Aperçu vidéo : bande-annonce Steam %s (%zu Ko)", job.steamId.c_str(), video.size() / 1024);
            } else if (page.ok() && !m_quit) {
                // Pas de vidéo pour ce jeu : on ne redemandera pas.
                std::ofstream(steamMissing(job.steamId)) << "";
            }
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        m_found[job.key] = fs::exists(file, ec) ? file : fs::path();
    }
}

// --- Lecture ----------------------------------------------------------------------

void VideoPreview::decoder(fs::path file, unsigned generation)
{
#ifdef _WIN32
    auto stopped = [&] { return m_generation != generation || m_quit; };
    auto fail = [&](const char* why) {
        SDL_Log("Aperçu vidéo : %s (%s)", why, toUtf8(file).c_str());
        std::lock_guard<std::mutex> lock(m_frameMutex);
        m_failed = true;
    };
    // [C++] Les objets COM se libèrent avec Release() : un petit "garde"
    // RAII le fait tout seul en sortant de la fonction, quel que soit le chemin.
    struct Releaser {
        IUnknown* p = nullptr;
        ~Releaser()
        {
            if (p)
                p->Release();
        }
    };
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    MFStartup(MF_VERSION, MFSTARTUP_LITE);
    {
        IMFAttributes* attrs = nullptr;
        MFCreateAttributes(&attrs, 1);
        Releaser attrsGuard{attrs};
        // Conversion en RGB faite par Windows (la vidéo est en YUV).
        if (attrs)
            attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
        IMFSourceReader* reader = nullptr;
        if (FAILED(MFCreateSourceReaderFromURL(file.c_str(), attrs, &reader)) || !reader) {
            fail("fichier illisible");
        } else {
            Releaser readerGuard{reader};
            const DWORD video = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
            reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
            reader->SetStreamSelection(video, TRUE);
            IMFMediaType* wanted = nullptr;
            MFCreateMediaType(&wanted);
            Releaser wantedGuard{wanted};
            wanted->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
            wanted->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
            IMFMediaType* actual = nullptr;
            UINT32 width = 0, height = 0;
            if (FAILED(reader->SetCurrentMediaType(video, nullptr, wanted)) ||
                FAILED(reader->GetCurrentMediaType(video, &actual))) {
                fail("format vidéo non pris en charge");
            } else {
                Releaser actualGuard{actual};
                MFGetAttributeSize(actual, MF_MT_FRAME_SIZE, &width, &height);
                // Le pas entre deux lignes (négatif : image rangée de bas en haut).
                INT32 stride = static_cast<INT32>(MFGetAttributeUINT32(actual, MF_MT_DEFAULT_STRIDE, width * 4));
                const int step = std::max(1, static_cast<int>((width + kMaxWidth - 1) / kMaxWidth));
                const int outW = static_cast<int>(width) / step, outH = static_cast<int>(height) / step;
                std::vector<uint8_t> rgba(static_cast<size_t>(outW) * outH * 4);
                auto start = std::chrono::steady_clock::now();
                LONGLONG first = -1;
                while (!stopped() && outW > 0 && outH > 0) {
                    DWORD flags = 0;
                    LONGLONG time = 0;
                    IMFSample* sample = nullptr;
                    if (FAILED(reader->ReadSample(video, 0, nullptr, &flags, &time, &sample))) {
                        fail("lecture interrompue");
                        break;
                    }
                    Releaser sampleGuard{sample};
                    if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
                        // En boucle : retour au début.
                        PROPVARIANT position{};
                        position.vt = VT_I8;
                        position.hVal.QuadPart = 0;
                        reader->SetCurrentPosition(GUID_NULL, position);
                        start = std::chrono::steady_clock::now();
                        first = -1;
                        continue;
                    }
                    if (!sample)
                        continue;
                    // À l'heure : on attend le moment de cette image (par
                    // petits bouts, pour s'arrêter vite si on change de jeu).
                    if (first < 0)
                        first = time;
                    const auto due = start + std::chrono::microseconds((time - first) / 10);
                    while (!stopped() && std::chrono::steady_clock::now() < due)
                        std::this_thread::sleep_for(std::min<std::chrono::steady_clock::duration>(
                            due - std::chrono::steady_clock::now(), std::chrono::milliseconds(15)));
                    if (stopped())
                        break;
                    IMFMediaBuffer* buffer = nullptr;
                    if (FAILED(sample->GetBufferByIndex(0, &buffer)) || !buffer)
                        continue;
                    Releaser bufferGuard{buffer};
                    // Le vrai pas entre deux lignes : Windows aligne souvent les
                    // lignes (854 points de large -> lignes de 864). IMF2DBuffer
                    // le donne ; sinon, on le déduit de la taille du tampon.
                    IMF2DBuffer* buffer2d = nullptr;
                    buffer->QueryInterface(IID_PPV_ARGS(&buffer2d));
                    Releaser buffer2dGuard{buffer2d};
                    BYTE* data = nullptr;
                    LONG pitch = 0;
                    DWORD length = 0;
                    bool locked = false;
                    if (buffer2d && SUCCEEDED(buffer2d->Lock2D(&data, &pitch))) {
                        locked = true;
                    } else if (SUCCEEDED(buffer->Lock(&data, nullptr, &length))) {
                        buffer2d = nullptr; // (déverrouiller par Unlock, pas Unlock2D)
                        locked = true;
                        // Le pas : la taille du tampon divisée par le nombre de
                        // lignes, lui-même parfois arrondi au multiple de 16
                        // (360 -> 368). Sinon, celui annoncé par le format.
                        pitch = stride;
                        for (const UINT32 rows : {height, (height + 15) / 16 * 16})
                            if (rows > 0 && length % rows == 0 && length / rows >= width * 4) {
                                pitch = static_cast<LONG>(length / rows) * (stride < 0 ? -1 : 1);
                                break;
                            }
                        if (pitch < 0) // (Lock donne le début du tampon : la DERNIÈRE ligne affichée)
                            data += static_cast<LONGLONG>(height - 1) * -pitch;
                    }
                    if (!locked)
                        continue;
                    {
                        // Pas négatif : image rangée de bas en haut (data = première ligne affichée).
                        for (int y = 0; y < outH; ++y) {
                            const BYTE* src = data + static_cast<LONGLONG>(y) * step * pitch;
                            uint8_t* dst = rgba.data() + static_cast<size_t>(y) * outW * 4;
                            for (int x = 0; x < outW; ++x, dst += 4) {
                                const BYTE* p = src + static_cast<size_t>(x) * step * 4;
                                dst[0] = p[2];
                                dst[1] = p[1];
                                dst[2] = p[0];
                                dst[3] = 255;
                            }
                        }
                        std::lock_guard<std::mutex> lock(m_frameMutex);
                        m_frame = rgba;
                        m_frameW = outW;
                        m_frameH = outH;
                        m_frameNew = true;
                    }
                    if (buffer2d)
                        buffer2d->Unlock2D();
                    else
                        buffer->Unlock();
                }
            }
        }
    }
    MFShutdown();
    if (SUCCEEDED(co))
        CoUninitialize();
#else
    (void)file;
    (void)generation;
#endif
}
