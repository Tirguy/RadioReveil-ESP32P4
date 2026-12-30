#pragma once

#include <Arduino.h>

// Fonctions HTML communes aux fichiers du portail.
void ajouterJeton(String &page, const String &jeton);
void ajouterTexteHtml(String &page, const String &texte);
