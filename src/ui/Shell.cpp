// Shell : la fenêtre principale de l'interface. Dessine la barre latérale
// (logo, menu, lancement rapide), la barre du haut (recherche, thème,
// Big Picture, Ajouter, profil) puis l'écran courant.

#include "../ExternalSetup.hpp"
#include "../Paths.hpp"
#include "../Trash.hpp"
#include "../Utf8.hpp"
#include "../Lang.hpp"
#include "../LibraryTools.hpp"
#include "Screens.hpp"
#include "Themes.hpp"
#include "Widgets.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <ctime>
#include <system_error>

namespace fs = std::filesystem;
using theme::px;
using theme::Weight;

namespace ui {

namespace {

struct NavItem {
    const char* label;
    Screen screen;
    draw::Icon icon;
};
constexpr NavItem kNav[] = {{"Accueil", Screen::Home, draw::Icon::Home},
                            {"Bibliothèque", Screen::Library, draw::Icon::Grid},
                            {"Amis", Screen::Friends, draw::Icon::Users},
                            {"Récap", Screen::Recap, draw::Icon::Chart},
                            {"Speedrun", Screen::Speedrun, draw::Icon::Timer},
                            {"BIOS", Screen::Bios, draw::Icon::Chip},
                            {"Paramètres", Screen::Settings, draw::Icon::Sliders}};

// La fiche d'un jeu fait partie de la bibliothèque.
Screen tabOf(Screen s)
{
    return s == Screen::Game ? Screen::Library : s;
}

// Mise en page : la barre latérale à gauche, l'écran à droite.
constexpr float kMargin = 20.0f;   // autour de la barre latérale et de la page
constexpr float kSidebarW = 248.0f;
constexpr float kTopBarH = 48.0f;

// Les jeux joués, du plus récent au plus ancien (au plus "max").
std::vector<const Game*> lastPlayed(const UiContext& ctx, size_t max)
{
    std::vector<std::pair<long long, const Game*>> played;
    for (const Game& g : ctx.library.games())
        if (const GameRecord* r = ctx.userData.find(g.path); r && r->lastPlayed > 0)
            played.emplace_back(r->lastPlayed, &g);
    std::sort(played.begin(), played.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<const Game*> out;
    for (size_t i = 0; i < played.size() && i < max; ++i)
        out.push_back(played[i].second);
    return out;
}

} // namespace

void Shell::draw(UiContext& ctx)
{
    // Big Picture : un écran à part, qui occupe toute la fenêtre.
    if (ctx.nav.bigPicture) {
        m_bigPicture.draw(ctx);
        return;
    }
    // Le bouton Start de la manette ouvre le mode Big Picture (sauf pendant
    // une fenêtre surgissante ou la saisie d'un texte).
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false) && !ImGui::GetIO().WantTextInput &&
        !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
        ctx.setBigPicture(true);
        return;
    }
    // Une fenêtre ImGui sans bordure qui occupe toute la fenêtre Windows.
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    // Coins carrés : avec des coins arrondis, le fond noir d'OpenGL
    // apparaissait dans les quatre coins de la fenêtre.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::Begin("##app", nullptr, flags);
    ImGui::PopStyleVar();
    // Le fond du thème (uni, dégradé ou image), sous tout le reste.
    theme::drawBackground(ImGui::GetWindowDrawList(), viewport->Pos,
                          ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y), ctx.covers);

    drawSidebar(ctx);
    drawTopBar(ctx);

    // La page, à droite de la barre latérale, sous la barre du haut.
    const float left = px(kMargin + kSidebarW + kMargin);
    const float top = px(kMargin + kTopBarH + 24.0f);
    ImGui::SetCursorPos(ImVec2(left, top));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("##page", ImVec2(ImGui::GetWindowSize().x - left - px(28.0f), ImGui::GetWindowSize().y - top - px(kMargin)),
                      ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar();
    switch (ctx.nav.screen) {
    case Screen::Home: m_home.draw(ctx); break;
    case Screen::Library: m_library.draw(ctx); break;
    case Screen::Game: m_game.draw(ctx); break;
    case Screen::AddGames: m_addGames.draw(ctx); break;
    case Screen::Bios: m_bios.draw(ctx); break;
    case Screen::Friends: m_friends.draw(ctx); break;
    case Screen::Settings: m_settings.draw(ctx); break;
    case Screen::Speedrun: m_speedrun.draw(ctx); break;
    case Screen::Recap: m_recap.draw(ctx); break;
    }
    ImGui::EndChild();

    ImGui::End();
    // Premier lancement : l'assistant, par-dessus tout le reste.
    if (!ctx.settings.firstRunDone)
        m_welcome.draw(ctx);
}

// La barre latérale : logo, menu, lancement rapide des derniers jeux, et en
// bas l'annonce d'une nouvelle version.
void Shell::drawSidebar(UiContext& ctx)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const float height = ImGui::GetWindowSize().y;
    const ImVec2 min(origin.x + px(kMargin), origin.y + px(kMargin));
    const ImVec2 max(min.x + px(kSidebarW), origin.y + height - px(kMargin));
    draw::rect(dl, min, max, theme::Surface, px(22.0f), theme::Hairline);
    const float inX = min.x + px(16.0f);
    const float inW = px(kSidebarW - 32.0f);

    // Logo : un clic ramène à l'accueil.
    const float logoWidth = px(34.0f + 10.0f + 5.0f) + draw::measure(Weight::ExtraBold, 18.0f, "Nexo").x +
                            draw::measure(Weight::ExtraBold, 18.0f, "Retro").x;
    ImGui::SetCursorScreenPos(ImVec2(inX + px(8.0f), min.y + px(22.0f)));
    if (ImGui::InvisibleButton("##logo", ImVec2(logoWidth, px(34.0f)), ImGuiButtonFlags_EnableNav))
        ctx.nav.go(Screen::Home);
    brand(ctx, dl, ImGui::GetItemRectMin(), 34.0f, 18.0f, theme::Ink);

    // Le menu.
    const bool dark = theme::isDark();
    float y = min.y + px(84.0f);
    for (const NavItem& item : kNav) {
        const ImVec2 size(inW, px(46.0f));
        ImGui::SetCursorScreenPos(ImVec2(inX, y));
        ImGui::PushID(item.label);
        if (ImGui::InvisibleButton("##nav", size, ImGuiButtonFlags_EnableNav)) {
            ctx.nav.go(item.screen);
            if (item.screen == Screen::Library)
                ctx.nav.librarySystem = "all";
        }
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        const bool active = tabOf(ctx.nav.screen) == item.screen;
        const ImVec2 a(inX, y);
        const ImVec2 b(inX + size.x, y + size.y);
        // Thème sombre : la ligne choisie s'éclaire ; thème clair : pastille noire.
        const ImU32 activeFill = dark ? theme::AccentSoft : theme::Ink;
        const ImU32 activeInk = dark ? theme::Ink : theme::Surface;
        if (active)
            draw::rect(dl, a, b, activeFill, px(12.0f));
        else if (hovered)
            draw::rect(dl, a, b, theme::SurfaceAlt, px(12.0f));
        const ImU32 ink = active ? activeInk : (hovered ? theme::Ink : theme::Muted);
        draw::icon(dl, item.icon, ImVec2(a.x + px(14.0f), a.y + px(14.0f)), px(18.0f), ink);
        const ImVec2 ts = draw::measure(active ? Weight::Bold : Weight::SemiBold, 14.0f, item.label);
        draw::text(dl, ImVec2(a.x + px(44.0f), a.y + (size.y - ts.y) / 2), active ? Weight::Bold : Weight::SemiBold, 14.0f,
                   ink, item.label);
        // Le nombre de jeux, à droite de « Bibliothèque ».
        if (item.screen == Screen::Library) {
            const std::string n = std::to_string(ctx.library.games().size());
            const ImVec2 ns = draw::measure(Weight::SemiBold, 12.0f, n);
            draw::text(dl, ImVec2(b.x - px(14.0f) - ns.x, a.y + (size.y - ns.y) / 2), Weight::SemiBold, 12.0f,
                       active ? activeInk : theme::Muted, n);
        }
        y += size.y + px(4.0f);
    }

    // En bas : une nouvelle version de Nexo Retro (sauf version ignorée).
    float bottom = max.y - px(16.0f);
    if (const AppUpdater* updater = ctx.appUpdater) {
        const AppUpdater::State state = updater->state();
        const bool found = state == AppUpdater::State::Available || state == AppUpdater::State::Downloading ||
                           state == AppUpdater::State::Ready;
        if (found && updater->latestVersion() != ctx.settings.appIgnoredVersion) {
            const ImVec2 size(inW, px(64.0f));
            const ImVec2 a(inX, bottom - size.y);
            ImGui::SetCursorScreenPos(a);
            if (ImGui::InvisibleButton("##appUpdate", size, ImGuiButtonFlags_EnableNav)) {
                ctx.nav.go(Screen::Settings);
                ctx.nav.settingsTab = 11; // l'onglet "Mises à jour"
            }
            const bool hovered = ImGui::IsItemHovered();
            draw::rect(dl, a, ImVec2(a.x + size.x, a.y + size.y), hovered ? theme::AccentSoft : theme::SurfaceAlt,
                       px(14.0f), theme::Hairline);
            const ImVec2 box(a.x + px(14.0f), a.y + px(16.0f));
            draw::rect(dl, box, ImVec2(box.x + px(32.0f), box.y + px(32.0f)), theme::AccentSoft, px(9.0f));
            draw::icon(dl, draw::Icon::Download, ImVec2(box.x + px(8.0f), box.y + px(8.0f)), px(16.0f), theme::AccentInk);
            const float tx = box.x + px(44.0f);
            draw::textEllipsis(dl, ImVec2(tx, a.y + px(14.0f)), Weight::Bold, 13.0f, theme::Ink,
                               "Nexo Retro " + updater->latestVersion(), a.x + size.x - tx - px(10.0f));
            draw::text(dl, ImVec2(tx, a.y + px(33.0f)), Weight::Medium, 12.0f, theme::Accent,
                       state == AppUpdater::State::Ready ? "Mise à jour prête" : "Mise à jour disponible");
            bottom = a.y - px(12.0f);
        }
    }

    // Lancement rapide : les derniers jeux, autant qu'il en tient.
    y += px(22.0f);
    const float rowH = px(62.0f);
    const int fits = static_cast<int>((bottom - (y + px(26.0f))) / (rowH + px(2.0f)));
    const std::vector<const Game*> recent = lastPlayed(ctx, static_cast<size_t>(std::clamp(fits, 0, 5)));
    if (recent.empty())
        return;
    draw::text(dl, ImVec2(inX + px(8.0f), y), Weight::Bold, 11.0f, theme::Muted, "LANCEMENT RAPIDE");
    y += px(24.0f);
    for (const Game* g : recent) {
        ImGui::SetCursorScreenPos(ImVec2(inX, y));
        ImGui::PushID(g->path.c_str());
        ImGui::InvisibleButton("##quick", ImVec2(inW, rowH), ImGuiButtonFlags_EnableNav);
        const bool hovered = ImGui::IsItemHovered();
        // Un clic : la fiche du jeu ; un double clic : on joue.
        if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && ctx.library.hasCore(*g))
            ctx.play(*g, {});
        else if (ImGui::IsItemClicked())
            ctx.nav.openGame(*g);
        if (hovered)
            ImGui::SetTooltip("%s", std::string(lang::tr("Double-clic pour jouer")).c_str());
        ImGui::PopID();
        if (hovered)
            draw::rect(dl, ImVec2(inX, y), ImVec2(inX + inW, y + rowH), theme::SurfaceAlt, px(12.0f));
        const ImVec2 c(inX + px(8.0f), y + px(6.0f));
        ctx.covers.draw(dl, c, ImVec2(c.x + px(36.0f), c.y + px(50.0f)), *g, ctx.userData, px(6.0f), 0.0f);
        const float tx = c.x + px(48.0f);
        draw::textEllipsis(dl, ImVec2(tx, y + px(14.0f)), Weight::SemiBold, 13.0f, theme::Ink, g->title,
                           inX + inW - tx - px(8.0f));
        draw::text(dl, ImVec2(tx, y + px(33.0f)), Weight::Medium, 12.0f, theme::Muted, g->system->name);
        y += rowH + px(2.0f);
    }
}

// La barre du haut, au-dessus de la page : recherche, thème clair / sombre,
// Big Picture, Ajouter et le profil.
void Shell::drawTopBar(UiContext& ctx)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetWindowPos();
    const float width = ImGui::GetWindowSize().x;
    const float left = origin.x + px(kMargin + kSidebarW + kMargin);
    const float right0 = origin.x + width - px(28.0f);
    const float top = origin.y + px(kMargin);
    const float h = px(kTopBarH);
    const float centerY = top + h / 2;

    // À droite : profil, Ajouter, Big Picture, thème.
    float right = right0;
    const std::string nick = ctx.settings.nickname.empty() ? std::string("Joueur") : ctx.settings.nickname;
    const std::string initial = nick.substr(0, 1);
    const float nickW = std::min(draw::measure(Weight::Bold, 13.0f, nick).x, px(120.0f));
    const float profileW = px(6.0f + 36.0f + 10.0f + 14.0f) + nickW;
    right -= profileW;
    {
        const ImVec2 a(right, top);
        const ImVec2 b(right + profileW, top + h);
        ImGui::SetCursorScreenPos(a);
        if (ImGui::InvisibleButton("##profile", ImVec2(profileW, h), ImGuiButtonFlags_EnableNav)) {
            ctx.nav.go(Screen::Settings);
            ctx.nav.settingsTab = 0;
        }
        const bool hovered = ImGui::IsItemHovered();
        draw::rect(dl, a, b, hovered ? theme::SurfaceAlt : theme::Surface, px(14.0f), theme::Hairline);
        const ImVec2 av(a.x + px(6.0f), a.y + px(6.0f));
        draw::rect(dl, av, ImVec2(av.x + px(36.0f), av.y + px(36.0f)), theme::AccentSoft, px(10.0f));
        const ImVec2 is = draw::measure(Weight::ExtraBold, 15.0f, initial);
        draw::text(dl, ImVec2(av.x + (px(36.0f) - is.x) / 2, av.y + (px(36.0f) - is.y) / 2), Weight::ExtraBold, 15.0f,
                   theme::AccentInk, initial);
        draw::textEllipsis(dl, ImVec2(av.x + px(46.0f), centerY - draw::measure(Weight::Bold, 13.0f, "A").y / 2),
                           Weight::Bold, 13.0f, theme::Ink, nick, nickW);
    }

    const float addWidth = draw::measure(Weight::Bold, 14.0f, "Ajouter des jeux").x + px(24.0f * 2 + 17.0f + 8.0f);
    right -= px(10.0f) + addWidth;
    ImGui::SetCursorScreenPos(ImVec2(right, top));
    if (ctx.nav.screen == Screen::AddGames) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        draw::rect(dl, ImVec2(p.x - px(4.0f), p.y - px(4.0f)), ImVec2(p.x + addWidth + px(4.0f), p.y + h + px(4.0f)),
                   theme::withAlpha(theme::Accent, 46), px(18.0f));
    }
    if (button("Ajouter des jeux##top", {.style = ButtonStyle::Accent, .icon = draw::Icon::Plus, .height = kTopBarH}))
        ctx.nav.go(Screen::AddGames);

    right -= px(10.0f) + h;
    ImGui::SetCursorScreenPos(ImVec2(right, top));
    if (iconButton("##bigpicture", draw::Icon::Tv, ButtonStyle::Outline, kTopBarH, "Mode Big Picture (Start à la manette)"))
        ctx.setBigPicture(true);

    // Thème clair <-> sombre en un clic (les autres thèmes sont dans
    // Paramètres > Apparence).
    right -= px(10.0f) + h;
    ImGui::SetCursorScreenPos(ImVec2(right, top));
    const bool dark = theme::isDark();
    if (iconButton("##theme", dark ? draw::Icon::Sun : draw::Icon::Moon, ButtonStyle::Outline, kTopBarH,
                   dark ? "Passer au thème clair" : "Passer au thème sombre")) {
        ctx.settings.theme = dark ? "clair" : "sombre";
        ctx.settingsChanged();
    }

    // À gauche : la recherche (elle s'ouvre dans la bibliothèque).
    const float searchW = std::min(px(460.0f), right - left - px(16.0f));
    if (searchW > px(120.0f)) {
        const ImVec2 a(left, top);
        const ImVec2 b(left + searchW, top + h);
        ImGui::SetCursorScreenPos(a);
        if (ImGui::InvisibleButton("##search", ImVec2(searchW, h), ImGuiButtonFlags_EnableNav)) {
            ctx.nav.go(Screen::Library);
            ctx.nav.librarySystem = "all";
            ctx.nav.focusSearch = true;
        }
        const bool hovered = ImGui::IsItemHovered();
        draw::rect(dl, a, b, theme::Surface, px(14.0f), hovered ? theme::Dashed : theme::Hairline);
        draw::icon(dl, draw::Icon::Search, ImVec2(a.x + px(16.0f), centerY - px(9.0f)), px(18.0f), theme::Muted);
        draw::textEllipsis(dl, ImVec2(a.x + px(44.0f), centerY - draw::measure(Weight::Medium, 14.0f, "A").y / 2),
                           Weight::Medium, 14.0f, theme::Muted, lang::tr("Rechercher un jeu, une console…"),
                           searchW - px(56.0f));
    }
}

void Shell::onDialogResult(UiContext& ctx, const DialogResult& result)
{
    if (result.paths.empty())
        return;
    switch (result.purpose) {
    case DialogPurpose::AddGameFiles:
    case DialogPurpose::AddGameFolder:
    case DialogPurpose::AddPcGame:
        ctx.nav.go(Screen::AddGames);
        m_addGames.import(ctx, result.paths);
        break;
    case DialogPurpose::AddBiosFile:
    case DialogPurpose::AddBiosFolder:
        m_bios.import(ctx, result.paths);
        break;
    case DialogPurpose::ChooseCover: {
        const Game* game = ctx.library.find(ctx.nav.game);
        if (!game)
            break;
        // On copie l'image dans covers/ : la jaquette reste disponible même
        // si l'original est déplacé. Le nom contient l'heure pour que le
        // cache d'images ne réutilise pas une ancienne version.
        std::error_code ec;
        const fs::path source = result.paths.front();
        fs::create_directories(ctx.dir("covers"), ec);
        const fs::path target = ctx.dir("covers") / fromUtf8(toUtf8(game->path.stem()) + "-" +
                                                              std::to_string(std::time(nullptr)) +
                                                              toUtf8(source.extension()));
        fs::copy_file(source, target, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            ctx.notify("Impossible de copier l'image : " + ec.message());
            break;
        }
        ctx.userData.record(game->path).cover = toUtf8(target);
        ctx.userData.save();
        ctx.notify("Jaquette mise à jour");
        break;
    }
    case DialogPurpose::ChooseBackground: {
        // L'image de fond est copiée dans themes/ (comme une jaquette : elle
        // reste là même si l'originale est déplacée).
        std::error_code ec;
        const fs::path source = result.paths.front();
        const fs::path dir = theme::themesDir();
        fs::create_directories(dir, ec);
        const std::string name = "fond-" + std::to_string(std::time(nullptr)) + toUtf8(source.extension());
        fs::copy_file(source, dir / fromUtf8(name), fs::copy_options::overwrite_existing, ec);
        if (ec) {
            ctx.notify("Impossible de copier l'image : " + ec.message());
            break;
        }
        ctx.settings.backgroundImage = name;
        ctx.settings.background = 3;
        ctx.settingsChanged();
        ctx.notify("Fond d'écran mis à jour");
        break;
    }
    case DialogPurpose::ChooseFont: {
        // La police est copiée dans themes/fonts/, puis rechargée.
        const fs::path source = result.paths.front();
        if (!theme::isFontFile(source)) {
            ctx.notify("Ce fichier n'est pas une police TrueType ou OpenType");
            break;
        }
        std::error_code ec;
        const fs::path dir = theme::themesDir() / "fonts";
        fs::create_directories(dir, ec);
        fs::copy_file(source, dir / source.filename(), fs::copy_options::overwrite_existing, ec);
        if (ec) {
            ctx.notify("Impossible de copier la police : " + ec.message());
            break;
        }
        ctx.settings.uiFont = "fonts/" + toUtf8(source.filename());
        ctx.settingsChanged();
        ctx.notify("Police : " + toUtf8(source.stem()));
        break;
    }
    case DialogPurpose::ChooseExternal: {
        // Le programme d'un émulateur externe (Ryujinx.exe...), pour une console.
        if (ctx.nav.externalChoosing.empty())
            break;
        ctx.settings.externalPaths[ctx.nav.externalChoosing] = toUtf8(result.paths.front());
        ctx.settingsChanged();
        ctx.notify("Émulateur enregistré : " + toUtf8(result.paths.front().filename()));
        break;
    }
    case DialogPurpose::ExportBios: {
        // "Enregistrer sous" ne force pas l'extension : on l'ajoute.
        fs::path zip = result.paths.front();
        if (toUtf8(zip.extension()) != ".zip" && toUtf8(zip.extension()) != ".ZIP")
            zip += ".zip";
        ctx.notify(ctx.bios.exportTo(zip));
        break;
    }
    case DialogPurpose::ExportLibraryCsv:
    case DialogPurpose::ExportLibraryHtml: {
        const bool csv = result.purpose == DialogPurpose::ExportLibraryCsv;
        fs::path file = result.paths.front();
        if (file.extension().empty())
            file += csv ? ".csv" : ".html";
        ctx.notify(csv ? library_tools::exportCsv(ctx.library.games(), ctx.userData, ctx.scraper, file)
                       : library_tools::exportHtml(ctx.library.games(), ctx.userData, ctx.scraper, file));
        break;
    }
    case DialogPurpose::ImportSplits:
        m_speedrun.importSplits(ctx, result.paths.front());
        break;
    case DialogPurpose::ExportSplits:
        m_speedrun.exportSplits(ctx, result.paths.front());
        break;
    case DialogPurpose::ChooseSpeedrunFolder:
        ctx.settings.speedrunFolder = toUtf8(result.paths.front());
        ctx.settingsChanged();
        ctx.notify("Les vidéos des runs iront dans " + toUtf8(result.paths.front()));
        break;
    case DialogPurpose::MakePortable:
        startPortableCopy(ctx, result.paths.front());
        break;
    case DialogPurpose::ImportBios:
        ctx.notify(ctx.bios.importArchive(result.paths.front()));
        break;
    case DialogPurpose::ImportSystemFiles: {
        // Firmware PS3, clés Switch, BIOS Xbox : rangés et branchés sur l'émulateur.
        const System* system = Library::systemById(ctx.nav.externalChoosing);
        if (!system)
            break;
        ctx.notify(external::importSystemFiles(system->id, ctx.library.externalPath(*system), ctx.dir("bios"), result.paths));
        break;
    }
    case DialogPurpose::ImportSave: {
        // Remplacer la sauvegarde du jeu par un autre fichier (celle d'un ami,
        // d'un autre émulateur...). L'ancienne part à la Corbeille : une
        // erreur se rattrape.
        const Game* game = ctx.library.find(ctx.nav.game);
        if (!game)
            break;
        const fs::path source = result.paths.front();
        // (PS2 : c'est le fichier de la carte mémoire qu'on remplace.)
        MemoryCard card;
        const bool cardFile = memoryCardOf(ctx, *game, card) && !card.file.empty();
        const fs::path target = cardFile ? card.file : gameSaveFile(ctx, *game);
        std::error_code ec;
        if (fs::equivalent(source, target, ec))
            break;
        fs::create_directories(target.parent_path(), ec);
        std::string error;
        const bool hadSave = fs::exists(target, ec);
        if (hadSave && !moveToTrash({target}, error)) {
            ctx.notify("Impossible de mettre l'ancienne sauvegarde à la Corbeille : " + error);
            break;
        }
        fs::copy_file(source, target, fs::copy_options::overwrite_existing, ec);
        if (ec)
            ctx.notify("Impossible de copier la sauvegarde : " + ec.message());
        else
            ctx.notify(hadSave ? "Sauvegarde remplacée (l'ancienne est dans la Corbeille)" : "Sauvegarde ajoutée");
        break;
    }
    }
}

void startPortableCopy(UiContext& ctx, const fs::path& dest)
{
    if (ctx.portableCopy.busy())
        return;
    PortableCopy::Plan plan;
    plan.exeDir = paths::base();
    plan.dataDir = ctx.dataDir;
    plan.dest = dest;
    plan.userData = ctx.userData;
    // Les jeux rangés hors du dossier des données sont recopiés dans
    // roms/<console>/ ; ceux d'un NAS restent sur le NAS (trop gros pour une
    // clé, et joignables d'ailleurs).
    const std::string data = UserData::keyOf(ctx.dataDir);
    for (const Game& g : ctx.library.games())
        if (UserData::keyOf(g.path).rfind(data, 0) != 0 && !Library::isNetworkPath(g.path))
            plan.outsideGames.emplace_back(g.path, g.system->id);
    ctx.portableCopy.start(std::move(plan));
    ctx.notify("Copie portable en cours…");
}

void Shell::onDrop(UiContext& ctx, const std::vector<fs::path>& paths)
{
    // Sur l'écran BIOS, un fichier déposé est un BIOS ; partout ailleurs,
    // c'est un jeu (ou un dossier de jeux).
    if (ctx.nav.screen == Screen::Bios) {
        m_bios.import(ctx, paths);
    } else {
        ctx.nav.go(Screen::AddGames);
        m_addGames.import(ctx, paths);
    }
}

} // namespace ui
