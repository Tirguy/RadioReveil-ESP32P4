#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/PagesEcran.h"
#pragma once

#include <Arduino.h>
#include <lvgl.h>

#include "IntegrationHA.h"
#include "MusiqueMA.h"

// Barre de boutons de l'horloge et pages ouvertes par ces boutons :
// Menu (réglages rapides), Radios (Music Assistant) et Caméras (Home Assistant).

namespace PagesEcran {

struct Contexte {
    IntegrationHA *integration;
    MusiqueMA *musique;
    uint8_t (*luminosite)();
    // « enregistrer » vaut false pendant le glissement du doigt, pour épargner la mémoire.
    void (*definirLuminosite)(uint8_t pourcentage, bool enregistrer);
    String (*informationsPortail)();
};

// Ajoute la barre de boutons en bas de l'écran de l'horloge.
void creer(lv_obj_t *horloge, const Contexte &contexte);
// Rend l'icône météo de l'horloge tactile : elle ouvre les prévisions.
void associerMeteo(lv_obj_t *icone);
// À appeler dans la boucle principale. Une alarme qui démarre ramène à l'horloge.
void actualiser(bool alarmeSonne);

} // namespace PagesEcran
