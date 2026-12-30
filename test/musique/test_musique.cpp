// Tests sur PC du réveil sonore, des réponses Music Assistant et du texte à l'écran.
// Depuis la racine du projet :
//   g++ -std=c++17 -Wall -Wextra -I ~/Arduino/libraries/ArduinoJson/src
//       test/musique/test_musique.cpp -o /tmp/test_musique && /tmp/test_musique
#include "../../RadioReveil/src/ReponsesMA.h"
#include "../../RadioReveil/src/SonReveil.h"
#include "../../RadioReveil/src/TexteEcran.h"

#include <cassert>
#include <cstring>

static void testerSecoursSansMusique()
{
    SonReveil son;
    const ActionsSonReveil debut = son.actualiser(true, false, false, 0);
    assert(debut.demarrer && !debut.demanderMusique);
    assert(son.etat() == EtatSonReveil::Secours);
    // Un flux non demandé ne remplace pas le secours.
    son.actualiser(true, false, true, 5000);
    assert(son.etat() == EtatSonReveil::Secours);
    const ActionsSonReveil fin = son.actualiser(false, false, false, 6000);
    assert(fin.terminer && !fin.arreterMusique && son.etat() == EtatSonReveil::Silence);
}

static void testerMusiquePuisCoupure()
{
    SonReveil son;
    assert(son.actualiser(true, true, true, 1000).demanderMusique);
    // Un flux antérieur à l'alarme est ignoré pendant la première seconde.
    son.actualiser(true, true, true, 1500);
    assert(son.etat() == EtatSonReveil::AttenteMusique);
    son.actualiser(true, true, true, 3000);
    assert(son.etat() == EtatSonReveil::Musique);
    son.actualiser(true, true, false, 3000 + DELAI_COUPURE_MUSIQUE_MS);
    assert(son.etat() == EtatSonReveil::Secours);
    son.actualiser(true, true, true, 20000);
    assert(son.etat() == EtatSonReveil::Musique);
    assert(son.actualiser(false, true, true, 21000).arreterMusique);
}

static void testerMusiqueAbsenteEtDebordement()
{
    SonReveil son;
    const uint32_t depart = UINT32_MAX - 1000; // millis() revient à zéro pendant l'attente.
    son.actualiser(true, true, false, depart);
    son.actualiser(true, true, false, depart + DELAI_DEMARRAGE_MUSIQUE_MS - 1);
    assert(son.etat() == EtatSonReveil::AttenteMusique);
    son.actualiser(true, true, false, depart + DELAI_DEMARRAGE_MUSIQUE_MS);
    assert(son.etat() == EtatSonReveil::Secours);
}

static void testerMonteeVolume()
{
    SonReveil son;
    son.actualiser(true, false, false, 100);
    assert(son.volume(50, 40, 100) == VOLUME_DEPART_MONTEE);
    assert(son.volume(50, 40, 20100) == 30);
    assert(son.volume(50, 40, 90000) == 50);
    assert(son.volume(50, 0, 100) == 50);
    assert(son.volume(5, 40, 100) == 5);
}

static void testerReponsesMA()
{
    JsonDocument reponse;
    assert(!deserializeJson(reponse,
        R"({"tracks":[{"uri":"a://1","name":"Titre","artists":[{"name":"Groupe"}]},)"
        R"({"uri":"","name":"sans uri"},{"uri":"a://2","name":"Seul"}]})"));
    const auto resultats = extraireResultatsMA(reponse.as<JsonVariantConst>(),
                                               *trouverTypeMediaMA("track"));
    assert(resultats.size() == 2);
    assert(resultats[0].nom == "Titre - Groupe" && resultats[1].uri == "a://2");
    assert(trouverTypeMediaMA("inconnu") == nullptr);
    assert(tronquerUtf8("ab\xC3\xA9", 3) == "ab");

    JsonDocument lecteurs;
    assert(!deserializeJson(lecteurs,
        R"([{"player_id":"abc"},)"
        R"({"player_id":"up1","output_protocols":[{"output_protocol_id":"abc"}]}])"));
    assert(trouverFileLectureMA(lecteurs.as<JsonVariantConst>(), "abc") == "up1");
    assert(trouverFileLectureMA(lecteurs.as<JsonVariantConst>(), "up1") == "up1");
    assert(trouverFileLectureMA(lecteurs.as<JsonVariantConst>(), "xyz").empty());

    JsonDocument radios, filtre;
    preparerFiltreRadiosMA(filtre);
    assert(!deserializeJson(radios,
        R"([{"uri":"library://radio/1","name":"Info","x":1},{"name":"sans uri"}])",
        DeserializationOption::Filter(filtre)));
    const auto liste = extraireRadiosMA(radios.as<JsonVariantConst>());
    assert(liste.size() == 1 && liste[0].nom == "Info" && liste[0].uri == "library://radio/1");
}

static void testerTexteEcran()
{
    assert(texteAscii("\xC3\x89t\xC3\xA9 \xC3\xA0 No\xC3\xABl") == "Ete a Noel");
    assert(texteAscii("A\xE2\x80\x99" "B\xF0\x9F\x8E\xB5") == "A?B?");
    assert(texteAscii("fin\xC3") == "fin?");
}

int main()
{
    testerSecoursSansMusique();
    testerMusiquePuisCoupure();
    testerMusiqueAbsenteEtDebordement();
    testerMonteeVolume();
    testerReponsesMA();
    testerTexteEcran();
}
