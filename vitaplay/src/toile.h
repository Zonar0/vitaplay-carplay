/*
 * The bare minimum to draw the interface: on the Vita it is vita2d (toile_vita.c), on a computer a
 * plain image (tests/mac/toile_mac.m), to see the screens without the console.
 */
#pragma once

#include <stdint.h>

#define ECRAN_L 960
#define ECRAN_H 544

/* Same layout as vita2d's RGBA8(). */
#define COULEUR(r, g, b, a) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(g) << 8 | (uint32_t)(r))

/* One font per size: otherwise the library enlarges letters drawn small, and it looks blurry. */
typedef enum { TXT_TITRE, TXT_SOUS_TITRE, TXT_NORMAL, TXT_GRAS, TXT_PETIT, TXT_MINI, NB_TXT } texte_style;

int toile_debut(void); /* loads the fonts; 0 if all is well */
void toile_rect(float x, float y, float l, float h, uint32_t couleur);
void toile_disque(float x, float y, float rayon, uint32_t couleur);
/* Thick line with square ends. */
void toile_trait(float x0, float y0, float x1, float y1, float epaisseur, uint32_t couleur);
/* (x, y): start of the text's baseline. */
void toile_texte(texte_style s, int x, int y, uint32_t couleur, const char *texte);
int toile_largeur(texte_style s, const char *texte);
