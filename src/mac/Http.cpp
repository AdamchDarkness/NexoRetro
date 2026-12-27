// HttpClient sous macOS : les téléchargements passent par libcurl, la
// bibliothèque fournie avec macOS (rien à ajouter au paquet). Les
// certificats HTTPS sont vérifiés avec ceux du système.
// Même interface que la version Windows (net/Http.cpp, WinHTTP).

#include "../net/Http.hpp"

#include <curl/curl.h>

#include <mutex>

namespace net {

namespace {

// [C] curl_global_init doit être appelé une fois, avant tout le reste, et
// n'est pas sûr entre plusieurs threads : std::call_once s'en charge.
void initCurl()
{
    static std::once_flag once;
    std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
}

// Ce que les fonctions de rappel de curl reçoivent (leur "userdata").
struct Transfer {
    std::string* body;
    const std::atomic<bool>* cancel;
    HttpClient::Progress* progress;
};

// [C] Fonction de rappel : curl nous donne les octets reçus, morceau par morceau.
size_t onData(char* data, size_t size, size_t count, void* user)
{
    auto* t = static_cast<Transfer*>(user);
    t->body->append(data, size * count);
    return size * count;
}

// Appelée régulièrement pendant le transfert : avance et annulation.
// Renvoyer autre chose que 0 arrête le téléchargement.
int onProgress(void* user, curl_off_t total, curl_off_t received, curl_off_t, curl_off_t)
{
    auto* t = static_cast<Transfer*>(user);
    if (t->progress) {
        t->progress->total = static_cast<uint64_t>(total > 0 ? total : 0);
        t->progress->received = static_cast<uint64_t>(received);
    }
    return t->cancel && *t->cancel ? 1 : 0;
}

// Les réglages communs à GET et POST, puis le transfert lui-même.
HttpResponse perform(CURL* curl, const std::string& url, const std::string& userAgent, Transfer& transfer)
{
    HttpResponse response;
    char error[CURL_ERROR_SIZE] = {};
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, userAgent.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L); // suit les redirections (GitHub, buildbot)
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L); // indispensable dans un thread
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, ""); // gzip accepté
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, onData);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &transfer);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, onProgress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &transfer);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    transfer.body = &response.body;

    const CURLcode code = curl_easy_perform(curl);
    if (code == CURLE_OK) {
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        response.status = static_cast<int>(status);
    } else {
        response.body.clear();
        response.error = code == CURLE_ABORTED_BY_CALLBACK ? "annulé" : (error[0] ? error : curl_easy_strerror(code));
    }
    return response;
}

} // namespace

HttpClient::HttpClient(const char* userAgent) : m_session(new std::string(userAgent ? userAgent : "NexoRetro"))
{
    initCurl();
}

HttpClient::~HttpClient()
{
    delete static_cast<std::string*>(m_session);
}

HttpResponse HttpClient::get(const std::string& url, const std::atomic<bool>* cancel, Progress* progress)
{
    if (cancel && *cancel)
        return {.status = 0, .body = {}, .error = "annulé"};
    CURL* curl = curl_easy_init();
    if (!curl)
        return {.status = 0, .body = {}, .error = "téléchargement indisponible"};
    Transfer transfer{nullptr, cancel, progress};
    HttpResponse response = perform(curl, url, *static_cast<std::string*>(m_session), transfer);
    curl_easy_cleanup(curl);
    return response;
}

HttpResponse HttpClient::post(const std::string& url, const std::string& body, const std::string& contentType)
{
    CURL* curl = curl_easy_init();
    if (!curl)
        return {.status = 0, .body = {}, .error = "envoi indisponible"};
    // [C] curl_slist : une liste chaînée d'en-têtes, à libérer après le transfert.
    const std::string header = "Content-Type: " + contentType;
    curl_slist* headers = curl_slist_append(nullptr, header.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body.size()));
    Transfer transfer{nullptr, nullptr, nullptr};
    HttpResponse response = perform(curl, url, *static_cast<std::string*>(m_session), transfer);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return response;
}

} // namespace net
