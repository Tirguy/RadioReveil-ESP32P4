// Test sur la carte de la récupération et du décodage des images de caméras.
// Voir faux_ha.py et lancer.sh. Aucun affichage : les résultats sont sur le port série.
// La configuration Wi-Fi est celle enregistrée par le firmware (ou wifi_prive.h).

#include <Preferences.h>
#include <WiFi.h>
#include <WirelessTagWiFi.h>
#include <esp_heap_caps.h>

#include "CamerasHA.cpp"
#include "EffacementConfiguration.h"
#include "reglages_test.h"
#if __has_include("wifi_prive.h")
#include "wifi_prive.h"
#else
#define WIFI_SSID ""
#define WIFI_MOT_DE_PASSE ""
#endif

uint16_t *mosaique = nullptr;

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
}

// Écart entre deux couleurs RGB565, le JPEG n'étant pas exact au bit près.
int distance(uint16_t a, uint16_t b)
{
    return abs((a >> 11) - (b >> 11)) + abs(((a >> 5) & 63) - ((b >> 5) & 63)) / 2 +
           abs((a & 31) - (b & 31));
}

// Reçoit les images pendant « duree » millisecondes et contrôle la couleur centrale.
void essayer(const char *titre, const ParametresHA &configuration, uint32_t duree,
             const uint16_t *couleurs)
{
    const uint8_t nombre = CamerasHA::demarrer(configuration);
    Serial.printf("--- %s : %u camera(s)\n", titre, nombre);
    memset(mosaique, 0, LARGEUR_MOSAIQUE * HAUTEUR_MOSAIQUE * 2);
    uint32_t images[NOMBRE_CAMERAS_MAX] = {};
    const uint32_t debut = millis();
    uint32_t premiere = 0;
    while (millis() - debut < duree) {
        uint8_t index = 0;
        if (CamerasHA::recupererImage(index, mosaique)) {
            if (premiere == 0) premiere = millis() - debut;
            ++images[index];
        }
        delay(5);
    }
    for (uint8_t i = 0; i < nombre; ++i) {
        const Vignette v = vignetteCamera(nombre, i);
        const uint16_t centre = mosaique[static_cast<size_t>(i) * v.largeur * v.hauteur +
                                         (v.hauteur / 2) * v.largeur + v.largeur / 2];
        Serial.printf("camera %u : %u image(s), %.2f/s, centre 0x%04X%s, message '%s'\n", i + 1,
                      static_cast<unsigned>(images[i]), images[i] * 1000.0 / duree, centre,
                      couleurs ? (distance(centre, couleurs[i]) <= 6 ? " OK" : " FAUX") : "",
                      CamerasHA::message(i).c_str());
    }
    Serial.printf("premiere image apres %u ms\n", static_cast<unsigned>(premiere));
    CamerasHA::arreter();
    delay(500);
}

void setup()
{
    Serial.begin(115200);
    delay(1500);
    mosaique = static_cast<uint16_t *>(heap_caps_malloc(
        LARGEUR_MOSAIQUE * HAUTEUR_MOSAIQUE * 2, MALLOC_CAP_SPIRAM));
    connecterWifi();

    ParametresHA ha;
    ha.adresse = ADRESSE_TEST;
    ha.jeton = JETON_TEST;
    ha.certificat = CERTIFICAT_TEST;
    const uint16_t couleurs[] = {0xF800, 0x07E0, 0x001F, 0xFFFF};

    ha.cameras[0] = "camera.rouge";
    ha.cameras[1] = "camera.verte";
    ha.cameras[2] = "camera.bleue";
    ha.cameras[3] = "camera.blanche";
    essayer("mosaique de 4", ha, 15000, couleurs);
    ha.cameras[2] = ha.cameras[3] = "";
    essayer("mosaique de 2", ha, 10000, couleurs);
    ha.cameras[1] = "";
    essayer("plein ecran", ha, 10000, couleurs);
    ha.cameras[0] = "camera.verte";
    essayer("plein ecran 1080p", ha, 10000, couleurs + 1);
    ha.cameras[0] = "camera.absente";
    ha.cameras[1] = "camera.progressive";
    essayer("erreurs", ha, 4000, nullptr);
    ha.jeton = "mauvais";
    essayer("jeton refuse", ha, 3000, nullptr);
    Serial.printf("Memoire libre : %u interne, %u PSRAM\nFIN\n",
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
}

void loop()
{
    delay(1000);
}
