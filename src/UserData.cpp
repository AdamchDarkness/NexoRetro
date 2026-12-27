#include "UserData.hpp"

#include "Library.hpp"
#include "PortablePath.hpp"
#include "Utf8.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

// Format du fichier (champs séparés par des tabulations) :
//   game    <chemin>  <dernière partie>  <secondes>  <favori 0/1>  <jaquette>  <nom choisi>
//   folder  <chemin>
//   file    <chemin>  <console>
//   hidden  <chemin>  (jeu retiré de la bibliothèque)
//   play    <chemin>  <début>  <secondes>   (une partie, pour les récapitulatifs)
//   smart   <nom>  <règles clé=valeur;...> (une collection intelligente)
// Après <nom choisi> et <manette>, une ligne "game" porte aussi mon suivi :
// <statut>  <note sur 5>  <mot pour moi>.
// Les chemins sont notés par rapport au dossier des données quand c'est
// possible (voir PortablePath.hpp) : la bibliothèque suit une clé USB.

const char* progressLabel(int status)
{
    switch (status) {
    case ProgressToPlay: return "À jouer";
    case ProgressPlaying: return "En cours";
    case ProgressFinished: return "Fini";
    case ProgressCompleted: return "Terminé à 100 %";
    case ProgressDropped: return "Abandonné";
    default: return "Pas de statut";
    }
}

namespace {

// Un texte libre sur une ligne : tabulations et retours à la ligne échappés.
std::string escapeField(const std::string& text)
{
    std::string out;
    for (char c : text) {
        if (c == '\\')
            out += "\\\\";
        else if (c == '\t')
            out += "\\t";
        else if (c == '\n')
            out += "\\n";
        else if (c != '\r')
            out += c;
    }
    return out;
}

std::string unescapeField(const std::string& text)
{
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 1 < text.size()) {
            const char n = text[++i];
            out += n == 't' ? '\t' : n == 'n' ? '\n' : n;
        } else {
            out += text[i];
        }
    }
    return out;
}

std::string collectionRules(const SmartCollection& c)
{
    std::ostringstream out;
    out << "system=" << c.system << ";genre=" << escapeField(c.genre) << ";status=" << c.status << ";rating=" << c.minRating
        << ";played=" << c.played << ";days=" << c.days << ";decade=" << c.decade << ";players=" << c.minPlayers
        << ";fav=" << (c.favorite ? 1 : 0) << ";hours=" << c.minHours;
    return out.str();
}

SmartCollection parseCollection(const std::string& name, const std::string& rules)
{
    SmartCollection c;
    c.name = unescapeField(name);
    std::istringstream in(rules);
    std::string part;
    while (std::getline(in, part, ';')) {
        const size_t eq = part.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string key = part.substr(0, eq);
        const std::string value = part.substr(eq + 1);
        const int n = std::atoi(value.c_str());
        if (key == "system") c.system = value;
        else if (key == "genre") c.genre = unescapeField(value);
        else if (key == "status") c.status = n;
        else if (key == "rating") c.minRating = n;
        else if (key == "played") c.played = n;
        else if (key == "days") c.days = n > 0 ? n : 30;
        else if (key == "decade") c.decade = n;
        else if (key == "players") c.minPlayers = n;
        else if (key == "fav") c.favorite = n != 0;
        else if (key == "hours") c.minHours = n;
    }
    return c;
}

// La ligne "game" d'un jeu (key : son chemin déjà noté pour le fichier).
void writeGame(std::ostream& out, const std::string& key, const GameRecord& r, const std::string& cover)
{
    out << "game\t" << key << '\t' << r.lastPlayed << '\t' << r.playSeconds << '\t' << (r.favorite ? 1 : 0) << '\t' << cover
        << '\t' << r.title << '\t' << r.controller << '\t' << r.status << '\t' << r.rating << '\t' << escapeField(r.note) << '\n';
}

} // namespace

UserData::UserData(fs::path file) : m_file(std::move(file)), m_base(portable::baseOf(m_file.parent_path())) {}

std::string UserData::keyOf(const fs::path& path)
{
    std::error_code ec;
    const fs::path absolute = fs::absolute(path, ec);
    return toUtf8((ec ? path : absolute).lexically_normal());
}

void UserData::load()
{
    std::ifstream in(m_file);
    std::string line;
    while (std::getline(in, line)) {
        std::vector<std::string> fields;
        std::istringstream stream(line);
        std::string field;
        while (std::getline(stream, field, '\t'))
            fields.push_back(field);
        if (fields.empty())
            continue;

        if (fields.size() >= 2)
            fields[1] = portable::load(fields[1], m_base);
        if (fields[0] == "game" && fields.size() >= 5) {
            GameRecord& r = m_games[fields[1]];
            r.lastPlayed = std::atoll(fields[2].c_str());
            r.playSeconds = std::atoll(fields[3].c_str());
            r.favorite = fields[4] == "1";
            if (fields.size() >= 6)
                r.cover = portable::load(fields[5], m_base);
            if (fields.size() >= 7)
                r.title = fields[6];
            if (fields.size() >= 8)
                r.controller = fields[7];
            // (Une note vide en fin de ligne : getline ne rend pas le dernier champ vide.)
            if (fields.size() >= 10) {
                r.status = std::clamp(std::atoi(fields[8].c_str()), 0, ProgressCount - 1);
                r.rating = std::clamp(std::atoi(fields[9].c_str()), 0, 5);
            }
            if (fields.size() >= 11)
                r.note = unescapeField(fields[10]);
        } else if (fields[0] == "folder" && fields.size() >= 2) {
            m_folders.push_back(fromUtf8(fields[1]));
        } else if (fields[0] == "file" && fields.size() >= 3) {
            m_manual[fields[1]] = fields[2];
        } else if (fields[0] == "hidden" && fields.size() >= 2) {
            m_hidden.insert(fields[1]);
        } else if (fields[0] == "play" && fields.size() >= 4) {
            m_sessions.push_back({fields[1], std::atoll(fields[2].c_str()), std::atoll(fields[3].c_str())});
        } else if (fields[0] == "smart" && fields.size() >= 3) {
            // (Pas un chemin : le nom a été passé par portable::load plus haut, sans effet sur un nom.)
            m_collections.push_back(parseCollection(fields[1], fields[2]));
        }
    }
}

void UserData::save() const
{
    std::ofstream out(m_file, std::ios::trunc);
    auto stored = [&](const std::string& path) { return portable::store(path, m_base); };
    for (const auto& [key, r] : m_games)
        writeGame(out, stored(key), r, stored(r.cover));
    for (const fs::path& folder : m_folders)
        out << "folder\t" << stored(toUtf8(folder)) << '\n';
    for (const auto& [key, system] : m_manual)
        out << "file\t" << stored(key) << '\t' << system << '\n';
    for (const std::string& key : m_hidden)
        out << "hidden\t" << stored(key) << '\n';
    for (const PlaySession& s : m_sessions)
        out << "play\t" << stored(s.game) << '\t' << s.start << '\t' << s.seconds << '\n';
    for (const SmartCollection& c : m_collections)
        out << "smart\t" << escapeField(c.name) << '\t' << collectionRules(c) << '\n';
}

void UserData::addSession(const fs::path& game, long long start, long long seconds)
{
    if (seconds < 60)
        return;
    m_sessions.push_back({keyOf(game), start, seconds});
}

GameRecord& UserData::record(const fs::path& game)
{
    return m_games[keyOf(game)];
}

const GameRecord* UserData::find(const fs::path& game) const
{
    const auto it = m_games.find(keyOf(game));
    return it == m_games.end() ? nullptr : &it->second;
}

void UserData::addWatchedFolder(const fs::path& folder)
{
    const std::string key = keyOf(folder);
    for (const fs::path& f : m_folders) {
        if (keyOf(f) == key)
            return;
    }
    m_folders.push_back(fromUtf8(key));
}

void UserData::removeWatchedFolder(const fs::path& folder)
{
    const std::string key = keyOf(folder);
    std::erase_if(m_folders, [&](const fs::path& f) { return keyOf(f) == key; });
}

void UserData::addManualGame(const fs::path& file, const std::string& systemId)
{
    m_manual[keyOf(file)] = systemId;
    m_hidden.erase(keyOf(file)); // ajouté à nouveau : il réapparaît
}

void UserData::hide(const fs::path& game)
{
    const std::string key = keyOf(game);
    // Un jeu ajouté à la main : il suffit de l'oublier.
    if (m_manual.erase(key) == 0)
        m_hidden.insert(key);
}

bool UserData::isHidden(const fs::path& game) const
{
    return m_hidden.count(keyOf(game)) > 0;
}

void UserData::forget(const fs::path& game)
{
    const std::string key = keyOf(game);
    m_games.erase(key);
    m_manual.erase(key);
    m_hidden.erase(key);
}

void UserData::exportTo(const fs::path& file, const std::map<std::string, std::string>& moved) const
{
    // Une clé se note par rapport au dossier d'où elle vient : un jeu de
    // notre roms/ devient ".\roms\...", relu sous le nouveau dossier ; un
    // jeu recopié, par rapport au nouveau dossier.
    const fs::path base = portable::baseOf(file.parent_path());
    auto stored = [&](const std::string& key) {
        const auto it = moved.find(key);
        return it != moved.end() ? portable::store(it->second, base) : portable::store(key, m_base);
    };
    std::ofstream out(file, std::ios::trunc);
    for (const auto& [key, r] : m_games)
        writeGame(out, stored(key), r, portable::store(r.cover, m_base));
    for (const fs::path& folder : m_folders)
        if (Library::isNetworkPath(folder))
            out << "folder\t" << toUtf8(folder) << '\n';
    for (const auto& [key, system] : m_manual)
        if (!moved.count(key))
            out << "file\t" << stored(key) << '\t' << system << '\n';
    for (const std::string& key : m_hidden)
        out << "hidden\t" << stored(key) << '\n';
    for (const PlaySession& s : m_sessions)
        out << "play\t" << stored(s.game) << '\t' << s.start << '\t' << s.seconds << '\n';
    for (const SmartCollection& c : m_collections)
        out << "smart\t" << escapeField(c.name) << '\t' << collectionRules(c) << '\n';
}
