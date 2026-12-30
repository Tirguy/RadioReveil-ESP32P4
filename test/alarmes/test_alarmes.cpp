#include "../../RadioReveil/src/Alarmes.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main()
{
    Alarmes alarmes;
    tm lundi = {};
    lundi.tm_year = 126;
    lundi.tm_yday = 5;
    lundi.tm_wday = 1;
    lundi.tm_hour = 7;
    lundi.tm_min = 30;

    assert(!alarmes.configurer(8, {true, 7, 30, 2, 10}));
    assert(!alarmes.configurer(0, {true, 7, 30, 0, 10}));
    assert(!alarmes.configurer(0, {true, 24, 30, 2, 10}));
    assert(!alarmes.configurer(0, {true, 7, 30, 2, 0}));
    assert(alarmes.configurer(0, {true, 7, 30, 2, 1}));
    assert(alarmes.configurer(7, {true, 7, 30, 2, 10}));
    assert(alarmes.actualiser(lundi, 100) == 0x81);
    assert(alarmes.actives() == 0x81);
    assert(alarmes.reporter(0, UINT32_MAX - 1000));
    assert(alarmes.arreter(7));
    assert(alarmes.actualiser(lundi, 58998) == 0);
    assert(alarmes.actives() == 0);
    assert(alarmes.actualiser(lundi, 58999) == 0);
    assert(alarmes.actives() == 1);
    assert(alarmes.arreter(0));
    assert(alarmes.actualiser(lundi, 60000) == 0);
    assert(alarmes.actives() == 0);

    Alarmes apresRedemarrage;
    assert(apresRedemarrage.configurer(0, {true, 7, 30, 2, 1}));
    apresRedemarrage.restaurerDernierJour(0, alarmes.dernierJour(0));
    assert(apresRedemarrage.actualiser(lundi, 0) == 0);
    lundi.tm_yday += 7;
    assert(apresRedemarrage.actualiser(lundi, 0) == 1);
    lundi.tm_wday = 2;
    lundi.tm_yday++;
    assert(apresRedemarrage.actualiser(lundi, 0) == 0);

    Alarmes modification;
    assert(modification.configurer(0, {true, 7, 30, 2, 1}));
    lundi.tm_wday = 1;
    assert(modification.actualiser(lundi, 0) == 1);
    assert(modification.reporter(0, 0));
    assert(modification.configurer(0, {false, 7, 30, 2, 1}));
    assert(modification.actualiser(lundi, 60000) == 0);
    assert(modification.actives() == 0);

    // Reproduit l'horaire et le jour du test sur la carte.
    Alarmes testCarte;
    tm dateCarte = {};
    dateCarte.tm_year = 126;
    dateCarte.tm_yday = 361;
    dateCarte.tm_wday = 1;
    dateCarte.tm_hour = 16;
    dateCarte.tm_min = 17;
    assert(testCarte.configurer(0, {true, 16, 17, 0x7f, 1}));
    assert(testCarte.actualiser(dateCarte, 0) == 1);
    assert(testCarte.dernierJour(0) == 2026361);

    // Changer le report seul ne doit pas annuler la protection quotidienne.
    assert(testCarte.arreter(0));
    assert(testCarte.configurer(0, {true, 16, 17, 0x7f, 2}));
    assert(testCarte.actualiser(dateCarte, 1) == 0);

    // Une nouvelle heure réarme l'alarme, sans toucher aux autres alarmes.
    assert(testCarte.configurer(1, {true, 16, 17, 0x7f, 1}));
    assert(testCarte.actualiser(dateCarte, 2) == 2);
    assert(testCarte.arreter(1));
    assert(testCarte.configurer(0, {true, 16, 18, 0x7f, 2}));
    dateCarte.tm_min = 18;
    assert(testCarte.actualiser(dateCarte, 3) == 1);
    assert(testCarte.dernierJour(1) == 2026361);
    assert(testCarte.arreter(0));

    // Une désactivation suivie d'une réactivation permet un nouveau test.
    assert(testCarte.configurer(0, {false, 16, 18, 0x7f, 2}));
    assert(testCarte.dernierJour(0) == 2026361);
    assert(testCarte.configurer(0, {true, 16, 18, 0x7f, 2}));
    assert(testCarte.actualiser(dateCarte, 4) == 1);
    assert(testCarte.arreter(0));
    assert(testCarte.configurer(0, {true, 16, 18, 0x02, 2}));
    assert(testCarte.actualiser(dateCarte, 5) == 1);

    // Sans reprogrammation, l'heure répétée en automne ne sonne qu'une fois.
    Alarmes changementHeure;
    tm automne = {};
    automne.tm_year = 126;
    automne.tm_yday = 298;
    automne.tm_wday = 0;
    automne.tm_hour = 2;
    automne.tm_min = 30;
    automne.tm_isdst = 1;
    assert(changementHeure.configurer(0, {true, 2, 30, 1, 10}));
    assert(changementHeure.actualiser(automne, 0) == 1);
    assert(changementHeure.arreter(0));
    automne.tm_isdst = 0;
    assert(changementHeure.configurer(0, {true, 2, 30, 1, 10}));
    assert(changementHeure.actualiser(automne, 3600000) == 0);

    // Mode vacances : coupe l'alarme en cours et le report, sans modifier les réglages.
    Alarmes vacances;
    tm matin = {};
    matin.tm_year = 126;
    matin.tm_yday = 5;
    matin.tm_wday = 1;
    matin.tm_hour = 7;
    assert(vacances.configurer(0, {true, 7, 0, 2, 1}));
    assert(vacances.configurer(1, {true, 7, 0, 2, 1}));
    assert(vacances.configurer(2, {true, 7, 1, 2, 1}));
    assert(vacances.actualiser(matin, 0) == 3);
    assert(vacances.reporter(0, 0));
    vacances.definirVacances(true);
    assert(vacances.actives() == 0);
    assert(vacances.actualiser(matin, 120000) == 0 && vacances.actives() == 0);
    matin.tm_min = 1;
    assert(vacances.actualiser(matin, 120000) == 0 && vacances.actives() == 0);
    assert(vacances.configuration(2).active);
    // Au retour, l'horaire passé ne sonne pas en retard ; la semaine suivante sonne.
    vacances.definirVacances(false);
    assert(vacances.actualiser(matin, 120000) == 0);
    matin.tm_yday += 7;
    assert(vacances.actualiser(matin, 120000) == 4);
    puts("Tests des alarmes réussis.");
}
