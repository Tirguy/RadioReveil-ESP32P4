#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/MosaiqueCameras.h"
#pragma once

#include <stddef.h>
#include <stdint.h>

// Découpage de l'écran en mosaïque et mise à l'échelle des images (testable sur PC).

// Quatre flux au maximum : au-delà, les vignettes deviennent illisibles sur 2,8 pouces.
constexpr uint8_t NOMBRE_CAMERAS_MAX = 4;
// Écran vu en paysage.
constexpr uint16_t LARGEUR_MOSAIQUE = 640;
constexpr uint16_t HAUTEUR_MOSAIQUE = 480;

struct Vignette {
    uint16_t x;
    uint16_t y;
    uint16_t largeur;
    uint16_t hauteur;
};

// 1 caméra : plein écran ; 2 : l'une au-dessus de l'autre (mieux pour le 16/9) ;
// 3 ou 4 : grille 2 x 2.
inline Vignette vignetteCamera(uint8_t nombre, uint8_t index)
{
    if (nombre <= 1) return {0, 0, LARGEUR_MOSAIQUE, HAUTEUR_MOSAIQUE};
    if (nombre == 2) {
        return {0, static_cast<uint16_t>(index * HAUTEUR_MOSAIQUE / 2),
                LARGEUR_MOSAIQUE, HAUTEUR_MOSAIQUE / 2};
    }
    return {static_cast<uint16_t>((index % 2) * LARGEUR_MOSAIQUE / 2),
            static_cast<uint16_t>((index / 2) * HAUTEUR_MOSAIQUE / 2),
            LARGEUR_MOSAIQUE / 2, HAUTEUR_MOSAIQUE / 2};
}

// Recopie une image RGB565 dans une vignette en gardant ses proportions (bandes noires).
// « pas » est la largeur d'une ligne source en pixels, remplissage du décodeur compris.
inline void ajusterImage(const uint16_t *source, uint32_t largeur, uint32_t hauteur, uint32_t pas,
                         uint16_t *destination, uint16_t largeurVignette, uint16_t hauteurVignette)
{
    for (size_t i = 0; i < static_cast<size_t>(largeurVignette) * hauteurVignette; ++i) {
        destination[i] = 0;
    }
    if (largeur == 0 || hauteur == 0) return;
    uint32_t largeurUtile = largeurVignette;
    uint32_t hauteurUtile = largeurUtile * hauteur / largeur;
    if (hauteurUtile > hauteurVignette) {
        hauteurUtile = hauteurVignette;
        largeurUtile = hauteurUtile * largeur / hauteur;
    }
    const uint32_t decalageX = (largeurVignette - largeurUtile) / 2;
    const uint32_t decalageY = (hauteurVignette - hauteurUtile) / 2;
    // Plus proche voisin : suffisant sur ce petit écran et très rapide.
    for (uint32_t y = 0; y < hauteurUtile; ++y) {
        const uint16_t *ligne = source + static_cast<size_t>(y * hauteur / hauteurUtile) * pas;
        uint16_t *sortie = destination + static_cast<size_t>(decalageY + y) * largeurVignette + decalageX;
        for (uint32_t x = 0; x < largeurUtile; ++x) sortie[x] = ligne[x * largeur / largeurUtile];
    }
}
