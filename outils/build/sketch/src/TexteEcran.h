#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/TexteEcran.h"
#pragma once

#include <string>

// Les polices Montserrat fournies par LVGL ne contiennent que l'ASCII :
// les lettres accentuées d'un titre sont remplacées, les autres signes deviennent '?'.
inline std::string texteAscii(const char *utf8)
{
    // Remplacements des caractères U+00C0 à U+00FF, dans l'ordre Unicode.
    static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    std::string sortie;
    for (const unsigned char *c = reinterpret_cast<const unsigned char *>(utf8); *c != 0; ++c) {
        if (*c < 0x80) {
            sortie += static_cast<char>(*c);
        } else if (*c == 0xC3 && c[1] >= 0x80 && c[1] <= 0xBF) {
            sortie += latin[*++c - 0x80];
        } else if (*c >= 0xC0) {
            // Un seul '?' pour tout le caractère : ses octets de suite sont ignorés.
            sortie += '?';
            while ((c[1] & 0xC0) == 0x80) ++c;
        }
    }
    return sortie;
}
