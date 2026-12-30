#include <Arduino.h>
#include <ESP_I2S.h>
#include <math.h>

namespace {

// Broches P4 proposées sur J3 ; à confirmer sur la carte avant raccordement.
constexpr int8_t BROCHE_BCLK = 20;
constexpr int8_t BROCHE_LRCLK = 21;
constexpr int8_t BROCHE_DONNEES = 22;

// 44,1 kHz et 16 bits stéréo sont compatibles avec un essai PCM I²S courant.
constexpr uint32_t FREQUENCE_ECHANTILLONNAGE = 44100;
// 440 Hz est audible sans être aigu ; une autre fréquence audible est possible.
constexpr float FREQUENCE_TEST = 440.0f;
// Faible niveau numérique (environ -30 dBFS) ; commencer aussi au volume minimal de l'amplificateur.
constexpr float AMPLITUDE = 1024.0f;
// Une demi-seconde par canal limite la durée du signal.
constexpr uint32_t DUREE_MS = 500;
// Un petit tampon évite une écriture I²S pour chaque échantillon.
constexpr size_t TRAMES_PAR_TAMPON = 128;
constexpr float DEUX_PI = 6.28318530718f;

I2SClass audio;
bool audioPret = false;

bool jouerCanal(bool gauche)
{
    int16_t echantillons[TRAMES_PAR_TAMPON * 2];
    const uint32_t nombreTrames = FREQUENCE_ECHANTILLONNAGE * DUREE_MS / 1000;
    for (uint32_t debut = 0; debut < nombreTrames; debut += TRAMES_PAR_TAMPON) {
        const size_t restantes = nombreTrames - debut;
        const size_t trames = restantes < TRAMES_PAR_TAMPON ? restantes : TRAMES_PAR_TAMPON;
        for (size_t i = 0; i < trames; ++i) {
            const float phase = DEUX_PI * FREQUENCE_TEST * (debut + i) / FREQUENCE_ECHANTILLONNAGE;
            const int16_t valeur = static_cast<int16_t>(AMPLITUDE * sinf(phase));
            echantillons[2 * i] = gauche ? valeur : 0;
            echantillons[2 * i + 1] = gauche ? 0 : valeur;
        }
        const size_t octets = trames * 2 * sizeof(int16_t);
        if (audio.write(echantillons, octets) != octets) {
            Serial.printf("Erreur : ecriture I2S incomplete, code %d.\n", audio.lastError());
            return false;
        }
    }
    return true;
}

bool envoyerSilence()
{
    const int16_t silence[TRAMES_PAR_TAMPON * 2] = {};
    for (unsigned i = 0; i < 10; ++i) {
        if (audio.write(silence, sizeof(silence)) != sizeof(silence)) {
            Serial.printf("Erreur : ecriture du silence I2S incomplete, code %d.\n", audio.lastError());
            return false;
        }
    }
    return true;
}

} // Espace de noms privé.

void setup()
{
    Serial.begin(115200);
    audio.setPins(BROCHE_BCLK, BROCHE_LRCLK, BROCHE_DONNEES);
    audioPret = audio.begin(I2S_MODE_STD, FREQUENCE_ECHANTILLONNAGE,
                            I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    if (!audioPret) {
        Serial.printf("Erreur : initialisation I2S impossible, code %d.\n", audio.lastError());
        return;
    }
    if (!envoyerSilence()) {
        audioPret = false;
        return;
    }
    Serial.println("Test pret : volume de l'amplificateur au minimum, puis envoyer t pour tester gauche et droite.");
}

void loop()
{
    if (!audioPret || !Serial.available()) {
        delay(10);
        return;
    }
    const int commande = Serial.read();
    if (commande != 't' && commande != 'T') return;
    Serial.println("Canal gauche.");
    if (!jouerCanal(true) || !envoyerSilence()) {
        audioPret = false;
        return;
    }
    delay(500);
    Serial.println("Canal droit.");
    if (!jouerCanal(false) || !envoyerSilence()) {
        audioPret = false;
        return;
    }
    Serial.println("Test termine.");
}
