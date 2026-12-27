// Amis : le salon privé (créer, rejoindre, membres, jeu, discussion).
//
// Pas de serveur : l'émulateur de l'hôte EST le salon. Un code d'invitation
// permet aux amis de le joindre (voir src/net/Session.hpp).

#include "../Lang.hpp"
#include "../Utf8.hpp"
#include "../net/LinkPlay.hpp"
#include "Screens.hpp"
#include "Widgets.hpp"

#include <SDL3/SDL.h>
#include <qrcodegen.hpp>

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>

using theme::px;
using theme::Weight;
using State = net::Session::State;
using net::GameStatus;

namespace ui {

namespace {

// Le code d'invitation, en gros, avec un bouton "Copier".
void codeBox(const char* id, const std::string& code, float width)
{
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = px(64.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    draw::rect(dl, p, ImVec2(p.x + width, p.y + h), theme::AccentSoft, px(16.0f));
    const float copyW = px(110.0f);
    draw::textEllipsis(dl, ImVec2(p.x + px(18.0f), p.y + px(21.0f)), Weight::ExtraBold, 15.0f, theme::AccentInk, code,
                       width - copyW - px(36.0f));
    ImGui::SetCursorScreenPos(ImVec2(p.x + width - copyW - px(12.0f), p.y + px(12.0f)));
    if (button("Copier", {.style = ButtonStyle::Primary, .icon = draw::Icon::Copy, .height = 40.0f, .width = 110.0f}))
        SDL_SetClipboardText(code.c_str());
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(width, h));
    ImGui::PopID();
}

// Le code d'invitation en QR code : "nexoretro://join?code=EMU-...". Un
// téléphone Android avec Nexo Retro le scanne et rejoint le salon tout seul.
void qrBox(const std::string& code, float size)
{
    // (Calculé une fois par code, pas à chaque image.)
    static std::string cachedFor;
    static std::vector<bool> modules;
    static int count = 0;
    if (cachedFor != code) {
        cachedFor = code;
        const qrcodegen::QrCode qr =
            qrcodegen::QrCode::encodeText(("nexoretro://join?code=" + code).c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
        count = qr.getSize();
        modules.assign(static_cast<size_t>(count * count), false);
        for (int y = 0; y < count; ++y)
            for (int x = 0; x < count; ++x)
                modules[static_cast<size_t>(y * count + x)] = qr.getModule(x, y);
    }
    if (count == 0)
        return;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Fond blanc (même en thème sombre : les lecteurs veulent du noir sur blanc),
    // avec la "marge de silence" de 4 modules que demande la norme.
    draw::rect(dl, p, ImVec2(p.x + size, p.y + size), IM_COL32_WHITE, px(14.0f), theme::Hairline);
    const float cell = size / static_cast<float>(count + 8);
    for (int y = 0; y < count; ++y)
        for (int x = 0; x < count; ++x)
            if (modules[static_cast<size_t>(y * count + x)]) {
                const float x0 = std::floor(p.x + (x + 4) * cell);
                const float y0 = std::floor(p.y + (y + 4) * cell);
                dl->AddRectFilled(ImVec2(x0, y0), ImVec2(std::floor(p.x + (x + 5) * cell), std::floor(p.y + (y + 5) * cell)),
                                  IM_COL32(0x11, 0x11, 0x14, 255));
            }
    ImGui::Dummy(ImVec2(size, size));
}

// Les lignes techniques ("Adresse publique : ...") en petit et en gris.
void details(const net::Session& session, float width)
{
    for (const std::string& line : session.details())
        textWrapped(line, 12.0f, Weight::Medium, theme::Muted, width);
}

Tone toneOf(GameStatus s)
{
    switch (s) {
    case GameStatus::Ready: return Tone::Success;
    case GameStatus::Missing: return Tone::Danger;
    case GameStatus::Different: return Tone::Warning;
    case GameStatus::CoreMissing: return Tone::Danger;
    case GameStatus::CoreDiffers: return Tone::Warning;
    case GameStatus::Checking: return Tone::Accent;
    case GameStatus::Unknown: return Tone::Neutral;
    }
    return Tone::Neutral;
}

// Une couleur d'avatar par membre, toujours la même pour un numéro donné.
void avatarColors(uint8_t id, ImU32& bg, ImU32& fg)
{
    static const unsigned bgs[] = {0xE8E4FF, 0xDCF5E6, 0xFFE6D5, 0xE0ECFF, 0xFFE4EC, 0xFEF3C7, 0xE0F2F1, 0xEDE9FE};
    static const unsigned fgs[] = {0x3B2DB8, 0x14532D, 0x9A3412, 0x1E3A8A, 0x9D174D, 0x854D0E, 0x115E59, 0x5B21B6};
    bg = theme::rgb(bgs[id % 8]);
    fg = theme::rgb(fgs[id % 8]);
}

Tone toneOf(net::LinkQuality q)
{
    switch (q) {
    case net::LinkQuality::Excellent:
    case net::LinkQuality::Good: return Tone::Success;
    case net::LinkQuality::Fair: return Tone::Warning;
    case net::LinkQuality::Poor: return Tone::Danger;
    case net::LinkQuality::Unknown: break;
    }
    return Tone::Neutral;
}

ImU32 dotColor(net::LinkQuality q)
{
    switch (q) {
    case net::LinkQuality::Excellent:
    case net::LinkQuality::Good: return theme::rgb(0x22C55E);
    case net::LinkQuality::Fair: return theme::rgb(0xF59E0B);
    case net::LinkQuality::Poor: return theme::rgb(0xEF4444);
    case net::LinkQuality::Unknown: break;
    }
    return theme::Track;
}

// "42 ms · 0 % de pertes"
std::string linkText(const net::Member& m)
{
    if (m.pingMs < 0)
        return "Mesure…";
    std::string t = std::to_string(m.pingMs) + " ms";
    if (m.lossPct >= 0)
        t += " · " + std::to_string(m.lossPct) + " % de pertes";
    return t;
}

// Les fenêtres de l'écran : centrées, coins arrondis (comme celles de la fiche).
bool beginModal(const char* id, float width)
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(px(width), 0.0f));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, theme::Surface);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, px(28.0f, 28.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(28.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
    if (ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize))
        return true;
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
    return false;
}

void endModal()
{
    ImGui::EndPopup();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
}

// Le numéro de salon d'un code (pour reconnaître un salon récent rouvert).
uint32_t sessionOf(const std::string& code)
{
    const std::optional<net::Invite> invite = net::decodeInvite(code);
    return invite ? invite->session : 0;
}

// Les bannis du salon, enregistrés dans le dossier des données.
void saveBans(UiContext& ctx)
{
    std::vector<BannedPlayer> bans;
    for (const net::Ban& b : ctx.session.bans())
        bans.push_back({b.playerId, b.name});
    ctx.online.log.setBans(bans);
}

// "Lou, Max et 2 autres"
std::string playersText(const std::vector<std::string>& players)
{
    std::string text;
    const size_t shown = std::min<size_t>(players.size(), 3);
    for (size_t i = 0; i < shown; ++i)
        text += (i ? ", " : "") + players[i];
    if (players.size() > shown)
        text += " +" + std::to_string(players.size() - shown);
    return text;
}

std::string lower(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

// Le pare-feu de Windows bloque les parties si sa question a été refusée au
// premier lancement (ou acceptée pour les seuls réseaux privés).
constexpr const char* kFirewallHint =
    "Toujours rien ? Sur les deux PC, le pare-feu de Windows doit autoriser Nexo Retro, réseaux publics compris "
    "(Sécurité Windows > Pare-feu > Autoriser une application).";

// --- Créer ou rejoindre -------------------------------------------------------------

void FriendsScreen::drawStart(UiContext& ctx, float inner)
{
    net::Session& session = ctx.session;
    textWrapped("Votre émulateur devient le salon : vos amis le rejoignent avec un code, sans compte ni serveur.", 14.0f,
                Weight::Medium, theme::Muted, inner);
    space(6.0f);
    overline("CRÉER UN SALON");
    textField("##salonName", m_salonName, sizeof(m_salonName), ("Salon de " + ctx.settings.nickname).c_str(), 0.0f);
    textField("##hostPassword", m_hostPassword, sizeof(m_hostPassword), "Mot de passe (facultatif)", 0.0f);
    // Cacher son adresse IP : tout passe par le relais d'un ami (chiffré).
    {
        const ImVec2 r = ImGui::GetCursorPos();
        text("Cacher mon adresse IP", 13.0f, Weight::Bold);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(6.0f));
        text("Par le relais d'un ami, chiffré", 12.0f, Weight::Medium, theme::Muted);
        const ImVec2 after = ImGui::GetCursorPos();
        ImGui::SetCursorPos(ImVec2(r.x + inner - px(46.0f), r.y + px(4.0f)));
        toggle("##useRelay", &m_useRelay);
        ImGui::SetCursorPos(after);
        if (m_useRelay)
            textField("##relayCode", m_relayCode, sizeof(m_relayCode), "Code du relais de votre ami (RLY-...)", 0.0f);
    }
    // Salon permanent : le même code à chaque fois (pas par un relais, dont
    // l'adresse est celle de l'ami qui le fait tourner).
    if (!m_useRelay) {
        const ImVec2 r = ImGui::GetCursorPos();
        text("Salon permanent", 13.0f, Weight::Bold);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(6.0f));
        text("Le même code à chaque fois : vos amis le gardent", 12.0f, Weight::Medium, theme::Muted);
        const ImVec2 after = ImGui::GetCursorPos();
        ImGui::SetCursorPos(ImVec2(r.x + inner - px(46.0f), r.y + px(4.0f)));
        if (toggle("##permanent", &ctx.settings.salonPermanent)) {
            if (ctx.settings.salonPermanent && ctx.settings.salonSession == 0)
                ctx.settings.salonSession = (SDL_rand_bits() & 0xFFFFFF) | 1; // tiré une fois pour toutes
            ctx.settingsChanged();
        }
        ImGui::SetCursorPos(after);
    }
    if (button("Créer le salon", {.style = ButtonStyle::Primary, .icon = draw::Icon::Plus, .height = 46.0f, .width = -1.0f,
                                  .disabled = m_useRelay && m_relayCode[0] == '\0'}))
        hostSalon(ctx);
    drawRecent(ctx, inner);
    for (const net::LanSalon& salon : ctx.online.openSalons) {
        if (!salon.local)
            continue;
        ImGui::PushID(salon.code.c_str());
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float h = px(58.0f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        draw::rect(dl, p, ImVec2(p.x + inner, p.y + h), theme::SurfaceAlt, px(14.0f), theme::Hairline);
        const float bw = px(110.0f);
        draw::textEllipsis(dl, ImVec2(p.x + px(14.0f), p.y + px(10.0f)), Weight::Bold, 14.0f, theme::Ink, salon.name,
                           inner - bw - px(30.0f));
        std::string info = salon.host + " · " + std::to_string(salon.players) + " " +
                           std::string(lang::tr(salon.players > 1 ? "joueurs" : "joueur"));
        if (!salon.game.empty())
            info += " · " + salon.game;
        if (salon.password)
            info += " · " + std::string(lang::tr("mot de passe"));
        draw::textEllipsis(dl, ImVec2(p.x + px(14.0f), p.y + px(31.0f)), Weight::Medium, 12.0f, theme::Muted, info,
                           inner - bw - px(30.0f));
        ImGui::SetCursorScreenPos(ImVec2(p.x + inner - bw - px(10.0f), p.y + px(11.0f)));
        if (button("Rejoindre", {.style = ButtonStyle::Primary, .height = 36.0f, .width = 110.0f, .fontSize = 13.0f})) {
            std::snprintf(m_code, sizeof(m_code), "%s", salon.code.c_str());
            if (!salon.password || m_joinPassword[0] != '\0') {
                joinSalon(ctx, salon.code);
            } else {
                ctx.notify("Ce salon a un mot de passe : tapez-le ci-dessous, puis Rejoindre");
            }
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + px(8.0f)));
        ImGui::Dummy(ImVec2(inner, 0.0f));
        ImGui::PopID();
    }
    space(16.0f);
    overline("REJOINDRE UN AMI");
    textField("##code", m_code, sizeof(m_code), "Code du salon (EMU-...)", 0.0f);
    textField("##joinPassword", m_joinPassword, sizeof(m_joinPassword), "Mot de passe (si le salon en a un)", 0.0f);
    if (button("Rejoindre", {.style = ButtonStyle::Outline, .icon = draw::Icon::Users, .height = 46.0f, .width = -1.0f,
                             .disabled = m_code[0] == '\0'})) {
        session.setNickname(ctx.settings.nickname);
        ctx.online.chat.clear();
        session.join(m_code, m_joinPassword);
    }
    // Servir de relais : ce PC fait passer les parties d'amis qui veulent
    // cacher leur adresse (il ne peut pas lire leurs paquets, chiffrés).
    space(16.0f);
    overline("SERVIR DE RELAIS");
    net::RelayServer& relayServer = ctx.relayServer;
    if (!relayServer.running()) {
        textWrapped("Votre PC transmet les parties d'un ami sans pouvoir les lire : ses joueurs ne voient pas son adresse IP.",
                    12.0f, Weight::Medium, theme::Muted, inner);
        space(2.0f);
        if (button("Ouvrir un relais", {.style = ButtonStyle::Outline, .icon = draw::Icon::Refresh, .height = 42.0f, .width = -1.0f}))
            relayServer.start();
    } else {
        text(relayServer.status(), 13.0f, Weight::SemiBold, relayServer.ready() ? theme::Success : theme::Warning);
        if (relayServer.ready()) {
            text("Donnez ce code à l'hôte :", 12.0f, Weight::Medium, theme::Muted);
            codeBox("relay", relayServer.code(), inner);
            const std::string stats = std::to_string(relayServer.rooms()) + " salon(s) · " + std::to_string(relayServer.players()) +
                                      " joueur(s) · " + formatSize(relayServer.bytesRelayed()) + " transmis";
            text(stats, 12.0f, Weight::Medium, theme::Muted);
        }
        if (button("Fermer le relais", {.style = ButtonStyle::Ghost, .icon = draw::Icon::Close, .height = 40.0f}))
            relayServer.stop();
    }
}

void FriendsScreen::joinSalon(UiContext& ctx, const std::string& code)
{
    std::snprintf(m_code, sizeof(m_code), "%s", code.c_str());
    ctx.session.setNickname(ctx.settings.nickname);
    ctx.online.chat.clear();
    ctx.session.join(m_code, m_joinPassword);
}

void FriendsScreen::hostSalon(UiContext& ctx)
{
    net::Session& session = ctx.session;
    session.setNickname(ctx.settings.nickname);
    ctx.online.chat.clear();
    if (m_useRelay) {
        session.hostViaRelay(m_salonName, m_hostPassword, m_relayCode);
        return;
    }
    if (ctx.settings.salonPermanent) {
        // Le salon permanent garde son nom d'une fois sur l'autre.
        if (m_salonName[0] != '\0' && ctx.settings.salonName != m_salonName) {
            ctx.settings.salonName = m_salonName;
            ctx.settingsChanged();
        }
        if (ctx.settings.salonSession == 0) {
            ctx.settings.salonSession = (SDL_rand_bits() & 0xFFFFFF) | 1;
            ctx.settingsChanged();
        }
        session.host(m_salonName, m_hostPassword, ctx.settings.salonSession);
    } else {
        session.host(m_salonName, m_hostPassword);
    }
}

// Les salons déjà rejoints : un clic pour y revenir, et un point vert quand
// leur hôte les a rouverts (salon permanent). Puis ceux du réseau local.
void FriendsScreen::drawRecent(UiContext& ctx, float inner)
{
    const auto& recent = ctx.online.log.recent();
    if (!recent.empty()) {
        space(16.0f);
        overline("SALONS RÉCENTS");
        for (size_t i = 0; i < recent.size(); ++i) {
            const RecentSalon& salon = recent[i];
            const uint32_t id = sessionOf(salon.code);
            const bool open = id != 0 && std::any_of(ctx.online.openSalons.begin(), ctx.online.openSalons.end(),
                                                     [&](const net::LanSalon& s) { return sessionOf(s.code) == id; });
            ImGui::PushID(static_cast<int>(i));
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float h = px(58.0f);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            draw::rect(dl, p, ImVec2(p.x + inner, p.y + h), theme::SurfaceAlt, px(14.0f), theme::Hairline);
            const float bw = px(110.0f), closeW = px(36.0f);
            const float textW = inner - bw - closeW - px(34.0f);
            float x = p.x + px(14.0f);
            if (open) {
                dl->AddCircleFilled(ImVec2(x + px(4.0f), p.y + px(19.0f)), px(4.0f), theme::rgb(0x22C55E));
                x += px(14.0f);
            }
            draw::textEllipsis(dl, ImVec2(x, p.y + px(10.0f)), Weight::Bold, 14.0f, theme::Ink,
                               salon.name.empty() ? salon.code : salon.name, textW - (x - p.x - px(14.0f)));
            std::string info = (salon.host.empty() ? std::string() : salon.host + " · ") +
                               (open ? std::string(lang::tr("Ouvert maintenant")) : formatAgo(salon.lastJoined));
            draw::textEllipsis(dl, ImVec2(p.x + px(14.0f), p.y + px(31.0f)), Weight::Medium, 12.0f,
                               open ? theme::Success : theme::Muted, info, textW);
            ImGui::SetCursorScreenPos(ImVec2(p.x + inner - bw - closeW - px(14.0f), p.y + px(11.0f)));
            if (button("Rejoindre", {.style = open ? ButtonStyle::Primary : ButtonStyle::Outline, .height = 36.0f,
                                     .width = 110.0f, .fontSize = 13.0f,
                                     .tooltip = open ? nullptr : "Pas de réponse pour l'instant : l'hôte n'a peut-être pas "
                                                                 "rouvert son salon"}))
                joinSalon(ctx, salon.code);
            ImGui::SetCursorScreenPos(ImVec2(p.x + inner - closeW - px(8.0f), p.y + px(13.0f)));
            bool forget = iconButton("##forget", draw::Icon::Close, ButtonStyle::Ghost, 32.0f, "Retirer de la liste");
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + px(8.0f)));
            ImGui::Dummy(ImVec2(inner, 0.0f));
            ImGui::PopID();
            if (forget) {
                ctx.online.log.forgetSalon(i);
                break;
            }
        }
    }
    // Les salons ouverts sur le même réseau (même box, ce PC) : un clic suffit.
    space(16.0f);
    overline("SUR VOTRE RÉSEAU");
    const bool anyLocal = std::any_of(ctx.online.openSalons.begin(), ctx.online.openSalons.end(),
                                      [](const net::LanSalon& s) { return s.local; });
    if (!anyLocal)
        textWrapped("Aucun salon ouvert sur votre réseau pour l'instant. Ceux de la même box apparaissent ici tout seuls.",
                    12.0f, Weight::Medium, theme::Muted, inner);
}

// --- Membres ------------------------------------------------------------------------

void FriendsScreen::drawMembers(UiContext& ctx, float width)
{
    net::Session& session = ctx.session;
    const auto& members = session.members();
    VoiceChat& voice = ctx.voice;
    const bool voiceOn = ctx.settings.voiceMode != 0;
    {
        // Titre de la liste, et à droite : son micro.
        const ImVec2 top = ImGui::GetCursorPos();
        overline(("MEMBRES · " + std::to_string(members.size()) + " / " + std::to_string(net::Session::kMaxMembers)).c_str());
        const ImVec2 after = ImGui::GetCursorPos();
        if (voiceOn) {
            const bool muted = voice.selfMuted();
            const char* label = muted ? "Micro coupé" : "Micro actif";
            const float bw = draw::measure(Weight::Bold, 12.0f, label).x + px(52.0f);
            ImGui::SetCursorPos(ImVec2(top.x + width - bw, top.y - px(6.0f)));
            if (button(label, {.style = muted ? ButtonStyle::Outline : ButtonStyle::Soft,
                               .icon = muted ? draw::Icon::MicOff : draw::Icon::Mic, .height = 30.0f, .fontSize = 12.0f,
                               .tooltip = muted ? "Vos amis ne vous entendent plus" : "Couper mon micro"}))
                voice.setSelfMuted(!muted);
            ImGui::SetCursorPos(after);
        }
    }
    for (const net::Member& m : members) {
        ImGui::PushID(m.id);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float h = px(58.0f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        draw::rect(dl, p, ImVec2(p.x + width, p.y + h), m.self ? theme::SurfaceAlt : theme::Surface, px(14.0f));
        ImU32 bg, fg;
        avatarColors(m.id, bg, fg);
        const std::string initial = m.name.substr(0, 1);
        // Un anneau vert autour de celui qui parle.
        if (voiceOn && voice.talking(m.id))
            dl->AddCircle(ImVec2(p.x + px(28.0f), p.y + h / 2), px(23.0f), theme::rgb(0x22C55E), 32, px(2.5f));
        avatar(dl, ImVec2(p.x + px(28.0f), p.y + h / 2), px(20.0f), initial.c_str(), bg, fg);

        // Nom (+ "vous" / "hôte") et ping.
        std::string name = m.name + (m.self ? " (vous)" : "");
        const ImVec2 status = pillSize(statusLabel(m.status));
        const bool canKick = session.isHost() && !m.self;
        const bool canMute = voiceOn && !m.self;
        const float buttons = (canKick ? px(40.0f) : 0.0f) + (canMute ? px(40.0f) : 0.0f);
        const float rightW = (session.game() ? status.x : 0.0f) + buttons + px(16.0f);
        draw::textEllipsis(dl, ImVec2(p.x + px(58.0f), p.y + px(10.0f)), Weight::Bold, 14.0f, theme::Ink, name,
                           width - px(70.0f) - rightW);
        // Hôte ou membre ; et la qualité de la liaison (un point de couleur,
        // le ping et les pertes). Pour un membre, celle des autres est
        // mesurée par l'hôte.
        const std::string role = m.host ? "Hôte" : "Membre";
        const ImVec2 subPos(p.x + px(58.0f), p.y + px(31.0f));
        draw::text(dl, subPos, Weight::Medium, 12.0f, theme::Muted, role);
        if (!m.self) {
            const float roleW = draw::measure(Weight::Medium, 12.0f, role).x;
            const net::LinkQuality q = net::qualityOf(m.pingMs, m.lossPct);
            dl->AddCircleFilled(ImVec2(subPos.x + roleW + px(10.0f), subPos.y + px(8.0f)), px(3.5f), dotColor(q));
            draw::textEllipsis(dl, ImVec2(subPos.x + roleW + px(18.0f), subPos.y), Weight::Medium, 12.0f, theme::Muted,
                               linkText(m), width - px(76.0f) - roleW - rightW);
        }

        // État du jeu, puis les boutons : ne plus l'entendre, retirer (hôte).
        float x = p.x + width - px(12.0f) - buttons - status.x;
        if (session.game())
            pillAt(dl, ImVec2(x, p.y + (h - status.y) / 2), statusLabel(m.status), toneOf(m.status));
        if (canMute) {
            const bool muted = voice.memberMuted(m.id);
            ImGui::SetCursorScreenPos(ImVec2(p.x + width - px(44.0f) - (canKick ? px(40.0f) : 0.0f), p.y + (h - px(32.0f)) / 2));
            if (iconButton("##mute", muted ? draw::Icon::SpeakerOff : draw::Icon::Speaker, ButtonStyle::Ghost, 32.0f,
                           muted ? "L'entendre à nouveau" : "Ne plus l'entendre"))
                voice.setMemberMuted(m.id, !muted);
        }
        if (canKick) {
            // Retirer (il peut revenir) ou bannir (il ne peut plus revenir).
            ImGui::SetCursorScreenPos(ImVec2(p.x + width - px(44.0f), p.y + (h - px(32.0f)) / 2));
            if (iconButton("##kick", draw::Icon::Close, ButtonStyle::Ghost, 32.0f, "Retirer ou bannir"))
                ImGui::OpenPopup("##memberMenu");
            ImGui::PushStyleColor(ImGuiCol_PopupBg, theme::Surface);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, px(10.0f, 10.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, px(16.0f));
            if (ImGui::BeginPopup("##memberMenu")) {
                text(m.name, 13.0f, Weight::ExtraBold);
                if (button("Retirer du salon", {.style = ButtonStyle::Ghost, .icon = draw::Icon::Close, .height = 38.0f,
                                                .width = 240.0f, .tooltip = "Il pourra revenir avec le code"})) {
                    session.kick(m.id);
                    ImGui::CloseCurrentPopup();
                }
                if (button("Bannir", {.style = ButtonStyle::Danger, .icon = draw::Icon::Trash, .height = 38.0f, .width = 240.0f,
                                      .tooltip = "Il ne pourra plus entrer dans vos salons, même avec le code"})) {
                    session.ban(m.id);
                    saveBans(ctx);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor();
        }
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(width, h - px(4.0f)));
        ImGui::PopID();
    }
    // Hôte : les personnes bannies (pour en débannir une).
    if (session.isHost() && !session.bans().empty()) {
        const std::string label = std::string(lang::tr("Personnes bannies")) + " (" + std::to_string(session.bans().size()) + ")";
        if (link(label.c_str(), 12.0f))
            m_openBans = true;
    }
}

// --- Carte de gauche : le salon -------------------------------------------------------

void FriendsScreen::drawSalon(UiContext& ctx, float width, float height)
{
    net::Session& session = ctx.session;
    beginCard("##salon", ImVec2(width, height), 24.0f, theme::Surface, 24.0f, true);
    const float inner = ImGui::GetContentRegionAvail().x;
    const ImVec2 top = ImGui::GetCursorPos();
    const std::string title = session.inSalon() ? session.salonName() : "Salon privé";
    draw::textEllipsis(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), Weight::ExtraBold, 26.0f, theme::Ink, title,
                       inner - px(130.0f));

    const char* stateText = "Hors ligne";
    Tone tone = Tone::Neutral;
    switch (session.state()) {
    case State::Idle: break;
    case State::Preparing: stateText = "Préparation"; tone = Tone::Warning; break;
    case State::Hosting: stateText = "Vous êtes l'hôte"; tone = Tone::Accent; break;
    case State::Joining: stateText = "Connexion…"; tone = Tone::Warning; break;
    case State::InSalon: stateText = "Connecté"; tone = Tone::Success; break;
    }
    const ImVec2 ps = pillSize(stateText, 12.0f);
    ImGui::SetCursorPos(ImVec2(top.x + inner - ps.x, top.y + px(8.0f)));
    pill(stateText, tone, 12.0f);
    ImGui::SetCursorPos(ImVec2(top.x, top.y + px(48.0f)));

    switch (session.state()) {
    case State::Idle:
        drawStart(ctx, inner);
        break;
    case State::Preparing:
        text("Préparation du salon…", 16.0f, Weight::ExtraBold);
        textWrapped("Recherche de votre adresse sur Internet et ouverture d'un port sur votre box (quelques secondes).",
                    14.0f, Weight::Medium, theme::Muted, inner);
        space(6.0f);
        details(session, inner);
        break;
    case State::Joining: {
        const int seconds = static_cast<int>(session.secondsInState());
        text("Connexion au salon… (" + std::to_string(seconds) + " s)", 16.0f, Weight::ExtraBold);
        if (session.answerCode().empty()) {
            textWrapped("On tente de joindre le PC de l'hôte par toutes les adresses connues.", 13.0f, Weight::Medium,
                        theme::Muted, inner);
        } else {
            textWrapped("La box de l'hôte bloque la connexion. Envoyez-lui ce code de réponse : quand il l'aura collé, "
                        "vos deux box s'ouvriront l'une vers l'autre.",
                        13.0f, Weight::Medium, theme::Muted, inner);
            space(4.0f);
            codeBox("answer", session.answerCode(), inner);
            space(2.0f);
            textWrapped(kFirewallHint, 12.0f, Weight::Medium, theme::Muted, inner);
        }
        space(6.0f);
        details(session, inner);
        break;
    }
    case State::Hosting:
        overline("CODE DU SALON");
        codeBox("invite", session.inviteCode(), inner);
        if (m_hostPassword[0] != '\0')
            text("Donnez aussi le mot de passe à vos amis.", 12.0f, Weight::SemiBold, theme::Muted);
        if (ctx.settings.salonPermanent && !session.viaRelay())
            textWrapped("Salon permanent : ce code reste le même d'une fois sur l'autre (tant que l'adresse de votre box ne "
                        "change pas).",
                        12.0f, Weight::SemiBold, theme::Success, inner);
        // Le code complet (toutes les adresses) : pour Tailscale et les
        // réseaux où le code court ne suffit pas.
        if (link(m_showFullCode ? "Masquer le code complet" : "Le code ne marche pas ? Code complet", 12.0f))
            m_showFullCode = !m_showFullCode;
        if (m_showFullCode) {
            space(2.0f);
            codeBox("full", session.fullInviteCode(), inner);
        }
        if (link(m_showQr ? "Masquer le QR code" : "Afficher le QR code (pour un téléphone)", 12.0f))
            m_showQr = !m_showQr;
        if (m_showQr) {
            space(4.0f);
            const float qr = std::min(inner, px(200.0f));
            const ImVec2 at = ImGui::GetCursorPos();
            qrBox(session.inviteCode(), qr);
            const ImVec2 after = ImGui::GetCursorPos();
            ImGui::SetCursorPos(ImVec2(at.x + qr + px(16.0f), at.y + px(8.0f)));
            textWrapped("Scannez-le avec l'appareil photo d'un téléphone Android où Nexo Retro est installé : il rejoint le "
                        "salon tout seul.",
                        12.0f, Weight::Medium, theme::Muted, inner - qr - px(16.0f));
            ImGui::SetCursorPos(after);
        }
        space(6.0f);
        drawMembers(ctx, inner);
        space(8.0f);
        overline("UN AMI N'ARRIVE PAS À SE CONNECTER ?");
        textField("##answer", m_answer, sizeof(m_answer), "Collez son code de réponse", (inner - px(110.0f)) / theme::scale());
        sameLine();
        if (button("Valider", {.style = ButtonStyle::Outline, .width = 100.0f, .disabled = m_answer[0] == '\0'})) {
            session.acceptAnswer(m_answer);
            m_answer[0] = '\0';
        }
        textWrapped(kFirewallHint, 12.0f, Weight::Medium, theme::Muted, inner);
        break;
    case State::InSalon:
        drawMembers(ctx, inner);
        break;
    }

    if (session.state() != State::Idle) {
        space(10.0f);
        const char* leave = session.state() == State::Hosting ? "Fermer le salon"
                          : session.state() == State::InSalon ? "Quitter le salon" : "Annuler";
        if (button(leave, {.style = ButtonStyle::Ghost, .icon = draw::Icon::Close, .height = 40.0f})) {
            session.leave();
            ctx.online.match.clear();
            m_answer[0] = '\0';
        }
    }
    endCard();
}

// --- Le jeu du salon -----------------------------------------------------------------------

void FriendsScreen::drawGame(UiContext& ctx, float width, float height)
{
    net::Session& session = ctx.session;
    beginCard("##salonGame", ImVec2(width, height), 22.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float inner = ImGui::GetContentRegionAvail().x;
    const auto& game = session.game();
    const bool host = session.isHost();
    const bool picking = !ctx.online.picking.empty();

    // Jaquette : la nôtre si on a le jeu, sinon un emplacement neutre.
    const ImVec2 p = ImGui::GetCursorScreenPos();
    // (Plafonnée : une carte plus haute, avec plus d'options, ne doit pas
    // élargir la jaquette aux dépens de la colonne de texte.)
    const float coverH = std::min(height - px(44.0f), px(300.0f));
    const float coverW = coverH * 0.75f;
    const Game* local = ctx.online.match.empty() ? nullptr : ctx.library.find(ctx.online.match);
    if (local) {
        draw::shadow(dl, p, ImVec2(p.x + coverW, p.y + coverH), px(12.0f), px(10.0f), px(6.0f), 28);
        ctx.covers.draw(dl, p, ImVec2(p.x + coverW, p.y + coverH), *local, ctx.userData, px(12.0f), 14.0f);
    } else {
        draw::rect(dl, p, ImVec2(p.x + coverW, p.y + coverH), theme::Ground, px(12.0f));
        draw::icon(dl, draw::Icon::Gamepad, ImVec2(p.x + coverW / 2 - px(16.0f), p.y + coverH / 2 - px(16.0f)), px(32.0f),
                   theme::Track);
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x + coverW + px(22.0f), p.y));
    ImGui::BeginGroup();
    const float textW = inner - coverW - px(22.0f);
    overline("JEU DU SALON");
    if (!game) {
        text(picking ? "Calcul de l'empreinte du jeu…" : "Aucun jeu choisi", 22.0f, Weight::ExtraBold);
        textWrapped(host ? "Choisissez un jeu de votre bibliothèque : l'émulateur vérifiera que chacun a exactement le "
                           "même fichier."
                         : "L'hôte n'a pas encore choisi de jeu.",
                    13.0f, Weight::Medium, theme::Muted, textW);
    } else {
        // Titre et console.
        draw::textEllipsis(dl, ImGui::GetCursorScreenPos(), Weight::ExtraBold, 22.0f, theme::Ink, game->title, textW);
        ImGui::Dummy(ImVec2(textW, px(30.0f)));
        const System* system = Library::systemById(game->systemId);
        text(system ? system->name : game->systemId, 13.0f, Weight::SemiBold, theme::Muted);
        space(2.0f);

        // Qui est prêt ?
        int ready = 0;
        for (const net::Member& m : session.members())
            ready += m.status == GameStatus::Ready ? 1 : 0;
        const std::string readyText = std::to_string(ready) + " / " + std::to_string(session.members().size()) + " prêts";
        pill(readyText.c_str(), ready == static_cast<int>(session.members().size()) ? Tone::Success : Tone::Warning, 13.0f);
        sameLine(8.0f);
        const GameStatus mine = session.localStatus();
        std::string mineText = std::string("Vous : ") + statusLabel(mine);
        if (mine == GameStatus::Checking && ctx.online.hashProgress > 0.0f) {
            char pct[16];
            std::snprintf(pct, sizeof(pct), " %d %%", static_cast<int>(ctx.online.hashProgress * 100));
            mineText += pct;
        }
        pill(mineText.c_str(), toneOf(mine), 13.0f);
        if (game->link) {
            // Câble link : chacun son jeu de cette console.
            space(2.0f);
            const std::string console = system ? system->shortName : game->systemId;
            textWrapped(local ? "Votre jeu : " + local->title
                              : "Choisissez votre jeu " + console + " : le vôtre, avec votre sauvegarde.",
                        13.0f, Weight::SemiBold, local ? theme::Ink : theme::Warning, textW);
        } else if (mine == GameStatus::Missing || mine == GameStatus::Different)
            textWrapped(mine == GameStatus::Missing
                            ? "Ce jeu n'est pas dans votre bibliothèque. Ajoutez votre copie, de la même version que l'hôte."
                            : "Vous avez ce jeu, mais pas le même fichier (autre région ou version). Il faut exactement le même.",
                        12.0f, Weight::Medium, theme::Muted, textW);
        else if (mine == GameStatus::CoreMissing || mine == GameStatus::CoreDiffers)
            textWrapped(mine == GameStatus::CoreMissing
                            ? "Le bon jeu, mais pas l'émulateur de cette console : installez-le dans Paramètres > Émulateurs (cores)."
                            : "Votre émulateur n'est pas dans la même version que celui de l'hôte : mettez vos cores à jour "
                              "(Paramètres > Mises à jour), et l'hôte aussi.",
                        12.0f, Weight::Medium, theme::Muted, textW);
    }
    // Une console portable (Game Boy, GBA, DS) se joue de deux façons : chacun
    // sa console reliée aux autres (le mode choisi d'office), ou une seule
    // console partagée. Les consoles de salon : toujours une console partagée.
    const net::LinkPlay::ConsoleLink* console = game ? net::LinkPlay::consoleLink(game->systemId) : nullptr;
    if (host && console) {
        space(6.0f);
        static const char* const modes[] = {"Chacun sa console", "Même console"};
        int mode = game->link ? 0 : 1;
        if (segmented("##mode", modes, &mode))
            ctx.setLinkMode(mode == 0);
    }
    // Chacun sa console : ce que ça permet, et le core nécessaire chez chacun.
    std::string missingCore;
    if (game && game->link && console) {
        std::error_code ec;
        if (!std::filesystem::exists(ctx.dir("cores") / console->coreFile, ec))
            missingCore = std::string("Ce mode demande le core ") + console->coreName + " (" + console->coreFile +
                          "), chez chaque joueur";
        space(2.0f);
        textWrapped(missingCore.empty() ? console->description : missingCore, 12.0f, Weight::Medium,
                    missingCore.empty() ? theme::Muted : theme::Warning, textW);
        if (!host) {
            if (button("Choisir mon jeu", {.style = ButtonStyle::Outline, .icon = draw::Icon::Gamepad, .height = 34.0f,
                                           .fontSize = 13.0f})) {
                m_pickOwn = true;
                m_pickNight = false;
                m_openPicker = true;
            }
        }
    }
    // Hôte, console partagée : d'où part la partie ? D'une partie neuve, ou de
    // sa propre progression (sa sauvegarde est envoyée à tous au départ).
    const char* missingSave = nullptr;
    if (host && game && local && !game->link) {
        space(6.0f);
        static const char* const starts[] = {"Nouvelle partie", "Ma progression", "Sauvegarde auto", "Sauvegarde F2"};
        segmented("##startFrom", starts, &ctx.online.startFrom);
        const std::filesystem::path files[] = {{}, gameSaveFile(ctx, *local),
                                               autoStateFile(ctx, *local), quickStateFile(ctx, *local)};
        const int start = ctx.online.startFrom;
        const char* explain = "Tout le monde part du début du jeu. Personne ne perd sa sauvegarde.";
        if (start == 1)
            explain = "Votre sauvegarde du jeu est chargée : vos amis jouent dans votre partie. Votre progression est "
                      "enregistrée à la fin.";
        else if (start >= 2)
            explain = "Reprise exacte de votre sauvegarde d'état. Votre progression est enregistrée à la fin.";
        if (start > 0 && fileTime(files[start]) == 0) {
            missingSave = start == 1 ? "Pas encore de sauvegarde pour ce jeu : jouez-y d'abord seul"
                                     : "Cette sauvegarde d'état n'existe pas pour ce jeu";
            explain = missingSave;
        }
        textWrapped(explain, 12.0f, Weight::Medium, missingSave ? theme::Warning : theme::Muted, textW);
    }
    // Hôte, console partagée : tous ensemble, ou chacun son tour (une seule
    // manette qui passe d'un joueur à l'autre, pour les jeux à un joueur).
    if (host && game && !game->link) {
        space(6.0f);
        static const char* const together[] = {"Tous ensemble", "Chacun son tour"};
        int turns = ctx.settings.turnMode > 0 ? 1 : 0;
        if (segmented("##turns", together, &turns)) {
            ctx.settings.turnMode = turns ? 2 : 0; // (5 min par défaut)
            ctx.settingsChanged();
        }
        if (ctx.settings.turnMode > 0) {
            space(4.0f);
            static const char* const lengths[] = {"2 min", "5 min", "10 min", "À la demande"};
            int length = std::clamp(ctx.settings.turnMode - 1, 0, 3);
            if (segmented("##turnLength", lengths, &length)) {
                ctx.settings.turnMode = length + 1;
                ctx.settingsChanged();
            }
            textWrapped(ctx.settings.turnMode == 4
                            ? "Une seule manette, qui passe au suivant quand celui qui joue le décide (menu pause)."
                            : "Une seule manette, qui passe d'un joueur à l'autre à chaque tour. Les autres regardent.",
                        12.0f, Weight::Medium, theme::Muted, textW);
        }
    }
    space(4.0f);
    if (host) {
        if (button(game ? "Changer de jeu" : "Choisir le jeu", {.style = game ? ButtonStyle::Outline : ButtonStyle::Primary,
                                                                 .icon = draw::Icon::Gamepad, .height = 40.0f,
                                                                 .disabled = picking})) {
            m_pickOwn = false;
            m_pickNight = false;
            m_openPicker = true;
        }
        sameLine();
    }
    // Lancer : l'hôte seul, quand tout le monde a le bon fichier (4 joueurs au plus).
    const char* why = nullptr;
    int ready = 0;
    for (const net::Member& m : session.members())
        ready += m.status == GameStatus::Ready ? 1 : 0;
    if (!host)
        why = "C'est l'hôte qui lance la partie";
    else if (!game)
        why = "Choisissez d'abord un jeu";
    else if (session.members().size() < 2)
        why = "Attendez qu'un ami rejoigne le salon";
    else if (game->link && session.members().size() > net::kNetPlayers)
        why = "4 joueurs au plus pour une partie"; // (partie partagée : les suivants regardent)
    else if (ready != static_cast<int>(session.members().size()))
        why = "Tout le monde doit être « Prêt »";
    else if (missingSave)
        why = missingSave;
    else if (!missingCore.empty())
        why = missingCore.c_str();
    if (button("Lancer la partie", {.style = ButtonStyle::Primary, .icon = draw::Icon::Play, .height = 40.0f,
                                    .disabled = why != nullptr,
                                    .tooltip = why ? why
                                               : session.members().size() > net::kNetPlayers && !game->link
                                                   ? "Les 4 premiers du salon jouent, les autres regardent la partie"
                                                   : nullptr}))
        ctx.startNetplay();
    // La connexion avec l'ami le moins bien relié : à voir avant de lancer.
    // (Un membre ne mesure lui-même que sa liaison avec l'hôte.)
    const net::Member* worst = nullptr;
    for (const net::Member& m : session.members()) {
        if (m.self || (!host && !m.host))
            continue;
        if (!worst || static_cast<int>(net::qualityOf(m.pingMs, m.lossPct)) >
                          static_cast<int>(net::qualityOf(worst->pingMs, worst->lossPct)))
            worst = &m;
    }
    if (worst) {
        const net::LinkQuality q = net::qualityOf(worst->pingMs, worst->lossPct);
        space(2.0f);
        const std::string label = std::string("Connexion : ") + net::qualityLabel(q);
        pill(label.c_str(), toneOf(q), 12.0f);
        if (worst->pingMs >= 0) {
            sameLine(8.0f);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(3.0f));
            text((session.members().size() > 2 ? worst->name + " : " : std::string()) + linkText(*worst), 12.0f,
                 Weight::Medium, theme::Muted);
        }
        if (q == net::LinkQuality::Poor)
            textWrapped("Connexion difficile : la partie risque de ramer. Un câble Ethernet aide souvent plus que le Wi-Fi.",
                        12.0f, Weight::Medium, theme::Warning, textW);
        // 10 secondes au rythme d'une vraie partie, avant de lancer.
        if (link("Tester : peut-on jouer ensemble ?", 12.0f)) {
            session.startLinkTest();
            m_openLinkTest = true;
        }
    }
    if (!host && game)
        text("La partie démarrera chez vous automatiquement.", 12.0f, Weight::Medium, theme::Muted);
    ImGui::EndGroup();
    endCard();
}

// --- Soirée jeu ------------------------------------------------------------------------------

void advanceGameNight(UiContext& ctx)
{
    OnlineState& o = ctx.online;
    if (!ctx.session.isHost() || o.night.empty())
        return;
    // Le jeu suivant encore présent dans la bibliothèque.
    const Game* next = nullptr;
    while (!next && ++o.nightIndex < static_cast<int>(o.night.size()))
        next = ctx.library.find(o.night[static_cast<size_t>(o.nightIndex)]);
    std::string message;
    if (!next) {
        o.nightIndex = -1; // (la liste reste, pour une autre soirée)
        message = "Fin de la soirée jeu, merci d'avoir joué !";
    } else {
        ctx.chooseSalonGame(*next);
        message = "Soirée jeu · jeu " + std::to_string(o.nightIndex + 1) + "/" + std::to_string(o.night.size()) + " : " +
                  next->title;
    }
    ctx.session.sendChat(message);
    ctx.online.chat.push_back({ctx.settings.nickname, message, true});
    ctx.notify(message);
}

void FriendsScreen::drawNight(UiContext& ctx, float width, float height)
{
    OnlineState& o = ctx.online;
    beginCard("##night", ImVec2(width, height), 20.0f);
    const float inner = ImGui::GetContentRegionAvail().x;
    overline("SOIRÉE JEU");
    const bool picking = !o.picking.empty();
    if (o.night.empty()) {
        // Le texte à gauche, le bouton à droite sur la même hauteur.
        const ImVec2 start = ImGui::GetCursorPos();
        textWrapped("Préparez une liste de jeux : à la fin de chaque partie, le suivant est choisi pour tout le salon.",
                    13.0f, Weight::Medium, theme::Muted, inner - px(210.0f));
        ImGui::SetCursorPos(ImVec2(start.x + inner - px(190.0f), start.y));
        if (button("Préparer la soirée", {.style = ButtonStyle::Outline, .icon = draw::Icon::List, .height = 40.0f,
                                          .width = 190.0f})) {
            m_pickNight = true;
            m_pickOwn = false;
            m_openPicker = true;
        }
        endCard();
        return;
    }
    // La liste en une ligne : le jeu en cours en gras, les suivants à la suite.
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int count = static_cast<int>(o.night.size());
    const bool started = o.nightIndex >= 0;
    std::string line;
    for (int i = std::max(0, o.nightIndex); i < count; ++i) {
        const Game* g = ctx.library.find(o.night[static_cast<size_t>(i)]);
        line += (line.empty() ? "" : "  ›  ") + (g ? g->title : toUtf8(o.night[static_cast<size_t>(i)].stem()));
    }
    const std::string status = started ? "Jeu " + std::to_string(o.nightIndex + 1) + " sur " + std::to_string(count)
                                       : std::to_string(count) + (count > 1 ? " jeux prévus" : " jeu prévu");
    // À gauche : où en est la soirée ; à droite : les boutons.
    const float buttonsW = px(190.0f + 8.0f + 38.0f + 8.0f + 38.0f);
    const ImVec2 start = ImGui::GetCursorPos();
    text(status, 16.0f, Weight::ExtraBold);
    draw::textEllipsis(dl, ImGui::GetCursorScreenPos(), Weight::Medium, 13.0f, theme::Muted, line, inner - buttonsW - px(16.0f));
    ImGui::SetCursorPos(ImVec2(start.x + inner - buttonsW, start.y + px(2.0f)));
    const bool last = o.nightIndex + 1 >= count;
    if (button(started ? (last ? "Terminer la soirée" : "Jeu suivant") : "Commencer la soirée",
               {.style = started ? ButtonStyle::Outline : ButtonStyle::Primary,
                .icon = started ? draw::Icon::ChevronRight : draw::Icon::Play, .height = 38.0f, .width = 190.0f,
                .fontSize = 13.0f, .disabled = picking}))
        advanceGameNight(ctx);
    sameLine(8.0f);
    if (iconButton("##editNight", draw::Icon::Pencil, ButtonStyle::Soft, 38.0f, "Modifier la liste")) {
        m_pickNight = true;
        m_pickOwn = false;
        m_openPicker = true;
    }
    sameLine(8.0f);
    if (iconButton("##clearNight", draw::Icon::Close, ButtonStyle::Soft, 38.0f, "Vider")) {
        o.night.clear();
        o.nightIndex = -1;
    }
    endCard();
}

void FriendsScreen::drawGamePicker(UiContext& ctx)
{
    if (m_openPicker) {
        ImGui::OpenPopup("##gamePicker");
        m_openPicker = false;
        m_pickerSearch[0] = '\0';
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(px(620.0f), px(620.0f)));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, theme::Surface);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, px(28.0f, 28.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, px(28.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
    if (ImGui::BeginPopupModal("##gamePicker", nullptr, ImGuiWindowFlags_NoDecoration)) {
        const float width = ImGui::GetContentRegionAvail().x;
        const ImVec2 top = ImGui::GetCursorPos();
        // Deux usages : l'hôte choisit le jeu du salon, ou (câble link)
        // chacun choisit SON jeu de la console du salon.
        const auto& salonGame = ctx.session.game();
        const bool own = m_pickOwn && salonGame;
        const bool night = m_pickNight && !own;
        text(night ? "Préparer la soirée jeu" : own ? "Choisir votre jeu" : "Choisir le jeu du salon", 22.0f, Weight::ExtraBold);
        text(night ? "Cliquez les jeux dans l'ordre où vous voulez y jouer."
                   : own ? "Le vôtre, avec votre sauvegarde : il sera relié par le câble à celui de vos amis."
                         : "Vos amis devront avoir exactement le même fichier.",
             13.0f, Weight::Medium, theme::Muted);
        const ImVec2 after = ImGui::GetCursorPos();
        ImGui::SetCursorPos(ImVec2(top.x + width - px(night ? 110.0f : 40.0f), top.y));
        if (night) {
            if (button("Terminé", {.style = ButtonStyle::Primary, .height = 40.0f, .width = 110.0f}))
                ImGui::CloseCurrentPopup();
        } else if (iconButton("##close", draw::Icon::Close, ButtonStyle::Soft, 40.0f))
            ImGui::CloseCurrentPopup();
        ImGui::SetCursorPos(after);
        space(4.0f);
        searchField("##search", m_pickerSearch, sizeof(m_pickerSearch), "Rechercher", width / theme::scale());
        space(4.0f);

        ImGui::BeginChild("##list", ImVec2(0, 0));
        const std::string needle = lower(m_pickerSearch);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float rowW = ImGui::GetContentRegionAvail().x;
        for (const Game& g : ctx.library.games()) {
            if (!needle.empty() && lower(g.title).find(needle) == std::string::npos)
                continue;
            if (own && g.system->id != salonGame->systemId)
                continue;
            if (g.system->external())
                continue; // (émulateur externe : pas de jeu en ligne)
            ImGui::PushID(&g);
            const bool clicked = ImGui::InvisibleButton("##row", ImVec2(rowW, px(64.0f)), ImGuiButtonFlags_EnableNav);
            const bool hovered = ImGui::IsItemHovered();
            ImGui::PopID();
            const ImVec2 p = ImGui::GetItemRectMin();
            if (hovered)
                draw::rect(dl, p, ImVec2(p.x + rowW, p.y + px(64.0f)), theme::Ground, px(12.0f));
            ctx.covers.draw(dl, ImVec2(p.x + px(8.0f), p.y + px(6.0f)), ImVec2(p.x + px(47.0f), p.y + px(58.0f)), g,
                            ctx.userData, px(6.0f), 0.0f);
            draw::textEllipsis(dl, ImVec2(p.x + px(60.0f), p.y + px(13.0f)), Weight::Bold, 14.0f, theme::Ink, g.title,
                               rowW - px(80.0f));
            draw::text(dl, ImVec2(p.x + px(60.0f), p.y + px(34.0f)), Weight::Medium, 12.0f, theme::Muted,
                       std::string(g.system->name) + " · " + formatSize(g.size));
            // Soirée jeu : le numéro du jeu dans la liste, à droite.
            auto& list = ctx.online.night;
            const auto inList = std::find(list.begin(), list.end(), g.path);
            if (night && inList != list.end()) {
                const ImVec2 c(p.x + rowW - px(30.0f), p.y + px(32.0f));
                dl->AddCircleFilled(c, px(14.0f), theme::Accent, 24);
                const std::string number = std::to_string(inList - list.begin() + 1);
                const ImVec2 ns = draw::measure(Weight::ExtraBold, 13.0f, number);
                draw::text(dl, ImVec2(c.x - ns.x / 2, c.y - ns.y / 2), Weight::ExtraBold, 13.0f, theme::White, number);
            }
            if (clicked && night) {
                // Un clic ajoute le jeu en fin de liste, un second le retire.
                if (inList != list.end()) {
                    const int removed = static_cast<int>(inList - list.begin());
                    list.erase(inList);
                    if (ctx.online.nightIndex >= removed && ctx.online.nightIndex > 0)
                        --ctx.online.nightIndex;
                } else {
                    list.push_back(g.path);
                }
            } else if (clicked) {
                if (own)
                    ctx.online.linkChoice = g.path;
                else
                    ctx.chooseSalonGame(g);
                ImGui::CloseCurrentPopup();
            }
        }
        if (ctx.library.games().empty())
            text("Votre bibliothèque est vide : ajoutez d'abord des jeux.", 14.0f, Weight::Medium, theme::Muted);
        ImGui::EndChild();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor();
}

// --- Discussion ----------------------------------------------------------------------------

void FriendsScreen::drawChat(UiContext& ctx, float width, float height)
{
    beginCard("##chat", ImVec2(width, height), 22.0f);
    const float inner = ImGui::GetContentRegionAvail().x;
    text("Discussion", 18.0f, Weight::ExtraBold);
    space(2.0f);

    // Messages, dans une zone qui défile.
    const float inputH = px(52.0f);
    ImGui::BeginChild("##messages", ImVec2(inner, ImGui::GetContentRegionAvail().y - inputH));
    for (const ChatLine& line : ctx.online.chat) {
        if (line.author.empty()) {
            text(line.text, 12.0f, Weight::SemiBold, theme::Muted);
            continue;
        }
        text(line.author, 12.0f, Weight::Bold, line.mine ? theme::Accent : theme::Ink);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(8.0f));
        textWrapped(line.text, 14.0f, Weight::Medium, theme::Body, inner - px(12.0f));
        space(2.0f);
    }
    if (m_chatSeen != ctx.online.chat.size()) {
        ImGui::SetScrollHereY(1.0f);
        m_chatSeen = ctx.online.chat.size();
    }
    ImGui::EndChild();

    // Saisie : Entrée envoie.
    const bool connected = ctx.session.inSalon();
    textField("##message", m_message, sizeof(m_message), connected ? "Écrire un message…" : "Pas encore connecté",
              (inner - px(110.0f)) / theme::scale(), !connected);
    const bool enter = ImGui::IsItemDeactivated() && ImGui::IsKeyPressed(ImGuiKey_Enter);
    sameLine();
    const bool clicked = button("Envoyer", {.style = ButtonStyle::Primary, .width = 100.0f, .disabled = !connected});
    if ((enter || clicked) && connected && m_message[0] != '\0') {
        ctx.session.sendChat(m_message);
        ctx.online.chat.push_back({ctx.settings.nickname, m_message, true});
        m_message[0] = '\0';
        ImGui::SetKeyboardFocusHere(-1);
    }
    endCard();
}

void FriendsScreen::drawHelp(UiContext& ctx, float width)
{
    // Les parties en ligne déjà jouées, à la place des explications.
    if (!ctx.online.log.games().empty() && !m_test.running() && !m_test.done()) {
        // (Aussi haute que ses parties, jusqu'à 4 lignes ; au-delà elle défile.)
        const float rows = static_cast<float>(std::min<size_t>(ctx.online.log.games().size(), 4));
        drawHistory(ctx, width, px(112.0f + rows * 70.0f));
        space(14.0f);
    } else if (!m_test.running() && !m_test.done()) {
        beginCard("##how", ImVec2(width, px(250.0f)), 24.0f);
        const float inner = ImGui::GetContentRegionAvail().x;
        text("Comment ça marche", 18.0f, Weight::ExtraBold);
        space(4.0f);
        struct Step {
            const char* title;
            const char* body;
        };
        const Step steps[] = {
            {"1. Créez un salon", "Donnez-lui un nom et, si vous voulez, un mot de passe. Votre émulateur trouve votre adresse "
                                  "sur Internet et demande à votre box d'ouvrir un port."},
            {"2. Partagez le code", "Le code contient tout ce qu'il faut pour vous joindre, jusqu'à 7 amis. Aucun compte."},
            {"3. Choisissez le jeu", "Chacun vérifie automatiquement qu'il a exactement le même fichier que vous."},
        };
        for (const Step& s : steps) {
            text(s.title, 14.0f, Weight::Bold);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(6.0f));
            textWrapped(s.body, 13.0f, Weight::Medium, theme::Muted, inner);
            space(2.0f);
        }
        endCard();
        space(14.0f);
    }
    const bool tested = m_test.running() || m_test.done();
    drawConnectionTest(ctx, width, px(tested ? 322.0f : 104.0f));
    space(14.0f);

    beginCard("##vpn", ImVec2(width, px(110.0f)), 20.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 ip = ImGui::GetCursorScreenPos();
    draw::rect(dl, ip, ImVec2(ip.x + px(44.0f), ip.y + px(44.0f)), theme::AccentSoft, px(14.0f));
    draw::icon(dl, draw::Icon::Gamepad, ImVec2(ip.x + px(11.0f), ip.y + px(11.0f)), px(22.0f), theme::Accent);
    ImGui::SetCursorScreenPos(ImVec2(ip.x + px(60.0f), ip.y + px(2.0f)));
    ImGui::BeginGroup();
    text("Ça ne passe toujours pas ?", 14.0f, Weight::ExtraBold);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(6.0f));
    textWrapped("Utilisez Radmin VPN, Hamachi ou Tailscale : l'émulateur passe directement par eux, sans réglage (avec "
                "Tailscale, donnez le code complet).",
                13.0f, Weight::Medium, theme::Muted, width - px(100.0f));
    ImGui::EndGroup();
    endCard();
}

// --- Tester ma connexion -----------------------------------------------------------------
// Dit en quelques secondes ce qui peut empêcher un ami de vous joindre
// (Internet, box, pare-feu), avec la marche à suivre. Voir ConnectionTest.hpp.

void FriendsScreen::drawConnectionTest(UiContext& ctx, float width, float height)
{
    using Test = net::ConnectionTest;
    m_test.update();
    beginCard("##connectionTest", ImVec2(width, height), 20.0f, theme::Surface, 24.0f, true);
    const float inner = ImGui::GetContentRegionAvail().x;
    const ImVec2 top = ImGui::GetCursorPos();
    text("Tester ma connexion", 14.0f, Weight::ExtraBold);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(6.0f));
    textWrapped("Vérifie en quelques secondes ce qui peut empêcher un ami de vous joindre.", 13.0f, Weight::Medium,
                theme::Muted, inner - px(170.0f));
    const ImVec2 after = ImGui::GetCursorPos();

    // Le test utilise le port d'un salon : pas pendant une partie en ligne.
    const bool busy = ctx.session.state() != State::Idle;
    ImGui::SetCursorPos(ImVec2(top.x + inner - px(160.0f), top.y + px(2.0f)));
    if (button(m_test.done() ? "Relancer" : "Lancer le test",
               {.style = m_test.done() ? ButtonStyle::Outline : ButtonStyle::Primary, .icon = draw::Icon::Refresh,
                .height = 40.0f, .width = 160.0f, .disabled = busy || m_test.running()}))
        m_test.start();
    ImGui::SetCursorPos(after);
    space(4.0f);

    if (busy && !m_test.done()) {
        text("Quittez le salon pour lancer le test.", 12.0f, Weight::Medium, theme::Muted);
    } else if (m_test.running()) {
        text("Test en cours…", 13.0f, Weight::SemiBold, theme::Accent);
    } else if (m_test.done()) {
        const Test::Verdict v = m_test.verdict();
        const ImU32 color = v == Test::Verdict::Ready         ? theme::Success
                            : v == Test::Verdict::NeedsAnswer ? theme::Accent
                            : v == Test::Verdict::Difficult   ? theme::Warning
                                                              : theme::Danger;
        text(net::verdictTitle(v), 15.0f, Weight::ExtraBold, color);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(6.0f));
        textWrapped(net::verdictAdvice(v), 13.0f, Weight::Medium, theme::Body, inner);
        space(6.0f);

        // Le détail, une ligne par point vérifié.
        auto row = [&](const char* label, const char* value, ImU32 valueColor) {
            const ImVec2 p = ImGui::GetCursorPos();
            text(label, 13.0f, Weight::Medium, theme::Muted);
            const ImVec2 next = ImGui::GetCursorPos();
            const ImVec2 vs = draw::measure(Weight::Bold, 13.0f, value);
            ImGui::SetCursorPos(ImVec2(p.x + inner - vs.x, p.y));
            text(value, 13.0f, Weight::Bold, valueColor);
            ImGui::SetCursorPos(ImVec2(next.x, next.y - px(4.0f)));
        };
        const int answers = m_test.answers();
        row("Internet", answers > 0 ? "Répond" : "Pas de réponse", answers > 0 ? theme::Success : theme::Danger);
        if (answers > 0) {
            const Test::Mapping m = m_test.mapping();
            row("Port de la box", m == Test::Mapping::Stable ? "Stable" : m == Test::Mapping::Nearby ? "Change un peu" : "Change à chaque fois",
                m == Test::Mapping::Stable ? theme::Success : m == Test::Mapping::Nearby ? theme::Accent : theme::Warning);
            row("Ouverture automatique (UPnP)", m_test.upnp() ? "Oui" : "Refusée", m_test.upnp() ? theme::Success : theme::Muted);
        }
#ifdef _WIN32
        const Test::Firewall fw = m_test.firewall();
        row("Pare-feu de Windows", fw == Test::Firewall::Allowed ? "Autorisé" : fw == Test::Firewall::Blocked ? "Bloqué" : "Inconnu",
            fw == Test::Firewall::Allowed ? theme::Success : fw == Test::Firewall::Blocked ? theme::Danger : theme::Muted);
#endif
        space(8.0f);
        // Le rapport complet, à envoyer à l'ami (ou dans un message d'aide).
        if (button("Copier le rapport", {.style = ButtonStyle::Ghost, .icon = draw::Icon::Copy, .height = 38.0f}))
            SDL_SetClipboardText(m_test.report().c_str());
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(4.0f));
        textWrapped("Faites aussi le test chez votre ami : le problème peut venir de chez lui.", 12.0f, Weight::Medium,
                    theme::Muted, inner);
    }
    endCard();
}

// --- Parties en ligne passées ------------------------------------------------------

void FriendsScreen::replay(UiContext& ctx, const OnlineGame& game)
{
    if (ctx.session.state() != State::Idle) {
        ctx.notify("Quittez d'abord votre salon pour en rejoindre un autre");
        return;
    }
    if (game.role != 0) {
        // J'étais invité : je retourne dans son salon (s'il l'a rouvert).
        joinSalon(ctx, game.salonCode);
        return;
    }
    // J'étais l'hôte : le même salon, avec le même jeu choisi d'office. Un
    // salon permanent garde son code : mes amis le voient s'ouvrir.
    std::snprintf(m_salonName, sizeof(m_salonName), "%s", game.salonName.c_str());
    m_useRelay = false;
    ctx.online.pendingGame = fromUtf8(game.gamePath);
    if (game.permanent && !ctx.settings.salonPermanent) {
        ctx.settings.salonPermanent = true;
        ctx.settingsChanged();
    }
    hostSalon(ctx);
    if (!game.permanent && !game.players.empty())
        ctx.notify("Nouveau code : envoyez-le à " + playersText(game.players) + " dès qu'il s'affiche");
}

void FriendsScreen::drawHistory(UiContext& ctx, float width, float height)
{
    beginCard("##history", ImVec2(width, height), 22.0f);
    const float inner = ImGui::GetContentRegionAvail().x;
    text("Parties en ligne", 18.0f, Weight::ExtraBold);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(6.0f));
    text("Avec qui, à quoi, et la qualité de la connexion.", 13.0f, Weight::Medium, theme::Muted);
    space(4.0f);
    ImGui::BeginChild("##historyList", ImVec2(inner, ImGui::GetContentRegionAvail().y), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground);
    const float w = ImGui::GetContentRegionAvail().x;
    const auto& games = ctx.online.log.games();
    for (size_t i = 0; i < games.size(); ++i) {
        const OnlineGame& g = games[i];
        ImGui::PushID(static_cast<int>(i));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float h = px(62.0f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        draw::rect(dl, p, ImVec2(p.x + w, p.y + h), theme::SurfaceAlt, px(14.0f));
        const float bw = px(120.0f);
        const float textW = w - bw - px(36.0f);
        // Le jeu, puis : avec qui · combien de temps · quand · rôle.
        std::string title = g.title.empty() ? std::string(lang::tr("Partie en ligne")) : g.title;
        if (g.turns)
            title += " · " + std::string(lang::tr("à tour de rôle"));
        draw::textEllipsis(dl, ImVec2(p.x + px(14.0f), p.y + px(10.0f)), Weight::Bold, 14.0f, theme::Ink, title, textW);
        static const char* const roles[] = {"Hôte", "Joueur", "Spectateur"};
        std::string info = std::string(lang::tr("Avec")) + " " + playersText(g.players) + " · " + formatDuration(g.seconds) +
                           " · " + formatAgo(g.start) + " · " + std::string(lang::tr(roles[std::clamp(g.role, 0, 2)]));
        if (g.pingAverage >= 0)
            info += " · " + std::to_string(g.pingAverage) + " ms";
        if (g.desyncs > 0)
            info += " · " + std::to_string(g.desyncs) + " " + std::string(lang::tr("resynchro."));
        draw::textEllipsis(dl, ImVec2(p.x + px(14.0f), p.y + px(33.0f)), Weight::Medium, 12.0f, theme::Muted, info, textW);
        // Rejouer avec eux : l'hôte rouvre son salon avec ce jeu, l'invité
        // retourne dans celui de l'hôte.
        const bool canReplay = g.role == 0 || !g.salonCode.empty();
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - bw - px(12.0f), p.y + px(13.0f)));
        if (button("Rejouer", {.style = ButtonStyle::Outline, .icon = draw::Icon::Users, .height = 36.0f, .width = 120.0f,
                               .fontSize = 13.0f, .disabled = !canReplay,
                               .tooltip = g.role == 0 ? (g.permanent ? "Rouvre votre salon permanent avec ce jeu : vos amis "
                                                                       "le voient s'ouvrir"
                                                                     : "Rouvre un salon avec ce jeu (nouveau code à leur envoyer)")
                                                      : "Retourne dans le salon de l'hôte (s'il l'a rouvert)"}))
            replay(ctx, g);
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + px(8.0f)));
        ImGui::Dummy(ImVec2(w, 0.0f));
        ImGui::PopID();
    }
    ImGui::EndChild();
    endCard();
}

// --- Peut-on jouer ensemble ? --------------------------------------------------------

void FriendsScreen::drawLinkTest(UiContext& ctx)
{
    net::Session& session = ctx.session;
    if (m_openLinkTest) {
        ImGui::OpenPopup("##linkTest");
        m_openLinkTest = false;
    }
    if (!beginModal("##linkTest", 600.0f))
        return;
    const float width = ImGui::GetContentRegionAvail().x;
    text("Peut-on jouer ensemble ?", 22.0f, Weight::ExtraBold);
    textWrapped("10 secondes de mesure au rythme d'une vraie partie (60 envois par seconde).", 13.0f, Weight::Medium,
                theme::Muted, width);
    space(8.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (session.linkTestRunning()) {
        // Barre de progression.
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float h = px(10.0f);
        draw::rect(dl, p, ImVec2(p.x + width, p.y + h), theme::Track, h / 2);
        draw::rect(dl, p, ImVec2(p.x + width * session.linkTestProgress(), p.y + h), theme::Accent, h / 2);
        ImGui::Dummy(ImVec2(width, h));
        space(4.0f);
        text("Mesure en cours…", 13.0f, Weight::SemiBold, theme::Accent);
    } else if (session.linkTestResults().empty()) {
        text(session.inSalon() ? "Personne à tester pour l'instant." : "Le salon est fermé.", 13.0f, Weight::Medium,
             theme::Muted);
    } else {
        for (const net::LinkTest& t : session.linkTestResults()) {
            const net::LinkVerdict v = net::verdictOf(t);
            const ImU32 color = v.level == 0   ? theme::Success
                                : v.level == 1 ? theme::Success
                                : v.level == 2 ? theme::Accent
                                : v.level == 3 ? theme::Warning
                                               : theme::Danger;
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float h = px(108.0f);
            draw::rect(dl, p, ImVec2(p.x + width, p.y + h), theme::SurfaceAlt, px(16.0f));
            draw::text(dl, ImVec2(p.x + px(16.0f), p.y + px(12.0f)), Weight::ExtraBold, 15.0f, theme::Ink, t.name);
            const std::string verdict(lang::tr(v.title));
            const ImVec2 vs = draw::measure(Weight::ExtraBold, 14.0f, verdict);
            draw::text(dl, ImVec2(p.x + width - vs.x - px(16.0f), p.y + px(13.0f)), Weight::ExtraBold, 14.0f, color, verdict);
            std::string line = std::string(lang::tr(net::pathLabel(t.path)));
            if (t.averageMs >= 0) {
                line += " · " + std::string(lang::tr("ping")) + " " + std::to_string(t.averageMs) + " ms";
                line += " · " + std::string(lang::tr("variation")) + " ±" + std::to_string(t.jitterMs) + " ms";
            }
            line += " · " + std::to_string(t.lossPct) + " % " + std::string(lang::tr("de pertes"));
            if (v.level < 4)
                line += " · " + std::string(lang::tr("délai conseillé")) + " " + std::to_string(v.delayFrames) + " " +
                        std::string(lang::tr(v.delayFrames > 1 ? "images" : "image"));
            draw::textEllipsis(dl, ImVec2(p.x + px(16.0f), p.y + px(38.0f)), Weight::Medium, 12.0f, theme::Muted, line,
                               width - px(32.0f));
            ImGui::SetCursorScreenPos(ImVec2(p.x + px(16.0f), p.y + px(60.0f)));
            textWrapped(v.advice, 12.0f, Weight::Medium, theme::Body, width - px(32.0f));
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + px(8.0f)));
            ImGui::Dummy(ImVec2(width, 0.0f));
        }
        if (!session.isHost())
            textWrapped("Vous mesurez votre liaison avec l'hôte : c'est lui qui relaie la partie aux autres.", 12.0f,
                        Weight::Medium, theme::Muted, width);
    }
    space(8.0f);
    const float buttonsW = px(130.0f + 10.0f + 110.0f);
    ImGui::SetCursorPosX(ImGui::GetStyle().WindowPadding.x + width - buttonsW);
    if (button("Relancer##linkTest", {.style = ButtonStyle::Outline, .icon = draw::Icon::Refresh, .width = 130.0f,
                                      .disabled = session.linkTestRunning() || !session.inSalon()}))
        session.startLinkTest();
    sameLine();
    if (button("Fermer##linkTest", {.style = ButtonStyle::Primary, .width = 110.0f}) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();
    endModal();
}

void FriendsScreen::drawBans(UiContext& ctx)
{
    net::Session& session = ctx.session;
    if (m_openBans) {
        ImGui::OpenPopup("##bans");
        m_openBans = false;
    }
    if (!beginModal("##bans", 520.0f))
        return;
    const float width = ImGui::GetContentRegionAvail().x;
    text("Personnes bannies", 22.0f, Weight::ExtraBold);
    textWrapped("Elles ne peuvent plus entrer dans vos salons, même avec le code (reconnues par leur émulateur, pas "
                "seulement par leur pseudo).",
                13.0f, Weight::Medium, theme::Muted, width);
    space(6.0f);
    if (session.bans().empty())
        text("Personne.", 13.0f, Weight::Medium, theme::Muted);
    for (size_t i = 0; i < session.bans().size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float h = px(48.0f);
        draw::rect(ImGui::GetWindowDrawList(), p, ImVec2(p.x + width, p.y + h), theme::SurfaceAlt, px(12.0f));
        draw::text(ImGui::GetWindowDrawList(), ImVec2(p.x + px(14.0f), p.y + px(14.0f)), Weight::Bold, 14.0f, theme::Ink,
                   session.bans()[i].name);
        ImGui::SetCursorScreenPos(ImVec2(p.x + width - px(130.0f), p.y + px(7.0f)));
        const bool unban = button("Débannir", {.style = ButtonStyle::Outline, .height = 34.0f, .width = 120.0f, .fontSize = 13.0f});
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + px(6.0f)));
        ImGui::Dummy(ImVec2(width, 0.0f));
        ImGui::PopID();
        if (unban) {
            session.unban(i);
            saveBans(ctx);
            break;
        }
    }
    space(8.0f);
    ImGui::SetCursorPosX(ImGui::GetStyle().WindowPadding.x + width - px(110.0f));
    if (button("Fermer##bans", {.style = ButtonStyle::Primary, .width = 110.0f}) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();
    endModal();
}

void FriendsScreen::draw(UiContext& ctx)
{
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float leftW = px(440.0f);
    const float rightW = avail.x - leftW - px(24.0f);

    // Un lien nexoretro:// (QR code) : on rejoint ce salon tout de suite.
    if (!ctx.nav.joinCode.empty()) {
        if (ctx.session.state() == net::Session::State::Idle) {
            std::snprintf(m_code, sizeof(m_code), "%s", ctx.nav.joinCode.c_str());
            ctx.session.setNickname(ctx.settings.nickname);
            ctx.online.chat.clear();
            ctx.session.join(m_code, m_joinPassword);
        } else {
            ctx.notify("Quittez d'abord votre salon pour en rejoindre un autre");
        }
        ctx.nav.joinCode.clear();
    }
    // Tests : le QR code affiché d'office.
    if (SDL_getenv("EMU_TEST_SHOWQR"))
        m_showQr = true;
    // Le nom du salon permanent, repris une fois.
    if (!m_salonNameFilled) {
        m_salonNameFilled = true;
        if (ctx.settings.salonPermanent && m_salonName[0] == '\0')
            std::snprintf(m_salonName, sizeof(m_salonName), "%s", ctx.settings.salonName.c_str());
    }
    // Tests : EMU_TEST_LINKTEST (fenêtre du test ouverte), EMU_TEST_BANS.
    if (SDL_getenv("EMU_TEST_LINKTEST") && ctx.session.inSalon() && !ctx.session.linkTestRunning() &&
        ctx.session.linkTestResults().empty() && ctx.session.members().size() > 1) {
        ctx.session.startLinkTest();
        m_openLinkTest = true;
    }
    drawSalon(ctx, leftW, avail.y);

    ImGui::SameLine(0.0f, px(24.0f));
    ImGui::BeginGroup();
    text("Jouer en ligne", 30.0f, Weight::ExtraBold);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - px(6.0f));
    text("Sans compte ni serveur : vos émulateurs se parlent directement.", 14.0f, Weight::Medium, theme::Muted);
    space(10.0f);
    if (ctx.session.inSalon()) {
        // (L'hôte a une ligne de plus : le point de départ de la partie.)
        const auto& salonGame = ctx.session.game();
        const bool linkable = salonGame && net::LinkPlay::consoleLink(salonGame->systemId);
        float gameH = 290.0f; // (+ la ligne "Connexion" et le lien du test)
        if (ctx.session.isHost() && salonGame) {
            gameH = linkable ? 450.0f : 360.0f;
            if (!salonGame->link)
                gameH += ctx.settings.turnMode > 0 ? 136.0f : 50.0f; // tous ensemble / chacun son tour
        } else if (salonGame && salonGame->link) {
            gameH = 420.0f;
        }
        drawGame(ctx, rightW, px(gameH));
        space(14.0f);
        if (ctx.session.isHost()) {
            drawNight(ctx, rightW, px(ctx.online.night.empty() ? 112.0f : 118.0f));
            space(14.0f);
        }
        drawChat(ctx, rightW, ImGui::GetContentRegionAvail().y);
    } else if (!ctx.online.chat.empty()) {
        drawChat(ctx, rightW, ImGui::GetContentRegionAvail().y); // la discussion reste lisible après la fin du salon
    } else {
        drawHelp(ctx, rightW);
    }
    ImGui::EndGroup();
    drawGamePicker(ctx);
    drawLinkTest(ctx);
    drawBans(ctx);
}

} // namespace ui
