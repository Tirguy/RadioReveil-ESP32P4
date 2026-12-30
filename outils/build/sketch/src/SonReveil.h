#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/SonReveil.h"
#pragma once

#include <stdint.h>

// Automate du son de réveil, sans dépendance matérielle pour pouvoir le tester sur PC.
// Il garantit qu'une alarme fait du bruit même si Music Assistant ne répond pas.

// Temps laissé à Music Assistant pour envoyer le son avant le secours ; 10 à 30 s conviennent.
constexpr uint32_t DELAI_DEMARRAGE_MUSIQUE_MS = 15000;
// Coupure du flux tolérée pendant l'alarme (changement de morceau) avant le secours.
constexpr uint32_t DELAI_COUPURE_MUSIQUE_MS = 10000;
// Volume de départ de la montée progressive (0 à 100) ; 0 débuterait dans un silence total.
constexpr uint8_t VOLUME_DEPART_MONTEE = 10;

enum class EtatSonReveil : uint8_t { Silence, AttenteMusique, Musique, Secours };

// Actions à exécuter par l'appelant après chaque mise à jour.
struct ActionsSonReveil {
    bool demarrer = false;        // Une alarme vient de commencer.
    bool demanderMusique = false; // Envoyer la demande de lecture à Music Assistant.
    bool terminer = false;        // L'alarme est arrêtée ou reportée.
    bool arreterMusique = false;  // Demander l'arrêt de la lecture à Music Assistant.
};

class SonReveil {
public:
    ActionsSonReveil actualiser(bool alarmeActive, bool musiquePrete, bool fluxRecent,
                                uint32_t maintenantMs)
    {
        ActionsSonReveil actions;
        if (!alarmeActive) {
            if (etat_ != EtatSonReveil::Silence) {
                actions.terminer = true;
                actions.arreterMusique = musiqueDemandee_;
                etat_ = EtatSonReveil::Silence;
                musiqueDemandee_ = false;
            }
            return actions;
        }
        switch (etat_) {
        case EtatSonReveil::Silence:
            actions.demarrer = true;
            debutMs_ = maintenantMs;
            repereMs_ = maintenantMs;
            if (musiquePrete) {
                actions.demanderMusique = true;
                musiqueDemandee_ = true;
                etat_ = EtatSonReveil::AttenteMusique;
            } else {
                etat_ = EtatSonReveil::Secours;
            }
            break;
        case EtatSonReveil::AttenteMusique:
            // Un flux déjà en cours avant l'alarme ne prouve pas que la demande a abouti :
            // on attend au moins une seconde avant de le prendre en compte.
            if (fluxRecent && maintenantMs - repereMs_ >= 1000) {
                etat_ = EtatSonReveil::Musique;
                repereMs_ = maintenantMs;
            } else if (maintenantMs - repereMs_ >= DELAI_DEMARRAGE_MUSIQUE_MS) {
                etat_ = EtatSonReveil::Secours;
            }
            break;
        case EtatSonReveil::Musique:
            if (fluxRecent) {
                repereMs_ = maintenantMs;
            } else if (maintenantMs - repereMs_ >= DELAI_COUPURE_MUSIQUE_MS) {
                etat_ = EtatSonReveil::Secours;
            }
            break;
        case EtatSonReveil::Secours:
            // La musique arrivée en retard remplace le son de secours.
            if (musiqueDemandee_ && fluxRecent) {
                etat_ = EtatSonReveil::Musique;
                repereMs_ = maintenantMs;
            }
            break;
        }
        return actions;
    }

    EtatSonReveil etat() const { return etat_; }

    // Volume à appliquer : montée linéaire jusqu'au volume visé ; durée 0 = immédiat.
    uint8_t volume(uint8_t vise, uint16_t monteeSecondes, uint32_t maintenantMs) const
    {
        const uint32_t dureeMs = static_cast<uint32_t>(monteeSecondes) * 1000U;
        const uint32_t ecoule = maintenantMs - debutMs_;
        if (dureeMs == 0 || ecoule >= dureeMs || vise <= VOLUME_DEPART_MONTEE) return vise;
        return static_cast<uint8_t>(VOLUME_DEPART_MONTEE +
            static_cast<uint64_t>(vise - VOLUME_DEPART_MONTEE) * ecoule / dureeMs);
    }

private:
    EtatSonReveil etat_ = EtatSonReveil::Silence;
    bool musiqueDemandee_ = false;
    uint32_t debutMs_ = 0;  // Début de l'alarme, pour la montée du volume.
    uint32_t repereMs_ = 0; // Début d'attente ou dernier flux reçu.
};
