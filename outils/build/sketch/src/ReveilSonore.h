#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/ReveilSonore.h"
#pragma once

#include "Alarmes.h"
#include "MusiqueMA.h"

// Fait le lien entre les alarmes, Music Assistant et la sortie audio.
// À appeler depuis la boucle principale, après LecteurSendspin::actualiser().
void actualiserReveilSonore(uint8_t alarmesActives, MusiqueMA &musique);
