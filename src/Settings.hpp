#pragma once
// Settings : les réglages de l'écran Paramètres, enregistrés dans
// settings.ini (une ligne "nom=valeur" par réglage).

#include <filesystem>
#include <map>
#include <string>

struct Settings {
    // Affichage
    std::string language = "en"; // langue de l'interface (voir Lang.hpp) : anglais par défaut
    bool fullscreenOnLaunch = false;
    bool bigPictureOnStart = false; // ouvrir directement le mode Big Picture (télé, manette)
    int scaling = 0;      // 0 = pixels nets, 1 = lissé
    int aspect = 0;       // 0 = d'origine, 1 = 4:3, 2 = 16:9
    bool showFps = false;
    bool firstRunDone = true; // l'assistant du premier lancement a été vu (faux au tout premier démarrage)
    int uiZoom = 100;     // taille du texte et de l'interface, en % (80 à 150)
    bool preferVulkan = false; // cores 3D qui savent faire les deux : Vulkan plutôt qu'OpenGL
    // Son
    int audioLatency = 1; // 0 = basse, 1 = normale, 2 = sûre
    int volume = 100;     // 0 à 100 %
    // Manettes
    int menuButton = 0;   // 0 = Select + Start, 1 = bouton central
    bool keyboardSeparate = false; // le clavier est un joueur à part (manettes = joueurs 2, 3...)
    bool wiiMousePointer = false;  // Wii : viser avec la souris (sinon au stick droit)
    bool rewind = true;            // retour en arrière (Retour arrière, ou Select + L)
    int touchPad = 0;              // manette tactile (Android) : 0 = sans manette branchée, 1 = toujours, 2 = jamais
    int touchOpacity = 60;         // son opacité, 20 à 100 %
    // Run-ahead : le jeu est calculé N images en avance puis ramené, pour
    // effacer le retard que les jeux ont eux-mêmes entre la touche et l'image
    // (0 = désactivé, 1 à 3 images). Solo seulement.
    int runAhead = 0;
    int fastForwardSpeed = 4;      // avance rapide : x2, x3, x4 ou x8 (Tab, ou Select + R)
    // Sauvegardes
    bool autoSaveState = true;
    // Jaquettes et informations
    bool autoScrape = true; // chercher tout seul les nouveaux jeux
    // Jeux PC installés (Steam, Epic, GOG) ajoutés à la bibliothèque.
    bool pcGames = true;
    // ... et, boutique par boutique, celles dont on veut les jeux.
    bool pcSteam = true;
    bool pcEpic = true;
    bool pcGog = true;
    bool pcUbisoft = true;
    // Mode hors ligne : aucune recherche sur Internet au démarrage (mises à
    // jour, jaquettes), pour un voyage ou une connexion payante.
    bool offline = false;
    // Aperçu vidéo du jeu choisi (bibliothèque), après un court instant.
    bool videoPreview = true; // (sans le son)
    // Bibliothèque : 0 = grille, 1 = liste, 2 = carrousel, 3 = boîtes 3D,
    // 4 = cartouches, 5 = CD
    int libraryView = 0;
    // Apparence (Paramètres > Apparence, voir ui/Themes.hpp). Les fichiers
    // (image, police) sont rangés dans <données>/themes/ : on garde leur
    // chemin relatif à ce dossier.
    std::string theme = "clair";      // "clair", "raffine", "sombre", "neon", "oled", "salon", "synthwave", "cyber", "arcade", "seize", "gameboy", "terminal", "pastel"...
    std::string accentColor;          // "#RRGGBB" ; vide = celle du thème
    int background = 0;               // 0 = celui du thème, 1 = couleur, 2 = dégradé, 3 = image
    std::string groundColor;          // fond "couleur" ; vide = celle du thème
    std::string gradientFrom = "#5865F2";
    std::string gradientTo = "#EB459E";
    int gradientAngle = 135;          // en degrés : 0 = de gauche à droite, 90 = de haut en bas
    std::string backgroundImage;      // ex. "fond-1712345678.png"
    int backgroundDim = 55;           // voile sur l'image, 0 à 90 %
    std::string uiFont;               // ex. "fonts/MaPolice.ttf" ; vide = Plus Jakarta Sans
    bool uiSounds = true;             // sons de l'interface (jamais pendant un jeu)
    int uiSoundVolume = 40;           // 0 à 100 %
    int uiSoundPack = 0;              // 0 = celui du thème, 1 = doux, 2 = 8 bits, 3 = arcade
    // Émulateurs (cores) : chercher les mises à jour au démarrage (une fois par jour)
    bool coreAutoUpdate = true;
    // Nexo Retro lui-même (voir AppUpdater.hpp).
    bool appAutoCheck = true;        // chercher une nouvelle version au démarrage (une fois par jour)
    bool appAutoInstall = false;     // la télécharger tout seul, l'installer en quittant l'appli
    long long appLastCheck = 0;      // dernière vérification (secondes depuis 1970, 0 = jamais)
    std::string appIgnoredVersion;   // "Ignorer cette version" : plus de rappel pour elle
    // Speedrun (écran Speedrun)
    std::string speedrunFolder;      // où ranger les vidéos des runs ; vide = <données>/speedruns
    bool speedrunRecord = true;      // enregistrer une vidéo de chaque run
    int speedrunKeep = 1;            // vidéos gardées : 0 = toutes, 1 = runs terminées, 2 = records seulement
    bool speedrunResetGame = true;   // remettre le chrono à zéro (F9) relance aussi le jeu
    int speedrunPadSplit = 8;        // bouton de manette (SDL) pour le split : 8 = clic du stick droit (R3), -1 = aucun
    int speedrunPadReset = -1;       // ... pour la remise à zéro (-1 = aucun)
    bool speedrunVideoOverlay = false; // le chrono (et les touches affichées) dans la vidéo
    bool inputDisplay = false;       // afficher les touches appuyées pendant le jeu
    // Contrôle parental (Paramètres > Contrôle parental)
    bool parentalOn = false;
    int parentalMinutes = 60;        // temps de jeu par jour
    std::string parentalPin;         // empreinte du code (jamais le code lui-même)
    int parentalDay = 0;             // jour compté (AAAAMMJJ)
    int parentalUsed = 0;            // secondes jouées ce jour-là
    int parentalBonus = 0;           // minutes accordées en plus ce jour-là (avec le code)
    // Jeu en ligne
    std::string nickname = "Joueur";
    bool netStats = false;      // ping et pertes affichés pendant la partie
    bool netGraph = false;      // graphique de la connexion affiché pendant la partie
    // L'identifiant de cet émulateur (tiré au hasard au premier lancement) :
    // un hôte reconnaît ainsi quelqu'un qu'il a banni, même sous un autre pseudo.
    unsigned long long playerId = 0;
    // Salon permanent : le même numéro de salon à chaque fois, donc le même
    // code (tant que l'adresse de la box ne change pas).
    bool salonPermanent = false;
    unsigned salonSession = 0;  // le numéro du salon permanent (24 bits)
    std::string salonName;      // son nom
    std::string salonLastCode;  // son dernier code (pour prévenir s'il change)
    // À tour de rôle : 0 = tous ensemble, 1 = 2 min, 2 = 5 min, 3 = 10 min, 4 = à la demande
    int turnMode = 0;
    bool netHeavyRollback = false; // rollback aussi pour les consoles lourdes (PS2, GameCube) : expérimental
    int voiceMode = 1;          // chat vocal : 0 = désactivé, 1 = micro ouvert, 2 = appuyer pour parler
    int voiceKey = 23;          // touche "appuyer pour parler" (code SDL : 23 = T)
    int voiceVolume = 100;      // volume des voix des autres, 0 à 200 %
    int voiceSensitivity = 50;  // micro ouvert : 0 = il faut parler fort, 100 = le moindre bruit passe
    bool discordPresence = true; // "Joue à Zelda sur SNES" sur Discord
    // L'identifiant de l'application Discord "Émulateur" (public, pas un
    // secret : il dit juste à Discord quel nom afficher). Vide = celui
    // fourni avec l'émulateur (kDiscordAppId, Discord.hpp).
    std::string discordAppId;
    // Succès RetroAchievements (voir Achievements.hpp). On garde le nom et le
    // "jeton" de connexion donné par le site, JAMAIS le mot de passe.
    std::string raUser;
    std::string raToken;
    bool raEnabled = true;       // succès actifs quand un compte est connecté
    bool raHardcore = false;     // mode Hardcore : sans sauvegarde d'état, retour en arrière ni triche
    bool raNotifications = true; // bandeau "Succès débloqué" pendant le jeu
    // Émulateurs externes (Switch, Xbox, PS3...) : console -> programme, et
    // console -> arguments ({rom} = le jeu). Vide = valeurs par défaut.
    std::map<std::string, std::string> externalPaths;
    std::map<std::string, std::string> externalArgs;

    void load(const std::filesystem::path& file);
    void save(const std::filesystem::path& file) const;

    // Le tampon de son visé, selon la latence choisie (la file est régulée
    // autour de lui, voir Audio::regulate).
    double maxAudioQueue() const;

    // Contrôle parental : un nouveau jour remet le compteur à zéro.
    void rollParentalDay();
    // Secondes de jeu qui restent aujourd'hui (très grand si le contrôle est coupé).
    int parentalSecondsLeft() const;
    // Le code parent, transformé en empreinte (c'est elle qui est enregistrée).
    static std::string pinHash(const std::string& pin);
};
