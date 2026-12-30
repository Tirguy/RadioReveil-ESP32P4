// Depuis la racine : g++ -std=c++17 -Wall -Wextra test/affichage/test_luminosite.cpp -o test/affichage/test_luminosite
#include "../../RadioReveil/src/LuminositeEcran.h"

#include <cassert>

int main()
{
    PaletteLuminosite palette;
    palette.regler(100);
    for (unsigned i = 0; i < 32; ++i) {
        assert(palette.rougeBleu[i] == ((i << 3) | (i >> 2)));
    }
    for (unsigned i = 0; i < 64; ++i) {
        assert(palette.vert[i] == ((i << 2) | (i >> 4)));
    }

    palette.regler(5);
    assert(palette.rougeBleu[0] == 0 && palette.vert[0] == 0);
    assert(palette.rougeBleu[31] == 13 && palette.vert[63] == 13);
    palette.regler(50);
    assert(palette.rougeBleu[31] == 128 && palette.vert[63] == 128);
    palette.regler(100);
    assert(palette.rougeBleu[31] == 255 && palette.vert[63] == 255);
}
