#include "ConfigurationHAJson.h"

bool decoderConfigurationHA(JsonDocument &document, const char *donnees, size_t taille)
{
    return !deserializeJson(document, donnees, taille);
}
