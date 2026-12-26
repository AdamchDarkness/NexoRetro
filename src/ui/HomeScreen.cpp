// Accueil : « Continuer à jouer » (les dernières parties, en grand bandeau
// qui défile), les jeux joués récemment et les consoles.

#include "Screens.hpp"
#include "Widgets.hpp"
#include "../Lang.hpp"

#include <algorithm>

using theme::px;
using theme::Weight;

namespace ui {

namespace {

// Le bandeau est toujours sombre (une capture du jeu assombrie), quel que
// soit le thème : son texte est blanc.
const ImU32 kNight = theme::rgb(0x0B0F1A);
const ImU32 kWhite = theme::rgb(0xFFFFFF);
constexpr int kHeroGames = 5; // jeux qui défilent dans le bandeau

// Les jeux joués, du plus récent au plus ancien.
std::vector<const Game*> recentGames(const UiContext& ctx)
{
    std::vector<const Game*> result;
    for (const Game& g : ctx.library.games()) {
        const GameRecord* r = ctx.userData.find(g.path);
        if (r && r->lastPlayed > 0)
            result.push_back(&g);
    }
    std::sort(result.begin(), result.end(), [&](const Game* a, const Game* b) {
        return ctx.userData.find(a->path)->lastPlayed > ctx.userData.find(b->path)->lastPlayed;
    });
    return result;
}

// Pastille translucide posée sur l'image du bandeau ; renvoie sa largeur.
float heroChip(ImDrawList* dl, ImVec2 pos, const std::string& label, ImU32 dot = 0)
{
    const ImVec2 ts = draw::measure(Weight::SemiBold, 12.0f, label);
    const float pad = px(12.0f);
    const float dotW = dot ? px(14.0f) : 0.0f;
    const float w = ts.x + pad * 2 + dotW;
    const float h = px(28.0f);
    draw::rect(dl, pos, ImVec2(pos.x + w, pos.y + h), theme::withAlpha(kWhite, 30), h / 2, theme::withAlpha(kWhite, 40));
    if (dot)
        dl->AddCircleFilled(ImVec2(pos.x + pad + px(4.0f), pos.y + h / 2), px(4.0f), dot);
    draw::text(dl, ImVec2(pos.x + pad + dotW, pos.y + (h - ts.y) / 2), Weight::SemiBold, 12.0f, kWhite, label);
    return w;
}

// Bouton rond translucide du bandeau (flèches, favori).
bool heroRoundButton(const char* id, draw::Icon icon, ImVec2 pos, float size, ImU32 iconColor, const char* tip)
{
    ImGui::SetCursorScreenPos(pos);
    const bool clicked = ImGui::InvisibleButton(id, ImVec2(size, size), ImGuiButtonFlags_EnableNav);
    const bool hovered = ImGui::IsItemHovered();
    if (hovered && tip)
        ImGui::SetTooltip("%s", std::string(lang::tr(tip)).c_str());
    ImDrawList* dl = ImGui::GetWindowDrawList();
    draw::rect(dl, pos, ImVec2(pos.x + size, pos.y + size), theme::withAlpha(kWhite, hovered ? 60 : 32), size / 2,
               theme::withAlpha(kWhite, 50));
    const float is = size * 0.46f;
    draw::icon(dl, icon, ImVec2(pos.x + (size - is) / 2, pos.y + (size - is) / 2), is, iconColor);
    return clicked;
}

// Premier lancement : pas encore de partie à reprendre.
void drawWelcome(UiContext& ctx, float width)
{
    beginCard("##welcome", ImVec2(width, px(290.0f)), 36.0f);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(22.0f));
    overline("BIENVENUE");
    text("Votre salle d'arcade personnelle", 40.0f, Weight::ExtraBold);
    textWrapped("Ajoutez vos jeux et les BIOS de vos consoles : l'émulateur reconnaît tout seul la console de chaque "
                "jeu. Votre dernière partie apparaîtra ici.",
                15.0f, Weight::Medium, theme::Body, px(620.0f));
    space(8.0f);
    if (button("Ajouter des jeux##welcome", {.style = ButtonStyle::Accent, .icon = draw::Icon::Plus, .height = 48.0f, .fontSize = 15.0f}))
        ctx.nav.go(Screen::AddGames);
    sameLine();
    if (button("Gérer les BIOS##welcome", {.style = ButtonStyle::Outline, .icon = draw::Icon::Chip, .height = 48.0f, .fontSize = 15.0f}))
        ctx.nav.go(Screen::Bios);
    endCard();
}

// Le bandeau « Continuer à jouer » : la capture du jeu en fond, sa jaquette,
// son titre, et de quoi reprendre. Les flèches et les points font défiler
// les dernières parties.
void drawHero(UiContext& ctx, const std::vector<const Game*>& games, int& index, float width)
{
    const int count = std::min(kHeroGames, static_cast<int>(games.size()));
    index = std::clamp(index, 0, count - 1);
    const Game& game = *games[static_cast<size_t>(index)];
    const GameRecord* record = ctx.userData.find(game.path);
    const scrape::GameInfo* info = ctx.scraper.find(game.path);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float height = px(310.0f);
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 max(min.x + width, min.y + height);
    const float r = px(24.0f);

    // Le fond : la capture d'écran du jeu, assombrie vers la gauche (là où
    // est le texte). Sans capture : un dégradé de la couleur de la console.
    draw::rect(dl, min, max, kNight, r);
    const bool snap = info && !info->snap.empty() && ctx.covers.drawImage(dl, min, max, info->snap, r);
    const ImU32 tint = theme::rgb(game.system->color);
    if (snap)
        draw::rect(dl, min, max, theme::withAlpha(kNight, 120), r);
    else
        dl->AddRectFilledMultiColor(ImVec2(min.x + r, min.y), ImVec2(max.x - r, max.y), theme::withAlpha(tint, 40),
                                    theme::withAlpha(tint, 110), theme::withAlpha(tint, 110), theme::withAlpha(tint, 40));
    dl->AddRectFilled(min, ImVec2(min.x + r, max.y), theme::withAlpha(kNight, 225), r, ImDrawFlags_RoundCornersLeft);
    dl->AddRectFilledMultiColor(ImVec2(min.x + r, min.y), ImVec2(min.x + width * 0.72f, max.y),
                                theme::withAlpha(kNight, 225), theme::withAlpha(kNight, 0), theme::withAlpha(kNight, 0),
                                theme::withAlpha(kNight, 225));

    // La jaquette (un clic : la fiche du jeu).
    const float pad = px(32.0f);
    const float coverH = height - pad * 2;
    const float coverW = coverH * 0.75f;
    const ImVec2 cMin(min.x + pad, min.y + pad);
    const ImVec2 cMax(cMin.x + coverW, cMin.y + coverH);
    draw::shadow(dl, cMin, cMax, px(14.0f), px(18.0f), px(10.0f), 90);
    ctx.covers.draw(dl, cMin, cMax, game, ctx.userData, px(14.0f), 22.0f);
    ImGui::SetCursorScreenPos(cMin);
    if (ImGui::InvisibleButton("##heroCover", ImVec2(coverW, coverH), ImGuiButtonFlags_EnableNav))
        ctx.nav.openGame(game);
    if (ImGui::IsItemHovered())
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    // Le texte.
    const float x0 = cMax.x + px(36.0f);
    const float textW = max.x - pad - x0 - px(60.0f);
    float y = min.y + px(42.0f);
    draw::text(dl, ImVec2(x0, y), Weight::Bold, 12.0f, theme::withAlpha(kWhite, 170), "CONTINUER À JOUER");
    y += px(24.0f);
    draw::textEllipsis(dl, ImVec2(x0, y), Weight::ExtraBold, 38.0f, kWhite, game.title, textW);
    y += px(60.0f);
    float cx = x0;
    cx += heroChip(dl, ImVec2(cx, y), game.system->name, tint) + px(8.0f);
    if (record && record->playSeconds > 0)
        cx += heroChip(dl, ImVec2(cx, y), formatDuration(record->playSeconds) + " de jeu") + px(8.0f);
    if (record && record->lastPlayed > 0)
        cx += heroChip(dl, ImVec2(cx, y), formatAgo(record->lastPlayed)) + px(8.0f);
    if (info && info->year > 0 && cx < x0 + textW - px(60.0f))
        heroChip(dl, ImVec2(cx, y), std::to_string(info->year));

    // Les boutons.
    y += px(52.0f);
    const std::filesystem::path autoState = autoStateFile(ctx, game);
    const bool canResume = !game.system->external() && fileTime(autoState) > 0;
    const bool canPlay = ctx.library.hasCore(game);
    ImGui::SetCursorScreenPos(ImVec2(x0, y));
    if (button(canResume ? "Reprendre##hero" : "Jouer##hero",
               {.style = ButtonStyle::Accent, .icon = draw::Icon::Play, .height = 48.0f, .fontSize = 15.0f,
                .disabled = !canPlay, .tooltip = canPlay ? nullptr : "L'émulateur de cette console est manquant"}))
        ctx.play(game, canResume ? autoState : std::filesystem::path());
    sameLine(10.0f);
    if (game.system->pc) { // (jeu PC : pas de salon Nexo Retro)
        if (button("Fiche du jeu##hero", {.style = ButtonStyle::Outline, .height = 48.0f, .fontSize = 15.0f}))
            ctx.nav.openGame(game);
    } else if (button("Jouer avec un ami##hero", {.style = ButtonStyle::Outline, .icon = draw::Icon::Users, .height = 48.0f,
                                                 .fontSize = 15.0f})) {
        ctx.nav.go(Screen::Friends);
    }
    const bool favorite = record && record->favorite;
    const ImVec2 favPos(ImGui::GetItemRectMax().x + px(10.0f), y);
    if (heroRoundButton("##heroFav", favorite ? draw::Icon::Heart : draw::Icon::HeartOutline, favPos, px(48.0f),
                        favorite ? theme::Favorite : kWhite, favorite ? "Retirer des favoris" : "Ajouter aux favoris")) {
        GameRecord& rec = ctx.userData.record(game.path);
        rec.favorite = !rec.favorite;
        ctx.userData.save();
    }

    // Défilement : les points et les flèches, en bas à droite.
    if (count > 1) {
        const float arrow = px(38.0f);
        const ImVec2 next(max.x - pad - arrow, max.y - pad - arrow);
        const ImVec2 prev(next.x - arrow - px(8.0f), next.y);
        if (heroRoundButton("##heroPrev", draw::Icon::ChevronLeft, prev, arrow, kWhite, nullptr))
            index = (index + count - 1) % count;
        if (heroRoundButton("##heroNext", draw::Icon::ChevronRight, next, arrow, kWhite, nullptr))
            index = (index + 1) % count;
        float dx = prev.x - px(18.0f);
        for (int i = count - 1; i >= 0; --i) {
            const bool active = i == index;
            const float w = active ? px(22.0f) : px(7.0f);
            dx -= w;
            const ImVec2 d(dx, next.y + arrow / 2 - px(3.5f));
            ImGui::SetCursorScreenPos(ImVec2(d.x, d.y - px(6.0f)));
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("##dot", ImVec2(w, px(19.0f))))
                index = i;
            ImGui::PopID();
            draw::rect(dl, d, ImVec2(d.x + w, d.y + px(7.0f)), theme::withAlpha(kWhite, active ? 255 : 90), px(3.5f));
            dx -= px(7.0f);
        }
    }

    ImGui::SetCursorScreenPos(ImVec2(min.x, max.y));
    ImGui::Dummy(ImVec2(width, 0.0f));
}

// Une carte « récemment joué » : la capture du jeu (ou sa jaquette), la
// console, le titre et la dernière partie.
TileResult recentCard(UiContext& ctx, const Game& game, float width)
{
    TileResult result;
    const float imgH = width * 0.62f;
    const float height = imgH + px(70.0f);
    ImGui::PushID(&game);
    result.clicked = ImGui::InvisibleButton("##recent", ImVec2(width, height), ImGuiButtonFlags_EnableNav);
    const bool hovered = ImGui::IsItemHovered();
    result.doubleClicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
    ImGui::PopID();
    if (hovered)
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    draw::rect(dl, min, max, hovered ? theme::SurfaceAlt : theme::Surface, px(18.0f), theme::Hairline);
    const ImVec2 iMin(min.x + px(8.0f), min.y + px(8.0f));
    const ImVec2 iMax(max.x - px(8.0f), min.y + imgH);
    const scrape::GameInfo* info = ctx.scraper.find(game.path);
    if (!(info && !info->snap.empty() && ctx.covers.drawImage(dl, iMin, iMax, info->snap, px(12.0f))))
        ctx.covers.draw(dl, iMin, iMax, game, ctx.userData, px(12.0f), 16.0f);
    if (hovered) {
        // Au survol : un bouton « jouer » au milieu de l'image.
        draw::rect(dl, iMin, iMax, theme::withAlpha(kNight, 90), px(12.0f));
        const ImVec2 c((iMin.x + iMax.x) / 2, (iMin.y + iMax.y) / 2);
        dl->AddCircleFilled(c, px(22.0f), kWhite);
        draw::icon(dl, draw::Icon::Play, ImVec2(c.x - px(10.0f), c.y - px(11.0f)), px(22.0f), kNight);
    }
    // La console, en haut à gauche de l'image.
    const std::string shortName = game.system->shortName;
    const ImVec2 ss = draw::measure(Weight::Bold, 11.0f, shortName);
    const ImVec2 b(iMin.x + px(8.0f), iMin.y + px(8.0f));
    draw::rect(dl, b, ImVec2(b.x + ss.x + px(16.0f), b.y + px(22.0f)), theme::withAlpha(kNight, 180), px(7.0f));
    draw::text(dl, ImVec2(b.x + px(8.0f), b.y + (px(22.0f) - ss.y) / 2), Weight::Bold, 11.0f, kWhite, shortName);
    const GameRecord* r = ctx.userData.find(game.path);
    if (r && r->favorite)
        draw::icon(dl, draw::Icon::Heart, ImVec2(iMax.x - px(28.0f), iMin.y + px(8.0f)), px(20.0f), theme::Favorite);

    const float tx = min.x + px(14.0f);
    draw::textEllipsis(dl, ImVec2(tx, iMax.y + px(12.0f)), Weight::Bold, 14.0f, theme::Ink, game.title,
                       width - px(28.0f));
    std::string sub = formatAgo(r ? r->lastPlayed : 0);
    if (r && r->playSeconds > 0)
        sub += "  ·  " + formatDuration(r->playSeconds);
    draw::textEllipsis(dl, ImVec2(tx, iMax.y + px(33.0f)), Weight::Medium, 12.0f, theme::Muted, sub, width - px(28.0f));
    return result;
}

} // namespace

void HomeScreen::draw(UiContext& ctx)
{
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float width = avail.x;
    const std::vector<const Game*> recents = recentGames(ctx);

    ImGui::BeginChild("##home", ImVec2(width, avail.y), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    if (recents.empty())
        drawWelcome(ctx, width);
    else
        drawHero(ctx, recents, m_hero, width);
    space(14.0f);

    // Jeux récents (ou, au début, les premiers jeux de la bibliothèque).
    const bool hasRecents = !recents.empty();
    std::vector<const Game*> shelf = recents;
    if (!hasRecents)
        for (const Game& g : ctx.library.games())
            shelf.push_back(&g);
    if (sectionHeader(hasRecents ? "Récemment joués" : "Dans votre bibliothèque", "Tout voir", width)) {
        ctx.nav.go(Screen::Library);
        ctx.nav.librarySystem = hasRecents ? "recent" : "all";
    }
    space(4.0f);
    if (shelf.empty()) {
        text("Vos jeux apparaîtront ici dès que vous en aurez ajouté.", 14.0f, Weight::Medium, theme::Muted);
        space(20.0f);
    } else {
        const float gap = px(18.0f);
        const int columns = std::max(1, static_cast<int>((width + gap) / (px(210.0f) + gap)));
        const float cardW = (width - gap * (columns - 1)) / columns;
        for (int i = 0; i < std::min(columns, static_cast<int>(shelf.size())); ++i) {
            if (i > 0)
                ImGui::SameLine(0.0f, gap);
            const Game& g = *shelf[static_cast<size_t>(i)];
            const TileResult t = recentCard(ctx, g, cardW);
            if (t.doubleClicked && ctx.library.hasCore(g))
                ctx.play(g, {});
            else if (t.clicked)
                ctx.nav.openGame(g);
        }
    }
    space(14.0f);

    // Consoles qui ont au moins un jeu.
    if (sectionHeader("Par console", "Gérer les BIOS", width))
        ctx.nav.go(Screen::Bios);
    space(4.0f);
    std::vector<const System*> systems;
    for (const System& s : Library::systems())
        if (ctx.library.countFor(s) > 0)
            systems.push_back(&s);
    if (systems.empty())
        for (const System& s : Library::systems())
            systems.push_back(&s);
    const int columns = 6;
    const float tileGap = px(14.0f);
    const float sysW = (width - tileGap * (columns - 1)) / columns;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < std::min(columns, static_cast<int>(systems.size())); ++i) {
        if (i > 0)
            ImGui::SameLine(0.0f, tileGap);
        const System& s = *systems[static_cast<size_t>(i)];
        ImGui::PushID(s.id);
        if (ImGui::InvisibleButton("##system", ImVec2(sysW, px(88.0f)), ImGuiButtonFlags_EnableNav)) {
            ctx.nav.go(Screen::Library);
            ctx.nav.librarySystem = s.id;
        }
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        const ImVec2 min = ImGui::GetItemRectMin();
        draw::rect(dl, min, ImVec2(min.x + sysW, min.y + px(88.0f)), hovered ? theme::SurfaceAlt : theme::Surface,
                   px(16.0f), theme::Hairline);
        draw::rect(dl, ImVec2(min.x + px(16.0f), min.y + px(14.0f)), ImVec2(min.x + px(40.0f), min.y + px(38.0f)),
                   theme::rgb(s.color), px(8.0f));
        draw::textEllipsis(dl, ImVec2(min.x + px(16.0f), min.y + px(46.0f)), Weight::Bold, 14.0f, theme::Ink, s.name,
                           sysW - px(32.0f));
        const int n = ctx.library.countFor(s);
        draw::text(dl, ImVec2(min.x + px(16.0f), min.y + px(65.0f)), Weight::Medium, 12.0f, theme::Muted,
                   std::to_string(n) + (n > 1 ? " jeux" : " jeu"));
    }
    space(10.0f);
    ImGui::EndChild();
}

} // namespace ui
