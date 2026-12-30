#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/HorlogeEcran.h"
#pragma once

#include <stddef.h>
#include <time.h>

// Les secondes ne sont affichées qu'en mode DEBUG.
// Retourne faux si le tampon ne permet pas de contenir l'heure et son terminateur.
inline bool formaterHeureEcran(char *texte, size_t taille, const tm &heure, bool modeDebug)
{
    return strftime(texte, taille, modeDebug ? "%H:%M:%S" : "%H:%M", &heure) != 0;
}
