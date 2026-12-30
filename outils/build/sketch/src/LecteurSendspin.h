#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/LecteurSendspin.h"
#pragma once

#include <Arduino.h>

// Lecteur Sendspin pour Music Assistant et sortie I2S vers le DAC PCM5102A.
// Toutes les méthodes s'appellent depuis la boucle principale.

// Broches P4 vers le DAC (BCK, LRCK, DIN) ; toute broche libre du connecteur convient.
constexpr int8_t BROCHE_AUDIO_BCK = 20;
constexpr int8_t BROCHE_AUDIO_LRCK = 21;
constexpr int8_t BROCHE_AUDIO_DIN = 22;

// Nom affiché dans Music Assistant ; 64 octets au maximum.
constexpr char NOM_LECTEUR_SENDSPIN[] = "RadioReveil";

struct EtatLecteurSendspin {
    bool sortiePrete = false; // Le périphérique I2S a démarré.
    bool demarre = false;     // Le serveur Sendspin écoute sur le réseau.
    bool connecte = false;    // Music Assistant est connecté.
    bool appaire = false;     // La connexion utilise un appairage mémorisé.
    bool fenetreDemandee = false; // Trop d'essais : autorisation locale nécessaire.
    String codeAppairage;     // Code à saisir dans Music Assistant, vide sinon.
    String titre;
    String artiste;
    String identifiant;       // Identifiant du lecteur côté Music Assistant.
};

namespace LecteurSendspin {

// Initialise la sortie audio et la tâche du son de secours.
bool commencer();
// Démarre Sendspin dès la première connexion Wi-Fi, puis traite ses événements.
void actualiser(bool wifiConnecte);
EtatLecteurSendspin etat();
// Vrai si Music Assistant a envoyé du son depuis moins de deux secondes.
bool fluxRecent();
uint8_t volume();
// Volume de 0 à 100 ; la coupure du son est levée.
void definirVolume(uint8_t valeur);
void activerSecours(bool actif);
// Bip local de quelques secondes pour vérifier le câblage du DAC.
void testerSon();
void autoriserAppairage();
// Supprime l'identité et les appairages ; un redémarrage est nécessaire ensuite.
bool oublierAppairages();

} // namespace LecteurSendspin
