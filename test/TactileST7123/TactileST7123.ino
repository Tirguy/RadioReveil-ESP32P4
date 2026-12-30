// Test du tactile du module écran : le contrôleur ST7123 répond-il sur le bus I2C ?
// Écran vert : tactile détecté (toucher l'écran dessine des points blancs).
// Écran rouge : aucun contrôleur tactile à l'adresse 0x55.
// Ce test remplace temporairement le firmware du radio-réveil.

#include <Arduino.h>
#include <Wire.h>
#include <WirelessTagDisplay.h>
#include <WirelessTagTouch.h>

WirelessTagDisplay ecran; // Panneau ST7102 de 480 x 640 pixels.
WirelessTagTouch tactile; // Pilote du contrôleur ST7123.
bool tactilePresent = false;

// Remplit l'écran d'une couleur ; le pilote attend les octets en ordre bleu, vert, rouge.
void remplirEcran(uint8_t bleu, uint8_t vert, uint8_t rouge)
{
    static uint8_t ligne[WirelessTagDisplay::Width * 3];
    for (size_t x = 0; x < WirelessTagDisplay::Width; ++x) {
        ligne[x * 3] = bleu;
        ligne[x * 3 + 1] = vert;
        ligne[x * 3 + 2] = rouge;
    }
    for (int y = 0; y < WirelessTagDisplay::Height; ++y) {
        ecran.drawBitmap(0, y, WirelessTagDisplay::Width, 1, ligne, sizeof(ligne));
    }
}

// Liste tous les périphériques qui répondent sur le bus partagé avec la caméra.
void balayerBusI2C()
{
    Serial.print("Peripheriques I2C :");
    // 0x08 à 0x77 : plage des adresses I2C sur 7 bits non réservées.
    for (uint8_t adresse = 0x08; adresse <= 0x77; ++adresse) {
        Wire.beginTransmission(adresse);
        if (Wire.endTransmission() == 0) Serial.printf(" 0x%02X", adresse);
    }
    Serial.println();
}

void setup()
{
    Serial.begin(115200);
    // La caméra partage le bus : la garder alimentée, sinon elle peut bloquer les lectures.
    pinMode(WT_CAMERA_POWER_PIN, OUTPUT);
    digitalWrite(WT_CAMERA_POWER_PIN, HIGH);
    // Laisse le temps aux modules de démarrer (100 ms au minimum).
    delay(1000);

    if (!ecran.begin() || !ecran.setBrightness(50)) {
        Serial.println("Erreur : initialisation de l'ecran impossible.");
    }
    // 100 kHz : vitesse prévue par le pilote tactile.
    if (!Wire.begin(SDA, SCL, 100000)) {
        Serial.println("Erreur : initialisation du bus I2C impossible.");
        return;
    }
    tactilePresent = tactile.begin(Wire);
    if (tactilePresent) remplirEcran(0, 128, 0);
    else remplirEcran(0, 0, 160);
}

void loop()
{
    // Le résultat est répété pour rester visible si le moniteur série est ouvert tard.
    static uint32_t dernierRapport = 0;
    if (millis() - dernierRapport >= 5000) {
        dernierRapport = millis();
        balayerBusI2C();
        Serial.println(tactilePresent ? "RESULTAT : tactile ST7123 detecte"
                                      : "RESULTAT : aucun tactile detecte");
    }
    if (!tactilePresent) return;

    WirelessTagTouch::Point points[5]; // Jusqu'à cinq doigts simultanés.
    size_t nombre = 0;
    if (tactile.read(points, 5, nombre)) {
        // Point blanc de 9 x 9 pixels sous chaque doigt.
        static uint8_t blanc[9 * 9 * 3];
        memset(blanc, 255, sizeof(blanc));
        for (size_t i = 0; i < nombre; ++i) {
            const int x = constrain(int(points[i].x) - 4, 0, WirelessTagDisplay::Width - 9);
            const int y = constrain(int(points[i].y) - 4, 0, WirelessTagDisplay::Height - 9);
            ecran.drawBitmap(x, y, 9, 9, blanc, sizeof(blanc));
        }
        static uint32_t dernierAffichage = 0;
        if (nombre != 0 && millis() - dernierAffichage >= 300) {
            dernierAffichage = millis();
            Serial.printf("Contact x=%u y=%u\n", unsigned(points[0].x), unsigned(points[0].y));
        }
    }
    delay(20);
}
