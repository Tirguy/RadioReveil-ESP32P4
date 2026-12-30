#include "../../RadioReveil/src/MesuresHA.h"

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
    // Prévisions : réponse quotidienne, deux fois par jour, puis horaire.
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    const time_t maintenant = 1798578000; // 29/12/2026 22:00, heure de Paris.
    std::vector<PrevisionJour> jours;
    FluxTest quotidien{R"({"changed_states":[],"service_response":{"weather.maison":{"forecast":[
        {"datetime":"2026-12-28T11:00:00+00:00","condition":"fog","temperature":1,"templow":0},
        {"datetime":"2026-12-29T11:00:00+00:00","condition":"sunny","temperature":7.6,"templow":-1.2},
        {"datetime":"2026-12-29T23:00:00+00:00","condition":"rainy","temperature":9}]}}})"};
    assert(lirePrevisionsHA(lire, &quotidien, TypePrevision::Quotidienne, maintenant, jours) ==
           ErreurMesureHA::Aucune);
    assert(jours.size() == 2 && jours[0].date == 20261229 && jours[0].jourSemaine == 2);
    assert(jours[0].condition == "sunny" && jours[0].maxi == 7.6f && jours[0].mini == -1.2f);
    // 23 h UTC correspond au lendemain à Paris ; minimum non fourni.
    assert(jours[1].date == 20261230 && std::isnan(jours[1].mini) && jours[1].maxi == 9);

    FluxTest deuxFois{R"({"service_response":{"weather.maison":{"forecast":[
        {"datetime":"2026-12-30T06:00:00+01:00","condition":"cloudy","temperature":8,"is_daytime":true},
        {"datetime":"2026-12-30T18:00:00+01:00","condition":"clear-night","temperature":2,"is_daytime":false}]}}})"};
    assert(lirePrevisionsHA(lire, &deuxFois, TypePrevision::DeuxFoisParJour, maintenant, jours) ==
           ErreurMesureHA::Aucune);
    assert(jours.size() == 1 && jours[0].condition == "cloudy");
    assert(jours[0].mini == 2 && jours[0].maxi == 8);

    FluxTest horaire{R"({"service_response":{"weather.maison":{"forecast":[
        {"datetime":"2026-12-30T08:00:00+01:00","condition":"fog","temperature":-2},
        {"datetime":"2026-12-30T13:00:00+01:00","condition":"sunny","temperature":6},
        {"datetime":"2026-12-30T20:00:00+01:00","condition":"cloudy","temperature":3}]}}})"};
    assert(lirePrevisionsHA(lire, &horaire, TypePrevision::Horaire, maintenant, jours) ==
           ErreurMesureHA::Aucune);
    assert(jours.size() == 1 && jours[0].condition == "sunny");
    assert(jours[0].mini == -2 && jours[0].maxi == 6);

    FluxTest vide{R"({"service_response":{"weather.maison":{"forecast":[]}}})"};
    assert(lirePrevisionsHA(lire, &vide, TypePrevision::Quotidienne, maintenant, jours) ==
           ErreurMesureHA::Indisponible);

    TemperatureHA temperature;
    FluxTest chambre{R"({"state":"21.5","attributes":{"unit_of_measurement":"°C"}})"};
    assert(lireTemperatureHA(lire, &chambre, temperature) == ErreurMesureHA::Aucune);
    assert(temperature.valeur == 21.5 && temperature.unite == "°C");

    FluxTest jardin{R"({"state":"-3.25","attributes":{"unit_of_measurement":"°F"}})"};
    assert(lireTemperatureHA(lire, &jardin, temperature) == ErreurMesureHA::Aucune);
    assert(temperature.valeur == -3.25 && temperature.unite == "°F");

    FluxTest indisponible{R"({"state":"unavailable","attributes":{"unit_of_measurement":"°C"}})"};
    assert(lireTemperatureHA(lire, &indisponible, temperature) == ErreurMesureHA::Indisponible);
    FluxTest mauvaisEtat{R"({"state":"12foo","attributes":{"unit_of_measurement":"°C"}})"};
    assert(lireTemperatureHA(lire, &mauvaisEtat, temperature) == ErreurMesureHA::FormatInvalide);
    FluxTest mauvaiseUnite{R"({"state":"12","attributes":{"unit_of_measurement":"%"}})"};
    assert(lireTemperatureHA(lire, &mauvaiseUnite, temperature) == ErreurMesureHA::UniteInvalide);
    FluxTest interrompu{R"({"state":"12","attributes":)"};
    assert(lireTemperatureHA(lire, &interrompu, temperature) == ErreurMesureHA::Interrompu);

    std::string condition;
    FluxTest meteo{R"({"state":"partlycloudy","attributes":{}})"};
    assert(lireMeteoHA(lire, &meteo, condition) == ErreurMesureHA::Aucune);
    assert(condition == "partlycloudy");
    assert(std::string(symboleMeteoHA(condition)) != "?");
    assert(std::string(symboleMeteoHA("sunny")) != std::string(symboleMeteoHA("rainy")));
    assert(std::string(symboleMeteoHA("unknown")) == "?");

    CacheMesureHA cacheChambre;
    CacheMesureHA cacheJardin;
    constexpr uint32_t dixMinutes = 10 * 60 * 1000;
    cacheChambre.actualiser("21.5 °C", 1000);
    cacheJardin.actualiser("10.0 °C", 2000);
    assert(!cacheChambre.expirer(1000 + dixMinutes - 1, dixMinutes));
    assert(cacheChambre.valeur() == "21.5 °C");
    assert(cacheChambre.expirer(1000 + dixMinutes, dixMinutes));
    assert(cacheChambre.valeur().empty());
    assert(!cacheJardin.expirer(1000 + dixMinutes, dixMinutes));
    assert(cacheJardin.valeur() == "10.0 °C");
    cacheJardin.actualiser("11.0 °C", 1000 + dixMinutes);
    assert(!cacheJardin.expirer(2000 + dixMinutes, dixMinutes));
    assert(cacheJardin.valeur() == "11.0 °C");

    CacheMesureHA cacheDebordement;
    cacheDebordement.actualiser("soleil", UINT32_MAX - 100);
    assert(!cacheDebordement.expirer(50, 200));
    assert(cacheDebordement.expirer(100, 200));
    puts("Lecture des temperatures et de la meteo : tests reussis.");
}
