#pragma once
// OnlineLog : ce que le jeu en ligne retient d'une fois sur l'autre.
//
//  - l'historique des parties en ligne (avec qui, à quoi, combien de temps,
//    la qualité de la connexion) ;
//  - les salons récemment rejoints (pour les rejoindre d'un clic, et voir
//    quand l'hôte d'un salon permanent l'ouvre de nouveau) ;
//  - les personnes bannies de mes salons (elles ne peuvent plus revenir).
//
// Trois petits fichiers texte dans le dossier des données, une ligne par
// élément, champs séparés par des tabulations.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// Une partie en ligne terminée.
struct OnlineGame {
    long long start = 0;  // heure de début (secondes depuis 1970)
    int seconds = 0;      // durée
    std::string title;    // le jeu
    std::string systemId;
    std::string gamePath; // le fichier de CE PC (pour relancer le même jeu)
    // 0 = j'étais l'hôte, 1 = joueur, 2 = spectateur
    int role = 0;
    std::string salonName;
    std::string salonCode; // code pour revenir (hôte : vide si le salon n'était pas permanent)
    bool permanent = false; // salon permanent (le même code à chaque fois)
    std::vector<std::string> players; // les autres membres (pseudos)
    int pingAverage = -1;  // ms, -1 = inconnu
    int pingWorst = -1;
    int desyncs = 0;
    bool turns = false;    // à tour de rôle
};

// Un salon rejoint (côté invité).
struct RecentSalon {
    std::string code;
    std::string name;
    std::string host; // pseudo de l'hôte
    long long lastJoined = 0;
};

// Une personne bannie de mes salons.
struct BannedPlayer {
    uint64_t playerId = 0; // identifiant de son émulateur (0 : ancienne version, on compare le pseudo)
    std::string name;
};

class OnlineLog {
public:
    void load(const std::filesystem::path& dataDir);

    const std::vector<OnlineGame>& games() const { return m_games; } // la plus récente d'abord
    void addGame(const OnlineGame& game);
    void removeGame(size_t index);

    const std::vector<RecentSalon>& recent() const { return m_recent; } // le plus récent d'abord
    void rememberSalon(const RecentSalon& salon);
    void forgetSalon(size_t index);

    const std::vector<BannedPlayer>& bans() const { return m_bans; }
    void setBans(const std::vector<BannedPlayer>& bans);

private:
    void saveGames() const;
    void saveRecent() const;
    void saveBans() const;

    std::filesystem::path m_dir;
    std::vector<OnlineGame> m_games;
    std::vector<RecentSalon> m_recent;
    std::vector<BannedPlayer> m_bans;
};
