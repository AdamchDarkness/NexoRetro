#include "PauseMenu.hpp"

#include "Widgets.hpp"

#include <imgui.h>

#include <algorithm>
#include <string_view>

using theme::px;
using theme::Weight;

namespace ui {

namespace {

// Une ligne du menu pause : icône, texte, et à droite la touche du clavier
// qui fait la même chose. primary : la ligne mise en avant (Reprendre).
bool menuRow(const char* label, const char* key, draw::Icon icon, bool primary = false, bool danger = false)
{
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = px(44.0f);
    const bool clicked = ImGui::InvisibleButton(label, ImVec2(width, height), ImGuiButtonFlags_EnableNav);
    const bool hovered = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImU32 ink = danger ? theme::Danger : theme::Ink;
    if (primary) {
        draw::rect(dl, min, max, hovered ? theme::AccentHover : theme::Accent, px(12.0f));
        ink = theme::OnAccent;
    } else if (hovered) {
        draw::rect(dl, min, max, theme::SurfaceAlt, px(12.0f));
    }
    if (icon != draw::Icon::None)
        draw::icon(dl, icon, ImVec2(min.x + px(14.0f), min.y + px(13.0f)), px(18.0f), primary ? ink : (danger ? ink : theme::Muted));
    const std::string_view shown = std::string_view(label).substr(0, std::string_view(label).find("##"));
    const ImVec2 ts = draw::measure(primary ? Weight::Bold : Weight::SemiBold, 14.0f, shown);
    draw::text(dl, ImVec2(min.x + px(44.0f), min.y + (height - ts.y) / 2), primary ? Weight::Bold : Weight::SemiBold,
               14.0f, ink, shown);
    if (key && *key) {
        // La touche, dans une petite pastille.
        const ImVec2 ks = draw::measure(Weight::Bold, 11.0f, key);
        const ImVec2 kMax(max.x - px(12.0f), min.y + height / 2 + px(11.0f));
        const ImVec2 kMin(kMax.x - ks.x - px(14.0f), kMax.y - px(22.0f));
        draw::rect(dl, kMin, kMax, primary ? theme::withAlpha(theme::OnAccent, 40) : theme::SurfaceAlt, px(6.0f),
                   primary ? 0 : theme::Hairline);
        draw::text(dl, ImVec2(kMin.x + px(7.0f), kMin.y + (px(22.0f) - ks.y) / 2), Weight::Bold, 11.0f,
                   primary ? ink : theme::Muted, key);
    }
    return clicked;
}

void separator()
{
    ImGui::Dummy(ImVec2(0.0f, px(2.0f)));
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(p, ImVec2(p.x + ImGui::GetContentRegionAvail().x, p.y), theme::Divider, px(1.0f));
    ImGui::Dummy(ImVec2(0.0f, px(4.0f)));
}

} // namespace

PauseAction PauseMenu::draw(const std::string& gameTitle, const std::string& systemName, int& volume, bool& volumeChanged,
                            const OnlineMenu& online)
{
    volumeChanged = false;
    PauseAction action = PauseAction::None;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    // Assombrit le jeu figé en arrière-plan, plus fort à gauche (sous le menu).
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    const ImVec2 vMin = viewport->Pos;
    const ImVec2 vMax(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y);
    const ImU32 night = theme::rgb(0x0B0F1A);
    bg->AddRectFilled(vMin, vMax, theme::withAlpha(night, 110));
    bg->AddRectFilledMultiColor(vMin, ImVec2(vMin.x + viewport->Size.x * 0.6f, vMax.y), theme::withAlpha(night, 150),
                                theme::withAlpha(night, 0), theme::withAlpha(night, 0), theme::withAlpha(night, 150));

    // Le menu : une carte à gauche, centrée en hauteur.
    const float width = px(390.0f);
    ImGui::SetNextWindowPos(ImVec2(viewport->Pos.x + std::max(px(24.0f), viewport->Size.x * 0.04f), viewport->GetCenter().y),
                            ImGuiCond_Always, ImVec2(0.0f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(width, 0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f), ImVec2(width, viewport->Size.y - px(32.0f)));
    if (m_justOpened)
        ImGui::SetNextWindowFocus();
    ImGui::PushStyleColor(ImGuiCol_WindowBg, theme::Surface);
    ImGui::PushStyleColor(ImGuiCol_Border, theme::Hairline);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, px(20.0f, 22.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(24.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, px(4.0f, 4.0f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("##pause", nullptr, flags);

    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + px(8.0f));
    ImGui::BeginGroup();
    overline("PAUSE");
    textWrapped(gameTitle, 22.0f, Weight::ExtraBold, theme::Ink, width - px(56.0f));
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(4.0f));
    text(systemName, 13.0f, Weight::Medium, theme::Muted);
    ImGui::EndGroup();
    space(8.0f);

    auto item = [&](const char* label, const char* key, PauseAction result, draw::Icon icon, bool primary = false) {
        if (menuRow(label, key, icon, primary))
            action = result;
    };
#ifdef __ANDROID__
    // (Pas de clavier sur un téléphone : pas de touches affichées.)
    constexpr bool kKeys = false;
#else
    constexpr bool kKeys = true;
#endif
    auto key = [&](const char* k) { return kKeys ? k : ""; };
    item("Reprendre", key("Échap"), PauseAction::Resume, draw::Icon::Play, true);
    if (m_justOpened)
        ImGui::SetItemDefaultFocus();
    space(2.0f);
    item("Sauvegarder l'état", key("F2"), PauseAction::SaveState, draw::Icon::Download);
    item("Charger l'état", key("F4"), PauseAction::LoadState, draw::Icon::Upload);
    item("Emplacements de sauvegarde", "", PauseAction::Slots, draw::Icon::Grid);
    item("Capture d'écran", key("F12"), PauseAction::Screenshot, draw::Icon::Image);
    separator();
    item("Commandes de la console", "", PauseAction::Controls, draw::Icon::Gamepad);
    if (online.achievements)
        item("Succès", "", PauseAction::Achievements, draw::Icon::Check);
    if (online.touchPad)
        item("Manette tactile", "", PauseAction::TouchLayout, draw::Icon::Gamepad);
#ifndef __ANDROID__
    item("Plein écran", key("F11"), PauseAction::Fullscreen, draw::Icon::Tv);
#endif
    item("Redémarrer", key("F8"), PauseAction::Reset, draw::Icon::Refresh);
    if (online.online) {
        // En ligne : le micro, et le ping à l'écran.
        separator();
        if (online.voice)
            item(online.micMuted ? "Réactiver mon micro" : "Couper mon micro", "", PauseAction::ToggleMic,
                 online.micMuted ? draw::Icon::Mic : draw::Icon::MicOff);
        item(online.netStats ? "Masquer le ping et les pertes" : "Afficher le ping et les pertes", "",
             PauseAction::ToggleNetStats, draw::Icon::Users);
        item(online.netGraph ? "Masquer le graphique de connexion" : "Graphique de connexion", "",
             PauseAction::ToggleNetGraph, draw::Icon::Chart);
        if (online.turns)
            item("Passer la main", "", PauseAction::PassTurn, draw::Icon::ChevronRight);
    }
    // Le volume : une barre à faire glisser (ou gauche/droite à la manette).
    separator();
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        draw::icon(ImGui::GetWindowDrawList(), volume > 0 ? draw::Icon::Speaker : draw::Icon::SpeakerOff,
                   ImVec2(p.x + px(14.0f), p.y + px(10.0f)), px(18.0f), theme::Muted);
        ImGui::SetCursorScreenPos(ImVec2(p.x + px(44.0f), p.y));
        volumeChanged = slider("##volume", &volume, 0, 100, (width - px(40.0f) - px(44.0f)) / theme::scale() - 56.0f, " %");
    }
    separator();
    item("Retour à la bibliothèque", "", PauseAction::Library, draw::Icon::ChevronLeft);
    if (menuRow("Quitter l'émulateur", "", draw::Icon::Close, false, true))
        action = PauseAction::Quit;

    // Bouton B de la manette : fermer le menu.
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))
        action = PauseAction::Resume;

    ImGui::End();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(2);
    m_justOpened = false;
    return action;
}

ControlsResult PauseMenu::drawControls(const std::string& subtitle, const std::vector<ControlRow>& rows,
                                       const std::array<int, 18>& table)
{
    ControlsResult result;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::GetBackgroundDrawList()->AddRectFilled(
        viewport->Pos, ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y),
        IM_COL32(17, 17, 20, 130));

    // Les boutons de la manette, par leur POSITION (les lettres changent
    // d'une marque à l'autre : le "A" Xbox est la "Croix" PlayStation).
    // L'ordre est celui des numéros du RetroPad ; "Aucun" en dernier.
    static const char* const sources[] = {
        "Bas (A Xbox · Croix PS)", "Gauche (X Xbox · Carré PS)", "Select / Back", "Start",
        "Croix : haut", "Croix : bas", "Croix : gauche", "Croix : droite",
        "Droite (B Xbox · Rond PS)", "Haut (Y Xbox · Triangle PS)", "L / LB", "R / RB",
        "L2 / LT", "R2 / RT", "Clic stick gauche", "Clic stick droit", "Aucun"};
    constexpr int kNoneIndex = 16;
    // Les sticks : 0 = gauche, 1 = droit, 2/3 = idem avec le vertical inversé.
    static const char* const sticks[] = {"Stick gauche", "Stick droit", "Stick gauche (vertical inversé)",
                                         "Stick droit (vertical inversé)", "Aucun"};
    constexpr int kNoStick = 4;

    const float width = px(620.0f);
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(width, 0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f), ImVec2(width, viewport->Size.y * 0.9f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, theme::Surface);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, px(28.0f, 28.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(28.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, px(8.0f, 8.0f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
    ImGui::Begin("##controls", nullptr, flags);

    overline("COMMANDES");
    text("Commandes de la console", 22.0f, Weight::ExtraBold, theme::Ink);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(4.0f));
    textWrapped(subtitle, 13.0f, Weight::Medium, theme::Muted, width - px(56.0f));
    space(6.0f);

    const float comboW = 260.0f;
    for (const ControlRow& row : rows) {
        ImGui::PushID(row.coreButton >= 0 ? row.coreButton : static_cast<int>(&row - rows.data()) + 100);
        const float y = ImGui::GetCursorPosY();
        ImGui::SetCursorPosY(y + px(9.0f));
        text(row.description, 14.0f, Weight::Bold, theme::Ink);
        ImGui::SameLine(width - px(56.0f) - px(comboW));
        ImGui::SetCursorPosY(y);
        if (row.coreButton >= 16) {
            // Un stick du core : quel stick de la manette le pilote.
            int current = table[row.coreButton] >= 0 ? table[row.coreButton] : kNoStick;
            if (combo("##stick", sticks, &current, comboW)) {
                result.coreButton = row.coreButton;
                result.source = current == kNoStick ? -1 : current;
            }
        } else if (row.coreButton >= 0) {
            int current = table[row.coreButton] >= 0 ? table[row.coreButton] : kNoneIndex;
            if (combo("##source", sources, &current, comboW)) {
                result.coreButton = row.coreButton;
                result.source = current == kNoneIndex ? -1 : current;
            }
        }
        ImGui::PopID();
    }

    space(8.0f);
    if (button("Revenir aux réglages d'origine", {.style = ButtonStyle::Outline, .icon = draw::Icon::Refresh, .height = 44.0f}))
        result.reset = true;
    sameLine();
    if (button("Retour", {.style = ButtonStyle::Primary, .height = 44.0f}))
        result.back = true;

    ImGui::End();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
    return result;
}

} // namespace ui
