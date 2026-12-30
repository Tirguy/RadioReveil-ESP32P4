#include "../../RadioReveil/src/EntitesHA.h"
#include "../../RadioReveil/src/ConfigurationHAJson.h"

#include <cassert>
#include <cstdio>
#include <string>

struct FluxTest {
    std::string texte;
    size_t position = 0;
};

int lire(void *contexte)
{
    FluxTest &flux = *static_cast<FluxTest *>(contexte);
    if (flux.position >= flux.texte.size()) return -1;
    return static_cast<unsigned char>(flux.texte[flux.position++]);
}

int main()
{
    char configuration[] = R"({"adresse":"https://exemple.local","jeton":"test-jeton","certificat":"test-ca"})";
    JsonDocument document;
    assert(decoderConfigurationHA(document, configuration, sizeof(configuration) - 1));
    for (char &c : configuration) c = 'x';
    assert(document["jeton"] == "test-jeton");
    assert(document["adresse"] == "https://exemple.local");
    assert(document["certificat"] == "test-ca");

    ListeEntitesHA resultat;
    FluxTest flux{R"([
      {"entity_id":"sensor.chambre","attributes":{"nom":"} \" {","nested":{"x":1}}},
      {"entity_id":"weather.jardin","state":"sunny"},
      {"entity_id":"light.lampe"},
      {"entity_id":"sensor.exterieur","attributes":{"x":[{"y":"}"}]}}
    ])"};
    assert(extraireEntitesHA(lire, &flux, 0, "", resultat) == ErreurEntitesHA::Aucune);
    assert(resultat.capteurs.size() == 2);
    assert(resultat.capteurs[0] == "sensor.chambre");
    assert(resultat.capteurs[1] == "sensor.exterieur");
    assert(resultat.meteo.size() == 1 && resultat.meteo[0] == "weather.jardin");

    FluxTest tronque{R"([{"entity_id":"sensor.incomplet"})"};
    assert(extraireEntitesHA(lire, &tronque, 0, "", resultat) == ErreurEntitesHA::Interrompu);
    assert(resultat.capteurs.size() == 2);
    FluxTest invalide{R"([{"entity_id":"sensor.a"},])"};
    assert(extraireEntitesHA(lire, &invalide, 0, "", resultat) == ErreurEntitesHA::FormatInvalide);
    FluxTest sansIdentifiant{R"([{"state":"ok"}])"};
    assert(extraireEntitesHA(lire, &sansIdentifiant, 0, "", resultat) == ErreurEntitesHA::FormatInvalide);
    FluxTest vide{"[]"};
    assert(extraireEntitesHA(lire, &vide, 0, "", resultat) == ErreurEntitesHA::Aucune);
    assert(resultat.capteurs.empty() && resultat.meteo.empty());

    FluxTest beaucoup;
    beaucoup.texte = "[";
    for (unsigned i = 0; i < 129; ++i) {
        if (i) beaucoup.texte += ",";
        beaucoup.texte += "{\"entity_id\":\"sensor." + std::to_string(i) + "\"}";
    }
    beaucoup.texte += "]";
    assert(extraireEntitesHA(lire, &beaucoup, 0, "", resultat) == ErreurEntitesHA::Aucune);
    assert(resultat.capteurs.size() == 100 && resultat.totalCapteurs == 129);

    beaucoup.position = 0;
    assert(extraireEntitesHA(lire, &beaucoup, 100, "", resultat) == ErreurEntitesHA::Aucune);
    assert(resultat.capteurs.size() == 29 && resultat.capteurs[0] == "sensor.100");

    FluxTest grand;
    grand.texte = R"([{"entity_id":"sensor.grand","attributes":{"x":")";
    grand.texte += std::string(100000, 'a');
    grand.texte += R"("}}])";
    assert(extraireEntitesHA(lire, &grand, 0, "", resultat) == ErreurEntitesHA::Aucune);
    assert(resultat.capteurs.size() == 1 && resultat.capteurs[0] == "sensor.grand");

    FluxTest tropGrand;
    tropGrand.texte = R"([{"entity_id":"sensor.grand","attributes":{"x":")";
    tropGrand.texte += std::string(2 * 1024 * 1024, 'a');
    tropGrand.texte += R"("}}])";
    assert(extraireEntitesHA(lire, &tropGrand, 0, "", resultat) == ErreurEntitesHA::EntiteTropGrande);

    FluxTest meteo;
    meteo.texte = "[";
    for (unsigned i = 0; i < 33; ++i) {
        if (i) meteo.texte += ",";
        meteo.texte += "{\"entity_id\":\"weather." + std::to_string(i) + "\"}";
    }
    meteo.texte += "]";
    assert(extraireEntitesHA(lire, &meteo, 0, "", resultat) == ErreurEntitesHA::Aucune);
    assert(resultat.meteo.size() == 32 && resultat.totalMeteo == 33);

    FluxTest cameras{R"([{"entity_id":"camera.entree"},{"entity_id":"camera.jardin_2"}])"};
    assert(extraireEntitesHA(lire, &cameras, 0, "", resultat) == ErreurEntitesHA::Aucune);
    assert(resultat.cameras.size() == 2 && resultat.cameras[1] == "camera.jardin_2");
    assert(resultat.capteurs.empty() && resultat.totalCameras == 2);

    FluxTest identifiantInvalide{R"([{"entity_id":"sensor.<script>"}])"};
    assert(extraireEntitesHA(lire, &identifiantInvalide, 0, "", resultat) == ErreurEntitesHA::IdentifiantInvalide);

    FluxTest filtre;
    filtre.texte = "[";
    for (unsigned i = 0; i < 1600; ++i) {
        if (i) filtre.texte += ",";
        filtre.texte += "{\"entity_id\":\"sensor." +
                        std::string(i % 4 == 0 ? "chambre_" : "jardin_") +
                        std::to_string(i) + "\"}";
    }
    filtre.texte += ",{\"entity_id\":\"weather.maison\"}]";
    assert(extraireEntitesHA(lire, &filtre, 0, "CHAMBRE", resultat) == ErreurEntitesHA::Aucune);
    assert(resultat.totalCapteurs == 1600 && resultat.totalCapteursCorrespondants == 400);
    assert(resultat.capteurs.size() == 100 && resultat.capteurs[0] == "sensor.chambre_0");
    assert(resultat.meteo.size() == 1 && resultat.meteo[0] == "weather.maison");
    filtre.position = 0;
    assert(extraireEntitesHA(lire, &filtre, 100, "chambre", resultat) == ErreurEntitesHA::Aucune);
    assert(resultat.capteurs[0] == "sensor.chambre_400");
    filtre.position = 0;
    assert(extraireEntitesHA(lire, &filtre, 0, "introuvable", resultat) == ErreurEntitesHA::Aucune);
    assert(resultat.capteurs.empty() && resultat.totalCapteursCorrespondants == 0);
    puts("Lecture des entites Home Assistant : tests reussis.");
}
