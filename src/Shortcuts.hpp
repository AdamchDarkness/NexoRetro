#pragma once
// Shortcuts : lancer un jeu sans ouvrir d'abord Nexo Retro.
//
//  - un raccourci sur le Bureau (fichier .lnk), avec la jaquette du jeu
//    comme icône ;
//  - un « jeu non-Steam » dans la bibliothèque Steam (fichier
//    shortcuts.vdf de Steam), avec ses images (jaquette, bannière).
//
// Les deux lancent « NexoRetro.exe --play <jeu> » (ou, pour un jeu PC, le
// jeu lui-même).

#include <filesystem>
#include <string>

namespace shortcuts {

struct Target {
    std::string title;              // UTF-8 : nom du raccourci
    std::filesystem::path program;  // le programme lancé
    std::string args;               // ses arguments (UTF-8)
    std::filesystem::path workDir;  // son dossier de travail (vide = celui du programme)
    std::filesystem::path icon;     // fichier .ico (vide = l'icône du programme)
};

// Une icône Windows (.ico 256 x 256) faite d'une image (jaquette .png/.jpg) :
// l'image entière, centrée, coins arrondis. false si l'image est illisible.
bool makeIcon(const std::filesystem::path& image, const std::filesystem::path& ico);

// Raccourci sur le Bureau. created : le fichier écrit.
bool createDesktop(const Target& target, std::string& error, std::filesystem::path* created = nullptr);

// Ajoute le jeu à Steam (Steam doit être fermé : il réécrit ce fichier en
// quittant). cover : image portrait (jaquette) ; hero : grande image
// horizontale (capture). Toutes deux facultatives.
bool addToSteam(const Target& target, const std::filesystem::path& cover, const std::filesystem::path& hero,
                std::string& error);

// Tests : écrire les raccourcis du Bureau dans ce dossier.
void setDesktopForTests(std::filesystem::path dir);

// Le programme en cours (NexoRetro.exe).
std::filesystem::path currentProgram();
// L'Explorateur de Windows : il ouvre une adresse (steam://, com.epicgames.launcher://)
// comme un double-clic.
std::filesystem::path explorerProgram();

} // namespace shortcuts
