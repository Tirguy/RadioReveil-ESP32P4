#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/Tactile.cpp"
#include "Tactile.h"

#include <Arduino.h>
#include <lvgl.h>
#include <Wire.h>
#include <WirelessTagTouch.h>

namespace {

// 100 kHz : vitesse prévue par le pilote Wireless-Tag (ne pas augmenter sans essai).
constexpr uint32_t FREQUENCE_I2C_HZ = 100000;
// Jusqu'à 10 essais espacés de 100 ms, le temps que le module démarre (1 s au plus).
constexpr uint8_t ESSAIS_DETECTION = 10;
constexpr uint32_t ATTENTE_ESSAI_MS = 100;

WirelessTagTouch controleur;   // Pilote du ST7123 (adresse I2C 0x55).
lv_indev_drv_t piloteTactile;  // Doit rester en mémoire tant que LVGL fonctionne.

// Appelée par LVGL (toutes les 30 ms par défaut) pour connaître la position du doigt.
void lireTactile(lv_indev_drv_t *, lv_indev_data_t *donnees)
{
    // LVGL attend la dernière position connue, même lorsque le doigt est relevé.
    static lv_point_t dernierPoint = {0, 0};
    WirelessTagTouch::Point point; // Un seul doigt suffit pour appuyer sur un bouton.
    size_t nombre = 0;
    donnees->state = LV_INDEV_STATE_RELEASED;
    if (controleur.read(&point, 1, nombre) && nombre != 0) {
        // Coordonnées natives (portrait) : LVGL applique lui-même la rotation de l'écran.
        dernierPoint.x = point.x;
        dernierPoint.y = point.y;
        donnees->state = LV_INDEV_STATE_PRESSED;
    }
    donnees->point = dernierPoint;
}

} // Espace de noms privé.

bool initialiserTactile()
{
    // La caméra partage le bus I2C : sans alimentation, elle peut bloquer les lectures.
    pinMode(WT_CAMERA_POWER_PIN, OUTPUT);
    digitalWrite(WT_CAMERA_POWER_PIN, HIGH);
    bool present = false;
    for (uint8_t essai = 0; essai < ESSAIS_DETECTION && !present; ++essai) {
        delay(ATTENTE_ESSAI_MS);
        present = Wire.begin(SDA, SCL, FREQUENCE_I2C_HZ) && controleur.begin(Wire);
    }
    if (!present) return false;

    lv_indev_drv_init(&piloteTactile);
    piloteTactile.type = LV_INDEV_TYPE_POINTER;
    piloteTactile.read_cb = lireTactile;
    return lv_indev_drv_register(&piloteTactile) != nullptr;
}
