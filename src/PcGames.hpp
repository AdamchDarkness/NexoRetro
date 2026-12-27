#pragma once
// PcGames : les jeux PC déjà installés sur l'ordinateur, trouvés dans les
// boutiques (Steam, Epic Games, GOG, Ubisoft Connect), pour les lancer depuis
// Nexo Retro.
//
// Rien n'est copié ni modifié : on lit seulement ce que chaque boutique
// note de ses jeux installés.
//   Steam : steamapps/libraryfolders.vdf (les bibliothèques, une par disque)
//           puis un appmanifest_<id>.acf par jeu ;
//   Epic  : un fichier .item (du JSON) par jeu, dans ProgramData ;
//   GOG   : une clé du registre par jeu (HKLM\SOFTWARE\GOG.com\Games) ;
//   Ubisoft Connect : une clé du registre par jeu (Ubisoft\Launcher\Installs),
//           son nom dans la liste des programmes installés de Windows.
//
// Les autres jeux PC (sans boutique) sont ajoutés à la main, par leur .exe :
// voir Library::scan.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct Game;

namespace pcgames {

struct Found {
    std::string title;                 // UTF-8
    std::string store;                 // "Steam", "Epic Games", "GOG", "Ubisoft Connect"
    std::filesystem::path installDir;  // le dossier du jeu (sert aussi d'identifiant)
    std::string launch;                // adresse qui lance le jeu (steam://..., com.epicgames.launcher://...)
    std::filesystem::path exe;         // le programme du jeu, s'il est connu (GOG : lancé directement)
    std::string args;                  // ses arguments (GOG)
    std::filesystem::path workDir;     // dossier de travail du programme (GOG)
    std::string steamAppId;            // Steam : numéro du jeu (pour ses images)
    std::uintmax_t size = 0;           // octets, si la boutique le dit
};

// Les boutiques où chercher.
struct Stores {
    bool steam = true;
    bool epic = true;
    bool gog = true;
    bool ubisoft = true;
};

// Tous les jeux installés trouvés (quelques millisecondes : aucun dossier
// n'est parcouru en entier).
std::vector<Found> detect(const Stores& stores = {});

// Le dossier de Steam (vide s'il n'est pas installé).
std::filesystem::path steamDir();
// Steam est-il ouvert ? (Il réécrit ses raccourcis en quittant.)
bool steamRunning();

// Lance un jeu PC (par sa boutique, ou son programme). error : pourquoi
// ça n'a pas marché.
bool launch(const Game& game, std::string& error);
// Un programme lancé depuis ce dossier tourne-t-il ? (Pour compter le temps
// de jeu : la boutique lance le jeu, on ne sait pas lequel de ses programmes.)
bool runningFrom(const std::filesystem::path& dir);

// Tests : chercher dans <root>/Steam et <root>/Epic au lieu des vrais
// dossiers (et pas dans le registre de GOG).
void setTestRoot(std::filesystem::path root);

} // namespace pcgames
