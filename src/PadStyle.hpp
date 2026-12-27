#pragma once
// PadStyle : la marque d'une manette, pour dessiner ses boutons comme ils
// sont vraiment écrits dessus. Le bouton du bas est « A » sur une manette
// Xbox, « Croix » sur une PlayStation et « B » sur une Nintendo.

enum class PadStyle { Xbox, PlayStation, Nintendo };

// Les quatre boutons de face, par leur POSITION.
enum class PadFace { South, East, West, North };

// Le nom écrit sur ce bouton : "A", "Croix", "B"...
inline const char* padFaceName(PadStyle style, PadFace face)
{
    static const char* const xbox[] = {"A", "B", "X", "Y"};
    static const char* const playstation[] = {"Croix", "Rond", "Carré", "Triangle"};
    static const char* const nintendo[] = {"B", "A", "Y", "X"};
    const int i = static_cast<int>(face);
    return style == PadStyle::PlayStation ? playstation[i] : style == PadStyle::Nintendo ? nintendo[i] : xbox[i];
}
