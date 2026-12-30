#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/EffacementConfiguration.h"
#pragma once

#include "Alarmes.h"
#include <cstdio>
#include <cstring>

enum class ConfigurationAEffacer { Wifi, HomeAssistantEtMqtt, Alarmes, MusicAssistant };

struct WifiEnregistre {
    uint8_t version;
    char ssid[33];
    char cle[64];
};

inline bool wifiEnregistreValide(const WifiEnregistre &wifi)
{
    return wifi.version == 1 &&
           std::memchr(wifi.ssid, '\0', sizeof(wifi.ssid)) != nullptr &&
           std::memchr(wifi.cle, '\0', sizeof(wifi.cle)) != nullptr &&
           (wifi.ssid[0] != '\0' || wifi.cle[0] == '\0');
}

template <typename Stockage>
bool effacerConfiguration(Stockage &stockage, ConfigurationAEffacer choix)
{
    if (choix == ConfigurationAEffacer::Wifi) {
        // Le SSID vide empêche la reprise des identifiants compilés après redémarrage.
        const WifiEnregistre vide = {1, {}, {}};
        return stockage.putBytes("wifi", &vide, sizeof(vide)) == sizeof(vide);
    }

    if (choix == ConfigurationAEffacer::HomeAssistantEtMqtt) {
        if (stockage.isKey("ha_config") && !stockage.remove("ha_config")) return false;
        if (stockage.isKey("mqtt_config") && !stockage.remove("mqtt_config")) return false;
        return true;
    }

    const bool alarmes = choix == ConfigurationAEffacer::Alarmes;
    if (!alarmes && choix != ConfigurationAEffacer::MusicAssistant) return false;
    if (!alarmes) {
        if (stockage.isKey("ma_url") && !stockage.remove("ma_url")) return false;
        if (stockage.isKey("ma_jeton") && !stockage.remove("ma_jeton")) return false;
    }
    if (alarmes && stockage.isKey("vacances") && !stockage.remove("vacances")) return false;
    for (uint8_t i = 0; i < NOMBRE_ALARMES; ++i) {
        char cle[8];
        // La musique choisie disparaît avec l'alarme comme avec Music Assistant.
        std::snprintf(cle, sizeof(cle), "ma_a%u", static_cast<unsigned>(i));
        if (stockage.isKey(cle) && !stockage.remove(cle)) return false;
        if (!alarmes) continue;
        std::snprintf(cle, sizeof(cle), "a%u", static_cast<unsigned>(i));
        if (stockage.isKey(cle) && !stockage.remove(cle)) return false;
        std::snprintf(cle, sizeof(cle), "j%u", static_cast<unsigned>(i));
        if (stockage.isKey(cle) && !stockage.remove(cle)) return false;
    }
    return true;
}
