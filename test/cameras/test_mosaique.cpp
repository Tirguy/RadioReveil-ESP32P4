// Tests sur PC de la mosaïque des caméras.
// Depuis la racine du projet :
//   g++ -std=c++17 -Wall -Wextra test/cameras/test_mosaique.cpp -o /tmp/test_mosaique && /tmp/test_mosaique
#include "../../RadioReveil/src/MosaiqueCameras.h"

#include <cassert>
#include <cstdio>
#include <vector>

// Les vignettes doivent couvrir l'écran sans se chevaucher.
static void testerDisposition()
{
    for (uint8_t nombre = 1; nombre <= NOMBRE_CAMERAS_MAX; ++nombre) {
        std::vector<int> couverture(LARGEUR_MOSAIQUE * HAUTEUR_MOSAIQUE, 0);
        for (uint8_t i = 0; i < nombre; ++i) {
            const Vignette v = vignetteCamera(nombre, i);
            for (int y = v.y; y < v.y + v.hauteur; ++y) {
                for (int x = v.x; x < v.x + v.largeur; ++x) ++couverture.at(y * LARGEUR_MOSAIQUE + x);
            }
        }
        size_t couverts = 0;
        for (int valeur : couverture) {
            assert(valeur <= 1);
            couverts += valeur;
        }
        // Avec 3 caméras, un quart de l'écran reste noir.
        assert(couverts == couverture.size() * (nombre == 3 ? 3 : 4) / 4);
    }
}

static void testerBandesNoires()
{
    // Image 2 x 1 dans une vignette 4 x 4 : bandes en haut et en bas.
    const uint16_t source[] = {1, 2, 99, 99}; // Pas de 4 pixels : deux de remplissage.
    uint16_t destination[16];
    ajusterImage(source, 2, 1, 4, destination, 4, 4);
    const uint16_t attendu[] = {0, 0, 0, 0, 1, 1, 2, 2, 1, 1, 2, 2, 0, 0, 0, 0};
    for (int i = 0; i < 16; ++i) assert(destination[i] == attendu[i]);

    // Image haute : bandes à gauche et à droite.
    const uint16_t haute[] = {7, 8};
    ajusterImage(haute, 1, 2, 1, destination, 4, 4);
    const uint16_t verticale[] = {0, 7, 7, 0, 0, 7, 7, 0, 0, 8, 8, 0, 0, 8, 8, 0};
    for (int i = 0; i < 16; ++i) assert(destination[i] == verticale[i]);
}

int main()
{
    testerDisposition();
    testerBandesNoires();
    puts("Mosaique des cameras : tests reussis.");
}
