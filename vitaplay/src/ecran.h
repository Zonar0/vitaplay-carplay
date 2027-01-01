/* VitaPlay's screens, apart from the CarPlay picture. */
#pragma once

#include "diag.h"

typedef struct {
    uint64_t ms;
    char heure[9];    /* "HH:MM:SS" */
    int batterie;     /* 0 to 100, or -1 */
    bool station;     /* the Vita goes through a router: Wi-Fi settings offered */
    bool par_dessus;  /* drawn over the CarPlay picture */
} ecran_contexte;

void ecran_accueil(const ecran_contexte *c, const diag_vue *v);
void ecran_details(const ecran_contexte *c, const diag_fait *f, int nb_f, const diag_evenement *e, int nb_e);
void ecran_journal(const ecran_contexte *c, char lignes[][96], int nb);
void ecran_commandes(const ecran_contexte *c);
