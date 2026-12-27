#pragma once
// App : le chef d'orchestre. Il possède tous les modules et passe d'un mode
// à l'autre : interface (bibliothèque...) <-> jeu (avec son menu pause).

#include "Achievements.hpp"
#include "ui/AchievementPopup.hpp"
#include "AppUpdater.hpp"
#include "Audio.hpp"
#include "Bios.hpp"
#include "CoreUpdater.hpp"
#include "Discord.hpp"
#include "Paths.hpp"
#include "ui/TouchPad.hpp"
#include "PortableCopy.hpp"
#include "Speedrun.hpp"
#include "SpeedrunCom.hpp"
#include "VideoRecorder.hpp"
#include "FileDialogs.hpp"
#include "FileHasher.hpp"
#include "Remaps.hpp"
#include "Rewind.hpp"
#include "Input.hpp"
#include "Library.hpp"
#include "Settings.hpp"
#include "Ui.hpp"
#include "UserData.hpp"
#include "Video.hpp"
#include "VoiceChat.hpp"
#include "ui/Covers.hpp"
#include "ui/VideoPreview.hpp"
#include "ui/PauseMenu.hpp"
#include "net/LinkPlay.hpp"
#include "net/LinkTunnel.hpp"
#include "net/Netplay.hpp"
#include "net/Session.hpp"
#include "net/Socket.hpp"
#include "scrape/Scraper.hpp"
#include "ui/Screens.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class Core;

struct AppOptions {
    std::filesystem::path dataDir; // contient cores/, bios/, roms/, saves/
    std::filesystem::path core;    // si fourni : lancement direct d'un jeu
    std::filesystem::path rom;
    // --play <jeu> : raccourci du Bureau ou de Steam. Le jeu démarre tout de
    // suite, et Nexo Retro se ferme avec lui.
    std::filesystem::path play;
    bool dataDirGiven = false;
    std::filesystem::path testPc;  // --test-pc <dossier> : faux Steam/Epic (tests)     // --data donné (le répéter dans les raccourcis)
    // Mode test : quitter après N images, en écrivant une capture d'écran.
    long long maxFrames = 0;
    std::filesystem::path exitScreenshot;
    // --clavier : n'écouter que le clavier ; --manette N : que la manette N.
    Input::Source inputSource = Input::Source::Auto;
    int inputPad = 0;
    std::string startScreen;       // "library", "game", "bios"... (tests)
    std::string link;              // nexoretro://join?code=... (ouvert par un QR code ou un clic)
    bool openMenu = false;         // ouvrir le menu pause dès le lancement (tests)
    // Test réseau automatique : l'hôte écrit son code dans ce fichier,
    // l'invité le lit et se connecte ; ils échangent un message puis quittent.
    std::filesystem::path netTestHost;
    std::filesystem::path netTestJoin;
    std::string netTestPassword;
    int netTestExpect = 1;     // hôte : nombre d'amis attendus
    bool netTestGame = false;  // hôte : choisir le premier jeu de la bibliothèque
    int netTestPlayFrames = 0; // hôte : lancer une partie en ligne de N images
    int simulatedLatencyMs = 0; // --net-latency : ping simulé (tester sur un seul PC)
    std::string testRemove;     // --test-remove hide|trash : retire le premier jeu (tests)
    std::filesystem::path importBios; // --import-bios <fichier, dossier ou .zip> : comme un dépôt sur l'écran BIOS
    std::filesystem::path exportLibrary; // --export-library <fichier.csv|.html>
    std::string testSpeedrun;            // --test-speedrun 60,200,400 : F5 à ces tours de boucle du jeu
    bool netTestNight = false;
    std::filesystem::path testLss;     // --test-lss <fichier.lss> : import puis export LiveSplit (journal)
    std::string testSrcom;             // --test-srcom "<jeu>" : recherche speedrun.com (journal)
    bool openSlots = false;
    bool welcome = false;              // --welcome : montrer l'assistant du premier lancement
    int welcomeStep = 0;               // --welcome-step n : à cette étape (captures)            // --slots : ouvre les emplacements de sauvegarde (avec --menu)
    std::filesystem::path netTestRelay;     // --net-relay <fichier> : servir de relais, code écrit dans ce fichier
    std::filesystem::path netTestRelayCode; // --net-relay-code <fichier> : héberger par ce relais           // --net-night : soirée jeu de test (hôte)
    bool testDuplicates = false;         // --test-duplicates : affiche les doublons dans le journal
    bool testCleanup = false;            // --test-cleanup : ouvre le nettoyeur, son résultat dans le journal
    std::filesystem::path portableCopy; // --portable-copy <dossier> : comme le bouton des Paramètres
    std::vector<std::filesystem::path> drop; // --drop <fichier> : comme un glisser-déposer (répétable)
    std::filesystem::path exportBios; // --export-bios <fichier.zip> : comme le bouton des Paramètres
    std::string installExternal; // --install-external ps3|ps4|xbox|x360 : comme le bouton "Installer"
    std::string importSystemId;  // --import-system <console> <dossier> : comme "Importer…" (fichiers système)
    std::filesystem::path importSystemDir;
    int netTestStart = 0;       // --net-start N : point de départ de l'hôte (0 à 3, voir OnlineState)
    bool netTestLink = false;
    bool testPlay = false;
    bool testResume = false;
    bool openControls = false; // --controls (avec --menu) : ouvre l'écran "Commandes" (tests) // --test-resume : comme "Reprendre" (sauvegarde automatique) sur le premier jeu
    bool bigPicture = false;    // --big-picture : démarre en mode Big Picture (tests)
    int libraryView = -1;       // --library-view 0|1|2 : grille, liste ou carrousel (tests, non enregistré)
    int settingsTab = -1;       // --settings-tab N : onglet des Paramètres à ouvrir (tests)      // --test-play : lance le premier jeu de la bibliothèque (tests)   // --net-link : partie en mode câble link (chacun son jeu)
};

class App {
public:
    explicit App(AppOptions options);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    int run();

private:
    enum class Mode { Interface, Playing };

    bool init();
    void handleEvent(const SDL_Event& event);
    void drawUi();
    void drawFps();
    void updateNetwork();
    void updateServices(); // chat vocal, mise à jour des cores, Discord
    void updateAppUpdates(); // nouvelle version de Nexo Retro : annonce, téléchargement
    void installAppUpdate(); // "Installer maintenant"
    bool playingOnline() const; // une partie ou un salon en ligne est en cours
    DiscordPresence::Activity discordActivity() const;
    void updateSalonGame();
    void updateNetplay();
    bool launchNetplayGame(const Game& game);
    void applyPendingState(); // recharge la sauvegarde d'état demandée au lancement
    void updateLink();      // câble link : lancement, relais, fin
    void drawLinkOverlay();
    void runNetplayFrames();
    void drawNetplayOverlay();
    void drawOnlineStats(); // en ligne : qui parle, ping et pertes
    void drawNetGraph();    // en ligne : graphique de la connexion (30 dernières secondes)
    void drawTurnBanner();  // à tour de rôle : à qui la manette
    void updateOnlineLog(); // historique des parties, salons récents, salons surveillés
    void finishOnlineRecord();
    Input::PadState scriptedInput() const;
    void updateNetTest(const net::Session::Event* event);

    // netplay : partie en ligne (sans charger ni écraser la sauvegarde du joueur).
    // keepSave (en ligne, hôte) : partir de sa sauvegarde et l'enregistrer à la fin.
    bool launch(const std::filesystem::path& corePath, const std::filesystem::path& romPath,
                const std::filesystem::path& state, bool netplay = false, bool keepSave = false);
    void closeGame();
    void returnToInterface();
    bool restartGraphics(); // contexte OpenGL "neutre" pour l'interface
    void setWindowIcon();   // le logo de Nexo Retro dans la barre des tâches
    void applySettings();
    void rescan(); // relit la bibliothèque, puis cherche les nouveaux jeux en ligne
    void applyScrapedInfo();

    void setMenuOpen(bool open);
    void handlePauseAction(ui::PauseAction action);
    void drawControlsScreen(); // menu pause > Commandes de la console
    // Une image de jeu, calculée avec le run-ahead si possible (voir
    // Settings::runAhead) : l'image vraie, puis N images d'avance pour
    // l'affichage, et retour à l'image vraie.
    void runGameFrame();
    void captureRewind();
    bool m_netTestCut = false;         // tests : coupure du réseau faite (EMU_NET_TEST_CUT)
    bool m_netTestCutRelaunch = false; // ... la partie s'est arrêtée chez nous
    bool m_netTestResumed = false;     // ... et a repris après la reconnexion
    // Un lien nexoretro:// (QR code d'un salon) : aller le rejoindre.
    void openLink(const std::string& link);
    unsigned m_linkPoll = 0;
    // Jeu en ligne : l'empreinte du core d'un jeu ("fichier:taille"), et
    // l'état "prêt" une fois le bon fichier trouvé (le core est-il le même ?).
    std::string coreStamp(const Game& game) const;
    net::GameStatus readyStatus(const Game& game, const net::SalonGame& wanted) const;      // photo de l'image qui vient d'être calculée (retour en arrière)
    void drawSpeedrunOverlay(); // chrono et splits en jeu (mode speedrun)
    void drawInputDisplay();    // les touches appuyées, à l'écran (réglage)
    bool touchPadVisible() const; // la manette tactile est-elle affichée en jeu ?
    // Emplacements de sauvegarde (8 par jeu), avec une miniature de l'image.
    void drawSlotsScreen();
    void saveSlot(int slot);
    void loadSlot(int slot);
    std::filesystem::path slotFile(int slot, const char* extension) const;
    // Frise du retour en arrière : une miniature de l'image toutes les secondes.
    void captureRewindThumbnail();
    void clearRewindThumbnails();
    void drawRewindTimeline();
    void updateSpeedrun();      // raccourcis du chrono, début et fin de l'enregistrement vidéo
    void updateParental();      // contrôle parental : temps de jeu du jour
    void speedrunKey(SDL_Keycode key);
    void drawTimeBadge();      // "Avance rapide x4" / "Retour en arrière" à l'écran
    void saveState();
    bool hardcoreRefuses();     // mode Hardcore : action refusée (avec un message)
    void updateAchievements();
    void loadState();
    void takeScreenshot();
    bool launchExternal(const Game& game); // Switch, Xbox, PS3... : émulateur externe
    bool launchPc(const Game& game);       // jeu PC : lancé par sa boutique
    void updateExternal();                 // compte le temps de jeu quand il se ferme

    std::filesystem::path dir(const char* name) const { return paths::data(m_options.dataDir, name); }

    AppOptions m_options;

    // [C++] Les membres sont détruits dans l'ordre INVERSE de leur
    // déclaration. Le core (déclaré en dernier) disparaît donc en premier,
    // pendant que la vidéo, l'audio et l'interface dont il dépend existent encore.
    Video m_video;
    Audio m_audio;
    Input m_input;
    Ui m_ui;
    UserData m_userData;
    Settings m_settings;
    Library m_library;
    BiosManager m_bios;
    Covers m_covers;
    VideoPreview m_videoPreview{dir("videos")};
    FileDialogs m_dialogs;
    ui::Navigation m_nav;
    ui::Shell m_shell;
    ui::PauseMenu m_pauseMenu;
    net::NetworkSystem m_network; // avant m_session : le réseau doit exister plus longtemps
    net::Session m_session;
    net::RelayServer m_relayServer;             // relais proposé à des amis (écran Amis)
    net::Netplay m_netplay;
    net::LinkPlay m_link;                       // câble link : chacun sa console
    std::unique_ptr<net::LinkTunnel> m_tunnel;  // câble Game Boy : le relais
    bool m_tunnelAddressesSent = false;
    int m_linkFrames = 0; // images jouées avec le câble branché (tests)
    std::vector<net::Session::Event> m_deferredEvents; // reçus pendant une image (pompe du câble)
    std::map<std::string, std::string> m_launchOptions; // options imposées au prochain lancement
    ui::OnlineState m_online;
    // Salons récents (et réseau local) : on regarde s'ils sont ouverts, quand
    // on n'est dans aucun salon. Ceux déjà annoncés ne le sont pas deux fois.
    net::LanFinder m_salonWatch;
    std::vector<std::string> m_announcedSalons;
    bool m_rememberSalon = false; // membre : retenir ce salon dès qu'on connaît son hôte
    // Partie en ligne en cours, pour l'historique.
    bool m_onlineRecording = false;
    OnlineGame m_onlineRecord;
    Uint64 m_onlineRecordStart = 0;
    long long m_pingSum = 0;
    int m_pingSamples = 0;
    Uint64 m_lastPingSample = 0;
    // Graphique de la connexion : un point toutes les 250 ms.
    struct NetSample {
        int pingMs = -1;
        int lossPct = -1;
        int rollbacks = 0; // retours en arrière pendant ces 250 ms
        bool waiting = false; // la partie attendait quelqu'un
    };
    std::vector<NetSample> m_netSamples;
    Uint64 m_lastNetSample = 0;
    int m_lastRollbacks = 0;
    FileHasher m_hasher;
    scrape::Scraper m_scraper;
    ExternalInstaller m_installer; // émulateurs externes installés en un clic
    CoreUpdater m_coreUpdater;     // cores gardés à jour tout seuls
    AppUpdater m_appUpdater;       // Nexo Retro lui-même gardé à jour
    bool m_installWhenReady = false; // "Installer maintenant" pendant le téléchargement
    std::string m_testAppUpdate;   // EMU_TEST_APP_UPDATE (tests) : "", "1", "download" ou "install"
    VoiceChat m_voice;             // chat vocal du salon
    DiscordPresence m_discord;     // "Joue à ..." sur Discord
    Achievements m_achievements;   // succès RetroAchievements
    ui::AchievementPopups m_achievementPopups; // ... et leurs bandeaux pendant le jeu
    PortableCopy m_portableCopy;   // copie portable sur clé USB (Paramètres > Dossiers)
    std::string m_coreInUse;       // le .dll du jeu en cours (à ne pas mettre à jour pendant la partie)
    Remaps m_remaps;               // commandes propres à chaque console (remaps.txt)
    std::string m_remapKey;        // console (et manette Wii) du jeu en cours
    speedrun::Speedrun m_speedrun; // chrono, splits et records des speedrunners
    VideoRecorder m_recorder;      // vidéo MP4 des runs
    uint64_t m_emuFrames = 0;      // images d'émulation calculées (dates de la vidéo)
    int m_testSpeedrunLoop = -1;
    bool m_netTestRelayWritten = false; // --net-relay : code du relais écrit
    SpeedrunCom m_testSrcom;            // --test-srcom   // --test-speedrun : dernier tour où F5 a été "appuyée"
    Uint64 m_parentalTick = 0;     // dernière seconde comptée
    bool m_parentalWarned = false; // "Plus que 5 minutes" déjà dit pour cette partie
    bool m_controlsOpen = false;   // écran "Commandes" ouvert dans le menu pause
    bool m_slotsOpen = false;      // écran "Emplacements de sauvegarde" ouvert dans le menu pause
    bool m_achievementsOpen = false; // menu pause > Succès
    bool m_touchEditing = false;     // menu pause > Manette tactile (disposition)
    struct LaunchAfterCore {       // jeu lancé dont l'émulateur se télécharge
        std::string core;
        std::filesystem::path game;
        std::filesystem::path state;
    };
    std::optional<LaunchAfterCore> m_launchAfterCore;
    ui::TouchPad m_touchPad;       // manette à l'écran (téléphones, tablettes)
    int m_pendingSlot = -1;        // emplacement à sauvegarder à la prochaine image (miniature comprise)
    struct RewindThumb {
        uint64_t index = 0;  // numéro de la photo du retour en arrière
        unsigned texture = 0;
        int width = 0;
        int height = 0;
    };
    std::deque<RewindThumb> m_rewindThumbs;
    uint64_t m_rewindFrom = 0;     // où en était le jeu quand le retour en arrière a commencé
    int m_testMenuFrames = 0;      // --menu : images jouées avant d'ouvrir le menu
    // Retour en arrière et avance rapide.
    Rewind m_rewind;
    // Run-ahead : possible pour ce jeu (états fiables et assez légers), et
    // la mesure de son coût (coupé si l'image prend trop de temps).
    bool m_runAheadUsable = true;
    std::string m_runAheadState;
    double m_runAheadCost = 0.0; // durée moyenne d'une image, en ms
    bool m_rewindUsable = true; // faux pour les consoles aux états trop gros (PS2, GameCube...)
    // Une photo toutes les N images : 1 d'habitude, plus quand photographier
    // coûte cher (voir captureRewind).
    int m_rewindInterval = 1;
    double m_rewindCostMs = 0.0; // coût moyen d'une photo (moyenne glissante)
    uint64_t m_rewindTick = 0;   // images jouées depuis le lancement du jeu
    enum class TimeMode { Normal, Fast, Rewinding, RewindEnd };
    TimeMode m_timeMode = TimeMode::Normal;
    int m_gameLoops = 0; // tours de boucle passés en jeu (tests du rewind)
    ui::UiContext m_context; // références vers les membres ci-dessus
    // [C++] std::unique_ptr : un pointeur qui possède son objet et le
    // détruit tout seul. Vide quand aucun jeu ne tourne.
    std::unique_ptr<Core> m_core;

    Mode m_mode = Mode::Interface;
    bool m_menuOpen = false;
    bool m_running = true;
    bool m_screenshotNextFrame = false;
    bool m_showImGuiDemo = false;
    std::vector<std::filesystem::path> m_dropped;

    // Le jeu en cours.
    std::filesystem::path m_romPath;
    std::string m_gameTitle;
    std::string m_systemName;
    std::filesystem::path m_gameSaveDir; // saves/<nom du jeu>/
    // Le jeu ouvert dans un émulateur externe (un seul à la fois).
    std::unique_ptr<class ExternalProcess> m_external;
    std::filesystem::path m_externalGame;
    long long m_externalStart = 0;
    Uint64 m_externalChecked = 0;
    // Jeu PC en cours : son dossier. Le temps de jeu court tant qu'un
    // programme de ce dossier est ouvert (la boutique met parfois une minute
    // à le lancer : on l'attend jusqu'à pcDeadline).
    std::filesystem::path m_pcGame;
    long long m_pcStart = 0;
    bool m_pcSeen = false;
    Uint64 m_pcDeadline = 0;
    Uint64 m_pcChecked = 0;
    bool m_playFromShortcut = false; // lancé par --play : se fermer avec le jeu
    Uint64 m_biosChecked = 0; // dernière vérification du dossier bios/
    std::filesystem::path m_sramFile;
    std::filesystem::path m_stateFile;
    std::filesystem::path m_autoStateFile;
    long long m_playStart = 0;
    bool m_netplayGame = false; // le jeu en cours est une partie en ligne
    bool m_netplayKeepsSave = false; // ... partie de la sauvegarde de l'hôte, enregistrée à la fin
    // Sauvegarde d'état à recharger dès que le core a calculé ses premières images.
    std::filesystem::path m_pendingState;
    int m_framesSinceLaunch = 0;
    std::string m_launchError;  // pourquoi le dernier lancement a échoué

    // Images par seconde mesurées (réglage "Afficher les images par seconde").
    Uint64 m_fpsWindowStart = 0;
    int m_fpsFrames = 0;
    float m_fps = 0.0f;

    // Lancer un jeu ou revenir à l'interface détruit le contexte OpenGL.
    // Impossible de le faire au milieu d'une image d'ImGui : on note la
    // demande, et on l'exécute une fois l'image terminée.
    struct LaunchRequest {
        std::filesystem::path core;
        std::filesystem::path rom;
        std::filesystem::path state;
    };
    std::optional<LaunchRequest> m_pendingLaunch;
    bool m_pendingReturn = false;

    // Test réseau automatique (--net-host / --net-join).
    bool m_netTestCodeWritten = false;
    bool m_netTestJoined = false;
    bool m_netTestGamePicked = false;
    bool m_netTestStatusesLogged = false;
    bool m_netTestScript = false; // touches simulées pendant le test
    bool m_netTestStarted = false;
    int m_netTestHellos = 0;
    Uint64 m_netTestQuitAt = 0;
};
