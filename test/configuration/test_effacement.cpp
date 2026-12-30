#include "../../RadioReveil/src/EffacementConfiguration.h"

#include <cassert>
#include <cstring>
#include <map>
#include <string>
#include <vector>

struct StockageTest {
    std::map<std::string, std::vector<unsigned char>> donnees;
    std::string echec;
    bool isKey(const char *cle) { return donnees.count(cle) != 0; }
    bool remove(const char *cle)
    {
        return echec != cle && donnees.erase(cle) == 1;
    }
    size_t putBytes(const char *cle, const void *valeur, size_t taille)
    {
        if (echec == cle) return 0;
        const auto *debut = static_cast<const unsigned char *>(valeur);
        donnees[cle] = std::vector<unsigned char>(debut, debut + taille);
        return taille;
    }
};

int main()
{
    StockageTest stockage;
    stockage.donnees["wifi"] = {1, 2, 3};
    stockage.donnees["ha_config"] = {1};
    stockage.donnees["mqtt_config"] = {2};
    stockage.donnees["a0"] = {3};
    stockage.donnees["j0"] = {4};
    stockage.donnees["a7"] = {5};
    stockage.donnees["autre"] = {6};

    assert(effacerConfiguration(stockage, ConfigurationAEffacer::Wifi));
    WifiEnregistre wifi;
    assert(stockage.donnees["wifi"].size() == sizeof(wifi));
    std::memcpy(&wifi, stockage.donnees["wifi"].data(), sizeof(wifi));
    assert(wifiEnregistreValide(wifi) && wifi.ssid[0] == '\0' && wifi.cle[0] == '\0');
    assert(stockage.isKey("ha_config") && stockage.isKey("a0"));
    wifi.cle[0] = 'x';
    assert(!wifiEnregistreValide(wifi));

    stockage.echec = "mqtt_config";
    assert(!effacerConfiguration(stockage, ConfigurationAEffacer::HomeAssistantEtMqtt));
    assert(!stockage.isKey("ha_config") && stockage.isKey("mqtt_config"));
    stockage.echec.clear();
    assert(effacerConfiguration(stockage, ConfigurationAEffacer::HomeAssistantEtMqtt));
    assert(!stockage.isKey("mqtt_config") && stockage.isKey("a0"));

    stockage.echec = "a7";
    assert(!effacerConfiguration(stockage, ConfigurationAEffacer::Alarmes));
    assert(!stockage.isKey("a0") && !stockage.isKey("j0") && stockage.isKey("a7"));
    stockage.echec.clear();
    assert(effacerConfiguration(stockage, ConfigurationAEffacer::Alarmes));
    assert(!stockage.isKey("a7") && stockage.isKey("autre") && stockage.isKey("wifi"));
    assert(effacerConfiguration(stockage, ConfigurationAEffacer::Alarmes));

    stockage.donnees["ma_url"] = {1};
    stockage.donnees["ma_jeton"] = {2};
    stockage.donnees["ma_a7"] = {3};
    stockage.donnees["a0"] = {4};
    assert(effacerConfiguration(stockage, ConfigurationAEffacer::MusicAssistant));
    assert(!stockage.isKey("ma_url") && !stockage.isKey("ma_jeton") && !stockage.isKey("ma_a7"));
    assert(stockage.isKey("a0"));
    stockage.donnees["ma_url"] = {1};
    stockage.donnees["ma_a0"] = {2};
    stockage.donnees["vacances"] = {1};
    assert(effacerConfiguration(stockage, ConfigurationAEffacer::Alarmes));
    assert(!stockage.isKey("vacances"));
    assert(!stockage.isKey("ma_a0") && !stockage.isKey("a0") && stockage.isKey("ma_url"));

    stockage.echec = "wifi";
    assert(!effacerConfiguration(stockage, ConfigurationAEffacer::Wifi));
    assert(!effacerConfiguration(stockage, static_cast<ConfigurationAEffacer>(99)));
}
