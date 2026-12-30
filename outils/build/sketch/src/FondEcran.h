#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/FondEcran.h"
#pragma once

#include <Arduino.h>

// Fond de l'écran principal : images JPEG choisies selon la météo, prises sur une URL
// (prioritaire) ou sur la carte microSD. Téléchargement et décodage (JPEG progressif
// compris) se font dans une tâche séparée.
namespace FondEcran {

// Monte la carte SD et démarre la tâche ; à appeler après Tiny.begin().
bool commencer();

// Demande le fond correspondant à une condition météo HA ("" si inconnue).
void demander(const String &condition);

// URL d'un dossier ou d'une image ("" : carte SD seule). Le certificat HA sert aux
// images hébergées par Home Assistant.
void definirSource(const String &url, const String &adresseHA, const String &certificatHA);

// Retourne vrai quand le fond doit changer. image : 640 x 480 pixels RGB565,
// ou nullptr pour revenir au fond uni. L'image reste valable jusqu'au changement suivant.
bool recuperer(const uint16_t *&image);

} // namespace FondEcran
