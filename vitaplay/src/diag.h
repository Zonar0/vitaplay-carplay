/*
 * Plain-language diagnosis: gathers what the app and the two plugins know, and works out the current
 * step, an explanation and what to do about it.
 *
 * This file depends neither on the Vita nor on the display: it can be tested on a computer by feeding
 * it real logs (see tests/mac/).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum { ETAPE_ATTENTE, ETAPE_EN_COURS, ETAPE_OK, ETAPE_ALERTE, ETAPE_PANNE } etape_etat;
enum { ETAPE_RESEAU, ETAPE_BLUETOOTH, ETAPE_IPHONE, ETAPE_CARPLAY, NB_ETAPES };

typedef enum {
    MSG_RESEAU_DEMARRE,
    MSG_WIFI_STATION,
    MSG_ATTENTE_IPHONE,
    MSG_RAPPEL,
    MSG_BT_ENTRANT,
    MSG_BT_RELIE,
    MSG_RECONNAISSANCE,
    MSG_REJOINT,
    MSG_JUMELAGE,
    MSG_IMAGE,
    MSG_EN_MARCHE,
    /* from here on: failures */
    PANNE_PLUGIN_RESEAU,
    PANNE_PUCE_MUETTE,
    PANNE_RESEAU_LENT,
    PANNE_RESEAU_REFUSE,
    PANNE_WIFI_ETEINT,
    PANNE_BT_ETEINT,
    PANNE_BT_GELE,
    PANNE_BT_REFUS,
    PANNE_A_REJUMELER,
    PANNE_BT_ABSENT,
    PANNE_BT_ECHEC,
    PANNE_BT_PERDU,
    PANNE_LIAISON_MUETTE,
    PANNE_LIAISON_MORTE,
    PANNE_IDENTITE_ABSENTE,
    PANNE_IDENTITE_REFUSEE,
    PANNE_PAS_DE_WIFI,
    PANNE_PAS_DE_CARPLAY,
    PANNE_JUMELAGE,
    PANNE_VIDEO,
    PANNE_HEVC,
    PANNE_COUPURE,
    NB_MESSAGES
} message_id;
#define EST_PANNE(m) ((m) >= PANNE_PLUGIN_RESEAU)

typedef struct {
    struct {
        etape_etat etat;
        char texte[48];
    } etapes[NB_ETAPES];
    message_id message;
    etape_etat niveau;
    char titre[64];
    char explication[320];
    const char *actions[3];
    int nb_actions;
    bool recreer_possible; /* the triangle button can create the network again */
    int secondes;          /* time spent in the state on screen */
    float progres;         /* 0 to 1, or negative when there is nothing to measure */
} diag_vue;

typedef struct {
    char heure[9];
    etape_etat niveau;
    char texte[96];
} diag_evenement;

typedef struct {
    char nom[24];
    char valeur[64];
    etape_etat niveau;
} diag_fait;

/* All times are in milliseconds since the app was launched. */
void diag_debut(bool reseau_propre, bool identite_presente, uint64_t ms);

/* The Vita's network. */
typedef enum { ECHEC_PAS_DE_REPONSE, ECHEC_REFUSE, ECHEC_INTERFACE } echec_reseau;
void diag_reseau_demande(uint64_t ms);
void diag_reseau_pret(bool reutilise, uint64_t ms);
void diag_reseau_echec(echec_reseau cause, uint64_t ms);
/* What the plugin log says: the network created earlier is still running / the chip is stuck. */
bool diag_reseau_encore_actif(void);
bool diag_puce_muette(void);

/* Bluetooth link as the app sees it: pipe open, and iAP2 state (values of iap2_link_state, -1 when
 * there is no link). */
void diag_liaison(int tuyau, int etat, uint64_t ms);
/* Answer of vpbt_keep (see bt_reco.h; negative if the plugin cannot call the iPhone), and whether the
 * app has just asked for a restart. */
void diag_reco(int reponse, bool relance, uint64_t ms);
/* AirPlay session (values of session_state). */
void diag_session(int etat, uint64_t ms);

/* Lines of the logs. `ancien`: written before the app was launched. */
void diag_ligne_app(const char *ligne, uint64_t ms);
void diag_ligne_bluetooth(const char *ligne, bool ancien, uint64_t ms);
void diag_ligne_reseau(const char *ligne, bool ancien, uint64_t ms);
/* End of the catch-up: forget incidents from before the launch, keep what still lasts. */
void diag_fin_relecture(uint64_t ms);

void diag_evaluer(uint64_t ms, diag_vue *vue);
int diag_evenements(diag_evenement *out, int max); /* oldest to newest */
int diag_faits(diag_fait *out, int max, uint64_t ms);
const char *diag_nom_message(message_id m);

/* Supplied by the caller: the local time, "HH:MM:SS". */
void diag_heure(char out[9]);
