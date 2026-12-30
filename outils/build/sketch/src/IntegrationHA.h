#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/IntegrationHA.h"
#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <vector>

#include "MesuresHA.h"
#include "MosaiqueCameras.h"

struct ParametresHA {
    String adresse;
    String jeton;
    String certificat;
    String temperatureChambre;
    String temperatureJardin;
    String meteo;
    // Caméras affichées en mosaïque ; chaîne vide = emplacement inutilisé.
    String cameras[NOMBRE_CAMERAS_MAX];
};

struct ParametresMQTT {
    String serveur;
    uint16_t port = 1883;
    bool tls = false;
    String utilisateur;
    String motDePasse;
    String certificat;
};

struct EntitesHA {
    std::vector<String> capteurs;
    std::vector<String> meteo;
    std::vector<String> cameras;
    String message;
    bool enCours = false;
    bool disponible = false;
    size_t debutCapteurs = 0;
    size_t totalCapteurs = 0;
    size_t totalCapteursCorrespondants = 0;
    size_t totalMeteo = 0;
    String filtre;
};

struct MesuresEcranHA {
    String chambre = "--";
    String jardin = "--";
    String condition;
    String diagnostic = "Donnees HA en attente.";
    uint32_t revision = 0;
};

struct PrevisionsEcranHA {
    std::vector<PrevisionJour> jours;
    String message = "Chargement...";
    uint32_t revision = 0;
};

class IntegrationHA {
public:
    bool commencer(Preferences &stockage);
    const ParametresHA &homeAssistant() const { return ha_; }
    const ParametresMQTT &mqtt() const { return mqtt_; }
    bool enregistrerHA(const ParametresHA &configuration);
    bool enregistrerMQTT(const ParametresMQTT &configuration);
    bool rechercherEntites(size_t debutCapteurs, const String &filtre);
    EntitesHA entites();
    void actualiserMesures(bool connexionDisponible);
    MesuresEcranHA mesures();
    // Lance si nécessaire la lecture des prévisions ; sans effet si elles sont récentes.
    void demanderPrevisions();
    PrevisionsEcranHA previsions();

private:
    struct Recherche;
    struct RequeteMesures;
    static void tacheRecherche(void *argument);
    static void tacheMesures(void *argument);
    static void tachePrevisions(void *argument);
    void terminerRecherche(EntitesHA &resultat);
    Preferences *stockage_ = nullptr;
    SemaphoreHandle_t verrou_ = nullptr;
    ParametresHA ha_;
    ParametresMQTT mqtt_;
    EntitesHA entites_;
    MesuresEcranHA mesures_;
    uint32_t revisionConfiguration_ = 0;
    uint32_t debutDerniereRequete_ = 0;
    // Chaque entité expire séparément : un capteur en échec ne vieillit pas les autres.
    CacheMesureHA cacheChambre_;
    CacheMesureHA cacheJardin_;
    CacheMesureHA cacheMeteo_;
    bool mesuresEnCours_ = false;
    bool requeteDejaLancee_ = false;
    bool connexionPrecedente_ = false;
    PrevisionsEcranHA previsions_;
    // Entité et serveur des prévisions en cache : un changement les rend périmées.
    String sourcePrevisions_;
    uint32_t dateDemandePrevisions_ = 0;
    bool previsionsEnCours_ = false;
};
