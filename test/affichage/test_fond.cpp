#include "../../RadioReveil/src/NomFondEcran.h"

#include <cassert>
#include <cstring>

int main()
{
    char chemin[48];
    cheminFondMeteo("sunny", chemin, sizeof(chemin));
    assert(std::strcmp(chemin, "/sunny.jpg") == 0);
    cheminFondMeteo("windy-variant", chemin, sizeof(chemin));
    assert(std::strcmp(chemin, "/windy-variant.jpg") == 0);
    // Météo inconnue ou contenu inattendu : image par défaut.
    const char *refuses[] = {"", "../secret", "Sunny", "a/b",
                             "condition-beaucoup-trop-longue-pour-un-nom", nullptr};
    for (const char *condition : refuses) {
        cheminFondMeteo(condition, chemin, sizeof(chemin));
        assert(std::strcmp(chemin, "/inconnu.jpg") == 0);
    }

    assert(urlFondValide(""));
    assert(urlFondValide("https://ha.local:8123/local/fonds"));
    assert(urlFondValide("http://192.168.1.2/meteo.jpg"));
    assert(!urlFondValide("ftp://serveur/fonds"));
    assert(!urlFondValide("http://"));
    assert(!urlFondValide("http:///fonds"));
    assert(!urlFondValide("http://serveur/mes fonds"));
    assert(!urlFondValide("http://" + std::string(200, 'a')));

    SourceFond sources[NOMBRE_SOURCES_FOND];
    // Dossier : l'URL passe avant la carte SD pour chaque fichier.
    assert(sourcesFond("http://s/fonds/", "/rainy.jpg", sources) == 4);
    assert(sources[0].distante && sources[0].adresse == "http://s/fonds/rainy.jpg");
    assert(!sources[1].distante && sources[1].adresse == "/rainy.jpg");
    assert(sources[2].distante && sources[2].adresse == "http://s/fonds/inconnu.jpg");
    assert(!sources[3].distante && sources[3].adresse == "/inconnu.jpg");
    // Image unique : avant toute image de la carte.
    assert(sourcesFond("https://s/photo.JPEG?v=2", "/rainy.jpg", sources) == 3);
    assert(sources[0].distante && sources[0].adresse == "https://s/photo.JPEG?v=2");
    assert(!sources[1].distante && !sources[2].distante);
    // Sans URL et météo inconnue : la seule image par défaut de la carte.
    assert(sourcesFond("", "/inconnu.jpg", sources) == 1);
    assert(!sources[0].distante);
}
