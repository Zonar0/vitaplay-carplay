/*
 * What the app asks the Bluetooth plugin (vpbt_keep) so that the iPhone stays connected.
 * No dependencies, so it can be tried on a computer against the real plugin (tests/mac/essai_bt.c).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Requests and answers of vpbt_keep: same values as btplugin/reco.h. */
enum { BT_LAISSER, BT_GARDER, BT_RELANCER, BT_FERMER };
enum { RECO_ABSENTE = -1, RECO_INCONNU = 1, RECO_PAUSE, RECO_APPELLE, RECO_ENTRANT, RECO_RELIE, RECO_RACCROCHE,
       RECO_CHERCHE, RECO_VU };
#define RECO_REJUMELER 0x100
#define RECO_ETAT(r) ((r) < 0 ? RECO_ABSENTE : (r) & 0xff)
#define RECO_ESSAIS(r) ((r) < 0 ? 0 : (r) >> 16 & 0xff)

/* Measured on a real connection: 0.8 s from the pipe opening to the dialogue being established. */
#define BT_SILENCE_MS 6000
#define BT_SILENCE_ANCIEN_MS 3000 /* pipe opened before the launch: the iPhone will not call any more */
#define BT_ENTRE_RELANCES_MS 12000

typedef struct {
    bool demarre, tuyau, ancien;
    int64_t tuyau_ms, relance_ms;
} bt_suivi;

/* Call it often; returns the request to pass on. liaison: dialogue established (1), broken (-1) or
 * not yet (0). session: CarPlay is open, leave everything alone. */
static inline int bt_demande(bt_suivi *s, bool tuyau, int liaison, bool session, int64_t ms) {
    if (!s->demarre) {
        s->demarre = true;
        s->ancien = tuyau;
        s->relance_ms = ms - BT_ENTRE_RELANCES_MS;
        s->tuyau = tuyau;
        s->tuyau_ms = ms;
    }
    if (tuyau != s->tuyau) {
        s->tuyau = tuyau;
        s->tuyau_ms = ms;
        s->ancien = false;
    }
    if (session) return BT_LAISSER;
    if (!tuyau || liaison > 0) return BT_GARDER;
    int64_t attente = s->ancien ? BT_SILENCE_ANCIEN_MS : BT_SILENCE_MS;
    if ((liaison < 0 || ms - s->tuyau_ms > attente) && ms - s->relance_ms >= BT_ENTRE_RELANCES_MS) {
        s->relance_ms = ms;
        return BT_RELANCER;
    }
    return BT_GARDER;
}
