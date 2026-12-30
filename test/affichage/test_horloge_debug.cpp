#include "../../RadioReveil/src/HorlogeEcran.h"

#include <cassert>
#include <cstring>

int main()
{
    tm heure = {};
    heure.tm_hour = 7;
    heure.tm_min = 5;
    heure.tm_sec = 9;
    char texte[9];
    assert(formaterHeureEcran(texte, sizeof(texte), heure, true));
    assert(std::strcmp(texte, "07:05:09") == 0);
    assert(formaterHeureEcran(texte, sizeof(texte), heure, false));
    assert(std::strcmp(texte, "07:05") == 0);
    heure.tm_sec = 59;
    assert(formaterHeureEcran(texte, sizeof(texte), heure, false));
    assert(std::strcmp(texte, "07:05") == 0);
    char tropPetit[5];
    assert(!formaterHeureEcran(tropPetit, sizeof(tropPetit), heure, false));
}
