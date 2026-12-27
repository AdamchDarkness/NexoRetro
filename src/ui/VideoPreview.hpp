#pragma once
// VideoPreview : l'aperçu vidéo du jeu choisi dans la bibliothèque.
//
// D'où vient la vidéo, dans l'ordre :
//   1. une vidéo à vous, posée à côté du jeu ("Zelda.sfc" -> "Zelda.mp4"),
//      ou dans <données>/videos/<console>/<nom du jeu>.mp4 ;
//   2. jeu Steam : sa bande-annonce, demandée au magasin de Steam puis
//      gardée dans <données>/videos/ (elle ne se télécharge qu'une fois).
// Sans vidéo, la bibliothèque montre à la place un diaporama des images du
// jeu (capture et écran-titre).
//
// La lecture est faite par Windows (Media Foundation, comme l'enregistrement
// des vidéos de speedrun) dans un thread à part : il dépose la dernière
// image dans un tampon, l'interface l'envoie à la carte graphique. Sans son :
// un aperçu ne doit pas surprendre.
//
// Sur Android et macOS : seulement le diaporama (pas de lecteur vidéo).

#include <imgui.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct Game;
namespace net {
class HttpClient;
}

class VideoPreview {
public:
    explicit VideoPreview(std::filesystem::path cacheDir);
    ~VideoPreview();
    VideoPreview(const VideoPreview&) = delete;
    VideoPreview& operator=(const VideoPreview&) = delete;

    // Réglages : aperçu actif ; hors ligne (rien n'est téléchargé, seules les
    // vidéos déjà là sont lues).
    void configure(bool enabled, bool offline);

    // Le jeu montré, à chaque image (nullptr = aucun). La vidéo démarre
    // après un court instant, pour ne pas en lancer une à chaque survol.
    void show(const Game* game);
    // Dessine l'image en cours dans [min, max] (recadrée pour remplir).
    // false : pas (encore) de vidéo pour ce jeu.
    bool draw(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding);

    // Une fois par image, avant l'interface : arrête la lecture si plus
    // personne ne montre de jeu (écran quitté, partie lancée).
    void newFrame();
    // La texture appartient au contexte OpenGL (voir Covers::releaseTextures).
    void releaseTexture();

    // Mode hors ligne : télécharger d'avance les bandes-annonces de ces jeux.
    void prefetch(const std::vector<Game>& games);
    int pending() const; // téléchargements en attente

    // Le fichier vidéo à vous pour ce jeu (vide s'il n'y en a pas).
    std::filesystem::path localVideo(const Game& game) const;

private:
    struct Job {
        std::string key;      // UserData::keyOf(jeu)
        std::string steamId;  // vide : pas de bande-annonce à chercher
        bool play = false;    // false : seulement télécharger (prefetch)
    };
    void resolver();
    std::string downloadHls(net::HttpClient& http, const std::string& masterUrl);
    void decoder(std::filesystem::path file, unsigned generation);
    void stopDecoder();
    std::filesystem::path steamFile(const std::string& id) const { return m_cacheDir / ("steam-" + id + ".mp4"); }
    std::filesystem::path steamMissing(const std::string& id) const { return m_cacheDir / ("steam-" + id + ".none"); }

    std::filesystem::path m_cacheDir;
    bool m_enabled = true;
    std::atomic<bool> m_offline{false};

    // Le jeu montré (thread principal).
    std::string m_key;
    double m_since = 0.0;       // depuis quand (secondes)
    bool m_requested = false;   // show() appelé pendant cette image
    bool m_asked = false;       // la recherche de sa vidéo est lancée
    std::filesystem::path m_playing;

    // Recherche et téléchargement (thread "resolver").
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<Job> m_jobs;
    std::map<std::string, std::filesystem::path> m_found; // clé -> vidéo (vide : aucune)
    std::atomic<bool> m_quit{false};
    std::thread m_resolver;

    // Lecture (thread "decoder").
    std::thread m_decoder;
    std::atomic<unsigned> m_generation{0}; // change à chaque nouvelle vidéo : l'ancien thread s'arrête
    std::mutex m_frameMutex;
    std::vector<uint8_t> m_frame; // RGBA
    int m_frameW = 0, m_frameH = 0;
    bool m_frameNew = false;
    std::atomic<bool> m_failed{false}; // (écrit par le thread de lecture)

    // La texture (thread principal).
    unsigned m_texture = 0;
    int m_texW = 0, m_texH = 0;
    bool m_hasImage = false;
};
