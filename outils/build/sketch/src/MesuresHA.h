#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/MesuresHA.h"
#pragma once

#include "EntitesHA.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

class CacheMesureHA {
public:
    void actualiser(const std::string &valeur, uint32_t maintenant)
    {
        valeur_ = valeur;
        date_ = maintenant;
        disponible_ = true;
    }

    bool expirer(uint32_t maintenant, uint32_t validite)
    {
        if (!disponible_ || maintenant - date_ < validite) return false;
        valeur_.clear();
        disponible_ = false;
        return true;
    }

    const std::string &valeur() const { return valeur_; }

private:
    // Chaîne vide tant qu'aucune mesure valide n'a été reçue.
    std::string valeur_;
    // Date en millisecondes de la dernière lecture réussie, compatible avec le débordement de millis().
    uint32_t date_ = 0;
    // Distingue une mesure reçue à millis() == 0 d'un cache encore vide.
    bool disponible_ = false;
};

struct TemperatureHA {
    double valeur = 0;
    std::string unite;
};

enum class ErreurMesureHA {
    Aucune, Interrompu, FormatInvalide, TropGrande, Indisponible, UniteInvalide
};

ErreurMesureHA lireTemperatureHA(LireOctetHA lire, void *contexte, TemperatureHA &temperature);
ErreurMesureHA lireMeteoHA(LireOctetHA lire, void *contexte, std::string &condition);
const char *symboleMeteoHA(const std::string &condition);
// Nom français (sans accents) d'une condition météo HA.
const char *libelleMeteoHA(const std::string &condition);

// Aujourd'hui et les 5 jours suivants : ce qui tient sur l'écran en lignes lisibles.
constexpr size_t NOMBRE_JOURS_PREVISION = 6;

struct PrevisionJour {
    // Date locale AAAAMMJJ, pour regrouper et trier les prévisions.
    int32_t date = 0;
    // Jour de la semaine : 0 = dimanche.
    uint8_t jourSemaine = 0;
    std::string condition;
    // Températures dans l'unité de HA ; NAN si HA ne les fournit pas.
    float mini = NAN;
    float maxi = NAN;
};

// Type demandé au service weather.get_forecasts, selon ce que propose l'intégration.
enum class TypePrevision : uint8_t { Quotidienne, DeuxFoisParJour, Horaire };

// Lit la réponse de weather.get_forecasts et la résume par jour à partir d'aujourd'hui.
ErreurMesureHA lirePrevisionsHA(LireOctetHA lire, void *contexte, TypePrevision type,
                                time_t maintenant, std::vector<PrevisionJour> &jours);
