#pragma once
// LibraryTools : ce qu'on peut faire de la bibliothèque tout entière.
//
//  - l'exporter en tableau (CSV, pour un tableur) ou en page web (HTML) :
//    une liste de sa collection à garder, imprimer ou partager ;
//  - y trouver les doublons (le même fichier en double) et les versions
//    multiples d'un même jeu (Europe, USA, Japon, révisions...) ;
//  - la nettoyer : fichiers vides, pistes ou disques introuvables, jeux sans
//    jaquette.

#include "Library.hpp"
#include "UserData.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace scrape {
class Scraper;
}

namespace library_tools {

// Écrit le fichier, renvoie un message pour l'utilisateur.
std::string exportCsv(const std::vector<Game>& games, const UserData& userData, const scrape::Scraper& scraper,
                      const std::filesystem::path& file);
std::string exportHtml(const std::vector<Game>& games, const UserData& userData, const scrape::Scraper& scraper,
                       const std::filesystem::path& file);

// Un même jeu (même console, même nom) présent plusieurs fois.
struct Duplicates {
    std::vector<const Game*> games;
    bool identical = false; // tous le même fichier (sinon : régions ou versions différentes)
};
// [C++] Les pointeurs visent les jeux de "games" : à recalculer après un
// nouveau scan de la bibliothèque.
std::vector<Duplicates> findDuplicates(const std::vector<Game>& games);

// Le nettoyeur : ce qui cloche dans la bibliothèque. (Des chemins et non des
// pointeurs : la liste survit à un nouveau scan.)
struct Cleanup {
    std::vector<std::filesystem::path> empty; // fichier vide (0 octet) : téléchargement raté, copie interrompue
    struct Missing {
        std::filesystem::path game;
        std::vector<std::string> parts; // les fichiers cités mais absents ("Piste 2.bin")
    };
    std::vector<Missing> missing;               // .cue, .m3u, .gdi dont une piste ou un disque manque
    std::vector<std::filesystem::path> noCover; // ni jaquette choisie, ni trouvée en ligne
    size_t duplicates = 0;                      // groupes de doublons (voir findDuplicates)
    bool clean() const { return empty.empty() && missing.empty() && noCover.empty() && duplicates == 0; }
};
Cleanup analyze(const std::vector<Game>& games, const UserData& userData, const scrape::Scraper& scraper);
// Les fichiers cités par un .cue, .m3u ou .gdi qui n'existent pas.
std::vector<std::string> missingParts(const std::filesystem::path& game);

} // namespace library_tools
