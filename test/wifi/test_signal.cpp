#include "../../RadioReveil/src/SignalWifi.h"

#include <cassert>
#include <cstdio>

int main()
{
    assert(niveauSignalWifi(0) == 0);
    assert(niveauSignalWifi(-128) == 0);
    assert(niveauSignalWifi(-55) == 4);
    assert(niveauSignalWifi(-56) == 3);
    assert(niveauSignalWifi(-67) == 3);
    assert(niveauSignalWifi(-68) == 2);
    assert(niveauSignalWifi(-75) == 2);
    assert(niveauSignalWifi(-76) == 1);
    assert(niveauSignalWifi(-127) == 1);
    puts("Niveaux du signal Wi-Fi : tests réussis.");
}
