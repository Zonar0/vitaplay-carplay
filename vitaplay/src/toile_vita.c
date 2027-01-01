/* Drawing on the Vita, with vita2d. See toile.h. */
#include "toile.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <vita2d.h>

#include "common.h"

/* The system fonts: they have every French accent. */
static const char *fichiers[2] = {"sa0:data/font/pvf/ltn0.pvf", "sa0:data/font/pvf/ltn4.pvf"};
static const struct { int gras; unsigned taille; } styles[NB_TXT] = {
    [TXT_TITRE] = {1, 31}, [TXT_SOUS_TITRE] = {1, 25}, [TXT_NORMAL] = {0, 23},
    [TXT_GRAS] = {1, 21},  [TXT_PETIT] = {0, 18},      [TXT_MINI] = {0, 15},
};
static vita2d_font *polices[NB_TXT];
static vita2d_pgf *secours; /* the Vita's built-in font if the files cannot be read */

static void *lire(const char *chemin, unsigned *taille) {
    FILE *f = fopen(chemin, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *m = n > 0 ? malloc(n) : NULL;
    if (m && fread(m, 1, n, f) != (size_t)n) {
        free(m);
        m = NULL;
    }
    fclose(f);
    *taille = (unsigned)n;
    return m;
}

int toile_debut(void) {
    void *donnees[2];
    unsigned tailles[2] = {0};
    for (int i = 0; i < 2; i++) donnees[i] = lire(fichiers[i], &tailles[i]);
    if (!donnees[1]) {
        donnees[1] = donnees[0];
        tailles[1] = tailles[0];
    }
    bool ok = donnees[0] != NULL;
    for (int i = 0; i < NB_TXT && ok; i++) {
        polices[i] = vita2d_load_font_mem(donnees[styles[i].gras], tailles[styles[i].gras]);
        ok = polices[i] != NULL;
    }
    if (ok) return 0;
    vp_log("system fonts unreadable; using the default PGF");
    for (int i = 0; i < NB_TXT; i++) polices[i] = NULL;
    secours = vita2d_load_default_pgf();
    return secours ? 0 : -1;
}

void toile_rect(float x, float y, float l, float h, uint32_t c) { vita2d_draw_rectangle(x, y, l, h, c); }
void toile_disque(float x, float y, float r, uint32_t c) { vita2d_draw_fill_circle(x, y, r, c); }

void toile_trait(float x0, float y0, float x1, float y1, float e, uint32_t c) {
    float dx = x1 - x0, dy = y1 - y0, n = sqrtf(dx * dx + dy * dy);
    if (n <= 0) return;
    dx *= e / (2 * n);
    dy *= e / (2 * n);
    vita2d_color_vertex *v = vita2d_pool_memalign(4 * sizeof(*v), sizeof(*v));
    if (!v) return;
    const float px[4] = {x0 - dy, x0 + dy, x1 - dy, x1 + dy};
    const float py[4] = {y0 + dx, y0 - dx, y1 + dx, y1 - dx};
    for (int i = 0; i < 4; i++) {
        v[i].x = px[i];
        v[i].y = py[i];
        v[i].z = 0.5f;
        v[i].color = c;
    }
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, 4);
}

void toile_texte(texte_style s, int x, int y, uint32_t c, const char *t) {
    if (polices[s]) vita2d_font_draw_text(polices[s], x, y, c, styles[s].taille, t);
    else if (secours) vita2d_pgf_draw_text(secours, x, y, c, styles[s].taille / 20.0f, t);
}

int toile_largeur(texte_style s, const char *t) {
    if (polices[s]) return vita2d_font_text_width(polices[s], styles[s].taille, t);
    return secours ? vita2d_pgf_text_width(secours, styles[s].taille / 20.0f, t) : 0;
}
