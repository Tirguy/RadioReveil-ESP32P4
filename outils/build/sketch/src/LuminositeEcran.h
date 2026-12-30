#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/LuminositeEcran.h"
#pragma once

#include <stdint.h>

// Tables de conversion RGB565 vers RGB888 avec atténuation logicielle.
struct PaletteLuminosite {
    uint8_t rougeBleu[32];
    uint8_t vert[64];

    void regler(uint8_t pourcentage)
    {
        for (unsigned i = 0; i < 32; ++i) {
            const unsigned valeur = (i << 3) | (i >> 2);
            rougeBleu[i] = (valeur * pourcentage + 50) / 100;
        }
        for (unsigned i = 0; i < 64; ++i) {
            const unsigned valeur = (i << 2) | (i >> 4);
            vert[i] = (valeur * pourcentage + 50) / 100;
        }
    }
};
