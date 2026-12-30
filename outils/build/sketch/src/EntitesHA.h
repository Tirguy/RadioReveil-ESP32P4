#line 1 "/home/thierry/DEV/RadioReveil-ESP32-P4.Tiny/RadioReveil/src/EntitesHA.h"
#pragma once

#include <string>
#include <vector>

struct ListeEntitesHA {
    std::vector<std::string> capteurs;
    std::vector<std::string> meteo;
    std::vector<std::string> cameras;
    size_t totalCapteurs = 0;
    size_t totalCapteursCorrespondants = 0;
    size_t totalMeteo = 0;
    size_t totalCameras = 0;
};

// Une page limitée conserve de la mémoire pour l'horloge et les alarmes.
constexpr size_t NOMBRE_CAPTEURS_PAR_PAGE = 100;
constexpr size_t NOMBRE_METEO_MAX = 32;
// 32 caméras proposées au portail ; augmenter pour une très grande installation.
constexpr size_t NOMBRE_CAMERAS_HA_MAX = 32;

enum class ErreurEntitesHA {
    Aucune, Interrompu, FormatInvalide, EntiteTropGrande, TropDEntites,
    IdentifiantInvalide, ImbricationProfonde, MemoireInsuffisante
};

// Retourne -1 en cas de fin prématurée ou d'erreur de lecture.
using LireOctetHA = int (*)(void *);
ErreurEntitesHA extraireEntitesHA(LireOctetHA lire, void *contexte, size_t debutCapteurs,
                                 const std::string &filtre, ListeEntitesHA &resultat);
