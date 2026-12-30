#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/Alarmes.cpp"
#include "Alarmes.h"

Alarmes::Alarmes() : configurations_{}, derniersJours_{}, debutReports_{},
                     dureeReportsMs_{}, actives_(0), reportees_(0), vacances_(false)
{
    for (uint8_t i = 0; i < NOMBRE_ALARMES; ++i) {
        configurations_[i] = {false, 7, 0, 0, 10};
        derniersJours_[i] = -1;
    }
}

bool Alarmes::configurationValide(const ConfigurationAlarme &configuration)
{
    return configuration.heure < 24 && configuration.minute < 60 &&
           (configuration.jours & 0x80) == 0 &&
           (!configuration.active || configuration.jours != 0) &&
           configuration.reportMinutes >= 1 && configuration.reportMinutes <= 120;
}

const ConfigurationAlarme &Alarmes::configuration(uint8_t index) const
{
    return configurations_[index];
}

bool Alarmes::configurer(uint8_t index, const ConfigurationAlarme &configuration)
{
    if (index >= NOMBRE_ALARMES || !configurationValide(configuration)) {
        return false;
    }
    const ConfigurationAlarme &precedente = configurations_[index];
    if (configuration.heure != precedente.heure || configuration.minute != precedente.minute ||
        configuration.jours != precedente.jours || (configuration.active && !precedente.active)) {
        derniersJours_[index] = -1;
    }
    configurations_[index] = configuration;
    if (!configuration.active) {
        const uint8_t masque = static_cast<uint8_t>(1U << index);
        actives_ &= static_cast<uint8_t>(~masque);
        reportees_ &= static_cast<uint8_t>(~masque);
    }
    return true;
}

void Alarmes::restaurerDernierJour(uint8_t index, int32_t jour)
{
    if (index < NOMBRE_ALARMES) {
        derniersJours_[index] = jour;
    }
}

int32_t Alarmes::dernierJour(uint8_t index) const
{
    return derniersJours_[index];
}

uint8_t Alarmes::actualiser(const tm &heureLocale, uint32_t maintenantMs)
{
    uint8_t declenchees = 0;
    const int32_t jour = (heureLocale.tm_year + 1900) * 1000 + heureLocale.tm_yday;
    for (uint8_t i = 0; i < NOMBRE_ALARMES; ++i) {
        const uint8_t masque = static_cast<uint8_t>(1U << i);
        const ConfigurationAlarme &alarme = configurations_[i];

        if ((reportees_ & masque) != 0 &&
            maintenantMs - debutReports_[i] >= dureeReportsMs_[i]) {
            reportees_ &= static_cast<uint8_t>(~masque);
            actives_ |= masque;
        }

        if (alarme.active && heureLocale.tm_wday >= 0 && heureLocale.tm_wday <= 6 &&
            (alarme.jours & (1U << heureLocale.tm_wday)) != 0 &&
            heureLocale.tm_hour == alarme.heure &&
            heureLocale.tm_min == alarme.minute &&
            derniersJours_[i] != jour) {
            derniersJours_[i] = jour;
            // En vacances, l'horaire est consommé sans sonner : quitter ce mode
            // pendant la même minute ne déclenche donc pas l'alarme en retard.
            if (vacances_) continue;
            reportees_ &= static_cast<uint8_t>(~masque);
            actives_ |= masque;
            declenchees |= masque;
        }
    }
    return declenchees;
}

void Alarmes::definirVacances(bool vacances)
{
    vacances_ = vacances;
    if (vacances) {
        // Coupe aussi l'alarme en cours et annule les reports en attente.
        actives_ = 0;
        reportees_ = 0;
    }
}

bool Alarmes::vacances() const
{
    return vacances_;
}

uint8_t Alarmes::actives() const
{
    return actives_;
}

bool Alarmes::arreter(uint8_t index)
{
    if (index >= NOMBRE_ALARMES || (actives_ & (1U << index)) == 0) {
        return false;
    }
    actives_ &= static_cast<uint8_t>(~(1U << index));
    return true;
}

bool Alarmes::reporter(uint8_t index, uint32_t maintenantMs)
{
    if (!arreter(index)) {
        return false;
    }
    // Utilise le temps écoulé, indépendant d'une éventuelle correction NTP.
    debutReports_[index] = maintenantMs;
    dureeReportsMs_[index] = static_cast<uint32_t>(configurations_[index].reportMinutes) * 60000U;
    reportees_ |= static_cast<uint8_t>(1U << index);
    return true;
}
