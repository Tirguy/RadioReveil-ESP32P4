#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/IntegrationHA.cpp"
#include "IntegrationHA.h"
#include "ConfigurationHAJson.h"
#include "EntitesHA.h"
#include "MesuresHA.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>

#include <new>
#include <utility>

namespace {

// Délai borné pour une lecture réseau sans réponse.
constexpr uint32_t DELAI_LECTURE_MS = 5000;
// Cinq minutes réduisent les connexions HTTPS ; une minute actualiserait plus souvent.
constexpr uint32_t INTERVALLE_MESURES_MS = 5 * 60 * 1000;
// Dix minutes bornent l'âge du cache même si HA ou le Wi-Fi ne répond plus.
constexpr uint32_t VALIDITE_MESURES_MS = 10 * 60 * 1000;
// Les prévisions changent peu : une relecture toutes les 30 minutes suffit.
constexpr uint32_t VALIDITE_PREVISIONS_MS = 30 * 60 * 1000;
// Après un échec, attente avant une nouvelle tentative pour ne pas saturer HA.
constexpr uint32_t REESSAI_PREVISIONS_MS = 60 * 1000;

bool lireDocument(Preferences &stockage, const char *cle, JsonDocument &document)
{
    const size_t taille = stockage.getBytesLength(cle);
    if (taille == 0) return !stockage.isKey(cle);
    // Deux certificats sont stockés séparément ; chaque bloc reste borné.
    if (taille > 8192) return false;
    std::vector<char> donnees(taille);
    if (stockage.getBytes(cle, donnees.data(), taille) != taille) return false;
    return decoderConfigurationHA(document, donnees.data(), taille);
}

bool enregistrerDocument(Preferences &stockage, const char *cle, const JsonDocument &document)
{
    String donnees;
    const size_t taille = measureJson(document);
    if (!donnees.reserve(taille + 1) || serializeJson(document, donnees) != taille) return false;
    return stockage.putBytes(cle, donnees.c_str(), taille) == taille;
}

int lireCaractere(void *contexte)
{
    NetworkClient &client = *static_cast<NetworkClient *>(contexte);
    const uint32_t debut = millis();
    while (!client.available()) {
        if (!client.connected() || millis() - debut >= DELAI_LECTURE_MS) return -1;
        delay(10);
    }
    return client.read();
}

bool preparerRequete(HTTPClient &http, NetworkClientSecure &client,
                     const ParametresHA &configuration, const String &chemin)
{
    if (configuration.certificat.isEmpty()) client.useBuiltinCACertBundle();
    else client.setCACert(configuration.certificat.c_str());
    client.setHandshakeTimeout(10);
    String url = configuration.adresse;
    while (url.endsWith("/")) url.remove(url.length() - 1);
    url += chemin;
    http.setConnectTimeout(5000);
    http.setTimeout(DELAI_LECTURE_MS);
    http.useHTTP10(true);
    if (!http.begin(client, url)) return false;
    http.addHeader("Authorization", String("Bearer ") + configuration.jeton);
    http.addHeader("Accept", "application/json");
    return true;
}

String lireMesure(const ParametresHA &configuration, const String &identifiant,
                  bool meteo, String &diagnostic)
{
    if (identifiant.isEmpty()) return meteo ? "" : "--";
    NetworkClientSecure client;
    HTTPClient http;
    if (!preparerRequete(http, client, configuration, String("/api/states/") + identifiant)) {
        diagnostic = "adresse HA invalide";
        return meteo ? "" : "--";
    }
    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        diagnostic = code > 0 ? String("HTTP ") + code : String("connexion HTTPS : ") + code;
        http.end();
        return meteo ? "" : "--";
    }
    NetworkClient &flux = http.getStream();
    ErreurMesureHA erreur;
    String valeur;
    if (meteo) {
        std::string condition;
        erreur = lireMeteoHA(lireCaractere, &flux, condition);
        if (erreur == ErreurMesureHA::Aucune) {
            valeur = condition.c_str();
            if (strcmp(symboleMeteoHA(condition), "?") == 0) diagnostic = "condition non prise en charge";
        }
    } else {
        TemperatureHA temperature;
        erreur = lireTemperatureHA(lireCaractere, &flux, temperature);
        if (erreur == ErreurMesureHA::Aucune) {
            char texte[32];
            snprintf(texte, sizeof(texte), "%.1f %s", temperature.valeur, temperature.unite.c_str());
            valeur = texte;
        }
    }
    http.end();
    if (erreur != ErreurMesureHA::Aucune) {
        switch (erreur) {
        case ErreurMesureHA::Interrompu: diagnostic = "lecture interrompue"; break;
        case ErreurMesureHA::FormatInvalide: diagnostic = "etat ou JSON invalide"; break;
        case ErreurMesureHA::TropGrande: diagnostic = "reponse trop grande"; break;
        case ErreurMesureHA::Indisponible: diagnostic = "entite indisponible"; break;
        case ErreurMesureHA::UniteInvalide: diagnostic = "unite de temperature invalide"; break;
        case ErreurMesureHA::Aucune: break;
        }
        return meteo ? "" : "--";
    }
    return valeur;
}

} // Espace de noms privé.

struct IntegrationHA::Recherche {
    IntegrationHA *integration;
    ParametresHA configuration;
    size_t debutCapteurs;
    String filtre;
};

struct IntegrationHA::RequeteMesures {
    IntegrationHA *integration;
    ParametresHA configuration;
    uint32_t revision;
};

void IntegrationHA::demanderPrevisions()
{
    if (!verrou_) return;
    const String source = ha_.adresse + "|" + ha_.meteo;
    xSemaphoreTake(verrou_, portMAX_DELAY);
    if (source != sourcePrevisions_ && !previsionsEnCours_) {
        sourcePrevisions_ = source;
        const uint32_t revision = previsions_.revision + 1;
        previsions_ = PrevisionsEcranHA{};
        previsions_.revision = revision;
        dateDemandePrevisions_ = 0;
    }
    const uint32_t validite = previsions_.jours.empty() ? REESSAI_PREVISIONS_MS
                                                        : VALIDITE_PREVISIONS_MS;
    if (previsionsEnCours_ ||
        (dateDemandePrevisions_ != 0 && millis() - dateDemandePrevisions_ < validite)) {
        xSemaphoreGive(verrou_);
        return;
    }
    const char *probleme = nullptr;
    if (ha_.adresse.isEmpty() || ha_.jeton.isEmpty() || ha_.meteo.isEmpty()) {
        probleme = "Choisir l'entite meteo dans le portail web, onglet Home Assistant.";
    } else if (WiFi.status() != WL_CONNECTED) {
        probleme = "Wi-Fi indisponible.";
    } else {
        RequeteMesures *requete = new (std::nothrow) RequeteMesures{this, ha_, 0};
        previsionsEnCours_ = true;
        dateDemandePrevisions_ = millis();
        if (!requete || xTaskCreate(tachePrevisions, "previsions_ha", 12288, requete, 1,
                                    nullptr) != pdPASS) {
            delete requete;
            previsionsEnCours_ = false;
            probleme = "Memoire insuffisante pour lire les previsions.";
        }
    }
    if (probleme && previsions_.message != probleme) {
        previsions_.message = probleme;
        ++previsions_.revision;
    }
    xSemaphoreGive(verrou_);
}

PrevisionsEcranHA IntegrationHA::previsions()
{
    if (!verrou_) return PrevisionsEcranHA{};
    xSemaphoreTake(verrou_, portMAX_DELAY);
    PrevisionsEcranHA copie = previsions_;
    xSemaphoreGive(verrou_);
    return copie;
}

void IntegrationHA::tachePrevisions(void *argument)
{
    RequeteMesures *requete = static_cast<RequeteMesures *>(argument);
    const ParametresHA &configuration = requete->configuration;
    std::vector<PrevisionJour> jours;
    String message = "Cette entite meteo ne fournit pas de previsions.";
    // Chaque intégration météo n'accepte que certains types : on les essaie dans l'ordre.
    const char *types[] = {"daily", "twice_daily", "hourly"};
    for (uint8_t i = 0; i < 3; ++i) {
        NetworkClientSecure client;
        HTTPClient http;
        if (!preparerRequete(http, client, configuration,
                             "/api/services/weather/get_forecasts?return_response")) {
            message = "Adresse HA invalide.";
            break;
        }
        http.addHeader("Content-Type", "application/json");
        const int code = http.POST(String("{\"entity_id\":\"") + configuration.meteo +
                                   "\",\"type\":\"" + types[i] + "\"}");
        if (code == HTTP_CODE_OK) {
            const ErreurMesureHA erreur = lirePrevisionsHA(
                lireCaractere, &http.getStream(), static_cast<TypePrevision>(i),
                time(nullptr), jours);
            http.end();
            if (erreur == ErreurMesureHA::Aucune) break;
            if (erreur != ErreurMesureHA::Indisponible) message = "Reponse HA illisible.";
            continue;
        }
        http.end();
        // 400 ou 500 : type non pris en charge, on essaie le suivant.
        if (code == 400 || code == 500) continue;
        message = code == 401 || code == 403 ? String("Jeton HA refuse.")
                : code < 0 ? String("Home Assistant injoignable.")
                : "HA : HTTP " + String(code);
        break;
    }
    if (jours.empty()) Serial.println("Previsions meteo : " + message);
    else message = "";

    IntegrationHA &integration = *requete->integration;
    xSemaphoreTake(integration.verrou_, portMAX_DELAY);
    integration.previsionsEnCours_ = false;
    // Après un échec, les prévisions précédentes restent affichées avec le message.
    if (!jours.empty()) integration.previsions_.jours = std::move(jours);
    integration.previsions_.message = message;
    ++integration.previsions_.revision;
    xSemaphoreGive(integration.verrou_);
    delete requete;
    vTaskDelete(nullptr);
}

bool IntegrationHA::commencer(Preferences &stockage)
{
    stockage_ = &stockage;
    verrou_ = xSemaphoreCreateMutex();
    if (!verrou_) return false;
    JsonDocument documentHA;
    JsonDocument documentMQTT;
    if (!lireDocument(stockage, "ha_config", documentHA) ||
        !lireDocument(stockage, "mqtt_config", documentMQTT)) return false;
    ha_.adresse = documentHA["adresse"] | "";
    ha_.jeton = documentHA["jeton"] | "";
    ha_.certificat = documentHA["certificat"] | "";
    ha_.temperatureChambre = documentHA["chambre"] | "";
    ha_.temperatureJardin = documentHA["jardin"] | "";
    ha_.meteo = documentHA["meteo"] | "";
    for (uint8_t i = 0; i < NOMBRE_CAMERAS_MAX; ++i) {
        ha_.cameras[i] = documentHA["cameras"][i] | "";
    }
    mqtt_.serveur = documentMQTT["serveur"] | "";
    mqtt_.port = documentMQTT["port"] | 1883;
    mqtt_.tls = documentMQTT["tls"] | false;
    mqtt_.utilisateur = documentMQTT["utilisateur"] | "";
    mqtt_.motDePasse = documentMQTT["motdepasse"] | "";
    mqtt_.certificat = documentMQTT["certificat"] | "";
    return true;
}

bool IntegrationHA::enregistrerHA(const ParametresHA &configuration)
{
    if (!stockage_) return false;
    JsonDocument document;
    document["adresse"] = configuration.adresse;
    document["jeton"] = configuration.jeton;
    document["certificat"] = configuration.certificat;
    document["chambre"] = configuration.temperatureChambre;
    document["jardin"] = configuration.temperatureJardin;
    document["meteo"] = configuration.meteo;
    for (const String &camera : configuration.cameras) document["cameras"].add(camera);
    if (document.overflowed() || !enregistrerDocument(*stockage_, "ha_config", document)) return false;
    const bool connexionModifiee = ha_.adresse != configuration.adresse ||
                                   ha_.jeton != configuration.jeton ||
                                   ha_.certificat != configuration.certificat;
    const bool mesuresModifiees = connexionModifiee ||
                                  ha_.temperatureChambre != configuration.temperatureChambre ||
                                  ha_.temperatureJardin != configuration.temperatureJardin ||
                                  ha_.meteo != configuration.meteo;
    if (verrou_ && mesuresModifiees) {
        xSemaphoreTake(verrou_, portMAX_DELAY);
        ++revisionConfiguration_;
        const uint32_t revisionAffichage = mesures_.revision + 1;
        mesures_ = MesuresEcranHA{};
        mesures_.revision = revisionAffichage;
        cacheChambre_ = CacheMesureHA{};
        cacheJardin_ = CacheMesureHA{};
        cacheMeteo_ = CacheMesureHA{};
        requeteDejaLancee_ = false;
        if (connexionModifiee) {
            entites_.capteurs.clear();
            entites_.meteo.clear();
            entites_.cameras.clear();
            entites_.disponible = false;
            entites_.filtre = "";
            entites_.message = "Configuration modifiee : relancer la recherche des entites.";
        }
        xSemaphoreGive(verrou_);
    }
    ha_ = configuration;
    return true;
}

bool IntegrationHA::enregistrerMQTT(const ParametresMQTT &configuration)
{
    if (!stockage_) return false;
    JsonDocument document;
    document["serveur"] = configuration.serveur;
    document["port"] = configuration.port;
    document["tls"] = configuration.tls;
    document["utilisateur"] = configuration.utilisateur;
    document["motdepasse"] = configuration.motDePasse;
    document["certificat"] = configuration.certificat;
    if (document.overflowed() || !enregistrerDocument(*stockage_, "mqtt_config", document)) return false;
    mqtt_ = configuration;
    return true;
}

bool IntegrationHA::rechercherEntites(size_t debutCapteurs, const String &filtre)
{
    if (!verrou_ || ha_.adresse.isEmpty() || ha_.jeton.isEmpty() ||
        WiFi.status() != WL_CONNECTED) return false;
    xSemaphoreTake(verrou_, portMAX_DELAY);
    if (entites_.enCours || mesuresEnCours_) {
        xSemaphoreGive(verrou_);
        return false;
    }
    entites_.enCours = true;
    entites_.message = "Recherche en cours...";
    entites_.filtre = filtre;
    xSemaphoreGive(verrou_);
    Recherche *recherche = new (std::nothrow) Recherche{this, ha_, debutCapteurs, filtre};
    if (recherche && xTaskCreate(tacheRecherche, "recherche_ha", 12288, recherche, 1, nullptr) == pdPASS) return true;
    delete recherche;
    EntitesHA erreur;
    erreur.message = "Impossible de demarrer la recherche : memoire insuffisante.";
    terminerRecherche(erreur);
    return false;
}

EntitesHA IntegrationHA::entites()
{
    if (!verrou_) {
        EntitesHA erreur;
        erreur.message = "Initialisation du stockage ou du diagnostic impossible.";
        return erreur;
    }
    xSemaphoreTake(verrou_, portMAX_DELAY);
    EntitesHA copie = entites_;
    xSemaphoreGive(verrou_);
    return copie;
}

void IntegrationHA::terminerRecherche(EntitesHA &resultat)
{
    xSemaphoreTake(verrou_, portMAX_DELAY);
    resultat.enCours = false;
    entites_ = std::move(resultat);
    xSemaphoreGive(verrou_);
}

void IntegrationHA::tacheRecherche(void *argument)
{
    Recherche *recherche = static_cast<Recherche *>(argument);
    EntitesHA resultat;
    resultat.filtre = recherche->filtre;
    NetworkClientSecure client;
    HTTPClient http;
    if (!preparerRequete(http, client, recherche->configuration, "/api/states")) {
        resultat.message = "Adresse HTTPS invalide ou connexion impossible.";
    } else {
        const int code = http.GET();
        if (code == 401) {
            resultat.message = "Home Assistant refuse le jeton (HTTP 401) : verifier ou renouveler le jeton.";
        } else if (code == 403) {
            resultat.message = "Acces refuse par Home Assistant (HTTP 403) : verifier les autorisations.";
        } else if (code < 0) {
            char descriptionTLS[160] = {};
            const int erreurTLS = client.lastError(descriptionTLS, sizeof(descriptionTLS));
            resultat.message = "Connexion HTTPS impossible. Code transport : " + String(code);
            if (erreurTLS != 0) {
                resultat.message += " ; code TLS : " + String(erreurTLS) + " (";
                resultat.message += descriptionTLS;
                resultat.message += "). Verifier le certificat CA, le nom du serveur et l'heure.";
            } else {
                resultat.message += ". Verifier le Wi-Fi, le DNS, le serveur et son port.";
            }
        } else if (code != HTTP_CODE_OK) {
            resultat.message = "Home Assistant a repondu HTTP " + String(code) +
                               ". Verifier l'adresse et l'acces a /api/states ; les redirections ne sont pas suivies.";
        } else {
            NetworkClient &flux = http.getStream();
            flux.setTimeout(DELAI_LECTURE_MS);
            ListeEntitesHA liste;
            const ErreurEntitesHA erreur = extraireEntitesHA(lireCaractere, &flux, recherche->debutCapteurs,
                                                            recherche->filtre.c_str(), liste);
            switch (erreur) {
            case ErreurEntitesHA::Interrompu:
                resultat.message = "Lecture interrompue : le serveur a ferme la connexion ou le delai de reception est depasse.";
                break;
            case ErreurEntitesHA::FormatInvalide:
                resultat.message = "Reponse HA invalide : le format JSON de /api/states est inattendu.";
                break;
            case ErreurEntitesHA::EntiteTropGrande:
                resultat.message = "Une entite HA depasse la limite de lecture de 2 Mio.";
                break;
            case ErreurEntitesHA::TropDEntites:
                resultat.message = "Le serveur depasse la limite de 10000 entites examinees.";
                break;
            case ErreurEntitesHA::IdentifiantInvalide:
                resultat.message = "Un identifiant de capteur, de meteo ou de camera recu de HA est invalide.";
                break;
            case ErreurEntitesHA::ImbricationProfonde:
                resultat.message = "Une entite HA contient des attributs trop profondement imbriques.";
                break;
            case ErreurEntitesHA::MemoireInsuffisante:
                resultat.message = "Memoire insuffisante pour lire une entite HA.";
                break;
            case ErreurEntitesHA::Aucune:
                if (recherche->debutCapteurs > 0 &&
                    recherche->debutCapteurs >= liste.totalCapteursCorrespondants) {
                    resultat.message = "La liste des capteurs a change ; relancer la recherche depuis la premiere page.";
                    break;
                }
                for (const std::string &entite : liste.capteurs) resultat.capteurs.emplace_back(entite.c_str());
                for (const std::string &entite : liste.meteo) resultat.meteo.emplace_back(entite.c_str());
                for (const std::string &entite : liste.cameras) resultat.cameras.emplace_back(entite.c_str());
                resultat.totalCapteurs = liste.totalCapteurs;
                resultat.totalCapteursCorrespondants = liste.totalCapteursCorrespondants;
                resultat.totalMeteo = liste.totalMeteo;
                resultat.debutCapteurs = recherche->debutCapteurs;
                resultat.filtre = recherche->filtre;
                resultat.message = "Entites chargees : " + String(liste.totalCapteurs) +
                                   " capteurs, " + String(liste.totalMeteo) + " entites meteo et " +
                                   String(liste.totalCameras) + " cameras.";
                if (liste.totalMeteo > NOMBRE_METEO_MAX) {
                    resultat.message += " Seules les 32 premieres entites meteo sont proposees.";
                }
                resultat.disponible = true;
                break;
            }
        }
        http.end();
    }
    recherche->integration->terminerRecherche(resultat);
    delete recherche;
    vTaskDelete(nullptr);
}

MesuresEcranHA IntegrationHA::mesures()
{
    if (!verrou_) return MesuresEcranHA{};
    xSemaphoreTake(verrou_, portMAX_DELAY);
    MesuresEcranHA copie = mesures_;
    xSemaphoreGive(verrou_);
    return copie;
}

void IntegrationHA::actualiserMesures(bool connexionDisponible)
{
    if (!verrou_) return;
    const uint32_t maintenant = millis();
    xSemaphoreTake(verrou_, portMAX_DELAY);
    if (connexionDisponible != connexionPrecedente_) {
        connexionPrecedente_ = connexionDisponible;
        ++revisionConfiguration_;
        mesures_.diagnostic = connexionDisponible
            ? "Connexion disponible : actualisation HA en attente."
            : "Wi-Fi ou horloge indisponible : dernieres mesures conservees temporairement.";
        requeteDejaLancee_ = false;
    }
    const bool chambreExpiree = cacheChambre_.expirer(maintenant, VALIDITE_MESURES_MS);
    const bool jardinExpire = cacheJardin_.expirer(maintenant, VALIDITE_MESURES_MS);
    const bool meteoExpiree = cacheMeteo_.expirer(maintenant, VALIDITE_MESURES_MS);
    if (chambreExpiree || jardinExpire || meteoExpiree) {
        if (chambreExpiree) mesures_.chambre = "--";
        if (jardinExpire) mesures_.jardin = "--";
        if (meteoExpiree) mesures_.condition = "";
        mesures_.diagnostic += " Certaines mesures HA ont expire.";
        ++mesures_.revision;
    }
    const bool configure = !ha_.adresse.isEmpty() && !ha_.jeton.isEmpty() &&
                            (!ha_.temperatureChambre.isEmpty() || !ha_.temperatureJardin.isEmpty() ||
                             !ha_.meteo.isEmpty());
    if (!connexionDisponible || !configure || mesuresEnCours_ || entites_.enCours ||
        (requeteDejaLancee_ && maintenant - debutDerniereRequete_ < INTERVALLE_MESURES_MS)) {
        xSemaphoreGive(verrou_);
        return;
    }
    mesuresEnCours_ = true;
    requeteDejaLancee_ = true;
    debutDerniereRequete_ = maintenant;
    const uint32_t revision = revisionConfiguration_;
    xSemaphoreGive(verrou_);

    RequeteMesures *requete = new (std::nothrow) RequeteMesures{this, ha_, revision};
    if (requete && xTaskCreate(tacheMesures, "mesures_ha", 12288, requete, 1, nullptr) == pdPASS) return;
    delete requete;
    xSemaphoreTake(verrou_, portMAX_DELAY);
    mesuresEnCours_ = false;
    mesures_.diagnostic = "Impossible de demarrer la lecture HA : memoire insuffisante ; cache conserve temporairement.";
    xSemaphoreGive(verrou_);
    Serial.println("Erreur : lancement de la lecture HA impossible.");
}

void IntegrationHA::tacheMesures(void *argument)
{
    RequeteMesures *requete = static_cast<RequeteMesures *>(argument);
    MesuresEcranHA resultat;
    String erreurChambre, erreurJardin, erreurMeteo;
    resultat.chambre = lireMesure(requete->configuration, requete->configuration.temperatureChambre,
                                   false, erreurChambre);
    resultat.jardin = lireMesure(requete->configuration, requete->configuration.temperatureJardin,
                                  false, erreurJardin);
    resultat.condition = lireMesure(requete->configuration, requete->configuration.meteo,
                                    true, erreurMeteo);
    resultat.diagnostic = "Derniere lecture HA terminee.";
    if (!erreurChambre.isEmpty() || !erreurJardin.isEmpty() || !erreurMeteo.isEmpty()) {
        resultat.diagnostic = "Lecture HA :";
        if (!erreurChambre.isEmpty()) resultat.diagnostic += " chambre : " + erreurChambre + ";";
        if (!erreurJardin.isEmpty()) resultat.diagnostic += " jardin : " + erreurJardin + ";";
        if (!erreurMeteo.isEmpty()) resultat.diagnostic += " meteo : " + erreurMeteo + ";";
        Serial.println(resultat.diagnostic);
    }
    IntegrationHA &integration = *requete->integration;
    xSemaphoreTake(integration.verrou_, portMAX_DELAY);
    integration.mesuresEnCours_ = false;
    if (requete->revision == integration.revisionConfiguration_) {
        const uint32_t maintenant = millis();
        if (resultat.chambre != "--") integration.cacheChambre_.actualiser(resultat.chambre.c_str(), maintenant);
        if (resultat.jardin != "--") integration.cacheJardin_.actualiser(resultat.jardin.c_str(), maintenant);
        if (!resultat.condition.isEmpty()) integration.cacheMeteo_.actualiser(resultat.condition.c_str(), maintenant);
        resultat.chambre = integration.cacheChambre_.valeur().empty() ? "--" : integration.cacheChambre_.valeur().c_str();
        resultat.jardin = integration.cacheJardin_.valeur().empty() ? "--" : integration.cacheJardin_.valeur().c_str();
        resultat.condition = integration.cacheMeteo_.valeur().c_str();
        if (!erreurChambre.isEmpty() || !erreurJardin.isEmpty() || !erreurMeteo.isEmpty()) {
            resultat.diagnostic += " Dernieres mesures conservees temporairement si disponibles.";
        }
        resultat.revision = integration.mesures_.revision + 1;
        integration.mesures_ = resultat;
    }
    xSemaphoreGive(integration.verrou_);
    delete requete;
    vTaskDelete(nullptr);
}
