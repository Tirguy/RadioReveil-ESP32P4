#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/ReveilSonore.cpp"
#include "ReveilSonore.h"

#include "LecteurSendspin.h"
#include "SonReveil.h"

namespace {

// Intervalle entre deux évaluations : suffisant pour une montée de volume fluide.
// Une valeur plus faible multiplierait les messages de volume envoyés à Music Assistant.
constexpr uint32_t INTERVALLE_REVEIL_MS = 200;

SonReveil sonReveil;
uint8_t alarmeSonore = 0;     // Alarme qui a lancé le son.
uint8_t volumeAvantAlarme = 0; // Restauré à la fin de l'alarme.

} // Espace de noms privé.

void actualiserReveilSonore(uint8_t alarmesActives, MusiqueMA &musique)
{
    static uint32_t derniereEvaluation = 0;
    const uint32_t maintenant = millis();
    if (maintenant - derniereEvaluation < INTERVALLE_REVEIL_MS) return;
    derniereEvaluation = maintenant;

    // Si plusieurs alarmes sonnent, la première détermine la musique.
    if (sonReveil.etat() == EtatSonReveil::Silence && alarmesActives != 0) {
        alarmeSonore = 0;
        while ((alarmesActives & (1U << alarmeSonore)) == 0) ++alarmeSonore;
    }
    const MusiqueAlarme &choix = musique.alarme(alarmeSonore);
    const EtatLecteurSendspin lecteur = LecteurSendspin::etat();
    const bool musiquePrete = choix.uri[0] != '\0' && musique.configuree() && lecteur.connecte;
    const ActionsSonReveil actions = sonReveil.actualiser(
        alarmesActives != 0, musiquePrete, LecteurSendspin::fluxRecent(), maintenant);

    if (actions.demarrer) volumeAvantAlarme = LecteurSendspin::volume();
    if (sonReveil.etat() != EtatSonReveil::Silence) {
        const uint8_t volume = sonReveil.volume(choix.volume, choix.monteeSecondes, maintenant);
        if (actions.demarrer || volume != LecteurSendspin::volume()) {
            LecteurSendspin::definirVolume(volume);
        }
    }
    if (actions.demanderMusique && !musique.jouer(choix.uri, lecteur.identifiant)) {
        Serial.println("Erreur : demande de musique impossible, le son local prendra le relais.");
    }
    LecteurSendspin::activerSecours(sonReveil.etat() == EtatSonReveil::Secours);
    if (actions.terminer) {
        if (actions.arreterMusique && !musique.arreter(lecteur.identifiant)) {
            Serial.println("Erreur : demande d'arret de la musique impossible.");
        }
        LecteurSendspin::definirVolume(volumeAvantAlarme);
    }
}
