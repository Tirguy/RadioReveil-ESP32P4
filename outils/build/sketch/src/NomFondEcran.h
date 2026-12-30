#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/NomFondEcran.h"
#pragma once

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <string>

// 200 caractères suffisent pour une adresse de dossier ou d'image (100 à 500 possibles).
constexpr size_t LONGUEUR_URL_FOND_MAX = 200;
// URL puis SD, pour l'image de la météo puis pour l'image par défaut.
constexpr size_t NOMBRE_SOURCES_FOND = 4;

struct SourceFond {
    std::string adresse; // URL complète, ou fichier à la racine de la carte SD.
    bool distante = false;
};

// Image utilisée quand la météo est inconnue ou que son fichier manque.
constexpr char FOND_PAR_DEFAUT[] = "/inconnu.jpg";

// Donne le fichier de la carte SD pour une condition météo HA : « sunny » -> « /sunny.jpg ».
// Seuls les minuscules et le tiret sont acceptés, ce qui interdit tout autre chemin.
inline void cheminFondMeteo(const char *condition, char *chemin, size_t taille)
{
    const size_t longueur = condition ? strlen(condition) : 0;
    bool valide = longueur > 0 && longueur <= 32;
    for (size_t i = 0; valide && i < longueur; ++i) {
        valide = (condition[i] >= 'a' && condition[i] <= 'z') || condition[i] == '-';
    }
    if (valide) snprintf(chemin, taille, "/%s.jpg", condition);
    else snprintf(chemin, taille, "%s", FOND_PAR_DEFAUT);
}

// Vide (aucune URL) ou adresse http(s) sans espace ni caractère de contrôle.
inline bool urlFondValide(const std::string &url)
{
    if (url.empty()) return true;
    if (url.size() > LONGUEUR_URL_FOND_MAX) return false;
    for (const unsigned char c : url) {
        if (c <= 32 || c == 127) return false;
    }
    const size_t debutHote = url.rfind("http://", 0) == 0 ? 7
                             : url.rfind("https://", 0) == 0 ? 8 : 0;
    return debutHote != 0 && url.size() > debutHote && url[debutHote] != '/';
}

// Vrai si l'URL désigne une image unique (.jpg ou .jpeg) plutôt qu'un dossier.
inline bool urlFondEstImage(const std::string &url)
{
    std::string chemin = url.substr(0, url.find_first_of("?#"));
    for (char &c : chemin) {
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    }
    for (const char *extension : {".jpg", ".jpeg"}) {
        const size_t longueur = strlen(extension);
        if (chemin.size() > longueur &&
            chemin.compare(chemin.size() - longueur, longueur, extension) == 0) return true;
    }
    return false;
}

// Liste les images à essayer, de la plus prioritaire à la moins prioritaire.
// « chemin » est le fichier donné par cheminFondMeteo ; retourne le nombre de sources.
inline size_t sourcesFond(const std::string &url, const std::string &chemin,
                          SourceFond (&sources)[NOMBRE_SOURCES_FOND])
{
    size_t nombre = 0;
    const bool image = !url.empty() && urlFondEstImage(url);
    std::string dossier = image ? "" : url;
    while (!dossier.empty() && dossier.back() == '/') dossier.pop_back();
    // L'image unique est prioritaire sur toute la carte SD.
    if (image) sources[nombre++] = {url, true};
    if (!dossier.empty()) sources[nombre++] = {dossier + chemin, true};
    sources[nombre++] = {chemin, false};
    if (chemin != FOND_PAR_DEFAUT) {
        if (!dossier.empty()) sources[nombre++] = {dossier + FOND_PAR_DEFAUT, true};
        sources[nombre++] = {FOND_PAR_DEFAUT, false};
    }
    return nombre;
}
