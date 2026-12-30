#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "lvgl.h"

LV_FONT_DECLARE(police_heure_128)
LV_FONT_DECLARE(police_meteo_128)

static lv_color_t pixels[480 * 20];
static unsigned pixelsClairs;

static void terminerDessin(lv_disp_drv_t *pilote, const lv_area_t *zone, lv_color_t *couleurs)
{
    const unsigned nombre = lv_area_get_width(zone) * lv_area_get_height(zone);
    for (unsigned i = 0; i < nombre; ++i) {
        if (couleurs[i].ch.red > 15 && couleurs[i].ch.green > 31 && couleurs[i].ch.blue > 15) {
            ++pixelsClairs;
        }
    }
    lv_disp_flush_ready(pilote);
}

int main(void)
{
    lv_init();
    static lv_disp_draw_buf_t tampon;
    lv_disp_draw_buf_init(&tampon, pixels, NULL, 480 * 20);
    static lv_disp_drv_t pilote;
    lv_disp_drv_init(&pilote);
    pilote.hor_res = 480;
    pilote.ver_res = 640;
    pilote.sw_rotate = 1;
    pilote.rotated = LV_DISP_ROT_90;
    pilote.draw_buf = &tampon;
    pilote.flush_cb = terminerDessin;
    lv_disp_t *affichage = lv_disp_drv_register(&pilote);
    assert(affichage != NULL);

    lv_obj_t *ecran = lv_scr_act();
    lv_obj_set_style_bg_color(ecran, lv_color_black(), LV_PART_MAIN);
    lv_obj_t *titre = lv_label_create(ecran);
    lv_obj_set_style_text_font(titre, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_label_set_text(titre, "RADIO REVEIL");
    lv_obj_align(titre, LV_ALIGN_CENTER, 0, -150);
    lv_obj_t *signal = lv_label_create(ecran);
    lv_obj_set_style_text_font(signal, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_label_set_text(signal, LV_SYMBOL_WIFI " 4/4");
    lv_obj_align(signal, LV_ALIGN_TOP_RIGHT, -16, 12);
    lv_obj_update_layout(ecran);
    lv_area_t zoneSignal, zoneTitre;
    lv_obj_get_coords(signal, &zoneSignal);
    lv_obj_get_coords(titre, &zoneTitre);
    assert(lv_font_get_glyph_width(&lv_font_montserrat_24, 0xf1eb, 0) > 0);
    assert(zoneSignal.x1 >= 0 && zoneSignal.x2 < 640 && zoneSignal.y1 >= 0);
    assert(zoneSignal.y2 < zoneTitre.y1);
    lv_obj_t *heure = lv_label_create(ecran);
    lv_label_set_text(heure, "12:34:56");
    lv_obj_set_style_text_color(heure, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_text_font(heure, &lv_font_montserrat_48, LV_PART_MAIN);
    lv_obj_align(heure, LV_ALIGN_CENTER, 0, -65);
    lv_refr_now(affichage);
    const unsigned pixelsSansZoom = pixelsClairs;
    assert(pixelsSansZoom > 0);

    pixelsClairs = 0;
    lv_obj_set_style_text_font(heure, &police_heure_128, LV_PART_MAIN);
    lv_obj_invalidate(ecran);
    lv_refr_now(affichage);
    assert(pixelsClairs > pixelsSansZoom * 3);

    unsigned largeurChiffreMax = 0;
    for (uint32_t chiffre = '0'; chiffre <= '9'; ++chiffre) {
        const unsigned largeur = lv_font_get_glyph_width(&police_heure_128, chiffre, 0);
        assert(largeur > 0);
        if (largeur > largeurChiffreMax) largeurChiffreMax = largeur;
    }
    const unsigned largeurSeparateur = lv_font_get_glyph_width(&police_heure_128, ':', 0);
    assert(largeurSeparateur > 0);
    assert(6 * largeurChiffreMax + 2 * largeurSeparateur <= 640);

    pixelsClairs = 0;
    lv_label_set_text(heure, "88:88:88");
    lv_obj_t *date = lv_label_create(ecran);
    lv_label_set_text(date, "Dimanche 30/09/2026");
    lv_obj_set_style_text_font(date, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_align(date, LV_ALIGN_CENTER, 0, 0);
    lv_obj_update_layout(ecran);
    assert(lv_obj_get_width(heure) <= 640);
    lv_area_t zoneHeure, zoneDate;
    lv_obj_get_coords(heure, &zoneHeure);
    lv_obj_get_coords(date, &zoneDate);
    assert(zoneHeure.y2 < zoneDate.y1);

    lv_obj_t *chambre = lv_label_create(ecran);
    lv_obj_set_width(chambre, 190);
    lv_obj_set_style_text_font(chambre, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_label_set_long_mode(chambre, LV_LABEL_LONG_CLIP);
    lv_label_set_text(chambre, "Chambre\n-99.9 °C");
    lv_obj_align(chambre, LV_ALIGN_CENTER, -205, 115);

    lv_obj_t *jardin = lv_label_create(ecran);
    lv_obj_set_width(jardin, 190);
    lv_obj_set_style_text_font(jardin, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_label_set_long_mode(jardin, LV_LABEL_LONG_CLIP);
    lv_label_set_text(jardin, "Jardin\n99.9 °C");
    lv_obj_align(jardin, LV_ALIGN_CENTER, 205, 115);

    lv_obj_t *meteo = lv_label_create(ecran);
    lv_obj_set_style_text_font(meteo, &police_meteo_128, LV_PART_MAIN);
    lv_label_set_text(meteo, "\xef\x86\x85");
    lv_obj_align(meteo, LV_ALIGN_CENTER, 0, 110);

    lv_obj_t *etat = lv_label_create(ecran);
    lv_obj_set_style_text_font(etat, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_label_set_text(etat, "ALARME 1");
    lv_obj_align(etat, LV_ALIGN_CENTER, 0, 35);
    lv_obj_t *portail = lv_label_create(ecran);
    lv_obj_set_style_text_font(portail, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_label_set_text(portail, "Wi-Fi : RadioReveil  http://255.255.255.255");
    lv_obj_align(portail, LV_ALIGN_TOP_LEFT, 16, 16);
    lv_obj_t *identifiants = lv_label_create(ecran);
    lv_obj_set_style_text_font(identifiants, &lv_font_montserrat_48, LV_PART_MAIN);
    lv_label_set_text(identifiants, "admin / 88888888");
    lv_obj_align(identifiants, LV_ALIGN_BOTTOM_MID, 0, -3);
    lv_obj_update_layout(ecran);
    lv_area_t zoneChambre, zoneJardin, zoneMeteo, zoneEtat, zonePortail, zoneIdentifiants;
    lv_obj_get_coords(chambre, &zoneChambre);
    lv_obj_get_coords(jardin, &zoneJardin);
    lv_obj_get_coords(meteo, &zoneMeteo);
    lv_obj_get_coords(etat, &zoneEtat);
    lv_obj_get_coords(portail, &zonePortail);
    lv_obj_get_coords(identifiants, &zoneIdentifiants);
    assert(zoneDate.y2 < zoneEtat.y1 && zoneEtat.y2 < zoneChambre.y1);
    assert(zoneChambre.x2 < zoneMeteo.x1);
    assert(zoneMeteo.x2 < zoneJardin.x1);
    assert(zoneEtat.y2 < zoneMeteo.y1);
    assert(zoneMeteo.y2 < zoneIdentifiants.y1);
    assert(zoneChambre.y2 < zoneIdentifiants.y1 && zoneJardin.y2 < zoneIdentifiants.y1);
    assert(zonePortail.x2 < zoneSignal.x1 && zonePortail.y2 < zoneTitre.y1);
    assert(zonePortail.x1 >= 0 && zonePortail.x2 < 640);
    assert(zoneIdentifiants.x1 >= 0 && zoneIdentifiants.x2 < 640);
    assert(zoneIdentifiants.y2 < 480);
    for (char chiffre = '0'; chiffre <= '9'; ++chiffre) {
        char texte[] = "admin / 00000000";
        for (unsigned i = 8; i < sizeof(texte) - 1; ++i) texte[i] = chiffre;
        lv_label_set_text(identifiants, texte);
        lv_obj_update_layout(ecran);
        lv_obj_get_coords(identifiants, &zoneIdentifiants);
        assert(zoneIdentifiants.x1 >= 0 && zoneIdentifiants.x2 < 640);
        assert(zoneMeteo.y2 < zoneIdentifiants.y1);
    }
    const uint32_t symboles[] = {0xf185, 0xf186, 0xf0c2, 0xf6c4, 0xf73d, 0xf740,
                                 0xf2dc, 0xf73b, 0xf0e7, 0xf75f, 0xf72e};
    for (unsigned i = 0; i < sizeof(symboles) / sizeof(symboles[0]); ++i) {
        assert(lv_font_get_glyph_width(&police_meteo_128, symboles[i], 0) >= 80);
        char texteSymbole[] = {
            (char)(0xe0 | (symboles[i] >> 12)),
            (char)(0x80 | ((symboles[i] >> 6) & 0x3f)),
            (char)(0x80 | (symboles[i] & 0x3f)), '\0'
        };
        lv_label_set_text(meteo, texteSymbole);
        lv_obj_update_layout(ecran);
        lv_obj_get_coords(meteo, &zoneMeteo);
        assert(zoneChambre.x2 < zoneMeteo.x1 && zoneMeteo.x2 < zoneJardin.x1);
        assert(zoneEtat.y2 < zoneMeteo.y1 && zoneMeteo.y2 < zoneIdentifiants.y1);
    }
    assert(lv_font_get_glyph_width(&lv_font_montserrat_24, 0x00b0, 0) > 0);
    lv_refr_now(affichage);
    assert(pixelsClairs > 0);
    puts("Affichage de l'heure agrandie : test réussi.");
    return 0;
}
