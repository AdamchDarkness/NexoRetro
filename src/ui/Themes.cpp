#include "Themes.hpp"

#include "../Paths.hpp"
#include "../Settings.hpp"
#include "../Utf8.hpp"
#include "Covers.hpp"

#include <SDL3/SDL.h>
#include <imgui_internal.h> // ImGui::ShadeVertsLinearColorGradientKeepAlpha

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace theme {

namespace {

constexpr ImU32 kBlack = IM_COL32(0, 0, 0, 255);

// Les teintes profondes des maquettes pour les jaquettes générées : chaque
// jeu en reçoit une, toujours la même (calculée à partir de son titre).
const std::vector<ImU32> kDefaultCovers = {
    rgb(0x1E2A78), rgb(0x8C1D2E), rgb(0x1F7A47), rgb(0xB3400B), rgb(0x4C3FB8), rgb(0x0F766E), rgb(0x9F1239),
    rgb(0x6D28D9), rgb(0x2563A8), rgb(0xB91C1C), rgb(0x334155), rgb(0x0E7490), rgb(0x7C2D12), rgb(0x3F4A5A)};

// --- Les thèmes intégrés -------------------------------------------------------
// [C++] Les "initialiseurs désignés" (.ground = ...) du C++20 : comme en C99,
// on nomme chaque champ. Ils doivent suivre l'ordre de la déclaration.

ThemeInfo lightTheme()
{
    ThemeInfo t;
    t.id = "clair";
    t.name = "Clair";
    // Gris très clair légèrement bleuté, cartes blanches, bleu Nexo.
    t.palette = {.ground = rgb(0xF3F4F8), .surface = rgb(0xFFFFFF), .surfaceAlt = rgb(0xF6F7FB), .ink = rgb(0x111827),
                 .inkHover = rgb(0x2A3346), .body = rgb(0x374151), .muted = rgb(0x5E6879), .hairline = rgb(0xE3E6EE),
                 .divider = rgb(0xECEEF3), .dashed = rgb(0xC6CBD6), .track = rgb(0xD9DDE6), .placeholder = rgb(0xDDE1EA),
                 .accent = rgb(0x2F56F0), .accentHover = rgb(0x2445C8), .accentSoft = rgb(0xEAEFFE),
                 .accentInk = rgb(0x2B47C9), .onAccent = rgb(0xFFFFFF), .success = rgb(0x0B7A49),
                 .successSoft = rgb(0xE3F7EE), .warning = rgb(0x8A5A00), .warningSoft = rgb(0xFFF4D6),
                 .danger = rgb(0xC02A40), .dangerSoft = rgb(0xFDE7EA), .neutralSoft = rgb(0xEEF0F5),
                 .favorite = rgb(0xE5485F), .coverInk = rgb(0xFFFFFF)};
    return t;
}

ThemeInfo darkTheme()
{
    ThemeInfo t;
    t.id = "sombre";
    t.name = "Sombre";
    // Bleu nuit profond : fond presque noir, cartes un cran plus claires.
    t.palette = {.ground = rgb(0x0B0F1A), .surface = rgb(0x121828), .surfaceAlt = rgb(0x1A2133), .ink = rgb(0xE8ECF5),
                 .inkHover = rgb(0xC9D0E0), .body = rgb(0xC3CBDC), .muted = rgb(0x8F9AB3), .hairline = rgb(0x232C42),
                 .divider = rgb(0x1C2437), .dashed = rgb(0x3A4560), .track = rgb(0x2A3450), .placeholder = rgb(0x1F2840),
                 .accent = rgb(0x3D63FF), .accentHover = rgb(0x5B7CFF), .accentSoft = rgb(0x1F2840),
                 .accentInk = rgb(0xA9B8FF), .onAccent = rgb(0xFFFFFF), .success = rgb(0x3DDC97),
                 .successSoft = rgb(0x12332A), .warning = rgb(0xFFC83D), .warningSoft = rgb(0x3A2E10),
                 .danger = rgb(0xFF6B81), .dangerSoft = rgb(0x3D1C26), .neutralSoft = rgb(0x1A2133),
                 .favorite = rgb(0xFF6B81), .coverInk = rgb(0xFFFFFF)};
    return t;
}

ThemeInfo oledTheme()
{
    // Noir pur : sur un écran OLED, les pixels noirs sont éteints.
    ThemeInfo t;
    t.id = "oled";
    t.name = "Nuit OLED";
    t.palette = {.ground = rgb(0x000000), .surface = rgb(0x0E0E10), .surfaceAlt = rgb(0x161619), .ink = rgb(0xFFFFFF),
                 .inkHover = rgb(0xDDDDE2), .body = rgb(0xD0D0D6), .muted = rgb(0x93939C), .hairline = rgb(0x26262B),
                 .divider = rgb(0x1C1C20), .dashed = rgb(0x3C3C44), .track = rgb(0x33333A), .placeholder = rgb(0x1E1E23),
                 .accent = rgb(0x00D1B2), .accentHover = rgb(0x3DE0C8), .accentSoft = rgb(0x06302A),
                 .accentInk = rgb(0x6BF0DC), .onAccent = rgb(0x00140F), .success = rgb(0x34D399),
                 .successSoft = rgb(0x0B2A1E), .warning = rgb(0xFBBF24), .warningSoft = rgb(0x2B2208),
                 .danger = rgb(0xF05252), .dangerSoft = rgb(0x301010), .neutralSoft = rgb(0x141417),
                 .favorite = rgb(0xFF5C6C), .coverInk = rgb(0xFFFFFF)};
    t.font = "themes/Inter-Medium.ttf";
    t.shape = {.round = 0.85f};
    return t;
}

ThemeInfo synthwaveTheme()
{
    // Les années 80 : violet nuit, rose et cyan néon, dégradé façon coucher
    // de soleil.
    ThemeInfo t;
    t.id = "synthwave";
    t.name = "Synthwave";
    t.palette = {.ground = rgb(0x1B1036), .surface = rgb(0x271848), .surfaceAlt = rgb(0x2F1E56), .ink = rgb(0xFDEEFF),
                 .inkHover = rgb(0xF4D2FF), .body = rgb(0xE6D0F5), .muted = rgb(0xBBA2D6), .hairline = rgb(0x412C6E),
                 .divider = rgb(0x36245F), .dashed = rgb(0x5E4794), .track = rgb(0x4C377C), .placeholder = rgb(0x372662),
                 .accent = rgb(0xFF3EA5), .accentHover = rgb(0xFF6EBD), .accentSoft = rgb(0x4B1B5A),
                 .accentInk = rgb(0xFFB8E0), .onAccent = rgb(0x1B0B2E), .success = rgb(0x5EF2C0),
                 .successSoft = rgb(0x173E3E), .warning = rgb(0xFFC857), .warningSoft = rgb(0x3E2A24),
                 .danger = rgb(0xFF5C7A), .dangerSoft = rgb(0x4A173C), .neutralSoft = rgb(0x2B1B4F),
                 .favorite = rgb(0xFF4D8D), .coverInk = rgb(0xFFFFFF)};
    t.background = Background::Gradient;
    t.gradientFrom = rgb(0x120A2E);
    t.gradientTo = rgb(0x3A0F4E);
    t.gradientAngle = 90;
    t.soundPack = 2; // arcade
    t.covers = {rgb(0x5B1A8C), rgb(0x8C1A6B), rgb(0x1A3B8C), rgb(0x0F5C73), rgb(0xA8326E), rgb(0x3D1A8C), rgb(0x6B1A4F)};
    return t;
}

ThemeInfo gameBoyTheme()
{
    // Les quatre verts de l'écran de la Game Boy (1989).
    ThemeInfo t;
    t.id = "gameboy";
    t.name = "Game Boy";
    t.palette = {.ground = rgb(0x8BAC0F), .surface = rgb(0x9BBC0F), .surfaceAlt = rgb(0x93B40F), .ink = rgb(0x0F380F),
                 .inkHover = rgb(0x1E4A1E), .body = rgb(0x0F380F), .muted = rgb(0x2A5A2C), .hairline = rgb(0x6F9010),
                 .divider = rgb(0x7FA00F), .dashed = rgb(0x306230), .track = rgb(0x6F9010), .placeholder = rgb(0x7FA00F),
                 .accent = rgb(0x306230), .accentHover = rgb(0x0F380F), .accentSoft = rgb(0x84A50F),
                 .accentInk = rgb(0x0F380F), .onAccent = rgb(0x9BBC0F), .success = rgb(0x0F380F),
                 .successSoft = rgb(0x84A50F), .warning = rgb(0x0F380F), .warningSoft = rgb(0x84A50F),
                 .danger = rgb(0x0F380F), .dangerSoft = rgb(0x84A50F), .neutralSoft = rgb(0x93B40F),
                 .favorite = rgb(0x0F380F), .coverInk = rgb(0x9BBC0F)};
    t.palette.hairline = rgb(0x306230);
    t.soundPack = 1; // 8 bits
    t.covers = {rgb(0x0F380F), rgb(0x306230), rgb(0x1E4A1E)};
    t.font = "themes/PixelifySans-Medium.ttf";
    t.shape = {.round = 0.0f, .border = 3.0f};
    return t;
}

// Les thèmes de la maquette « 10 ambiances ». Chacun a sa police (fichier
// relatif à assets/fonts/, voir fontPath) et sa forme.

ThemeInfo refinedTheme()
{
    // Le Clair, en plus doux : coins plus ronds, police Manrope.
    ThemeInfo t = lightTheme();
    t.id = "raffine";
    t.name = "Clair raffiné";
    t.palette.accent = rgb(0x2B4BE0);
    t.palette.accentHover = rgb(0x1F3BC0);
    t.palette.accentInk = rgb(0x2440C4);
    t.palette.favorite = rgb(0xE03D6B);
    t.font = "themes/Manrope-SemiBold.ttf";
    t.shape = {.round = 1.15f};
    t.covers = {rgb(0x6D3AE0), rgb(0xE0562A), rgb(0x0E9488), rgb(0x2563EB), rgb(0xD97706), rgb(0x059669), rgb(0xC0262D)};
    return t;
}

ThemeInfo neonTheme()
{
    // Bleu nuit presque noir, accent indigo électrique, touches de rose.
    ThemeInfo t;
    t.id = "neon";
    t.name = "Néon";
    t.palette = {.ground = rgb(0x070914), .surface = rgb(0x11152A), .surfaceAlt = rgb(0x171C36), .ink = rgb(0xF4F6FF),
                 .inkHover = rgb(0xC9CFE6), .body = rgb(0xD3D8EC), .muted = rgb(0x9AA3C0), .hairline = rgb(0x232947),
                 .divider = rgb(0x1A1F3A), .dashed = rgb(0x3A4266), .track = rgb(0x2C3354), .placeholder = rgb(0x1D2340),
                 .accent = rgb(0x5563F5), .accentHover = rgb(0x6E7BFF), .accentSoft = rgb(0x1E2350),
                 .accentInk = rgb(0x9DA9FF), .onAccent = rgb(0xFFFFFF), .success = rgb(0x3BD67A),
                 .successSoft = rgb(0x10301F), .warning = rgb(0xFFC857), .warningSoft = rgb(0x3A2E12),
                 .danger = rgb(0xFF5C7A), .dangerSoft = rgb(0x3D1626), .neutralSoft = rgb(0x161B33),
                 .favorite = rgb(0xFF4D8D), .coverInk = rgb(0xFFFFFF)};
    t.background = Background::Gradient;
    t.gradientFrom = rgb(0x0B0E26);
    t.gradientTo = rgb(0x1A0F33);
    t.gradientAngle = 45;
    t.font = "themes/Sora-SemiBold.ttf";
    t.covers = {rgb(0x6D3AE0), rgb(0xE0562A), rgb(0x0E9488), rgb(0x2563EB), rgb(0xD97706), rgb(0x059669), rgb(0xC0262D),
                rgb(0xDB2777)};
    return t;
}

ThemeInfo livingRoomTheme()
{
    // Façon console de salon : noir bleuté, lueur bleue en haut, tout arrondi.
    ThemeInfo t;
    t.id = "salon";
    t.name = "Console de salon";
    t.palette = {.ground = rgb(0x04060C), .surface = rgb(0x0E121D), .surfaceAlt = rgb(0x151A28), .ink = rgb(0xFFFFFF),
                 .inkHover = rgb(0xDCE2F0), .body = rgb(0xD0D6E4), .muted = rgb(0xA7B0C8), .hairline = rgb(0x1E2433),
                 .divider = rgb(0x171C29), .dashed = rgb(0x3A4256), .track = rgb(0x2A3142), .placeholder = rgb(0x1A2030),
                 .accent = rgb(0x3E7BFA), .accentHover = rgb(0x5B8FFF), .accentSoft = rgb(0x13234A),
                 .accentInk = rgb(0x9CC0FF), .onAccent = rgb(0xFFFFFF), .success = rgb(0x3DDC97),
                 .successSoft = rgb(0x0F2E24), .warning = rgb(0xFFC83D), .warningSoft = rgb(0x33290E),
                 .danger = rgb(0xFF6B81), .dangerSoft = rgb(0x3A1822), .neutralSoft = rgb(0x121725),
                 .favorite = rgb(0xFFFFFF), .coverInk = rgb(0xFFFFFF)};
    t.background = Background::Gradient;
    t.gradientFrom = rgb(0x0C1B44);
    t.gradientTo = rgb(0x04060C);
    t.gradientAngle = 90;
    t.font = "themes/Outfit-Medium.ttf";
    t.shape = {.round = 1.35f};
    return t;
}

ThemeInfo retro16Theme()
{
    // Les consoles 16 bits : gris et violet, gros contours, ombres "bloc".
    ThemeInfo t;
    t.id = "seize";
    t.name = "Rétro 16 bits";
    t.palette = {.ground = rgb(0xCFCDD9), .surface = rgb(0xECEBF2), .surfaceAlt = rgb(0xE2E0EA), .ink = rgb(0x2B2840),
                 .inkHover = rgb(0x403C5C), .body = rgb(0x2B2840), .muted = rgb(0x4E4968), .hairline = rgb(0x2B2840),
                 .divider = rgb(0xB7B4C6), .dashed = rgb(0x6E6890), .track = rgb(0xA9A5BC), .placeholder = rgb(0xC2BFD0),
                 .accent = rgb(0x5A3FB8), .accentHover = rgb(0x4A31A0), .accentSoft = rgb(0xDCD3F7),
                 .accentInk = rgb(0x3F2A90), .onAccent = rgb(0xFFFFFF), .success = rgb(0x1E7A3C),
                 .successSoft = rgb(0xD4F0DC), .warning = rgb(0x8A5A00), .warningSoft = rgb(0xFFF0C2),
                 .danger = rgb(0xB3261E), .dangerSoft = rgb(0xF8D7D4), .neutralSoft = rgb(0xDDDBE6),
                 .favorite = rgb(0xD9312B), .coverInk = rgb(0xFFFFFF)};
    t.font = "themes/PixelifySans-Medium.ttf";
    t.soundPack = 1; // 8 bits
    t.shape = {.round = 0.15f, .border = 3.0f, .shadowOffset = 5.0f, .shadowColor = rgb(0x2B2840)};
    t.covers = {rgb(0xD9312B), rgb(0x2E6FD8), rgb(0x1E9E4A), rgb(0xB07D00), rgb(0x5A3FB8), rgb(0x8A4FBF)};
    return t;
}

ThemeInfo arcadeTheme()
{
    // La borne d'arcade : noir, jaune et rouge.
    ThemeInfo t;
    t.id = "arcade";
    t.name = "Arcade";
    t.palette = {.ground = rgb(0x0A0A0A), .surface = rgb(0x151515), .surfaceAlt = rgb(0x1C1C1C), .ink = rgb(0xFFFFFF),
                 .inkHover = rgb(0xE0E0E0), .body = rgb(0xDADADA), .muted = rgb(0xB8B8B8), .hairline = rgb(0x2A2A2A),
                 .divider = rgb(0x202020), .dashed = rgb(0x444444), .track = rgb(0x333333), .placeholder = rgb(0x222222),
                 .accent = rgb(0xFFD600), .accentHover = rgb(0xFFE347), .accentSoft = rgb(0x2E2A0A),
                 .accentInk = rgb(0xFFE45C), .onAccent = rgb(0x0A0A0A), .success = rgb(0x4ADE80),
                 .successSoft = rgb(0x0F2A18), .warning = rgb(0xFFB020), .warningSoft = rgb(0x2E220A),
                 .danger = rgb(0xFF4B3E), .dangerSoft = rgb(0x3A1210), .neutralSoft = rgb(0x1A1A1A),
                 .favorite = rgb(0xE1251B), .coverInk = rgb(0xFFFFFF)};
    t.font = "themes/RussoOne-Regular.ttf";
    t.soundPack = 2; // arcade
    t.shape = {.round = 0.6f, .border = 2.0f};
    t.covers = {rgb(0xE1251B), rgb(0x1D4ED8), rgb(0x059669), rgb(0xD97706), rgb(0x7C3AED), rgb(0x0E7490), rgb(0xBE185D)};
    return t;
}

ThemeInfo cyberTheme()
{
    // Cyberpunk : violet nuit, jaune électrique, angles droits, ombre cyan.
    ThemeInfo t;
    t.id = "cyber";
    t.name = "Cyberpunk";
    t.palette = {.ground = rgb(0x0B0716), .surface = rgb(0x140E24), .surfaceAlt = rgb(0x1B1430), .ink = rgb(0xF2F2F2),
                 .inkHover = rgb(0xFFFFFF), .body = rgb(0xDCD7EC), .muted = rgb(0xAEA8C4), .hairline = rgb(0x5E5913),
                 .divider = rgb(0x2A2140), .dashed = rgb(0x7A7420), .track = rgb(0x33294D), .placeholder = rgb(0x221A38),
                 .accent = rgb(0xFCEE0A), .accentHover = rgb(0xFFF45C), .accentSoft = rgb(0x2E2A10),
                 .accentInk = rgb(0xFCEE0A), .onAccent = rgb(0x0B0716), .success = rgb(0x00F0A0),
                 .successSoft = rgb(0x0A2E26), .warning = rgb(0xFFB020), .warningSoft = rgb(0x2E220A),
                 .danger = rgb(0xFF2A6D), .dangerSoft = rgb(0x3A0F22), .neutralSoft = rgb(0x1A1330),
                 .favorite = rgb(0xFF2A6D), .coverInk = rgb(0xFFFFFF)};
    t.font = "themes/ChakraPetch-SemiBold.ttf";
    t.soundPack = 2; // arcade
    t.shape = {.round = 0.0f, .border = 1.0f, .shadowOffset = 5.0f, .shadowColor = rgb(0x00F0FF, 140)};
    t.covers = {rgb(0xFF2A6D), rgb(0x7B2CBF), rgb(0x00838C), rgb(0x3A0CA3), rgb(0xC9184A), rgb(0x4361EE)};
    return t;
}

ThemeInfo pastelTheme()
{
    // Pastel : rose et lavande, tout rond, boutons "en relief".
    ThemeInfo t;
    t.id = "pastel";
    t.name = "Pastel";
    t.palette = {.ground = rgb(0xFFF4F8), .surface = rgb(0xFFFFFF), .surfaceAlt = rgb(0xFFF0F6), .ink = rgb(0x3B2A4A),
                 .inkHover = rgb(0x52406A), .body = rgb(0x4A3A5A), .muted = rgb(0x6E5A7C), .hairline = rgb(0xF6DDE8),
                 .divider = rgb(0xF8E6EE), .dashed = rgb(0xE2B9CC), .track = rgb(0xEBD3DF), .placeholder = rgb(0xF5E3EC),
                 .accent = rgb(0x8B5CF6), .accentHover = rgb(0x7C3AED), .accentSoft = rgb(0xEDE4FF),
                 .accentInk = rgb(0x5B21B6), .onAccent = rgb(0xFFFFFF), .success = rgb(0x15803D),
                 .successSoft = rgb(0xDCFCE7), .warning = rgb(0x9A5B00), .warningSoft = rgb(0xFEF3C7),
                 .danger = rgb(0xBE185D), .dangerSoft = rgb(0xFCE7F3), .neutralSoft = rgb(0xF8EEF3),
                 .favorite = rgb(0xEC4899), .coverInk = rgb(0xFFFFFF)};
    t.background = Background::Gradient;
    t.gradientFrom = rgb(0xF3EBFF);
    t.gradientTo = rgb(0xFFE9F1);
    t.gradientAngle = 45;
    t.font = "themes/Fredoka-Medium.ttf";
    t.shape = {.round = 1.4f, .border = 2.0f, .shadowOffset = 4.0f, .shadowColor = rgb(0x3B2A4A, 30)};
    t.covers = {rgb(0x8B5CF6), rgb(0xDB2777), rgb(0x2563EB), rgb(0x059669), rgb(0xD97706), rgb(0xE11D48)};
    return t;
}

ThemeInfo terminalTheme()
{
    // Un vieux terminal : texte ambre sur noir, police à chasse fixe.
    ThemeInfo t;
    t.id = "terminal";
    t.name = "Terminal ambre";
    t.palette = {.ground = rgb(0x0A0703), .surface = rgb(0x120D05), .surfaceAlt = rgb(0x1A1307), .ink = rgb(0xFFB000),
                 .inkHover = rgb(0xFFC940), .body = rgb(0xF0A800), .muted = rgb(0xD49A1A), .hairline = rgb(0x5A3E00),
                 .divider = rgb(0x2A1D00), .dashed = rgb(0x7A5500), .track = rgb(0x3D2A00), .placeholder = rgb(0x241900),
                 .accent = rgb(0xFFB000), .accentHover = rgb(0xFFC940), .accentSoft = rgb(0x2E2000),
                 .accentInk = rgb(0xFFC940), .onAccent = rgb(0x0A0703), .success = rgb(0xFFC940),
                 .successSoft = rgb(0x2E2000), .warning = rgb(0xFFD36B), .warningSoft = rgb(0x2E2400),
                 .danger = rgb(0xFF6B3D), .dangerSoft = rgb(0x3A1A0A), .neutralSoft = rgb(0x1A1307),
                 .favorite = rgb(0xFFB000), .coverInk = rgb(0xFFC940)};
    t.font = "themes/IBMPlexMono-Medium.ttf";
    t.soundPack = 1; // 8 bits
    t.shape = {.round = 0.0f, .border = 1.0f};
    t.covers = {rgb(0x3D2600), rgb(0x5C3A00), rgb(0x2A1A00), rgb(0x4A3000)};
    return t;
}

// Tous les thèmes intégrés, dans l'ordre des vignettes.
std::vector<ThemeInfo> builtinThemes()
{
    return {lightTheme(),  refinedTheme(), darkTheme(),  neonTheme(),    oledTheme(),   livingRoomTheme(), synthwaveTheme(),
            cyberTheme(),  arcadeTheme(),  retro16Theme(), gameBoyTheme(), terminalTheme(), pastelTheme()};
}

// --- Fichiers de thème ---------------------------------------------------------

// Les clés d'un fichier .ini et la couleur de la palette qu'elles règlent.
// [C++] "ImU32 Palette::*" est un "pointeur sur membre" : il désigne un
// champ de Palette (pas celui d'une palette précise). palette.*membre
// donne ce champ dans une palette donnée.
struct ColorKey {
    const char* name;
    ImU32 Palette::*member;
};
const ColorKey kKeys[] = {
    {"ground", &Palette::ground},         {"surface", &Palette::surface},       {"surfaceAlt", &Palette::surfaceAlt},
    {"ink", &Palette::ink},               {"inkHover", &Palette::inkHover},     {"body", &Palette::body},
    {"muted", &Palette::muted},           {"hairline", &Palette::hairline},     {"divider", &Palette::divider},
    {"dashed", &Palette::dashed},         {"track", &Palette::track},           {"placeholder", &Palette::placeholder},
    {"accentHover", &Palette::accentHover}, {"accentSoft", &Palette::accentSoft}, {"accentInk", &Palette::accentInk},
    {"onAccent", &Palette::onAccent},     {"success", &Palette::success},       {"successSoft", &Palette::successSoft},
    {"warning", &Palette::warning},       {"warningSoft", &Palette::warningSoft}, {"danger", &Palette::danger},
    {"dangerSoft", &Palette::dangerSoft}, {"neutralSoft", &Palette::neutralSoft}, {"favorite", &Palette::favorite},
    {"coverInk", &Palette::coverInk}};

std::string trim(std::string s)
{
    while (!s.empty() && (s.back() == ' ' || s.back() == '\r' || s.back() == '\t'))
        s.pop_back();
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
        s.erase(s.begin());
    return s;
}

int soundPackFromName(const std::string& name)
{
    if (name == "8bits" || name == "8 bits")
        return 1;
    if (name == "arcade")
        return 2;
    return 0;
}

// Lit un fichier de thème. Renvoie false s'il ne contient rien d'utile.
bool readThemeFile(const fs::path& file, const std::vector<ThemeInfo>& known, ThemeInfo& out)
{
    std::ifstream in(file);
    if (!in)
        return false;
    // D'abord toutes les lignes "clé=valeur" ; "base" doit être connue avant le reste.
    std::vector<std::pair<std::string, std::string>> lines;
    std::string line, base = "clair";
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#' || line[0] == ';')
            continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        std::string key = trim(line.substr(0, eq));
        std::string value = trim(line.substr(eq + 1));
        if (key == "base")
            base = value;
        lines.emplace_back(std::move(key), std::move(value));
    }
    for (const ThemeInfo& t : known)
        if (t.id == base)
            out = t;
    out.id = toUtf8(file.stem());
    out.name = out.id;
    // (L'accent est appliqué à la fin : ses teintes dépendent du fond.)
    std::string accent;
    for (const auto& [key, value] : lines) {
        ImU32 color = 0;
        if (key == "name" && !value.empty())
            out.name = value;
        else if (key == "accent")
            accent = value;
        else if (key == "background")
            out.background = value == "gradient" ? Background::Gradient : value == "image" ? Background::Image : Background::Solid;
        else if (key == "gradientFrom" && parseColor(value, color))
            out.gradientFrom = color;
        else if (key == "gradientTo" && parseColor(value, color))
            out.gradientTo = color;
        else if (key == "gradientAngle")
            out.gradientAngle = std::atoi(value.c_str());
        else if (key == "image" && !value.empty())
            out.image = file.parent_path() / fromUtf8(value);
        else if (key == "imageDim")
            out.imageDim = std::clamp(std::atoi(value.c_str()), 0, 90);
        else if (key == "font" && !value.empty())
            out.font = file.parent_path() / fromUtf8(value);
        else if (key == "sounds")
            out.soundPack = soundPackFromName(value);
        else if (key == "round")
            out.shape.round = std::clamp(std::atoi(value.c_str()), 0, 200) / 100.0f;
        else if (key == "border")
            out.shape.border = static_cast<float>(std::clamp(std::atoi(value.c_str()), 0, 6));
        else if (key == "blockShadow")
            out.shape.shadowOffset = static_cast<float>(std::clamp(std::atoi(value.c_str()), 0, 12));
        else if (key == "shadowColor" && parseColor(value, color))
            out.shape.shadowColor = color;
        else if (key == "covers") {
            out.covers.clear();
            std::istringstream list(value);
            std::string item;
            while (std::getline(list, item, ','))
                if (parseColor(trim(item), color))
                    out.covers.push_back(color);
        } else {
            for (const ColorKey& k : kKeys)
                if (key == k.name && parseColor(value, color))
                    out.palette.*k.member = color; // [C++] le champ désigné par le pointeur sur membre
        }
    }
    if (ImU32 color = 0; parseColor(accent, color)) // [C++17] un "if" avec sa propre variable
        out.palette = withAccent(out.palette, color);
    return !lines.empty();
}

std::vector<ThemeInfo> g_themes = builtinThemes();
ThemeInfo g_active = lightTheme();
fs::path g_dir;

// Chemin d'un fichier du dossier des thèmes (les réglages gardent des
// chemins relatifs : le dossier de données peut être déplacé).
fs::path resolve(const std::string& value)
{
    if (value.empty())
        return {};
    const fs::path p = fromUtf8(value);
    return p.is_absolute() ? p : g_dir / p;
}

// Le contraste entre deux couleurs (1 = aucun, 21 = noir sur blanc).
float contrast(ImU32 a, ImU32 b)
{
    const float la = luminance(a) + 0.05f;
    const float lb = luminance(b) + 0.05f;
    return std::max(la, lb) / std::min(la, lb);
}

// La couleur fg, rapprochée de "toward" juste ce qu'il faut pour atteindre
// le contraste voulu sur le fond bg (texte lisible quel que soit le fond).
ImU32 ensureContrast(ImU32 fg, ImU32 bg, float ratio, ImU32 toward)
{
    for (int step = 0; step <= 10; ++step) {
        const ImU32 c = mix(fg, toward, static_cast<float>(step) / 10.0f);
        if (contrast(c, bg) >= ratio)
            return c;
    }
    return toward;
}

} // namespace

void loadThemes(const fs::path& dir)
{
    g_dir = dir;
    g_themes = builtinThemes();
    std::error_code ec;
    std::vector<fs::path> files;
    for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
        if (it->path().extension() == ".ini")
            files.push_back(it->path());
    std::sort(files.begin(), files.end());
    for (const fs::path& file : files) {
        ThemeInfo t;
        if (!readThemeFile(file, g_themes, t))
            continue;
        // Un fichier qui porte le nom d'un thème intégré le remplace.
        const auto same = std::find_if(g_themes.begin(), g_themes.end(), [&](const ThemeInfo& o) { return o.id == t.id; });
        if (same != g_themes.end())
            *same = t;
        else
            g_themes.push_back(t);
        SDL_Log("Thème chargé : %s (%s)", t.name.c_str(), toUtf8(file.filename()).c_str());
    }
}

const fs::path& themesDir()
{
    return g_dir;
}

const std::vector<ThemeInfo>& themes()
{
    return g_themes;
}

const ThemeInfo& findTheme(const std::string& id)
{
    for (const ThemeInfo& t : g_themes)
        if (t.id == id)
            return t;
    return g_themes.front();
}

const ThemeInfo& active()
{
    return g_active;
}

Palette withAccent(Palette p, ImU32 accent)
{
    const bool dark = luminance(p.ground) < 0.25f;
    p.accent = accent;
    p.accentHover = dark ? mix(accent, White, 0.18f) : mix(accent, kBlack, 0.2f);
    p.accentSoft = mix(p.surface, accent, dark ? 0.24f : 0.11f);
    p.accentInk = dark ? mix(accent, White, 0.6f) : mix(accent, kBlack, 0.5f);
    // Le texte posé sur l'accent : blanc ou presque noir, le plus lisible des deux.
    const ImU32 darkInk = mix(accent, kBlack, 0.85f);
    p.onAccent = contrast(accent, White) >= contrast(accent, darkInk) ? White : darkInk;
    return p;
}

Palette withGround(Palette p, ImU32 g)
{
    const bool dark = luminance(g) < 0.2f;
    const bool wasDark = luminance(p.ground) < 0.25f;
    // Fond foncé sur un thème clair (ou l'inverse) : les textes et les
    // couleurs d'état viennent du thème Sombre (ou Clair), sinon ils seraient
    // illisibles.
    if (dark != wasDark)
        p = (dark ? darkTheme() : lightTheme()).palette;
    const ImU32 toward = dark ? White : kBlack;
    p.ground = g;
    if (dark) {
        p.surface = mix(g, White, 0.07f);
        p.surfaceAlt = mix(g, White, 0.11f);
        p.neutralSoft = mix(g, White, 0.09f);
        p.hairline = mix(g, White, 0.16f);
        p.divider = mix(g, White, 0.11f);
        p.dashed = mix(g, White, 0.3f);
        p.track = mix(g, White, 0.24f);
        p.placeholder = mix(g, White, 0.18f);
    } else {
        p.surface = mix(g, White, 0.78f);
        p.surfaceAlt = mix(g, White, 0.55f);
        p.neutralSoft = mix(g, toward, 0.025f);
        p.hairline = mix(g, toward, 0.08f);
        p.divider = mix(g, toward, 0.05f);
        p.dashed = mix(g, toward, 0.2f);
        p.track = mix(g, toward, 0.14f);
        p.placeholder = mix(g, toward, 0.1f);
    }
    // Les textes restent lisibles, sur le fond comme sur les cartes.
    p.ink = ensureContrast(p.ink, g, 9.0f, toward);
    p.body = ensureContrast(ensureContrast(p.body, p.surface, 6.0f, toward), g, 6.0f, toward);
    p.muted = ensureContrast(ensureContrast(p.muted, p.surface, 3.8f, toward), g, 3.8f, toward);
    // Les fonds teintés suivent les nouvelles cartes.
    p.accentSoft = mix(p.surface, p.accent, dark ? 0.24f : 0.11f);
    p.successSoft = mix(p.surface, p.success, dark ? 0.2f : 0.12f);
    p.warningSoft = mix(p.surface, p.warning, dark ? 0.2f : 0.12f);
    p.dangerSoft = mix(p.surface, p.danger, dark ? 0.2f : 0.1f);
    return p;
}

void applySettings(const Settings& s)
{
    ThemeInfo t = findTheme(s.theme);
    Palette p = t.palette;
    ImU32 a = 0, b = 0;
    switch (s.background) {
    case 1: // une couleur unie
        t.background = Background::Solid;
        if (parseColor(s.groundColor, a))
            p = withGround(p, a);
        break;
    case 2: // un dégradé : les cartes prennent la teinte du milieu
        if (parseColor(s.gradientFrom, a) && parseColor(s.gradientTo, b)) {
            // Comme sur Discord, le dégradé est "accordé" au thème : assombri
            // pour un thème sombre, éclairci pour un thème clair, juste ce
            // qu'il faut pour que le texte reste lisible dessus.
            const bool dark = luminance(p.ground) < 0.25f;
            const ImU32 toward = dark ? kBlack : White;
            float k = 0.0f;
            while (k < 0.85f && (dark ? luminance(mix(mix(a, b, 0.5f), toward, k)) > 0.05f
                                      : luminance(mix(mix(a, b, 0.5f), toward, k)) < 0.55f))
                k += 0.05f;
            t.background = Background::Gradient;
            t.gradientFrom = mix(a, toward, k);
            t.gradientTo = mix(b, toward, k);
            t.gradientAngle = s.gradientAngle;
            p = withGround(p, mix(t.gradientFrom, t.gradientTo, 0.5f));
        }
        break;
    case 3: // une image
        if (!s.backgroundImage.empty()) {
            t.background = Background::Image;
            t.image = resolve(s.backgroundImage);
            t.imageDim = std::clamp(s.backgroundDim, 0, 90);
        }
        break;
    default: // celui du thème
        break;
    }
    if (parseColor(s.accentColor, a))
        p = withAccent(p, a);
    if (!s.uiFont.empty())
        t.font = resolve(s.uiFont);
    else if (!t.font.empty() && t.font.is_relative())
        t.font = paths::base() / "assets" / "fonts" / t.font; // police d'un thème intégré
    t.palette = p;
    g_active = std::move(t);
    setShape(g_active.shape); // (avant setPalette, qui refait le style d'ImGui)
    setPalette(p);
    setCustomFont(g_active.font);
}

ImU32 coverColor(size_t hash)
{
    const std::vector<ImU32>& list = g_active.covers.empty() ? kDefaultCovers : g_active.covers;
    return list[hash % list.size()];
}

void gradientRect(ImDrawList* dl, ImVec2 min, ImVec2 max, ImU32 from, ImU32 to, int angleDeg, float rounding)
{
    // On dessine la forme en blanc, puis on recolore ses sommets selon leur
    // position le long de la direction du dégradé (fonction d'ImGui).
    const int first = dl->VtxBuffer.Size;
    dl->AddRectFilled(min, max, White, rounding);
    const int last = dl->VtxBuffer.Size;
    const float angle = static_cast<float>(angleDeg) * 3.14159265f / 180.0f;
    const ImVec2 dir(std::cos(angle), std::sin(angle));
    const ImVec2 center((min.x + max.x) / 2, (min.y + max.y) / 2);
    // La demi-longueur du rectangle mesurée dans cette direction : le
    // dégradé commence pile sur un coin et finit sur le coin opposé.
    const float half = (std::abs(dir.x) * (max.x - min.x) + std::abs(dir.y) * (max.y - min.y)) / 2;
    const ImVec2 p0(center.x - dir.x * half, center.y - dir.y * half);
    const ImVec2 p1(center.x + dir.x * half, center.y + dir.y * half);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, first, last, p0, p1, from, to);
}

void drawBackground(ImDrawList* dl, ImVec2 min, ImVec2 max, const Covers& covers)
{
    const ThemeInfo& t = g_active;
    dl->AddRectFilled(min, max, Ground);
    if (t.background == Background::Gradient) {
        gradientRect(dl, min, max, t.gradientFrom, t.gradientTo, t.gradientAngle);
    } else if (t.background == Background::Image) {
        // L'image remplit la fenêtre, puis un voile de la couleur du fond la
        // calme pour que le texte reste lisible.
        if (covers.drawImage(dl, min, max, toUtf8(t.image), 0.0f, 2560))
            dl->AddRectFilled(min, max, withAlpha(Ground, t.imageDim * 255 / 100));
    }
}

bool parseColor(const std::string& text, ImU32& out)
{
    std::string hex = text;
    if (!hex.empty() && hex[0] == '#')
        hex.erase(0, 1);
    if (hex.size() != 6 || hex.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        return false;
    out = rgb(static_cast<unsigned>(std::stoul(hex, nullptr, 16)));
    return true;
}

std::string formatColor(ImU32 color)
{
    char text[8];
    std::snprintf(text, sizeof(text), "#%02X%02X%02X", (color >> IM_COL32_R_SHIFT) & 0xFF, (color >> IM_COL32_G_SHIFT) & 0xFF,
                  (color >> IM_COL32_B_SHIFT) & 0xFF);
    return text;
}

} // namespace theme
