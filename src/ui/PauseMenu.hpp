#pragma once
// PauseMenu : le menu affiché par-dessus le jeu (Échap, ou raccourci manette).

#include <array>
#include <string>
#include <vector>

namespace ui {

enum class PauseAction { None, Resume, SaveState, LoadState, Reset, Screenshot, Fullscreen, Controls, Library, Quit,
                         ToggleMic, ToggleNetStats, Slots, Achievements, TouchLayout, ToggleNetGraph, PassTurn };

// Ce que le menu montre en plus pendant une partie en ligne.
struct OnlineMenu {
    bool online = false;    // partie en ligne en cours
    bool voice = false;     // chat vocal activé (micro ouvert ou appuyer pour parler)
    bool micMuted = false;
    bool netStats = false;  // ping et pertes affichés à l'écran
    bool achievements = false; // le jeu a des succès RetroAchievements (entrée "Succès")
    bool touchPad = false;     // la manette tactile est affichée (entrée "Manette tactile")
    bool netGraph = false;     // graphique de la connexion affiché
    bool turns = false;        // partie à tour de rôle (entrée "Passer la main")
};

// Une ligne de l'écran "Commandes" : une action de la console émulée.
struct ControlRow {
    int coreButton = -1;     // n° du bouton RetroPad que le core lit ; 16/17 = son stick gauche/droit
    std::string description; // ce que le core en fait ("Wiimote 1", "Shake"...)
};

// Ce que l'utilisateur a fait dans l'écran "Commandes".
struct ControlsResult {
    int coreButton = -1; // >= 0 : ce bouton du core vient maintenant de "source"
    int source = 0;      // bouton de la manette, -1 = aucun
    bool reset = false;  // tout remettre comme à l'origine
    bool back = false;   // retour au menu pause
};

class PauseMenu {
public:
    // À appeler quand le menu s'ouvre, pour placer le curseur sur "Reprendre".
    void open() { m_justOpened = true; }
    // volume : modifiable par la barre du menu ; renvoyé dans *volumeChanged.
    PauseAction draw(const std::string& gameTitle, const std::string& systemName, int& volume, bool& volumeChanged,
                     const OnlineMenu& online = {});
    // L'écran "Commandes" : pour chaque action de la console, le bouton de
    // la manette qui la déclenche (table : [bouton du core] = bouton de la manette).
    ControlsResult drawControls(const std::string& subtitle, const std::vector<ControlRow>& rows,
                                const std::array<int, 18>& table);

private:
    bool m_justOpened = false;
};

} // namespace ui
