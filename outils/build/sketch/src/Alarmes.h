#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/Alarmes.h"
#pragma once

#include <stdint.h>
#include <time.h>

// Huit alarmes indépendantes ; bit 0 = dimanche, bit 6 = samedi.
constexpr uint8_t NOMBRE_ALARMES = 8;

struct ConfigurationAlarme {
    bool active;
    uint8_t heure;
    uint8_t minute;
    uint8_t jours;
    uint8_t reportMinutes;
};

class Alarmes {
public:
    Alarmes();

    static bool configurationValide(const ConfigurationAlarme &configuration);
    const ConfigurationAlarme &configuration(uint8_t index) const;
    bool configurer(uint8_t index, const ConfigurationAlarme &configuration);
    void restaurerDernierJour(uint8_t index, int32_t jour);
    int32_t dernierJour(uint8_t index) const;
    uint8_t actualiser(const tm &heureLocale, uint32_t maintenantMs);
    uint8_t actives() const;
    bool arreter(uint8_t index);
    bool reporter(uint8_t index, uint32_t maintenantMs);
    // Mode vacances : aucune alarme ne sonne, mais leurs réglages restent intacts.
    void definirVacances(bool vacances);
    bool vacances() const;

private:
    ConfigurationAlarme configurations_[NOMBRE_ALARMES];
    int32_t derniersJours_[NOMBRE_ALARMES];
    uint32_t debutReports_[NOMBRE_ALARMES];
    uint32_t dureeReportsMs_[NOMBRE_ALARMES];
    uint8_t actives_;
    uint8_t reportees_;
    bool vacances_; // false au départ ; true suspend tous les déclenchements.
};
