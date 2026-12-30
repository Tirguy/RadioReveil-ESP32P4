#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/MesuresHA.cpp"
#include "MesuresHA.h"

#include <ArduinoJson.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

// Une réponse excessive est interrompue sans monopoliser la mémoire du réveil.
constexpr size_t MAX_OCTETS_REPONSE = 2 * 1024 * 1024;

struct LecteurMesure {
    LireOctetHA lire;
    void *contexte;
    size_t lus = 0;
    bool interrompu = false;
    bool limite = false;

    int read()
    {
        if (lus >= MAX_OCTETS_REPONSE) {
            limite = true;
            return -1;
        }
        ++lus;
        const int c = lire(contexte);
        if (c < 0) interrompu = true;
        return c;
    }

    size_t readBytes(char *tampon, size_t taille)
    {
        size_t lus = 0;
        while (lus < taille) {
            const int c = read();
            if (c < 0) break;
            tampon[lus++] = static_cast<char>(c);
        }
        return lus;
    }
};

ErreurMesureHA lireEtat(LireOctetHA lire, void *contexte, JsonDocument &document)
{
    JsonDocument filtre;
    filtre["state"] = true;
    filtre["attributes"]["unit_of_measurement"] = true;
    LecteurMesure lecteur{lire, contexte};
    const DeserializationError erreur = deserializeJson(
        document, lecteur, DeserializationOption::Filter(filtre),
        DeserializationOption::NestingLimit(20));
    if (erreur) {
        if (lecteur.limite) return ErreurMesureHA::TropGrande;
        if (lecteur.interrompu) return ErreurMesureHA::Interrompu;
        return ErreurMesureHA::FormatInvalide;
    }
    return ErreurMesureHA::Aucune;
}

// Convertit « 2026-12-30T11:00:00+01:00 » en secondes Unix ; -1 si invalide.
time_t lireDateISO(const char *texte)
{
    int annee, mois, jour, heure, minute, seconde, lus = 0;
    if (!texte || sscanf(texte, "%4d-%2d-%2dT%2d:%2d:%2d%n", &annee, &mois, &jour,
                         &heure, &minute, &seconde, &lus) != 6) return -1;
    if (mois < 1 || mois > 12 || jour < 1 || jour > 31) return -1;
    const char *reste = texte + lus;
    while (*reste == '.' || (*reste >= '0' && *reste <= '9')) ++reste;
    long decalage = 0;
    int heures = 0, minutes = 0;
    if ((*reste == '+' || *reste == '-') && sscanf(reste + 1, "%2d:%2d", &heures, &minutes) == 2) {
        decalage = (heures * 3600L + minutes * 60L) * (*reste == '-' ? -1 : 1);
    }
    // Nombre de jours depuis le 1er janvier 1970 (calendrier grégorien, année débutant en mars).
    const int a = annee - (mois <= 2);
    const int ere = a / 400;
    const int anneeEre = a - ere * 400;
    const int jourAnnee = (153 * (mois + (mois > 2 ? -3 : 9)) + 2) / 5 + jour - 1;
    const long jours = ere * 146097L + anneeEre * 365 + anneeEre / 4 - anneeEre / 100 +
                       jourAnnee - 719468L;
    return static_cast<time_t>(jours) * 86400 + heure * 3600 + minute * 60 + seconde - decalage;
}

int32_t dateLocale(const tm &date)
{
    return (date.tm_year + 1900) * 10000 + (date.tm_mon + 1) * 100 + date.tm_mday;
}

// NAN est ignoré : la première valeur connue initialise le minimum ou le maximum.
void garderMini(float &mini, float valeur)
{
    if (!std::isnan(valeur) && !(mini <= valeur)) mini = valeur;
}

void garderMaxi(float &maxi, float valeur)
{
    if (!std::isnan(valeur) && !(maxi >= valeur)) maxi = valeur;
}

} // Espace de noms privé.

ErreurMesureHA lireTemperatureHA(LireOctetHA lire, void *contexte, TemperatureHA &temperature)
{
    JsonDocument document;
    const ErreurMesureHA erreur = lireEtat(lire, contexte, document);
    if (erreur != ErreurMesureHA::Aucune) return erreur;
    const char *etat = document["state"];
    if (!etat || !*etat || std::string(etat) == "unknown" || std::string(etat) == "unavailable") {
        return ErreurMesureHA::Indisponible;
    }
    char *fin = nullptr;
    const double valeur = std::strtod(etat, &fin);
    if (fin == etat || *fin != '\0' || !std::isfinite(valeur) || valeur < -999 || valeur > 999) {
        return ErreurMesureHA::FormatInvalide;
    }
    const char *unite = document["attributes"]["unit_of_measurement"];
    if (!unite || (std::string(unite) != "\xC2\xB0" "C" &&
                   std::string(unite) != "\xC2\xB0" "F" && std::string(unite) != "K")) {
        return ErreurMesureHA::UniteInvalide;
    }
    temperature.valeur = valeur;
    temperature.unite = unite;
    return ErreurMesureHA::Aucune;
}

ErreurMesureHA lireMeteoHA(LireOctetHA lire, void *contexte, std::string &condition)
{
    JsonDocument document;
    const ErreurMesureHA erreur = lireEtat(lire, contexte, document);
    if (erreur != ErreurMesureHA::Aucune) return erreur;
    const char *etat = document["state"];
    if (!etat || !*etat || std::string(etat) == "unknown" || std::string(etat) == "unavailable") {
        return ErreurMesureHA::Indisponible;
    }
    if (strlen(etat) > 40) return ErreurMesureHA::FormatInvalide;
    condition = etat;
    return ErreurMesureHA::Aucune;
}

const char *symboleMeteoHA(const std::string &condition)
{
    if (condition == "sunny") return "\xef\x86\x85";
    if (condition == "clear-night") return "\xef\x86\x86";
    if (condition == "cloudy") return "\xef\x83\x82";
    if (condition == "partlycloudy") return "\xef\x9b\x84";
    if (condition == "rainy" || condition == "snowy-rainy") return "\xef\x9c\xbd";
    if (condition == "pouring") return "\xef\x9d\x80";
    if (condition == "snowy") return "\xef\x8b\x9c";
    if (condition == "hail") return "\xef\x9c\xbb";
    if (condition == "lightning" || condition == "lightning-rainy") return "\xef\x83\xa7";
    if (condition == "fog") return "\xef\x9d\x9f";
    if (condition == "windy" || condition == "windy-variant") return "\xef\x9c\xae";
    return "?";
}

const char *libelleMeteoHA(const std::string &condition)
{
    if (condition == "sunny") return "Ensoleille";
    if (condition == "clear-night") return "Nuit claire";
    if (condition == "cloudy") return "Nuageux";
    if (condition == "partlycloudy") return "Eclaircies";
    if (condition == "rainy") return "Pluie";
    if (condition == "pouring") return "Forte pluie";
    if (condition == "snowy") return "Neige";
    if (condition == "snowy-rainy") return "Pluie, neige";
    if (condition == "hail") return "Grele";
    if (condition == "lightning") return "Orage";
    if (condition == "lightning-rainy") return "Orage, pluie";
    if (condition == "fog") return "Brouillard";
    if (condition == "windy" || condition == "windy-variant") return "Venteux";
    if (condition == "exceptional") return "Exceptionnel";
    return "--";
}

ErreurMesureHA lirePrevisionsHA(LireOctetHA lire, void *contexte, TypePrevision type,
                                time_t maintenant, std::vector<PrevisionJour> &jours)
{
    jours.clear();
    JsonDocument filtre;
    // « * » : quel que soit le nom de l'entité météo.
    JsonObject champs = filtre["service_response"]["*"]["forecast"].add<JsonObject>();
    for (const char *champ : {"datetime", "condition", "temperature", "templow", "is_daytime"}) {
        champs[champ] = true;
    }
    JsonDocument document;
    LecteurMesure lecteur{lire, contexte};
    const DeserializationError erreur = deserializeJson(
        document, lecteur, DeserializationOption::Filter(filtre),
        DeserializationOption::NestingLimit(20));
    if (erreur) {
        if (lecteur.limite) return ErreurMesureHA::TropGrande;
        if (lecteur.interrompu) return ErreurMesureHA::Interrompu;
        return ErreurMesureHA::FormatInvalide;
    }

    tm local = {};
    localtime_r(&maintenant, &local);
    const int32_t aujourdhui = dateLocale(local);
    // Écart à 13 h de la prévision qui a fourni la condition de chaque jour.
    int ecarts[NOMBRE_JOURS_PREVISION] = {};
    JsonArray previsions;
    for (JsonPair entite : document["service_response"].as<JsonObject>()) {
        previsions = entite.value()["forecast"];
    }
    // HA fournit les prévisions dans l'ordre chronologique.
    for (JsonObject prevision : previsions) {
        const time_t instant = lireDateISO(prevision["datetime"]);
        if (instant < 0 || !localtime_r(&instant, &local)) continue;
        const int32_t date = dateLocale(local);
        if (date < aujourdhui) continue;
        size_t i = 0;
        while (i < jours.size() && jours[i].date != date) ++i;
        if (i == jours.size()) {
            if (jours.size() >= NOMBRE_JOURS_PREVISION) continue;
            PrevisionJour jour;
            jour.date = date;
            jour.jourSemaine = local.tm_wday;
            jours.push_back(jour);
            ecarts[i] = 1000;
        }
        PrevisionJour &jour = jours[i];
        const float temperature = prevision["temperature"] | NAN;
        const float basse = prevision["templow"] | NAN;
        const bool journee = prevision["is_daytime"] | true;
        int ecart = 0;
        if (type == TypePrevision::Horaire) {
            ecart = abs(local.tm_hour - 13);
            garderMini(jour.mini, temperature);
            garderMaxi(jour.maxi, temperature);
        } else if (type == TypePrevision::DeuxFoisParJour && !journee) {
            ecart = 100; // La nuit ne décrit le temps du jour qu'à défaut d'autre chose.
            garderMini(jour.mini, std::isnan(basse) ? temperature : basse);
        } else {
            garderMini(jour.mini, basse);
            garderMaxi(jour.maxi, temperature);
        }
        const char *condition = prevision["condition"];
        if (condition && strlen(condition) <= 40 && ecart < ecarts[i]) {
            jour.condition = condition;
            ecarts[i] = ecart;
        }
    }
    return jours.empty() ? ErreurMesureHA::Indisponible : ErreurMesureHA::Aucune;
}
