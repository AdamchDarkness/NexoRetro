#pragma once
// TouchPad : la manette dessinée sur l'écran tactile (téléphones, tablettes).
//
// Croix directionnelle à gauche, boutons A B X Y à droite, gâchettes L / R
// (et L2 / R2) en haut, Select et Start en bas, un bouton de menu en haut au
// centre. Plusieurs doigts à la fois (croix + bouton), et on peut glisser
// d'un bouton à l'autre sans lever le doigt, comme sur une vraie manette.
//
// Les boutons appuyés vont au jeu par le même chemin qu'une vraie manette
// (Input::setTouchButtons). La manette tactile se cache toute seule dès
// qu'une vraie manette est branchée.
//
// Chaque groupe de boutons (la croix, A B X Y, les gâchettes...) peut être
// déplacé et agrandi, et la manette rendue plus ou moins transparente : pour
// toutes les consoles, ou pour une seule (menu pause > Manette tactile).
// Enregistré dans touchpad.ini.

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>

namespace ui {

class TouchPad {
public:
    // Les groupes de boutons qu'on peut déplacer.
    enum Group { Dpad, Face, LeftShoulders, RightShoulders, StartSelect, Menu, GroupCount };
    // Le réglage d'un groupe : décalage (en fraction de la plus petite
    // dimension de l'écran) et taille (1 = normale).
    struct Tweak {
        float dx = 0.0f, dy = 0.0f, scale = 1.0f;
    };
    struct Custom {
        std::array<Tweak, GroupCount> groups{};
        int opacity = -1; // 20 à 100 %, -1 = celle des paramètres
    };

    // Les doigts posés, levés ou déplacés.
    void handleEvent(const SDL_Event& event);
    // Recalcule les boutons appuyés (à chaque image), pour un écran de cette taille.
    void update(float width, float height);
    uint16_t buttons() const { return m_buttons; } // 1 bit par bouton du RetroPad
    // Le bouton de menu a été touché (une seule fois).
    bool takeMenu();
    // Dessine la manette (opacity : 0 à 1, sauf si la console a la sienne).
    void draw(float opacity) const;
    void clear(); // oublie les doigts (menu ouvert, fin de partie)

    // Les dispositions enregistrées, et celle de la console en cours.
    void load(const std::filesystem::path& file);
    void setSystem(const std::string& id);

    // L'éditeur : la manette en grand, chaque groupe se déplace au doigt (ou
    // à la souris). drawEditor renvoie false quand l'éditeur est fermé.
    void beginEdit(int defaultOpacity);
    bool drawEditor(float width, float height);

private:
    struct Layout {
        float unit = 0; // la plus petite dimension de l'écran
        float width = 0, height = 0, margin = 0;
        float dpadX = 0, dpadY = 0, dpadR = 0;
        float faceX = 0, faceY = 0, faceR = 0, faceGap = 0;
        float leftX = 0, leftY = 0, leftW = 0, leftH = 0;    // coin haut gauche
        float rightX = 0, rightY = 0, rightW = 0, rightH = 0; // coin haut DROIT
        float pillX = 0, pillY = 0, pillW = 0, pillH = 0;     // centre, en haut
        float menuX = 0, menuY = 0, menuR = 0;
    };
    // La disposition pour un écran de cette taille, avec ces réglages.
    static Layout compute(float width, float height, const Custom& custom);
    // Le rectangle d'un groupe (pour le saisir dans l'éditeur).
    static void groupRect(const Layout& l, Group g, float& x0, float& y0, float& x1, float& y1);
    uint16_t buttonsAt(float x, float y) const;
    bool onMenu(float x, float y) const;
    const Custom& current() const;
    void drawPad(const Layout& l, int alpha, uint16_t buttons, bool menuDown) const;
    void save() const;

    std::map<SDL_FingerID, SDL_FPoint> m_fingers; // position de chaque doigt (en points)
    Layout m_layout;
    uint16_t m_buttons = 0;
    uint16_t m_tapped = 0; // touchés depuis la dernière image (appuis très brefs)
    bool m_menuDown = false;
    bool m_menu = false;

    std::filesystem::path m_file;
    std::map<std::string, Custom> m_customs; // "*" = toutes les consoles
    std::string m_system;

    // Éditeur.
    bool m_editing = false;
    Custom m_draft;
    bool m_draftForSystem = false; // pour cette console seulement
    int m_selected = Dpad;
    bool m_dragging = false;
    int m_defaultOpacity = 60;
};

} // namespace ui
