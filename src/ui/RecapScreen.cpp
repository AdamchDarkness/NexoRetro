// Récap : le bilan d'un mois ou d'une année de jeu, d'après l'historique
// des parties (UserData::sessions) : temps joué, jeux les plus joués,
// consoles, jours de jeu... et un texte à copier pour le partager.

#include "Covers.hpp"
#include "Draw.hpp"
#include "Screens.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include "../Lang.hpp"
#include "../Utf8.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <ctime>
#include <map>
#include <set>
#include <string>
#include <vector>

using theme::px;
using theme::Weight;

namespace ui {

namespace {

const char* const kMonths[] = {"Janvier", "Février", "Mars",      "Avril",   "Mai",      "Juin",
                               "Juillet", "Août",    "Septembre", "Octobre", "Novembre", "Décembre"};
const char* const kShortMonths[] = {"Janv.", "Févr.", "Mars", "Avr.", "Mai", "Juin",
                                    "Juil.", "Août",  "Sept.", "Oct.", "Nov.", "Déc."};

std::tm localTime(long long t)
{
    const std::time_t tt = static_cast<std::time_t>(t);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif
    return tm;
}

long long makeTime(int year, int month, int day)
{
    std::tm tm{};
    tm.tm_year = year - 1900;
    tm.tm_mon = month;
    tm.tm_mday = day;
    tm.tm_isdst = -1;
    return static_cast<long long>(std::mktime(&tm));
}

int daysIn(int year, int month)
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return month == 1 && leap ? 29 : days[month];
}

// "12 h 05" ou "35 min" : plus précis que formatDuration pour un bilan.
std::string hoursMinutes(long long seconds)
{
    if (seconds < 3600)
        return std::to_string(std::max(1LL, seconds / 60)) + " min";
    char text[32];
    std::snprintf(text, sizeof(text), "%lld h %02lld", seconds / 3600, seconds / 60 % 60);
    return text;
}

// Une case de chiffre : petit titre en capitales, gros chiffre, détail.
void bigStat(ImDrawList* dl, ImVec2 min, ImVec2 max, const char* label, const std::string& value, const std::string& detail,
             ImU32 accent)
{
    draw::rect(dl, min, max, theme::Surface, px(20.0f));
    draw::text(dl, ImVec2(min.x + px(18.0f), min.y + px(16.0f)), Weight::Bold, 11.0f, theme::Muted, label);
    draw::textEllipsis(dl, ImVec2(min.x + px(18.0f), min.y + px(36.0f)), Weight::ExtraBold, 26.0f, accent, value,
                       max.x - min.x - px(36.0f));
    if (!detail.empty())
        draw::textEllipsis(dl, ImVec2(min.x + px(18.0f), min.y + px(74.0f)), Weight::Medium, 12.0f, theme::Muted, detail,
                           max.x - min.x - px(36.0f));
}

} // namespace

void RecapScreen::draw(UiContext& ctx)
{
    const long long now = static_cast<long long>(std::time(nullptr));
    if (m_year == 0) {
        const std::tm t = localTime(now);
        m_year = t.tm_year + 1900;
        m_month = t.tm_mon;
    }
    const float width = ImGui::GetContentRegionAvail().x;
    const bool yearly = m_mode == 1;

    // La période choisie : [from, to).
    const long long from = yearly ? makeTime(m_year, 0, 1) : makeTime(m_year, m_month, 1);
    const long long to = yearly ? makeTime(m_year + 1, 0, 1)
                                : (m_month == 11 ? makeTime(m_year + 1, 0, 1) : makeTime(m_year, m_month + 1, 1));
    const std::string periodName =
        yearly ? std::to_string(m_year) : std::string(lang::tr(kMonths[m_month])) + " " + std::to_string(m_year);

    // --- Les chiffres de la période ---------------------------------------
    const int buckets = yearly ? 12 : daysIn(m_year, m_month); // une barre par mois, ou par jour
    std::vector<long long> perBucket(static_cast<size_t>(buckets), 0);
    std::map<std::string, long long> perGame;
    std::map<std::string, long long> perSystem;
    std::set<int> playedDays; // jour de l'année (pour les séries)
    std::set<std::string> earlierGames;
    long long total = 0;
    int sessions = 0;
    const PlaySession* longest = nullptr;
    for (const PlaySession& s : ctx.userData.sessions()) {
        if (s.start < from) {
            earlierGames.insert(s.game);
            continue;
        }
        if (s.start >= to)
            continue;
        ++sessions;
        total += s.seconds;
        perGame[s.game] += s.seconds;
        const std::tm t = localTime(s.start);
        const int bucket = yearly ? t.tm_mon : t.tm_mday - 1;
        if (bucket >= 0 && bucket < buckets)
            perBucket[static_cast<size_t>(bucket)] += s.seconds;
        playedDays.insert(t.tm_yday + (t.tm_year + 1900) * 400);
        if (!longest || s.seconds > longest->seconds)
            longest = &s;
        if (const Game* g = ctx.library.find(fromUtf8(s.game)))
            perSystem[g->system->id] += s.seconds;
    }
    int newGames = 0;
    for (const auto& [game, seconds] : perGame)
        newGames += earlierGames.count(game) ? 0 : 1;
    // La plus longue série de jours de jeu d'affilée.
    int streak = 0, run = 0, previous = -10;
    for (int d : playedDays) {
        run = d == previous + 1 ? run + 1 : 1;
        streak = std::max(streak, run);
        previous = d;
    }
    std::vector<std::pair<std::string, long long>> topGames(perGame.begin(), perGame.end());
    std::sort(topGames.begin(), topGames.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    std::vector<std::pair<std::string, long long>> topSystems(perSystem.begin(), perSystem.end());
    std::sort(topSystems.begin(), topSystems.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    const int busiest = static_cast<int>(std::max_element(perBucket.begin(), perBucket.end()) - perBucket.begin());
    auto titleOf = [&](const std::string& key) {
        const Game* g = ctx.library.find(fromUtf8(key));
        if (!g)
            return toUtf8(fromUtf8(key).stem());
        const GameRecord* r = ctx.userData.find(g->path);
        return r && !r->title.empty() ? r->title : g->title;
    };

    // --- En-tête : titre, mois ou année, et la période ----------------------
    const ImVec2 headerPos = ImGui::GetCursorPos();
    pageTitle("Récap", total > 0 ? periodName + " · " + hoursMinutes(total) + " de jeu" : periodName);
    const ImVec2 afterTitle = ImGui::GetCursorPos();
    {
        static const char* const modes[] = {"Mois", "Année"};
        const float navW = px(40.0f + 8.0f + 170.0f + 8.0f + 40.0f);
        ImGui::SetCursorPos(ImVec2(headerPos.x + width - navW - px(190.0f), headerPos.y + px(16.0f)));
        segmented("##mode", modes, &m_mode);
        ImGui::SameLine(0.0f, px(16.0f));
        if (iconButton("##prev", draw::Icon::ChevronLeft, ButtonStyle::Outline, 40.0f, "Période précédente")) {
            if (yearly)
                --m_year;
            else if (--m_month < 0) {
                m_month = 11;
                --m_year;
            }
        }
        ImGui::SameLine(0.0f, px(8.0f));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const ImVec2 ts = draw::measure(Weight::ExtraBold, 15.0f, periodName);
        draw::text(ImGui::GetWindowDrawList(), ImVec2(p.x + (px(170.0f) - ts.x) / 2, p.y + (px(40.0f) - ts.y) / 2),
                   Weight::ExtraBold, 15.0f, theme::Ink, periodName);
        ImGui::Dummy(ImVec2(px(170.0f), px(40.0f)));
        ImGui::SameLine(0.0f, px(8.0f));
        const std::tm t = localTime(now);
        const bool atNow = yearly ? m_year >= t.tm_year + 1900 : (m_year > t.tm_year + 1900 || (m_year == t.tm_year + 1900 && m_month >= t.tm_mon));
        if (iconButton("##next", draw::Icon::ChevronRight, ButtonStyle::Outline, 40.0f, "Période suivante", atNow)) {
            if (yearly)
                ++m_year;
            else if (++m_month > 11) {
                m_month = 0;
                ++m_year;
            }
        }
    }
    ImGui::SetCursorPos(ImVec2(afterTitle.x, afterTitle.y + px(18.0f)));

    ImGui::BeginChild("##recap", ImVec2(width, ImGui::GetContentRegionAvail().y), ImGuiChildFlags_None);
    const float innerW = ImGui::GetContentRegionAvail().x - px(8.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    if (sessions == 0) {
        space(30.0f);
        text("Pas encore de partie enregistrée pour " + periodName + ".", 18.0f, Weight::ExtraBold);
        textWrapped("Le récap se remplit tout seul au fil de vos parties : chaque partie de plus d'une minute est comptée "
                    "(jeux des consoles, émulateurs externes et jeux PC).",
                    14.0f, Weight::Medium, theme::Muted, std::min(innerW, px(620.0f)));
        ImGui::EndChild();
        return;
    }

    // --- Quatre grands chiffres --------------------------------------------
    {
        const float gap = px(14.0f);
        const float w = (innerW - gap * 3) / 4;
        const float h = px(104.0f);
        const ImVec2 o = ImGui::GetCursorScreenPos();
        const long long average = playedDays.empty() ? 0 : total / static_cast<long long>(playedDays.size());
        bigStat(dl, o, ImVec2(o.x + w, o.y + h), "TEMPS DE JEU", hoursMinutes(total),
                std::to_string(playedDays.size()) + (playedDays.size() > 1 ? " jours de jeu" : " jour de jeu"), theme::Accent);
        bigStat(dl, ImVec2(o.x + (w + gap), o.y), ImVec2(o.x + w * 2 + gap, o.y + h), "PARTIES", std::to_string(sessions),
                "En moyenne " + hoursMinutes(average) + " par jour joué", theme::Ink);
        bigStat(dl, ImVec2(o.x + (w + gap) * 2, o.y), ImVec2(o.x + w * 3 + gap * 2, o.y + h), "JEUX JOUÉS",
                std::to_string(perGame.size()),
                newGames > 0 ? std::to_string(newGames) + (newGames > 1 ? " découverts" : " découvert") : std::string(), theme::Ink);
        bigStat(dl, ImVec2(o.x + (w + gap) * 3, o.y), ImVec2(o.x + innerW, o.y + h), "PLUS LONGUE SÉRIE",
                std::to_string(streak) + (streak > 1 ? " jours" : " jour"), "de jeu d'affilée", IM_COL32(0xF2, 0xB1, 0x2C, 255));
        ImGui::Dummy(ImVec2(innerW, h));
    }
    space(18.0f);

    // --- Le temps de jeu, jour par jour (ou mois par mois) ------------------
    {
        text(yearly ? "Mois par mois" : "Jour par jour", 18.0f, Weight::ExtraBold);
        space(4.0f);
        const float h = px(170.0f);
        const ImVec2 o = ImGui::GetCursorScreenPos();
        draw::rect(dl, o, ImVec2(o.x + innerW, o.y + h), theme::Surface, px(20.0f));
        const long long maxValue = std::max(1LL, *std::max_element(perBucket.begin(), perBucket.end()));
        const float left = o.x + px(18.0f), right = o.x + innerW - px(18.0f);
        const float top = o.y + px(18.0f), bottom = o.y + h - px(30.0f);
        const float slot = (right - left) / buckets;
        const float barW = std::max(px(3.0f), slot * 0.62f);
        for (int i = 0; i < buckets; ++i) {
            const float x = left + slot * i + (slot - barW) / 2;
            const float value = static_cast<float>(perBucket[static_cast<size_t>(i)]) / static_cast<float>(maxValue);
            draw::rect(dl, ImVec2(x, top), ImVec2(x + barW, bottom), theme::withAlpha(theme::Track, 90), barW / 2);
            if (value > 0)
                draw::rect(dl, ImVec2(x, bottom - std::max(barW, (bottom - top) * value)), ImVec2(x + barW, bottom),
                           i == busiest ? theme::Accent : theme::withAlpha(theme::Accent, 150), barW / 2);
            // Une étiquette sur deux (jours) ou toutes (mois).
            if (yearly || i % (buckets > 20 ? 5 : 2) == 0 || i == buckets - 1) {
                const std::string label = yearly ? std::string(lang::tr(kShortMonths[i])) : std::to_string(i + 1);
                const ImVec2 ls = draw::measure(Weight::SemiBold, 11.0f, label);
                draw::text(dl, ImVec2(left + slot * i + (slot - ls.x) / 2, bottom + px(8.0f)), Weight::SemiBold, 11.0f,
                           theme::Muted, label);
            }
            // Survol : la durée exacte.
            if (ImGui::IsMouseHoveringRect(ImVec2(left + slot * i, top), ImVec2(left + slot * (i + 1), bottom + px(24.0f))) &&
                perBucket[static_cast<size_t>(i)] > 0)
                ImGui::SetTooltip("%s", (hoursMinutes(perBucket[static_cast<size_t>(i)]) + " — " +
                                         (yearly ? std::string(lang::tr(kMonths[i]))
                                                 : std::to_string(i + 1) + " " + std::string(lang::tr(kMonths[m_month]))))
                                            .c_str());
        }
        ImGui::Dummy(ImVec2(innerW, h));
    }
    space(18.0f);

    // --- Les jeux les plus joués, et les consoles ---------------------------
    const float gap = px(18.0f);
    const float leftW = (innerW - gap) * 0.6f;
    const float rightW = innerW - gap - leftW;
    const ImVec2 columns = ImGui::GetCursorScreenPos();
    float leftH = 0.0f;
    {
        const size_t shown = std::min<size_t>(5, topGames.size());
        const float rowH = px(78.0f);
        leftH = px(56.0f) + rowH * shown + px(10.0f);
        draw::rect(dl, columns, ImVec2(columns.x + leftW, columns.y + leftH), theme::Surface, px(20.0f));
        draw::text(dl, ImVec2(columns.x + px(20.0f), columns.y + px(18.0f)), Weight::ExtraBold, 18.0f, theme::Ink,
                   "Vos jeux les plus joués");
        for (size_t i = 0; i < shown; ++i) {
            const auto& [key, seconds] = topGames[i];
            const float y = columns.y + px(56.0f) + rowH * i;
            const ImVec2 cMin(columns.x + px(20.0f), y + px(4.0f));
            const ImVec2 cMax(cMin.x + px(50.0f), cMin.y + px(66.0f));
            const Game* g = ctx.library.find(fromUtf8(key));
            if (g)
                ctx.covers.draw(dl, cMin, cMax, *g, ctx.userData, px(8.0f), 0.0f);
            else
                draw::rect(dl, cMin, cMax, theme::Placeholder, px(8.0f));
            const float tx = cMax.x + px(16.0f);
            const float tw = columns.x + leftW - px(20.0f) - tx;
            draw::text(dl, ImVec2(tx, y + px(8.0f)), Weight::ExtraBold, 13.0f, theme::Muted, std::to_string(i + 1) + ".");
            draw::textEllipsis(dl, ImVec2(tx + px(24.0f), y + px(6.0f)), Weight::ExtraBold, 15.0f, theme::Ink, titleOf(key),
                               tw - px(110.0f));
            const std::string time = hoursMinutes(seconds);
            const ImVec2 ts = draw::measure(Weight::Bold, 13.0f, time);
            draw::text(dl, ImVec2(tx + tw - ts.x, y + px(8.0f)), Weight::Bold, 13.0f, theme::Ink, time);
            if (g)
                draw::text(dl, ImVec2(tx + px(24.0f), y + px(28.0f)), Weight::Medium, 12.0f, theme::Muted, g->system->name);
            const float ratio = static_cast<float>(seconds) / static_cast<float>(std::max(1LL, topGames.front().second));
            draw::rect(dl, ImVec2(tx, y + px(52.0f)), ImVec2(tx + tw, y + px(58.0f)), theme::Track, px(3.0f));
            draw::rect(dl, ImVec2(tx, y + px(52.0f)), ImVec2(tx + tw * ratio, y + px(58.0f)),
                       g ? theme::rgb(g->system->color) : theme::Accent, px(3.0f));
            // Un clic ouvre la fiche du jeu.
            ImGui::SetCursorScreenPos(ImVec2(columns.x, y));
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::InvisibleButton("##topGame", ImVec2(leftW, rowH)) && g)
                ctx.nav.openGame(*g);
            ImGui::PopID();
        }
    }
    float rightH = 0.0f;
    {
        const ImVec2 o(columns.x + leftW + gap, columns.y);
        const size_t shown = std::min<size_t>(6, topSystems.size());
        const float rowH = px(42.0f);
        rightH = px(56.0f) + rowH * shown + px(100.0f);
        draw::rect(dl, o, ImVec2(o.x + rightW, o.y + rightH), theme::Surface, px(20.0f));
        draw::text(dl, ImVec2(o.x + px(20.0f), o.y + px(18.0f)), Weight::ExtraBold, 18.0f, theme::Ink, "Par console");
        for (size_t i = 0; i < shown; ++i) {
            const System* s = Library::systemById(topSystems[i].first);
            if (!s)
                continue;
            const float y = o.y + px(56.0f) + rowH * i;
            const float pct = static_cast<float>(topSystems[i].second) * 100.0f / static_cast<float>(std::max(1LL, total));
            dl->AddCircleFilled(ImVec2(o.x + px(26.0f), y + px(9.0f)), px(5.0f), theme::rgb(s->color));
            draw::textEllipsis(dl, ImVec2(o.x + px(40.0f), y), Weight::Bold, 13.0f, theme::Ink, s->name, rightW - px(120.0f));
            const std::string p = std::to_string(static_cast<int>(pct + 0.5f)) + " %";
            const ImVec2 ps = draw::measure(Weight::Bold, 13.0f, p);
            draw::text(dl, ImVec2(o.x + rightW - px(20.0f) - ps.x, y), Weight::Bold, 13.0f, theme::Muted, p);
            draw::rect(dl, ImVec2(o.x + px(40.0f), y + px(22.0f)), ImVec2(o.x + rightW - px(20.0f), y + px(26.0f)), theme::Track,
                       px(2.0f));
            draw::rect(dl, ImVec2(o.x + px(40.0f), y + px(22.0f)),
                       ImVec2(o.x + px(40.0f) + (rightW - px(60.0f)) * pct / 100.0f, y + px(26.0f)), theme::rgb(s->color), px(2.0f));
        }
        // En bas : la plus longue partie, et le meilleur jour.
        float y = o.y + px(56.0f) + rowH * shown + px(10.0f);
        if (longest) {
            draw::text(dl, ImVec2(o.x + px(20.0f), y), Weight::Bold, 11.0f, theme::Muted, "PLUS LONGUE PARTIE");
            draw::textEllipsis(dl, ImVec2(o.x + px(20.0f), y + px(16.0f)), Weight::Bold, 13.0f, theme::Ink,
                               hoursMinutes(longest->seconds) + " · " + titleOf(longest->game), rightW - px(40.0f));
            y += px(42.0f);
        }
        draw::text(dl, ImVec2(o.x + px(20.0f), y), Weight::Bold, 11.0f, theme::Muted, yearly ? "MOIS LE PLUS JOUÉ" : "JOUR LE PLUS JOUÉ");
        draw::text(dl, ImVec2(o.x + px(20.0f), y + px(16.0f)), Weight::Bold, 13.0f, theme::Ink,
                   (yearly ? std::string(lang::tr(kMonths[busiest]))
                           : std::to_string(busiest + 1) + " " + std::string(lang::tr(kMonths[m_month]))) +
                       " · " + hoursMinutes(perBucket[static_cast<size_t>(busiest)]));
    }
    ImGui::SetCursorScreenPos(ImVec2(columns.x, columns.y + std::max(leftH, rightH)));
    ImGui::Dummy(ImVec2(innerW, 1.0f));
    space(16.0f);

    // --- À partager -----------------------------------------------------------
    if (button("Copier le récap##copyRecap", {.style = ButtonStyle::Accent, .icon = draw::Icon::Copy, .height = 42.0f})) {
        std::string out = std::string(lang::tr("Mon récap Nexo Retro")) + " — " + periodName + "\n";
        out += "⏱ " + hoursMinutes(total) + " " + std::string(lang::tr("de jeu")) + ", " + std::to_string(sessions) + " " +
               std::string(lang::tr("parties")) + ", " + std::to_string(perGame.size()) + " " + std::string(lang::tr("jeux")) +
               "\n";
        for (size_t i = 0; i < std::min<size_t>(5, topGames.size()); ++i)
            out += std::to_string(i + 1) + ". " + titleOf(topGames[i].first) + " (" + hoursMinutes(topGames[i].second) + ")\n";
        if (streak > 1)
            out += "🔥 " + std::to_string(streak) + " " + std::string(lang::tr("jours de jeu d'affilée")) + "\n";
        SDL_SetClipboardText(out.c_str());
        ctx.notify("Récap copié : collez-le où vous voulez");
    }
    space(20.0f);
    ImGui::EndChild();
}

} // namespace ui
