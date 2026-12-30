#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/MusiqueMA.h"
#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include <vector>

#include "Alarmes.h"
#include "ReponsesMA.h"

// Réglages de l'API Music Assistant et musique associée à chaque alarme.

// Volume de réveil par défaut (0 à 100).
constexpr uint8_t VOLUME_REVEIL_DEFAUT = 30;
// Montée progressive par défaut en secondes ; 0 désactive la montée.
constexpr uint16_t MONTEE_DEFAUT_S = 60;
constexpr uint16_t MONTEE_MAXIMALE_S = 600;

struct ParametresMA {
    String adresse; // Par exemple http://192.168.1.10:8095
    String jeton;   // Jeton longue durée créé dans Music Assistant.
};

// Structure enregistrée telle quelle en mémoire non volatile.
struct MusiqueAlarme {
    uint8_t version = 1;
    uint8_t volume = VOLUME_REVEIL_DEFAUT;
    uint16_t monteeSecondes = MONTEE_DEFAUT_S;
    char uri[TAILLE_URI_MA + 1] = {};  // Vide : son local.
    char nom[TAILLE_NOM_MA + 1] = {};
};

struct RechercheMA {
    bool enCours = false;
    String message;
    String type = "track";
    String texte;
    std::vector<ResultatMA> resultats;
};

struct RadiosMA {
    bool enCours = false;
    String message;
    std::vector<ResultatMA> radios;
    uint32_t revision = 0; // Augmente à chaque changement, pour redessiner l'écran.
};

class MusiqueMA {
public:
    bool commencer(Preferences &stockage);
    const ParametresMA &parametres() const { return parametres_; }
    bool configuree() const { return !parametres_.adresse.isEmpty() && !parametres_.jeton.isEmpty(); }
    bool enregistrerParametres(const ParametresMA &parametres);
    const MusiqueAlarme &alarme(uint8_t index) const { return alarmes_[index]; }
    bool enregistrerAlarme(uint8_t index, const MusiqueAlarme &musique);

    // Les demandes sont exécutées dans l'ordre par une tâche réseau.
    bool rechercher(const String &type, const String &texte);
    bool jouer(const String &uri, const String &identifiantLecteur);
    bool arreter(const String &identifiantLecteur);
    RechercheMA recherche();
    // Charge les radios de la bibliothèque Music Assistant.
    bool listerRadios();
    RadiosMA radios();
    String diagnostic();

private:
    enum class Action : uint8_t { Rechercher, Jouer, Arreter, ListerRadios };
    struct Demande {
        Action action;
        ParametresMA parametres;
        String type;
        String valeur;
        String identifiant;
    };

    static void tache(void *argument);
    bool deposer(Demande *demande);
    void traiter(const Demande &demande);
    void publierDiagnostic(const String &message);

    Preferences *stockage_ = nullptr;
    SemaphoreHandle_t verrou_ = nullptr;
    QueueHandle_t file_ = nullptr;
    ParametresMA parametres_;
    MusiqueAlarme alarmes_[NOMBRE_ALARMES];
    RechercheMA recherche_;
    RadiosMA radios_;
    String diagnostic_ = "Aucune demande envoyee a Music Assistant.";
};
