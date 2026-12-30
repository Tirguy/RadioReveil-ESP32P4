#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/EntitesHA.cpp"
#include "EntitesHA.h"

#include <ArduinoJson.h>

namespace {

// Les objets sont filtrés au fil de l'eau, sans stocker leurs attributs volumineux.
constexpr size_t MAX_ENTITES_LUES = 10000;
constexpr size_t MAX_OCTETS_ENTITE = 2 * 1024 * 1024;
constexpr uint8_t IMBRICATION_MAX = 20;

int lireNonBlanc(LireOctetHA lire, void *contexte)
{
    int caractere;
    do {
        caractere = lire(contexte);
    } while (caractere == ' ' || caractere == '\n' || caractere == '\r' || caractere == '\t');
    return caractere;
}

char minusculeAscii(char caractere)
{
    return caractere >= 'A' && caractere <= 'Z' ? caractere + ('a' - 'A') : caractere;
}

bool correspondAuFiltre(const std::string &identifiant, const std::string &filtre)
{
    if (filtre.size() > identifiant.size()) return false;
    for (size_t debut = 0; debut <= identifiant.size() - filtre.size(); ++debut) {
        size_t position = 0;
        while (position < filtre.size() &&
               minusculeAscii(identifiant[debut + position]) == minusculeAscii(filtre[position])) {
            ++position;
        }
        if (position == filtre.size()) return true;
    }
    return false;
}

struct LecteurEntite {
    LireOctetHA lire;
    void *contexte;
    size_t lus = 0;
    bool interrompu = false;
    bool limite = false;

    int read()
    {
        if (lus >= MAX_OCTETS_ENTITE) {
            limite = true;
            return -1;
        }
        ++lus;
        if (lus == 1) return '{';
        const int c = lire(contexte);
        if (c < 0) interrompu = true;
        return c;
    }

    size_t readBytes(char *tampon, size_t longueur)
    {
        size_t count = 0;
        while (count < longueur) {
            const int c = read();
            if (c < 0) break;
            tampon[count++] = static_cast<char>(c);
        }
        return count;
    }
};

} // Espace de noms privé.

ErreurEntitesHA extraireEntitesHA(LireOctetHA lire, void *contexte, size_t debutCapteurs,
                                 const std::string &filtre, ListeEntitesHA &resultat)
{
    ListeEntitesHA nouvelles;
    JsonDocument filtreJson;
    filtreJson["entity_id"] = true;
    int debut = lireNonBlanc(lire, contexte);
    if (debut < 0) return ErreurEntitesHA::Interrompu;
    if (debut != '[') return ErreurEntitesHA::FormatInvalide;
    size_t nombre = 0;
    while (true) {
        const int caractere = lireNonBlanc(lire, contexte);
        if (caractere < 0) return ErreurEntitesHA::Interrompu;
        if (caractere == ']') break;
        if ((nombre > 0 && caractere != ',') ||
            (nombre == 0 && caractere != '{')) return ErreurEntitesHA::FormatInvalide;
        if (nombre >= MAX_ENTITES_LUES) return ErreurEntitesHA::TropDEntites;
        if (nombre > 0) {
            const int ouverture = lireNonBlanc(lire, contexte);
            if (ouverture < 0) return ErreurEntitesHA::Interrompu;
            if (ouverture != '{') return ErreurEntitesHA::FormatInvalide;
        }
        LecteurEntite lecteur{lire, contexte};
        JsonDocument document;
        const DeserializationError erreur = deserializeJson(
            document, lecteur, DeserializationOption::Filter(filtreJson),
            DeserializationOption::NestingLimit(IMBRICATION_MAX));
        if (erreur) {
            if (lecteur.limite) return ErreurEntitesHA::EntiteTropGrande;
            if (lecteur.interrompu) return ErreurEntitesHA::Interrompu;
            if (erreur == DeserializationError::TooDeep) return ErreurEntitesHA::ImbricationProfonde;
            if (erreur == DeserializationError::NoMemory) return ErreurEntitesHA::MemoireInsuffisante;
            return ErreurEntitesHA::FormatInvalide;
        }
        const char *identifiant = document["entity_id"];
        if (!identifiant) return ErreurEntitesHA::FormatInvalide;
        const std::string entite(identifiant);
        const bool capteur = entite.compare(0, 7, "sensor.") == 0;
        const bool meteo = entite.compare(0, 8, "weather.") == 0;
        const bool camera = entite.compare(0, 7, "camera.") == 0;
        if (capteur || meteo || camera) {
            const size_t debut = meteo ? 8 : 7; // Longueur du préfixe du domaine.
            if (entite.length() <= debut || entite.length() > 255) return ErreurEntitesHA::IdentifiantInvalide;
            for (size_t i = debut; i < entite.length(); ++i) {
                const char c = entite[i];
                if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_') {
                    return ErreurEntitesHA::IdentifiantInvalide;
                }
            }
            if (capteur) {
                ++nouvelles.totalCapteurs;
                if (correspondAuFiltre(entite, filtre)) {
                    if (nouvelles.totalCapteursCorrespondants >= debutCapteurs &&
                        nouvelles.capteurs.size() < NOMBRE_CAPTEURS_PAR_PAGE) nouvelles.capteurs.push_back(entite);
                    ++nouvelles.totalCapteursCorrespondants;
                }
            } else if (camera) {
                if (nouvelles.cameras.size() < NOMBRE_CAMERAS_HA_MAX) nouvelles.cameras.push_back(entite);
                ++nouvelles.totalCameras;
            } else {
                if (nouvelles.meteo.size() < NOMBRE_METEO_MAX) nouvelles.meteo.push_back(entite);
                ++nouvelles.totalMeteo;
            }
        }
        ++nombre;
    }
    resultat = std::move(nouvelles);
    return ErreurEntitesHA::Aucune;
}
