#pragma once

#include <ArduinoJson.h>

// Copie les chaînes pour qu'elles restent valides après libération du tampon NVS.
bool decoderConfigurationHA(JsonDocument &document, const char *donnees, size_t taille);
