#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/PortailOutils.h"
#pragma once

#include <Arduino.h>

// Fonctions HTML communes aux fichiers du portail.
void ajouterJeton(String &page, const String &jeton);
void ajouterTexteHtml(String &page, const String &texte);
