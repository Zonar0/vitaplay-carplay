/* VitaPlay's screens. See ecran.h. */
#include "ecran.h"

#include <stdio.h>
#include <string.h>

#include "langue.h"
#include "toile.h"

#define FOND COULEUR(0x0a, 0x0b, 0x0f, 0xff)
#define VOILE COULEUR(0x0a, 0x0b, 0x0f, 0xe6)
#define SURFACE COULEUR(0x16, 0x18, 0x1f, 0xff)
#define FILET COULEUR(0x33, 0x38, 0x44, 0xff)
#define TEXTE COULEUR(0xf2, 0xf3, 0xf5, 0xff)
#define DOUX COULEUR(0xa4, 0xaa, 0xb6, 0xff)
#define BLEU COULEUR(0x5a, 0xa9, 0xff, 0xff)
#define VERT COULEUR(0x4c, 0xc7, 0x7b, 0xff)
#define ORANGE COULEUR(0xff, 0xb8, 0x4d, 0xff)
#define ROUGE COULEUR(0xff, 0x6b, 0x5e, 0xff)

static uint32_t teinte(etape_etat e) {
    switch (e) {
    case ETAPE_EN_COURS: return BLEU;
    case ETAPE_OK: return VERT;
    case ETAPE_ALERTE: return ORANGE;
    case ETAPE_PANNE: return ROUGE;
    case ETAPE_ATTENTE: break;
    }
    return FILET;
}

static uint32_t alpha(uint32_t couleur, unsigned a) { return (couleur & 0x00ffffffu) | (uint32_t)a << 24; }

static void bloc(float x, float y, float l, float h, float r, uint32_t c) {
    toile_rect(x + r, y, l - 2 * r, h, c);
    toile_rect(x, y + r, r, h - 2 * r, c);
    toile_rect(x + l - r, y + r, r, h - 2 * r, c);
    toile_disque(x + r, y + r, r, c);
    toile_disque(x + l - r, y + r, r, c);
    toile_disque(x + r, y + h - r, r, c);
    toile_disque(x + l - r, y + h - r, r, c);
}

/* Status badge: tick, exclamation mark, spinning wheel or number. */
static void pastille(float x, float y, float r, etape_etat e, int numero, uint64_t ms) {
    uint32_t c = teinte(e);
    float t = r / 14.0f;
    switch (e) {
    case ETAPE_OK:
        toile_disque(x, y, r, c);
        toile_trait(x - 6 * t, y + 0.5f * t, x - 1.5f * t, y + 5 * t, 2.6f * t, FOND);
        toile_trait(x - 2.2f * t, y + 5 * t, x + 6.2f * t, y - 4.5f * t, 2.6f * t, FOND);
        break;
    case ETAPE_ALERTE:
    case ETAPE_PANNE:
        toile_disque(x, y, r, c);
        toile_rect(x - 1.5f * t, y - 7 * t, 3 * t, 8.5f * t, FOND);
        toile_disque(x, y + 5.3f * t, 1.9f * t, FOND);
        break;
    case ETAPE_EN_COURS: {
        static const float dx[8] = {0, 0.707f, 1, 0.707f, 0, -0.707f, -1, -0.707f};
        static const float dy[8] = {-1, -0.707f, 0, 0.707f, 1, 0.707f, 0, -0.707f};
        int tete = (int)(ms / 110 % 8);
        for (int i = 0; i < 8; i++) {
            int retard = (tete - i + 8) % 8;
            toile_disque(x + dx[i] * r * 0.78f, y + dy[i] * r * 0.78f, 2.5f * t, alpha(c, 255 - retard * 30));
        }
        break;
    }
    case ETAPE_ATTENTE: {
        toile_disque(x, y, r, FILET);
        toile_disque(x, y, r - 2, FOND);
        char n[4];
        snprintf(n, sizeof(n), "%d", numero);
        toile_texte(TXT_PETIT, (int)x - toile_largeur(TXT_PETIT, n) / 2, (int)y + 6, DOUX, n);
        break;
    }
    }
}

/* Wraps a text into lines; never separates a word from a following " :" or " ?" (French spacing).
 * Returns the y position after the last line. */
static int paragraphe(texte_style s, int x, int y, int largeur, int interligne, uint32_t c, const char *texte) {
    char ligne[200] = "";
    const char *p = texte;
    while (*p) {
        const char *fin = p;
        for (;;) {
            while (*fin && *fin != ' ') fin++;
            if (fin[0] == ' ' && fin[1] && strchr(":?!;", fin[1]) && (fin[2] == ' ' || !fin[2])) fin += 2;
            else break;
        }
        char essai[200];
        snprintf(essai, sizeof(essai), "%s%s%.*s", ligne, ligne[0] ? " " : "", (int)(fin - p), p);
        if (ligne[0] && toile_largeur(s, essai) > largeur) {
            toile_texte(s, x, y, c, ligne);
            y += interligne;
            snprintf(ligne, sizeof(ligne), "%.*s", (int)(fin - p), p);
        } else {
            memcpy(ligne, essai, sizeof(ligne));
        }
        p = fin;
        while (*p == ' ') p++;
    }
    if (ligne[0]) {
        toile_texte(s, x, y, c, ligne);
        y += interligne;
    }
    return y;
}

/* ------------------------------------------------------------------ cadre commun */

static void entete(const ecran_contexte *c, const char *page) {
    toile_rect(0, 0, ECRAN_L, ECRAN_H, c->par_dessus ? VOILE : FOND);
    toile_texte(TXT_SOUS_TITRE, 36, 46, TEXTE, "VitaPlay");
    toile_texte(TXT_NORMAL, 36 + toile_largeur(TXT_SOUS_TITRE, "VitaPlay") + 14, 46, DOUX, page);
    char droite[32];
    if (c->batterie >= 0) snprintf(droite, sizeof(droite), TR("%.5s   %d %%", "%.5s   %d%%"), c->heure, c->batterie);
    else snprintf(droite, sizeof(droite), "%.5s", c->heure);
    toile_texte(TXT_NORMAL, ECRAN_L - 36 - toile_largeur(TXT_NORMAL, droite), 46, DOUX, droite);
}

typedef enum { BTN_TRIANGLE, BTN_CARRE, BTN_ROND, BTN_CROIX, BTN_TEXTE } bouton;

static int dessine_bouton(int x, int y, bouton b, const char *nom) {
    if (b == BTN_TEXTE) {
        int l = toile_largeur(TXT_MINI, nom) + 18;
        bloc(x, y - 18, l, 25, 6, FILET);
        toile_texte(TXT_MINI, x + 9, y, TEXTE, nom);
        return l;
    }
    float cx = x + 13, cy = y - 6;
    toile_disque(cx, cy, 13, FILET);
    switch (b) {
    case BTN_TRIANGLE:
        toile_trait(cx - 6, cy + 4, cx, cy - 6.5f, 2, TEXTE);
        toile_trait(cx, cy - 6.5f, cx + 6, cy + 4, 2, TEXTE);
        toile_trait(cx - 6.8f, cy + 4, cx + 6.8f, cy + 4, 2, TEXTE);
        break;
    case BTN_CARRE:
        toile_rect(cx - 5.5f, cy - 5.5f, 11, 11, TEXTE);
        toile_rect(cx - 3.5f, cy - 3.5f, 7, 7, FILET);
        break;
    case BTN_ROND:
        toile_disque(cx, cy, 6.5f, TEXTE);
        toile_disque(cx, cy, 4.5f, FILET);
        break;
    default:
        toile_trait(cx - 5, cy - 5, cx + 5, cy + 5, 2, TEXTE);
        toile_trait(cx - 5, cy + 5, cx + 5, cy - 5, 2, TEXTE);
    }
    return 26;
}

/* A button and what it does, at the bottom of the screen; returns the next x position. */
static int touche(int x, bouton b, const char *nom, const char *action) {
    x += dessine_bouton(x, 516, b, nom) + 9;
    toile_texte(TXT_PETIT, x, 516, DOUX, action);
    return x + toile_largeur(TXT_PETIT, action) + 28;
}

static void quitter(void) {
    int l = toile_largeur(TXT_MINI, "START") + toile_largeur(TXT_MINI, "SELECT") + 36 + 20 + 9 +
            toile_largeur(TXT_PETIT, TR("Quitter", "Quit"));
    int x = ECRAN_L - 36 - l;
    x += dessine_bouton(x, 516, BTN_TEXTE, "START") + 5;
    toile_texte(TXT_PETIT, x, 516, DOUX, "+");
    x += 15;
    x += dessine_bouton(x, 516, BTN_TEXTE, "SELECT") + 9;
    toile_texte(TXT_PETIT, x, 516, DOUX, TR("Quitter", "Quit"));
}

/* ------------------------------------------------------------------ accueil */

int ecran_fin_contenu; /* y position below the last line, for the tests */

void ecran_accueil(const ecran_contexte *c, const diag_vue *v) {
    entete(c, TR("CarPlay sans fil", "Wireless CarPlay"));

    static const char *noms[NB_ETAPES] = {TR("Wi-Fi de la Vita", "Vita Wi-Fi"), "Bluetooth", "iPhone", "CarPlay"};
    const int px = 54, py = 118, pas = 92;
    for (int i = 0; i < NB_ETAPES; i++) {
        int y = py + i * pas;
        if (i + 1 < NB_ETAPES)
            toile_rect(px - 1, y + 22, 2, pas - 44, v->etapes[i].etat == ETAPE_OK ? VERT : FILET);
        pastille(px, y, 15, v->etapes[i].etat, i + 1, c->ms);
        bool repos = v->etapes[i].etat == ETAPE_ATTENTE;
        toile_texte(TXT_GRAS, 86, y - 2, repos ? DOUX : TEXTE, noms[i]);
        toile_texte(TXT_PETIT, 86, y + 21, repos || v->etapes[i].etat == ETAPE_OK ? DOUX : teinte(v->etapes[i].etat),
                    v->etapes[i].texte);
    }

    const int x = 304, l = 620, haut = 76, h = 404;
    bloc(x, haut, l, h, 14, SURFACE);
    const int tx = x + 32, tl = l - 64;
    uint32_t t = teinte(v->niveau);
    int y = haut + 52;
    y = paragraphe(TXT_TITRE, tx, y, tl, 38, EST_PANNE(v->message) ? t : TEXTE, v->titre) + 3;
    y = paragraphe(TXT_NORMAL, tx, y, tl, 31, TEXTE, v->explication) + 22;
    if (v->nb_actions) {
        toile_texte(TXT_GRAS, tx, y, DOUX, EST_PANNE(v->message) ? TR("Pour réparer", "How to fix it") : TR("À faire", "What to do"));
        y += 35;
        for (int i = 0; i < v->nb_actions; i++) {
            if (v->nb_actions > 1) {
                char n[4];
                snprintf(n, sizeof(n), "%d", i + 1);
                toile_texte(TXT_GRAS, tx, y, t, n);
                y = paragraphe(TXT_NORMAL, tx + 26, y, tl - 26, 29, TEXTE, v->actions[i]) + 6;
            } else {
                y = paragraphe(TXT_NORMAL, tx, y, tl, 29, TEXTE, v->actions[i]) + 6;
            }
        }
    }

    ecran_fin_contenu = y - 29;
    const int bas = haut + h - 24;
    char duree[48];
    if (v->progres >= 0) {
        float p = v->progres > 1 ? 1 : v->progres;
        toile_rect(tx, bas - 30, tl, 4, FILET);
        toile_rect(tx, bas - 30, tl * p, 4, t);
        snprintf(duree, sizeof(duree), TR("%d s sur 70 au maximum", "%d s of 70 at most"), v->secondes);
        toile_texte(TXT_PETIT, tx, bas, DOUX, duree);
    } else if (v->secondes >= 5 && v->message != MSG_EN_MARCHE) {
        if (v->secondes < 60) snprintf(duree, sizeof(duree), TR("Depuis %d s", "For %d s"), v->secondes);
        else snprintf(duree, sizeof(duree), TR("Depuis %d min %02d", "For %d min %02d s"), v->secondes / 60, v->secondes % 60);
        toile_texte(TXT_PETIT, tx, bas, DOUX, duree);
    }

    int bx = 36;
    bx = touche(bx, BTN_TEXTE, "SELECT", TR("Détails", "Details"));
    if (c->station) {
        bx = touche(bx, BTN_CARRE, NULL, TR("Nom du Wi-Fi", "Wi-Fi name"));
        touche(bx, BTN_TRIANGLE, NULL, TR("Mot de passe", "Password"));
    } else if (v->recreer_possible) {
        touche(bx, BTN_TRIANGLE, NULL, TR("Recréer le réseau", "Create the network again"));
    }
    quitter();
}

/* ------------------------------------------------------------------ details */

void ecran_details(const ecran_contexte *c, const diag_fait *f, int nb_f, const diag_evenement *e, int nb_e) {
    entete(c, TR("Détails", "Details"));
    toile_texte(TXT_GRAS, 36, 98, TEXTE, TR("État en ce moment", "Current status"));
    for (int i = 0; i < nb_f; i++) {
        int y = 134 + i * 45;
        toile_disque(42, y - 8, 5, teinte(f[i].niveau));
        toile_texte(TXT_PETIT, 60, y - 2, DOUX, f[i].nom);
        toile_texte(TXT_PETIT, 60, y + 18, TEXTE, f[i].valeur);
    }
    const int x = 372;
    toile_rect(x - 24, 82, 1, 396, FILET);
    toile_texte(TXT_GRAS, x, 98, TEXTE, TR("Ce qui s’est passé", "What happened"));
    if (!nb_e) toile_texte(TXT_PETIT, x, 134, DOUX, TR("Rien pour l’instant.", "Nothing yet."));
    int premier = nb_e > 13 ? nb_e - 13 : 0;
    for (int i = premier; i < nb_e; i++) {
        int y = 134 + (i - premier) * 27;
        toile_texte(TXT_PETIT, x, y, DOUX, e[i].heure);
        toile_texte(TXT_PETIT, x + 100, y,
                    e[i].niveau == ETAPE_PANNE || e[i].niveau == ETAPE_ALERTE ? teinte(e[i].niveau) : TEXTE,
                    e[i].texte);
    }
    int bx = touche(36, BTN_TEXTE, "SELECT", TR("Journal technique", "Technical log"));
    if (!c->station && !c->par_dessus) touche(bx, BTN_CARRE, NULL, TR("Mot de passe du Wi-Fi", "Wi-Fi password"));
    quitter();
}

/* ------------------------------------------------------------------ journal technique */

void ecran_journal(const ecran_contexte *c, char lignes[][96], int nb) {
    entete(c, TR("Journal technique", "Technical log"));
    toile_texte(TXT_PETIT, 36, 80, DOUX, TR("En anglais, pour dépanner en profondeur. Le fichier complet : ux0:data/VitaPlay/log.txt",
        "For in-depth troubleshooting. Full file: ux0:data/VitaPlay/log.txt"));
    for (int i = 0; i < nb; i++) toile_texte(TXT_MINI, 36, 110 + i * 21, TEXTE, lignes[i]);
    touche(36, BTN_TEXTE, "SELECT", c->par_dessus ? TR("Retour à CarPlay", "Back to CarPlay") : TR("Retour à l’accueil", "Back to home"));
    quitter();
}

/* ------------------------------------------------------------------ commandes pendant CarPlay */

void ecran_commandes(const ecran_contexte *c) {
    static const struct { const char *touche, *action; } t[] = {
        {TR("Écran tactile", "Touchscreen"), TR("Comme sur une voiture : touche, glisse", "Just like in a car: tap, swipe")},
        {TR("Croix", "Cross"), TR("Valider", "Select")},
        {TR("Rond", "Circle"), TR("Retour", "Back")},
        {"Triangle", TR("Accueil de CarPlay", "CarPlay home")},
        {TR("Carré", "Square"), TR("Lecture, pause ; en appel : décrocher, raccrocher",
            "Play, pause; during a call: answer, hang up")},
        {"START", "Siri"},
        {TR("Flèches gauche, droite", "D-pad left, right"), TR("Morceau précédent, suivant", "Previous, next track")},
        {TR("Flèches haut, bas", "D-pad up, down"), TR("Affichage de nuit, de jour", "Night, day display")},
        {TR("Stick droit", "Right stick"), TR("Faire défiler", "Scroll")},
        {TR("Stick gauche", "Left stick"), TR("Se déplacer", "Move around")},
    };
    entete(c, TR("Commandes", "Controls"));
    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        int y = 108 + (int)i * 38;
        toile_texte(TXT_GRAS, 36, y, TEXTE, t[i].touche);
        toile_texte(TXT_NORMAL, 300, y, DOUX, t[i].action);
    }
    touche(36, BTN_TEXTE, "SELECT", TR("Détails", "Details"));
    quitter();
}
