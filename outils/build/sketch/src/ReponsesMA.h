#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/ReponsesMA.h"
#pragma once

#include <ArduinoJson.h>

#include <string>
#include <vector>

// Analyse des réponses de l'API Music Assistant, testable sur PC (ArduinoJson seulement).

// Nombre de résultats demandés par recherche ; 5 à 25 gardent une page lisible.
constexpr size_t RESULTATS_MA_MAX = 10;
// Longueurs maximales conservées en mémoire et dans le stockage de la carte.
constexpr size_t TAILLE_URI_MA = 200;
constexpr size_t TAILLE_NOM_MA = 96;

struct ResultatMA {
    std::string uri;
    std::string nom;
};

// Types proposés par le portail, avec la clé correspondante de la réponse de recherche.
struct TypeMediaMA {
    const char *type;
    const char *cle;
    const char *libelle;
};

constexpr TypeMediaMA TYPES_MEDIA_MA[] = {
    {"track", "tracks", "Chanson"},
    {"artist", "artists", "Artiste"},
    {"playlist", "playlists", "Liste de lecture"},
    {"album", "albums", "Album"},
    {"radio", "radio", "Radio"},
};

inline const TypeMediaMA *trouverTypeMediaMA(const char *type)
{
    for (const TypeMediaMA &candidat : TYPES_MEDIA_MA) {
        if (std::string(candidat.type) == type) return &candidat;
    }
    return nullptr;
}

// Coupe un texte UTF-8 sans séparer les octets d'un même caractère.
inline std::string tronquerUtf8(const std::string &texte, size_t maximum)
{
    if (texte.size() <= maximum) return texte;
    size_t fin = maximum;
    while (fin > 0 && (static_cast<unsigned char>(texte[fin]) & 0xC0) == 0x80) --fin;
    return texte.substr(0, fin);
}

// Ne conserve en mémoire que les champs utiles d'une réponse de recherche.
inline void preparerFiltreRechercheMA(JsonDocument &filtre, const TypeMediaMA &type)
{
    filtre[type.cle][0]["uri"] = true;
    filtre[type.cle][0]["name"] = true;
    filtre[type.cle][0]["artists"][0]["name"] = true;
}

inline std::vector<ResultatMA> extraireResultatsMA(JsonVariantConst racine, const TypeMediaMA &type)
{
    std::vector<ResultatMA> resultats;
    for (JsonVariantConst element : racine[type.cle].as<JsonArrayConst>()) {
        const std::string uri = element["uri"] | "";
        std::string nom = element["name"] | "";
        // Un URI trop long serait inutilisable après troncature : on l'ignore.
        if (uri.empty() || uri.size() > TAILLE_URI_MA || nom.empty()) continue;
        const char *artiste = element["artists"][0]["name"] | "";
        if (artiste[0] != '\0') nom += std::string(" - ") + artiste;
        resultats.push_back({uri, tronquerUtf8(nom, TAILLE_NOM_MA)});
        if (resultats.size() >= RESULTATS_MA_MAX) break;
    }
    return resultats;
}

// Radios affichées sur l'écran : 24 limitent la mémoire LVGL ; 10 à 30 sont raisonnables.
constexpr size_t RADIOS_MA_MAX = 24;

// La liste de la bibliothèque est un tableau (contrairement à la recherche).
inline void preparerFiltreRadiosMA(JsonDocument &filtre)
{
    filtre[0]["uri"] = true;
    filtre[0]["name"] = true;
}

inline std::vector<ResultatMA> extraireRadiosMA(JsonVariantConst racine)
{
    std::vector<ResultatMA> radios;
    for (JsonVariantConst element : racine.as<JsonArrayConst>()) {
        const std::string uri = element["uri"] | "";
        const std::string nom = element["name"] | "";
        if (uri.empty() || uri.size() > TAILLE_URI_MA || nom.empty()) continue;
        radios.push_back({uri, tronquerUtf8(nom, TAILLE_NOM_MA)});
        if (radios.size() >= RADIOS_MA_MAX) break;
    }
    return radios;
}

inline void preparerFiltreLecteursMA(JsonDocument &filtre)
{
    filtre[0]["player_id"] = true;
    filtre[0]["output_protocols"][0]["output_protocol_id"] = true;
}

// Music Assistant peut envelopper le lecteur Sendspin dans un lecteur « universel » :
// la file de lecture porte alors l'identifiant du parent.
inline std::string trouverFileLectureMA(JsonVariantConst racine, const std::string &identifiant)
{
    if (identifiant.empty()) return "";
    std::string parent;
    for (JsonVariantConst lecteur : racine.as<JsonArrayConst>()) {
        const std::string id = lecteur["player_id"] | "";
        for (JsonVariantConst protocole : lecteur["output_protocols"].as<JsonArrayConst>()) {
            if (identifiant == (protocole["output_protocol_id"] | "") && id != identifiant) {
                return id;
            }
        }
        if (id == identifiant) parent = id;
    }
    return parent;
}
