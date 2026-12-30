#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/SignalWifi.h"
#pragma once

// Quatre niveaux indicatifs ; d'autres seuils conviendraient selon l'environnement.
inline int niveauSignalWifi(int dbm)
{
    if (dbm >= 0 || dbm < -127) return 0;
    if (dbm >= -55) return 4;
    if (dbm >= -67) return 3;
    if (dbm >= -75) return 2;
    return 1;
}
