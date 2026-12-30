#include <Arduino.h>
#include <string.h>

#include <WirelessTagDisplay.h>
#include <WirelessTagTiny.h>

namespace {

WirelessTagDisplay affichage;

bool dessinerBarresDeCouleur()
{
    const uint8_t couleurs[][3] = {
        {0, 0, 255},
        {0, 255, 0},
        {255, 0, 0},
        {0, 255, 255},
        {255, 255, 0},
        {255, 0, 255}
    };
    uint8_t ligne[WirelessTagDisplay::Width * 3];

    for (int x = 0; x < WirelessTagDisplay::Width; ++x) {
        const uint8_t *couleur = couleurs[x * 6 / WirelessTagDisplay::Width];
        memcpy(&ligne[x * 3], couleur, 3);
    }

    for (int y = 0; y < WirelessTagDisplay::Height; ++y) {
        if (!affichage.drawBitmap(
                0,
                y,
                WirelessTagDisplay::Width,
                1,
                ligne,
                sizeof(ligne))) {
            return false;
        }
    }

    return true;
}

void arreterSurErreur(const char *message)
{
    Serial.println(message);
    Tiny.setRGB(16, 0, 0);
    while (true) {
        delay(1000);
    }
}

} // Espace de noms prive.

void setup()
{
    Serial.begin(115200);
    delay(500);

    if (!Tiny.begin()) {
        Serial.println("Erreur : initialisation de la carte impossible.");
        while (true) {
            delay(1000);
        }
    }
    Tiny.setRGB(16, 0, 0);

    // Maintient la ligne de commande caméra à l'état haut pendant le test.
    pinMode(WT_CAMERA_POWER_PIN, OUTPUT);
    digitalWrite(WT_CAMERA_POWER_PIN, HIGH);
    delay(1000);

    if (!affichage.begin()) {
        arreterSurErreur("Erreur : initialisation du ST7102 impossible.");
    }

    if (!dessinerBarresDeCouleur()) {
        arreterSurErreur("Erreur : dessin des barres impossible.");
    }

    if (!affichage.setBrightness(100)) {
        arreterSurErreur("Erreur : reglage de luminosite impossible.");
    }

    Tiny.clearRGB();
    Serial.println("Test termine : six barres BGR888 affichees.");
}

void loop()
{
    delay(1000);
}
