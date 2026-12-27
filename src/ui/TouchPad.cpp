#include "TouchPad.hpp"

#include "../Lang.hpp"
#include "Draw.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <imgui.h>
#include <libretro.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace ui {

namespace {

constexpr uint16_t bit(unsigned id)
{
    return static_cast<uint16_t>(1u << id);
}

bool inRect(float x, float y, float x0, float y0, float w, float h)
{
    return x >= x0 && x <= x0 + w && y >= y0 && y <= y0 + h;
}

// Les quatre boutons de droite (disposition Super Nintendo) : position
// relative au centre, bouton du RetroPad, nom affiché.
struct FaceButton {
    float dx, dy;
    unsigned id;
    const char* label;
};
constexpr FaceButton kFaces[] = {{0, -1, RETRO_DEVICE_ID_JOYPAD_X, "X"},
                           {-1, 0, RETRO_DEVICE_ID_JOYPAD_Y, "Y"},
                           {1, 0, RETRO_DEVICE_ID_JOYPAD_A, "A"},
                           {0, 1, RETRO_DEVICE_ID_JOYPAD_B, "B"}};

// Les noms des groupes dans touchpad.ini, et à l'écran.
constexpr const char* kGroupKeys[] = {"dpad", "face", "left", "right", "startselect", "menu"};
constexpr const char* kGroupNames[] = {"Croix", "Boutons A B X Y", "Gâchettes gauches", "Gâchettes droites",
                                       "Select et Start", "Bouton menu"};

} // namespace

// --- Disposition ------------------------------------------------------------------

TouchPad::Layout TouchPad::compute(float width, float height, const Custom& custom)
{
    // La disposition de base suit la taille de l'écran (téléphone ou
    // tablette, en largeur) ; puis chaque groupe est décalé et agrandi.
    Layout l;
    l.width = width;
    l.height = height;
    l.unit = std::min(width, height);
    l.margin = l.unit * 0.04f;
    const auto& g = custom.groups;
    const float u = l.unit;

    l.dpadR = u * 0.15f * g[Dpad].scale;
    l.dpadX = l.margin + u * 0.15f * 1.25f + g[Dpad].dx * u;
    l.dpadY = height - l.margin - u * 0.15f * 1.35f + g[Dpad].dy * u;

    l.faceR = u * 0.065f * g[Face].scale;
    l.faceGap = u * 0.115f * g[Face].scale;
    l.faceX = width - l.margin - u * 0.115f - u * 0.065f * 1.4f + g[Face].dx * u;
    l.faceY = height - l.margin - u * 0.115f - u * 0.065f * 1.6f + g[Face].dy * u;

    l.leftW = u * 0.22f * g[LeftShoulders].scale;
    l.leftH = u * 0.085f * g[LeftShoulders].scale;
    l.leftX = l.margin + g[LeftShoulders].dx * u;
    l.leftY = l.margin + g[LeftShoulders].dy * u;
    l.rightW = u * 0.22f * g[RightShoulders].scale;
    l.rightH = u * 0.085f * g[RightShoulders].scale;
    l.rightX = width - l.margin + g[RightShoulders].dx * u;
    l.rightY = l.margin + g[RightShoulders].dy * u;

    l.pillW = u * 0.16f * g[StartSelect].scale;
    l.pillH = u * 0.07f * g[StartSelect].scale;
    l.pillX = width / 2 + g[StartSelect].dx * u;
    l.pillY = height - l.margin - u * 0.07f + g[StartSelect].dy * u;

    l.menuR = u * 0.045f * g[Menu].scale;
    l.menuX = width / 2 + g[Menu].dx * u;
    l.menuY = l.margin + u * 0.05f + g[Menu].dy * u;
    return l;
}

void TouchPad::groupRect(const Layout& l, Group g, float& x0, float& y0, float& x1, float& y1)
{
    switch (g) {
    case Dpad:
        x0 = l.dpadX - l.dpadR * 1.15f, y0 = l.dpadY - l.dpadR * 1.15f;
        x1 = l.dpadX + l.dpadR * 1.15f, y1 = l.dpadY + l.dpadR * 1.15f;
        break;
    case Face:
        x0 = l.faceX - l.faceGap - l.faceR, y0 = l.faceY - l.faceGap - l.faceR;
        x1 = l.faceX + l.faceGap + l.faceR, y1 = l.faceY + l.faceGap + l.faceR;
        break;
    case LeftShoulders:
        x0 = l.leftX, y0 = l.leftY;
        x1 = l.leftX + l.leftW, y1 = l.leftY + l.leftH * 1.85f + l.margin * 0.5f;
        break;
    case RightShoulders:
        x0 = l.rightX - l.rightW, y0 = l.rightY;
        x1 = l.rightX, y1 = l.rightY + l.rightH * 1.85f + l.margin * 0.5f;
        break;
    case StartSelect:
        x0 = l.pillX - l.pillW - l.margin * 0.5f, y0 = l.pillY;
        x1 = l.pillX + l.margin * 0.5f + l.pillW, y1 = l.pillY + l.pillH;
        break;
    default:
        x0 = l.menuX - l.menuR, y0 = l.menuY - l.menuR;
        x1 = l.menuX + l.menuR, y1 = l.menuY + l.menuR;
        break;
    }
}

const TouchPad::Custom& TouchPad::current() const
{
    static const Custom kDefault;
    if (auto it = m_customs.find(m_system); it != m_customs.end())
        return it->second;
    if (auto it = m_customs.find("*"); it != m_customs.end())
        return it->second;
    return kDefault;
}

// --- Doigts -------------------------------------------------------------------------

void TouchPad::handleEvent(const SDL_Event& event)
{
    if (m_editing)
        return; // l'éditeur suit le doigt par ImGui (comme une souris)
    switch (event.type) {
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION: {
        // (SDL donne la position entre 0 et 1 : on la ramène à la taille de l'écran.)
        const SDL_FPoint p{event.tfinger.x * m_layout.width, event.tfinger.y * m_layout.height};
        m_fingers[event.tfinger.fingerID] = p;
        // Un appui très bref (doigt posé et levé entre deux images) compte
        // quand même : le bouton reste appuyé pendant au moins une image.
        if (event.type == SDL_EVENT_FINGER_DOWN) {
            m_tapped |= buttonsAt(p.x, p.y);
            if (onMenu(p.x, p.y))
                m_menu = true;
        }
        break;
    }
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        m_fingers.erase(event.tfinger.fingerID);
        break;
    default:
        break;
    }
}

void TouchPad::clear()
{
    m_fingers.clear();
    m_buttons = 0;
    m_tapped = 0;
    m_menuDown = false;
}

bool TouchPad::takeMenu()
{
    const bool v = m_menu;
    m_menu = false;
    return v;
}

bool TouchPad::onMenu(float x, float y) const
{
    return std::hypot(x - m_layout.menuX, y - m_layout.menuY) < m_layout.menuR * 1.55f;
}

void TouchPad::update(float width, float height)
{
    m_layout = compute(width, height, current());
    uint16_t buttons = 0;
    bool menu = false;
    for (const auto& [id, p] : m_fingers) {
        buttons |= buttonsAt(p.x, p.y);
        menu |= onMenu(p.x, p.y);
    }
    // (Le menu s'ouvre au moment où le doigt se pose : voir handleEvent.)
    m_menuDown = menu;
    m_buttons = buttons | m_tapped;
    m_tapped = 0;
}

uint16_t TouchPad::buttonsAt(float x, float y) const
{
    const Layout& l = m_layout;
    uint16_t b = 0;
    // Croix directionnelle : selon l'angle du doigt autour du centre (8
    // directions), dans un cercle un peu plus grand que celui dessiné.
    const float dx = x - l.dpadX;
    const float dy = y - l.dpadY;
    const float dist = std::hypot(dx, dy);
    if (dist < l.dpadR * 1.6f && dist > l.dpadR * 0.18f) {
        const float threshold = dist * 0.38f; // ~22° : les diagonales sont faciles à prendre
        if (dx < -threshold) b |= bit(RETRO_DEVICE_ID_JOYPAD_LEFT);
        if (dx > threshold) b |= bit(RETRO_DEVICE_ID_JOYPAD_RIGHT);
        if (dy < -threshold) b |= bit(RETRO_DEVICE_ID_JOYPAD_UP);
        if (dy > threshold) b |= bit(RETRO_DEVICE_ID_JOYPAD_DOWN);
        return b;
    }
    // Boutons A B X Y : le plus proche du doigt (on glisse de l'un à l'autre).
    float best = l.faceR * 1.7f;
    unsigned bestId = 99;
    for (const FaceButton& f : kFaces) {
        const float d = std::hypot(x - (l.faceX + f.dx * l.faceGap), y - (l.faceY + f.dy * l.faceGap));
        if (d < best) {
            best = d;
            bestId = f.id;
        }
    }
    if (bestId != 99)
        return bit(bestId);
    // Gâchettes : L / R en haut, L2 / R2 juste en dessous.
    if (inRect(x, y, l.leftX, l.leftY, l.leftW, l.leftH))
        return bit(RETRO_DEVICE_ID_JOYPAD_L);
    if (inRect(x, y, l.rightX - l.rightW, l.rightY, l.rightW, l.rightH))
        return bit(RETRO_DEVICE_ID_JOYPAD_R);
    const float left2 = l.leftY + l.leftH + l.margin * 0.5f;
    const float right2 = l.rightY + l.rightH + l.margin * 0.5f;
    if (inRect(x, y, l.leftX, left2, l.leftW * 0.7f, l.leftH * 0.85f))
        return bit(RETRO_DEVICE_ID_JOYPAD_L2);
    if (inRect(x, y, l.rightX - l.rightW * 0.7f, right2, l.rightW * 0.7f, l.rightH * 0.85f))
        return bit(RETRO_DEVICE_ID_JOYPAD_R2);
    // Select et Start : en bas, au centre (zone un peu plus haute que dessinée).
    if (inRect(x, y, l.pillX - l.pillW - l.margin * 0.5f, l.pillY - l.pillH * 0.4f, l.pillW, l.pillH * 1.8f))
        return bit(RETRO_DEVICE_ID_JOYPAD_SELECT);
    if (inRect(x, y, l.pillX + l.margin * 0.5f, l.pillY - l.pillH * 0.4f, l.pillW, l.pillH * 1.8f))
        return bit(RETRO_DEVICE_ID_JOYPAD_START);
    return 0;
}

// --- Dessin ---------------------------------------------------------------------------

void TouchPad::draw(float opacity) const
{
    if (m_layout.unit <= 0)
        return;
    const Custom& c = current();
    const float o = c.opacity >= 0 ? c.opacity / 100.0f : opacity;
    drawPad(m_layout, static_cast<int>(255 * std::clamp(o, 0.1f, 1.0f)), m_buttons, m_menuDown);
}

void TouchPad::drawPad(const Layout& l, int a, uint16_t buttons, bool menuDown) const
{
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImU32 fill = IM_COL32(255, 255, 255, a * 45 / 255);
    const ImU32 line = IM_COL32(255, 255, 255, a * 120 / 255);
    const ImU32 pressed = IM_COL32(110, 140, 255, a * 200 / 255);
    const ImU32 text = IM_COL32(255, 255, 255, a * 220 / 255);
    auto down = [&](unsigned id) { return (buttons & bit(id)) != 0; };
    auto label = [&](ImVec2 center, const char* s, float size) {
        const ImVec2 ts = draw::measure(theme::Weight::ExtraBold, size, s);
        draw::text(dl, ImVec2(center.x - ts.x / 2, center.y - ts.y / 2), theme::Weight::ExtraBold, size, text, s);
    };
    // (Tailles des textes : en "pixels de design", convertis par draw::.)
    const float fontSize = l.unit * 0.045f / theme::scale();

    // Croix : un disque, et les quatre branches.
    dl->AddCircleFilled(ImVec2(l.dpadX, l.dpadY), l.dpadR * 1.15f, fill, 48);
    dl->AddCircle(ImVec2(l.dpadX, l.dpadY), l.dpadR * 1.15f, line, 48, 2.0f);
    const float arm = l.dpadR * 0.42f;
    struct Arm {
        float dx, dy;
        unsigned id;
    };
    const Arm arms[] = {{0, -1, RETRO_DEVICE_ID_JOYPAD_UP}, {0, 1, RETRO_DEVICE_ID_JOYPAD_DOWN},
                        {-1, 0, RETRO_DEVICE_ID_JOYPAD_LEFT}, {1, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT}};
    for (const Arm& r : arms) {
        const ImVec2 c(l.dpadX + r.dx * l.dpadR * 0.62f, l.dpadY + r.dy * l.dpadR * 0.62f);
        dl->AddRectFilled(ImVec2(c.x - arm, c.y - arm), ImVec2(c.x + arm, c.y + arm), down(r.id) ? pressed : fill, arm * 0.4f);
    }
    // Boutons A B X Y.
    const float faceFont = fontSize * std::clamp(l.faceR / (l.unit * 0.065f), 0.6f, 2.0f);
    for (const FaceButton& f : kFaces) {
        const ImVec2 c(l.faceX + f.dx * l.faceGap, l.faceY + f.dy * l.faceGap);
        dl->AddCircleFilled(c, l.faceR, down(f.id) ? pressed : fill, 32);
        dl->AddCircle(c, l.faceR, line, 32, 2.0f);
        label(c, f.label, faceFont);
    }
    // Gâchettes.
    auto shoulder = [&](float x, float y, float w, float h, unsigned id, const char* s, float size) {
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), down(id) ? pressed : fill, h * 0.45f);
        dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), line, h * 0.45f, 0, 2.0f);
        label(ImVec2(x + w / 2, y + h / 2), s, size);
    };
    const float leftFont = fontSize * 0.85f * std::clamp(l.leftH / (l.unit * 0.085f), 0.6f, 2.0f);
    const float rightFont = fontSize * 0.85f * std::clamp(l.rightH / (l.unit * 0.085f), 0.6f, 2.0f);
    shoulder(l.leftX, l.leftY, l.leftW, l.leftH, RETRO_DEVICE_ID_JOYPAD_L, "L", leftFont);
    shoulder(l.rightX - l.rightW, l.rightY, l.rightW, l.rightH, RETRO_DEVICE_ID_JOYPAD_R, "R", rightFont);
    shoulder(l.leftX, l.leftY + l.leftH + l.margin * 0.5f, l.leftW * 0.7f, l.leftH * 0.85f, RETRO_DEVICE_ID_JOYPAD_L2, "L2",
             leftFont);
    shoulder(l.rightX - l.rightW * 0.7f, l.rightY + l.rightH + l.margin * 0.5f, l.rightW * 0.7f, l.rightH * 0.85f,
             RETRO_DEVICE_ID_JOYPAD_R2, "R2", rightFont);
    // Select et Start.
    const float pillFont = fontSize * 0.85f * std::clamp(l.pillH / (l.unit * 0.07f), 0.6f, 2.0f);
    shoulder(l.pillX - l.pillW - l.margin * 0.5f, l.pillY, l.pillW, l.pillH, RETRO_DEVICE_ID_JOYPAD_SELECT, "SELECT", pillFont);
    shoulder(l.pillX + l.margin * 0.5f, l.pillY, l.pillW, l.pillH, RETRO_DEVICE_ID_JOYPAD_START, "START", pillFont);
    // Menu : trois traits dans un rond.
    const ImVec2 m(l.menuX, l.menuY);
    const float r = l.menuR;
    dl->AddCircleFilled(m, r, menuDown ? pressed : fill, 32);
    dl->AddCircle(m, r, line, 32, 2.0f);
    for (int i = -1; i <= 1; ++i)
        dl->AddLine(ImVec2(m.x - r * 0.45f, m.y + i * r * 0.32f), ImVec2(m.x + r * 0.45f, m.y + i * r * 0.32f), text, 2.5f);
}

// --- Enregistrement ------------------------------------------------------------------

void TouchPad::load(const std::filesystem::path& file)
{
    // touchpad.ini : une section par console ([*] = toutes), puis
    //   opacity=60
    //   dpad=0.02 -0.05 1.2      (décalage horizontal, vertical, taille)
    m_file = file;
    m_customs.clear();
    std::ifstream in(file);
    std::string line, section;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.size() > 2 && line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        const size_t eq = line.find('=');
        if (section.empty() || eq == std::string::npos)
            continue;
        const std::string key = line.substr(0, eq);
        std::istringstream value(line.substr(eq + 1));
        Custom& c = m_customs[section];
        if (key == "opacity") {
            value >> c.opacity;
            c.opacity = c.opacity < 0 ? -1 : std::clamp(c.opacity, 20, 100);
            continue;
        }
        for (int g = 0; g < GroupCount; ++g)
            if (key == kGroupKeys[g]) {
                Tweak t;
                value >> t.dx >> t.dy >> t.scale;
                t.dx = std::clamp(t.dx, -2.0f, 2.0f);
                t.dy = std::clamp(t.dy, -2.0f, 2.0f);
                t.scale = std::clamp(t.scale, 0.5f, 2.0f);
                c.groups[g] = t;
            }
    }
}

void TouchPad::save() const
{
    if (m_file.empty())
        return;
    std::ofstream out(m_file, std::ios::trunc);
    for (const auto& [section, c] : m_customs) {
        out << '[' << section << "]\n";
        if (c.opacity >= 0)
            out << "opacity=" << c.opacity << '\n';
        for (int g = 0; g < GroupCount; ++g) {
            char buffer[96];
            std::snprintf(buffer, sizeof(buffer), "%s=%.4f %.4f %.3f\n", kGroupKeys[g], c.groups[g].dx, c.groups[g].dy,
                          c.groups[g].scale);
            out << buffer;
        }
    }
}

void TouchPad::setSystem(const std::string& id)
{
    m_system = id;
}

// --- Éditeur ---------------------------------------------------------------------------

void TouchPad::beginEdit(int defaultOpacity)
{
    m_editing = true;
    m_draftForSystem = m_customs.count(m_system) > 0;
    m_draft = current();
    m_defaultOpacity = defaultOpacity;
    if (m_draft.opacity < 0)
        m_draft.opacity = defaultOpacity;
    m_selected = Dpad;
    m_dragging = false;
    clear();
}

bool TouchPad::drawEditor(float width, float height)
{
    using theme::px;
    if (!m_editing)
        return false;
    // Le jeu, assombri, derrière la manette.
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), ImVec2(width, height), IM_COL32(10, 10, 14, 150));
    Layout l = compute(width, height, m_draft);
    drawPad(l, static_cast<int>(255 * m_draft.opacity / 100.0f), 0, false);

    // Le panneau de réglages, au milieu, du côté opposé au groupe choisi
    // (en haut s'il est en bas) : il ne le cache pas pendant qu'on le règle.
    float gx0, gy0, gx1, gy1;
    groupRect(l, static_cast<Group>(m_selected), gx0, gy0, gx1, gy1);
    const bool panelTop = (gy0 + gy1) / 2 > height / 2;
    const float panelW = std::min(width - px(40.0f), px(400.0f));
    ImGui::SetNextWindowPos(ImVec2(width / 2, panelTop ? l.margin : height - l.margin), ImGuiCond_Always,
                            ImVec2(0.5f, panelTop ? 0.0f : 1.0f));
    ImGui::SetNextWindowSize(ImVec2(panelW, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, theme::Surface);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, px(22.0f, 20.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(22.0f));
    ImGui::Begin("##touchEditor", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    const float inner = panelW - px(44.0f);
    text("Manette tactile", 19.0f, theme::Weight::ExtraBold, theme::Ink);
    textWrapped("Faites glisser un groupe de boutons pour le déplacer. Touchez-le pour régler sa taille.", 12.0f,
                theme::Weight::Medium, theme::Muted, inner);
    space(6.0f);
    text(kGroupNames[m_selected], 13.0f, theme::Weight::Bold, theme::Accent);
    int size = static_cast<int>(std::lround(m_draft.groups[m_selected].scale * 100));
    text("Taille", 12.0f, theme::Weight::Bold, theme::Muted);
    if (slider("##size", &size, 50, 200, inner / theme::scale() - 60.0f, " %"))
        m_draft.groups[m_selected].scale = size / 100.0f;
    text("Opacité (toute la manette)", 12.0f, theme::Weight::Bold, theme::Muted);
    slider("##opacity", &m_draft.opacity, 20, 100, inner / theme::scale() - 60.0f, " %");
    space(4.0f);
    static const char* const scopes[] = {"Toutes les consoles", "Cette console"};
    int scope = m_draftForSystem ? 1 : 0;
    ImGui::BeginDisabled(m_system.empty());
    if (segmented("##scope", scopes, &scope))
        m_draftForSystem = scope == 1;
    ImGui::EndDisabled();
    space(8.0f);
    bool done = false;
    if (button("Enregistrer", {.height = 38.0f, .fontSize = 13.0f})) {
        Custom saved = m_draft;
        if (saved.opacity == m_defaultOpacity)
            saved.opacity = -1; // suit les paramètres tant qu'on n'y touche pas
        if (m_draftForSystem && !m_system.empty()) {
            m_customs[m_system] = saved;
        } else {
            m_customs["*"] = saved;
            m_customs.erase(m_system); // la disposition commune s'applique ici aussi
        }
        save();
        done = true;
    }
    ImGui::SameLine(0.0f, px(8.0f));
    if (button("Annuler", {.style = ButtonStyle::Ghost, .height = 38.0f, .fontSize = 13.0f}))
        done = true;
    ImGui::SameLine(0.0f, px(8.0f));
    if (button("Par défaut", {.style = ButtonStyle::Ghost, .height = 38.0f, .fontSize = 13.0f})) {
        m_draft.groups = {};
        m_draft.opacity = m_defaultOpacity;
    }
    const bool overPanel = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) ||
                           ImGui::IsAnyItemActive();
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    // Le groupe choisi : entouré.
    {
        float x0, y0, x1, y1;
        groupRect(l, static_cast<Group>(m_selected), x0, y0, x1, y1);
        const float pad = px(6.0f);
        ImGui::GetForegroundDrawList()->AddRect(ImVec2(x0 - pad, y0 - pad), ImVec2(x1 + pad, y1 + pad), theme::Accent, px(10.0f),
                                                0, px(2.5f));
    }

    // Saisir un groupe (doigt ou souris) et le faire glisser.
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !overPanel) {
        // Le plus petit rectangle sous le doigt (le bouton menu avant la croix...).
        float bestArea = 1e30f;
        for (int g = 0; g < GroupCount; ++g) {
            float x0, y0, x1, y1;
            groupRect(l, static_cast<Group>(g), x0, y0, x1, y1);
            const float pad = px(10.0f);
            if (io.MousePos.x >= x0 - pad && io.MousePos.x <= x1 + pad && io.MousePos.y >= y0 - pad && io.MousePos.y <= y1 + pad) {
                const float area = (x1 - x0) * (y1 - y0);
                if (area < bestArea) {
                    bestArea = area;
                    m_selected = g;
                    m_dragging = true;
                }
            }
        }
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        m_dragging = false;
    if (m_dragging && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        Tweak& t = m_draft.groups[m_selected];
        t.dx += io.MouseDelta.x / l.unit;
        t.dy += io.MouseDelta.y / l.unit;
        // Le groupe reste entièrement à l'écran.
        const Layout moved = compute(width, height, m_draft);
        float x0, y0, x1, y1;
        groupRect(moved, static_cast<Group>(m_selected), x0, y0, x1, y1);
        if (x0 < 0) t.dx -= x0 / l.unit;
        if (y0 < 0) t.dy -= y0 / l.unit;
        if (x1 > width) t.dx -= (x1 - width) / l.unit;
        if (y1 > height) t.dy -= (y1 - height) / l.unit;
    }
    if (done)
        m_editing = false;
    return m_editing;
}

} // namespace ui
