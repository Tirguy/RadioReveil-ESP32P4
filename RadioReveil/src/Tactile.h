#pragma once

// Déclare l'écran tactile (contrôleur ST7123 du module ST7102) comme pointeur LVGL.
// À appeler une fois, après l'enregistrement de l'écran dans LVGL.
// Retourne false si le contrôleur ne répond pas : l'affichage continue sans tactile.
bool initialiserTactile();
