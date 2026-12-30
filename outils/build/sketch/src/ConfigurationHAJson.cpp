#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/ConfigurationHAJson.cpp"
#include "ConfigurationHAJson.h"

bool decoderConfigurationHA(JsonDocument &document, const char *donnees, size_t taille)
{
    return !deserializeJson(document, donnees, taille);
}
