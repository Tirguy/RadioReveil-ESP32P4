#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/CamerasHA.h"
#pragma once

#include <Arduino.h>

#include "IntegrationHA.h"
#include "MosaiqueCameras.h"

// Récupère les images des caméras de Home Assistant et les décode (JPEG matériel du P4).
// Une tâche dédiée télécharge les images à tour de rôle ; l'écran les recopie ensuite.
// Toutes les fonctions s'appellent depuis la boucle principale.

namespace CamerasHA {

// Commence à afficher les caméras de la configuration. Retourne leur nombre (0 à 4) ;
// 0 si aucune n'est choisie, ou si la mémoire manque (voir erreur()).
uint8_t demarrer(const ParametresHA &configuration);
// Arrête les téléchargements (à la fermeture de la page).
void arreter();
// Si une nouvelle image est prête, la copie à l'emplacement de sa caméra dans
// « mosaique » (640 x 480 pixels : les vignettes s'y suivent) et indique son numéro.
bool recupererImage(uint8_t &index, uint16_t *mosaique);
// Dernier état de la caméra « index » : chaîne vide quand tout va bien.
String message(uint8_t index);
// Raison d'un échec de demarrer().
const char *erreur();

} // namespace CamerasHA
