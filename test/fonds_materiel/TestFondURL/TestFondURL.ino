// Test matériel des fonds d'écran : URL prioritaire, repli sur la carte SD.
// Lancé par ../lancer.sh ; la configuration Wi-Fi est celle enregistrée par le firmware.
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WirelessTagTiny.h>
#include <WirelessTagWiFi.h>

#include "FondEcran.cpp"
#include "EffacementConfiguration.h"
#include "reglages_test.h"
#if __has_include("wifi_prive.h")
#include "wifi_prive.h"
#else
#define WIFI_SSID ""
#define WIFI_MOT_DE_PASSE ""
#endif

void connecterWifi()
{
    String ssid = WIFI_SSID;
    String cle = WIFI_MOT_DE_PASSE;
    Preferences stockage;
    WifiEnregistre wifi = {};
    if (stockage.begin("radioreveil", true) &&
        stockage.getBytes("wifi", &wifi, sizeof(wifi)) == sizeof(wifi) && wifiEnregistreValide(wifi)) {
        ssid = wifi.ssid;
        cle = wifi.cle;
    }
    stockage.end();
    TinyWiFi::prepare();
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(ssid.c_str(), cle.c_str());
    const uint32_t debut = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - debut < 20000) delay(200);
    Serial.println(WiFi.status() == WL_CONNECTED ? "Wi-Fi connecte" : "ECHEC Wi-Fi");
    // La tâche attend une heure valide avant d'utiliser le réseau.
    configTime(0, 0, "pool.ntp.org");
    while (time(nullptr) < 1700000000 && millis() - debut < 40000) delay(200);
}

// Attend le fond suivant et affiche la couleur du premier pixel (assombrie à 55 %).
void attendreFond(const char *etape)
{
    const uint16_t *image = nullptr;
    const uint32_t debut = millis();
    while (!FondEcran::recuperer(image)) {
        if (millis() - debut > 20000) {
            Serial.printf("%s : aucun changement\n", etape);
            return;
        }
        delay(20);
    }
    if (!image) {
        Serial.printf("%s : fond uni\n", etape);
        return;
    }
    const uint16_t p = image[0];
    Serial.printf("%s : pixel R=%u V=%u B=%u\n", etape,
                  (p >> 11) << 3, ((p >> 5) & 0x3F) << 2, (p & 0x1F) << 3);
}

void setup()
{
    Serial.begin(115200);
    delay(1500);
    Tiny.begin();
    connecterWifi();
    const String dossier = String(URL_TEST) + "/fonds";
    FondEcran::commencer();
    attendreFond("0 SD inconnu (trop grande attendue)");
    FondEcran::demander("sunny");
    attendreFond("1 SD sunny sans URL");
    FondEcran::definirSource(dossier, "", "");
    attendreFond("2 URL sunny (rouge)");
    FondEcran::demander("rainy");
    attendreFond("3 SD rainy car absente de l'URL");
    FondEcran::demander("exceptional");
    attendreFond("4 URL inconnu (vert)");
    FondEcran::definirSource(String(URL_TEST) + "/photo.jpg", "", "");
    attendreFond("5 URL image unique (bleu)");
    FondEcran::demander("rainy");
    attendreFond("6 image unique prioritaire sur la SD (bleu)");
    FondEcran::definirSource("", "", "");
    attendreFond("7 retour SD rainy");
    Serial.printf("PSRAM libre : %u o\n", static_cast<unsigned>(ESP.getFreePsram()));
    Serial.println("FIN");
}

void loop()
{
    delay(1000);
}
