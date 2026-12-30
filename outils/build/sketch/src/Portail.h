#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/Portail.h"
#pragma once

#include <Arduino.h>
#include <WebServer.h>

#include "Alarmes.h"
#include "EffacementConfiguration.h"
#include "IntegrationHA.h"
#include "MusiqueMA.h"

enum class EtatConnexionPortail { NonConfigure, Connexion, Connecte, Echec, Erreur };

class Portail {
public:
    using EnregistrerWifi = bool (*)(const String &, const String &);
    using EnregistrerAlarme = bool (*)(uint8_t, const ConfigurationAlarme &);
    using LireEtatWifi = EtatConnexionPortail (*)();
    using LireHeureLocale = bool (*)(tm &);
    using EffacerConfiguration = bool (*)(ConfigurationAEffacer);
    using DefinirVacances = bool (*)(bool);
    using LireModeDebug = bool (*)();
    using DefinirModeDebug = bool (*)(bool);
    using LireUrlFond = String (*)();
    using DefinirUrlFond = bool (*)(const String &);

    Portail(Alarmes &alarmes, IntegrationHA &integration, MusiqueMA &musique,
            EnregistrerWifi wifi, EnregistrerAlarme alarme,
            LireEtatWifi etatWifi, LireHeureLocale heureLocale, EffacerConfiguration effacer,
            DefinirVacances vacances, LireModeDebug lireDebug, DefinirModeDebug definirDebug,
            LireUrlFond lireUrlFond, DefinirUrlFond definirUrlFond);
    void commencer(const char *motDePasse, const char *jeton);
    void actualiser();

private:
    bool autoriser(bool modification);
    bool lireNombre(const char *nom, unsigned maximum, unsigned &valeur);
    void afficherAccueil();
    void afficherEtatWifi();
    void rechercherReseaux();
    void rechercherEntites();
    void modifierHA();
    void modifierMQTT();
    void modifierWifi();
    void modifierAlarme();
    void commanderAlarme();
    void effacerReglages();
    void modifierVacances();
    void modifierDebug();
    void modifierFond();
    void ajouterOngletMusique(String &page, const RechercheMA &recherche);
    void modifierMA();
    void rechercherMusique();
    void modifierMusiqueAlarme();
    void commanderLecteur(bool appairage);

    WebServer serveur_;
    Alarmes &alarmes_;
    IntegrationHA &integration_;
    MusiqueMA &musique_;
    EnregistrerWifi enregistrerWifi_;
    EnregistrerAlarme enregistrerAlarme_;
    LireEtatWifi lireEtatWifi_;
    LireHeureLocale lireHeureLocale_;
    EffacerConfiguration effacerConfiguration_;
    DefinirVacances definirVacances_;
    LireModeDebug lireModeDebug_;
    DefinirModeDebug definirModeDebug_;
    LireUrlFond lireUrlFond_;
    DefinirUrlFond definirUrlFond_;
    String motDePasse_;
    String jeton_;
    bool rechercheInitialisee_ = false;
};
