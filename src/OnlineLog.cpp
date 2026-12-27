#include "OnlineLog.hpp"

#include "Utf8.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

constexpr size_t kMaxGames = 200;  // l'historique garde les 200 dernières parties
constexpr size_t kMaxRecent = 8;   // et les 8 derniers salons rejoints

// Un texte libre sur une ligne : ni tabulation ni retour à la ligne.
std::string clean(std::string text)
{
    for (char& c : text)
        if (c == '\t' || c == '\n' || c == '\r')
            c = ' ';
    return text;
}

std::vector<std::string> split(const std::string& line, char separator)
{
    std::vector<std::string> fields;
    std::string field;
    std::istringstream in(line);
    while (std::getline(in, field, separator))
        fields.push_back(field);
    if (!line.empty() && line.back() == separator)
        fields.emplace_back();
    return fields;
}

long long toNumber(const std::string& text)
{
    return std::strtoll(text.c_str(), nullptr, 10);
}

// Lit les lignes d'un fichier (sans les retours chariot de Windows).
std::vector<std::vector<std::string>> readLines(const fs::path& file)
{
    std::vector<std::vector<std::string>> lines;
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty())
            lines.push_back(split(line, '\t'));
    }
    return lines;
}

} // namespace

void OnlineLog::load(const fs::path& dataDir)
{
    m_dir = dataDir;
    m_games.clear();
    m_recent.clear();
    m_bans.clear();

    // online-history.txt : début, durée, rôle, jeu, console, fichier, salon,
    // code, permanent, joueurs (séparés par des ;), ping moyen, pire ping,
    // désynchronisations, tour de rôle.
    for (const auto& f : readLines(m_dir / "online-history.txt")) {
        if (f.size() < 14)
            continue;
        OnlineGame g;
        g.start = toNumber(f[0]);
        g.seconds = static_cast<int>(toNumber(f[1]));
        g.role = std::clamp(static_cast<int>(toNumber(f[2])), 0, 2);
        g.title = f[3];
        g.systemId = f[4];
        g.gamePath = f[5];
        g.salonName = f[6];
        g.salonCode = f[7];
        g.permanent = f[8] == "1";
        for (const std::string& name : split(f[9], ';'))
            if (!name.empty())
                g.players.push_back(name);
        g.pingAverage = static_cast<int>(toNumber(f[10]));
        g.pingWorst = static_cast<int>(toNumber(f[11]));
        g.desyncs = static_cast<int>(toNumber(f[12]));
        g.turns = f[13] == "1";
        m_games.push_back(std::move(g));
    }
    // online-salons.txt : code, nom, hôte, dernière fois.
    for (const auto& f : readLines(m_dir / "online-salons.txt")) {
        if (f.size() < 4 || f[0].empty())
            continue;
        // (Le fichier est du plus récent au plus ancien : on garde la première
        // fois qu'on voit un salon.)
        const bool seen = std::any_of(m_recent.begin(), m_recent.end(), [&](const RecentSalon& r) {
            return r.code == f[0] || (!f[2].empty() && r.host == f[2] && r.name == f[1]);
        });
        if (!seen)
            m_recent.push_back({f[0], f[1], f[2], toNumber(f[3])});
    }
    // salon-bans.txt : identifiant (hexadécimal), pseudo.
    for (const auto& f : readLines(m_dir / "salon-bans.txt")) {
        if (f.size() < 2)
            continue;
        m_bans.push_back({std::strtoull(f[0].c_str(), nullptr, 16), f[1]});
    }
}

void OnlineLog::addGame(const OnlineGame& game)
{
    m_games.insert(m_games.begin(), game);
    if (m_games.size() > kMaxGames)
        m_games.resize(kMaxGames);
    saveGames();
}

void OnlineLog::removeGame(size_t index)
{
    if (index >= m_games.size())
        return;
    m_games.erase(m_games.begin() + static_cast<std::ptrdiff_t>(index));
    saveGames();
}

void OnlineLog::rememberSalon(const RecentSalon& salon)
{
    // Le même salon remonte en tête de liste : même code, ou même hôte et
    // même nom (un salon non permanent change de code à chaque fois : on
    // garde le dernier).
    std::erase_if(m_recent, [&](const RecentSalon& r) {
        return r.code == salon.code || (!salon.host.empty() && r.host == salon.host && r.name == salon.name);
    });
    m_recent.insert(m_recent.begin(), salon);
    if (m_recent.size() > kMaxRecent)
        m_recent.resize(kMaxRecent);
    saveRecent();
}

void OnlineLog::forgetSalon(size_t index)
{
    if (index >= m_recent.size())
        return;
    m_recent.erase(m_recent.begin() + static_cast<std::ptrdiff_t>(index));
    saveRecent();
}

void OnlineLog::setBans(const std::vector<BannedPlayer>& bans)
{
    m_bans = bans;
    saveBans();
}

void OnlineLog::saveGames() const
{
    if (m_dir.empty())
        return;
    std::ofstream out(m_dir / "online-history.txt", std::ios::trunc);
    for (const OnlineGame& g : m_games) {
        std::string players;
        for (const std::string& name : g.players)
            players += (players.empty() ? "" : ";") + clean(name);
        out << g.start << '\t' << g.seconds << '\t' << g.role << '\t' << clean(g.title) << '\t' << clean(g.systemId) << '\t'
            << clean(g.gamePath) << '\t' << clean(g.salonName) << '\t' << clean(g.salonCode) << '\t' << (g.permanent ? 1 : 0)
            << '\t' << players << '\t' << g.pingAverage << '\t' << g.pingWorst << '\t' << g.desyncs << '\t'
            << (g.turns ? 1 : 0) << '\n';
    }
}

void OnlineLog::saveRecent() const
{
    if (m_dir.empty())
        return;
    std::ofstream out(m_dir / "online-salons.txt", std::ios::trunc);
    for (const RecentSalon& r : m_recent)
        out << clean(r.code) << '\t' << clean(r.name) << '\t' << clean(r.host) << '\t' << r.lastJoined << '\n';
}

void OnlineLog::saveBans() const
{
    if (m_dir.empty())
        return;
    std::ofstream out(m_dir / "salon-bans.txt", std::ios::trunc);
    for (const BannedPlayer& b : m_bans) {
        char id[17];
        std::snprintf(id, sizeof(id), "%016llx", static_cast<unsigned long long>(b.playerId));
        out << id << '\t' << clean(b.name) << '\n';
    }
}
