/* Plain-language diagnosis. See diag.h. */
#include "diag.h"

#include "bt_reco.h"
#include "langue.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Values of iap2_link_state and session_state (repeated here so this file can be tested without the Vita). */
enum { LIAISON_AUCUNE = -1, LIAISON_REPOS, LIAISON_DETECTION, LIAISON_NEGOCIE, LIAISON_NORMALE, LIAISON_MORTE };
enum { SESSION_AUCUNE, SESSION_OUVERTE, SESSION_VERIFIEE, SESSION_IMAGE };

/* Delays (ms) after which a normal wait becomes a failure. Measured on real successful connections,
 * then rounded up generously. */
#define DELAI_RESEAU_LENT 25000
#define DELAI_RESEAU_MAX 70000
#define DELAI_BT_TUYAU 15000
#define DELAI_DETECTION 12000
#define DELAI_COUPURE 6000 /* the plugin is calling the iPhone: say why it dropped, then where things stand */
#define ESSAIS_ABSENT 3
#define RELANCES_MAX 3
#define DELAI_WIFI 30000
#define DELAI_CARPLAY 30000
#define DELAI_JUMELAGE 20000
#define DELAI_IMAGE 20000
#define DELAI_INCIDENT 60000 /* a past incident stays on screen for a minute if nothing moves */

typedef enum { RESEAU_STATION, RESEAU_ATTENTE, RESEAU_DEMANDE, RESEAU_PRET, RESEAU_ECHEC } reseau_etat;
typedef enum { BT_INCONNU, BT_LIBRE, BT_CONNECTE, BT_TUYAU } bt_etat;
typedef enum { INC_AUCUN, INC_REFUS, INC_ECHEC, INC_PERDU, INC_LIAISON_MORTE, INC_COUPURE } incident;

#define MAX_EVENEMENTS 48

static struct {
    /* network */
    reseau_etat reseau;
    uint64_t reseau_ms;
    echec_reseau echec;
    bool reutilise;
    bool station; /* the Vita goes through a router: no DHCP to watch here */
    /* network plugin log */
    bool res_journal, res_adaptateur, res_actif, res_muet, res_stop_sans_reponse, res_refus;
    int res_essais;
    /* Bluetooth, according to the plugin */
    bool bt_journal, bt_eteint, bt_gele, bt_corrige;
    bt_etat bt;
    uint64_t bt_ms;
    int bt_raison;
    incident inc;
    uint64_t inc_ms;
    int inc_code;
    int refus_de_suite;
    int reco, relances; /* automatic calling of the iPhone (vpbt_keep) */
    /* iAP2 link, according to the app */
    int tuyau, liaison;
    uint64_t liaison_ms;
    bool identite; /* MFi files present */
    bool ident_envoyee, ident_ok, ident_refusee;
    bool wifi_envoye, carplay_demande, carplay_annonce;
    uint64_t wifi_ms, carplay_ms;
    /* iPhone on the Wi-Fi */
    bool dhcp_vu, dhcp_ok, ping_ok;
    uint64_t dhcp_ms, ping_ms;
    /* session AirPlay */
    int session;
    uint64_t session_ms;
    bool a_diffuse;
    bool jumelage_refuse, video_absente, hevc;
    /* affichage */
    message_id dernier;
    uint64_t dernier_ms;
    diag_evenement ev[MAX_EVENEMENTS];
    int nb_ev;
} d;

static pthread_mutex_t verrou = PTHREAD_MUTEX_INITIALIZER;
static bool relecture; /* lines from before the launch: no event on screen */

/* ------------------------------------------------------------------ events */

static void evenement(etape_etat niveau, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void evenement(etape_etat niveau, const char *fmt, ...) {
    if (relecture) return;
    char texte[sizeof(d.ev[0].texte)];
    va_list a;
    va_start(a, fmt);
    vsnprintf(texte, sizeof(texte), fmt, a);
    va_end(a);
    if (d.nb_ev && strcmp(d.ev[(d.nb_ev - 1) % MAX_EVENEMENTS].texte, texte) == 0) return;
    diag_evenement *e = &d.ev[d.nb_ev % MAX_EVENEMENTS];
    diag_heure(e->heure);
    e->niveau = niveau;
    snprintf(e->texte, sizeof(e->texte), "%s", texte);
    d.nb_ev++;
}

static void incident_note(incident i, int code, uint64_t ms) {
    d.inc = i;
    d.inc_code = code;
    d.inc_ms = ms;
}

/* What a Bluetooth disconnect reason means (codes of the Bluetooth standard). */
static const char *raison_bt(int code) {
    switch (code) {
    case 0x08: return TR("signal perdu", "signal lost");
    case 0x13: return TR("coupé par l’iPhone", "ended by the iPhone");
    case 0x16: return TR("coupé par la Vita", "ended by the Vita");
    case 0x22: return TR("l’iPhone ne répondait plus", "the iPhone stopped answering");
    case 0x05: case 0x06: return TR("jumelage oublié", "pairing forgotten");
    default: return TR("raison inconnue", "unknown reason");
    }
}

static void oublie_liaison(void) {
    d.ident_envoyee = d.ident_ok = d.ident_refusee = false;
    d.wifi_envoye = d.carplay_demande = d.carplay_annonce = false;
}

/* ------------------------------------------------------------------ inputs */

void diag_debut(bool reseau_propre, bool identite_presente, uint64_t ms) {
    pthread_mutex_lock(&verrou);
    memset(&d, 0, sizeof(d));
    relecture = false;
    d.reseau = reseau_propre ? RESEAU_ATTENTE : RESEAU_STATION;
    d.station = !reseau_propre;
    d.reco = -1;
    d.reseau_ms = d.bt_ms = d.liaison_ms = d.session_ms = d.dernier_ms = ms;
    d.identite = identite_presente;
    d.liaison = LIAISON_AUCUNE;
    d.dernier = NB_MESSAGES;
    pthread_mutex_unlock(&verrou);
}

void diag_reseau_demande(uint64_t ms) {
    pthread_mutex_lock(&verrou);
    d.reseau = RESEAU_DEMANDE;
    d.reseau_ms = ms;
    d.reutilise = false;
    d.res_essais = 0;
    d.res_actif = d.res_refus = d.res_stop_sans_reponse = false;
    d.dhcp_vu = d.dhcp_ok = d.ping_ok = false;
    evenement(ETAPE_EN_COURS, TR("La Vita crée son réseau Wi-Fi", "The Vita is creating its Wi-Fi network"));
    pthread_mutex_unlock(&verrou);
}

void diag_reseau_pret(bool reutilise, uint64_t ms) {
    pthread_mutex_lock(&verrou);
    d.reseau = RESEAU_PRET;
    d.reseau_ms = ms;
    d.reutilise = reutilise;
    evenement(ETAPE_OK, d.station ? TR("La Vita est connectée au Wi-Fi", "The Vita is connected to Wi-Fi")
                        : reutilise ? TR("Réseau VitaPlay-CP encore allumé : gardé", "VitaPlay-CP network still on: kept")
                                    : TR("Réseau VitaPlay-CP allumé", "VitaPlay-CP network is on"));
    pthread_mutex_unlock(&verrou);
}

void diag_reseau_echec(echec_reseau cause, uint64_t ms) {
    pthread_mutex_lock(&verrou);
    d.reseau = RESEAU_ECHEC;
    d.reseau_ms = ms;
    d.echec = cause;
    evenement(ETAPE_PANNE, TR("Le réseau Wi-Fi de la Vita n’a pas démarré", "The Vita’s Wi-Fi network did not start"));
    pthread_mutex_unlock(&verrou);
}

bool diag_reseau_encore_actif(void) {
    pthread_mutex_lock(&verrou);
    bool r = d.res_actif && !d.res_muet;
    pthread_mutex_unlock(&verrou);
    return r;
}

bool diag_puce_muette(void) {
    pthread_mutex_lock(&verrou);
    bool r = d.res_muet;
    pthread_mutex_unlock(&verrou);
    return r;
}

void diag_liaison(int tuyau, int etat, uint64_t ms) {
    pthread_mutex_lock(&verrou);
    if (tuyau != d.tuyau) {
        d.tuyau = tuyau;
        d.liaison_ms = ms;
        if (tuyau != 1) oublie_liaison();
    }
    if (etat != d.liaison) {
        int avant = d.liaison;
        d.liaison = etat;
        d.liaison_ms = ms;
        if (etat == LIAISON_DETECTION) oublie_liaison();
        if (etat == LIAISON_NORMALE) {
            evenement(ETAPE_OK, TR("L’iPhone et la Vita se comprennent", "The iPhone and the Vita are talking"));
            d.inc = INC_AUCUN;
        }
        if (etat == LIAISON_MORTE && avant != LIAISON_MORTE) {
            incident_note(INC_LIAISON_MORTE, 0, ms);
            evenement(ETAPE_PANNE, TR("La discussion avec l’iPhone s’est arrêtée", "The iPhone stopped talking to the Vita"));
        }
    }
    pthread_mutex_unlock(&verrou);
}

void diag_reco(int reponse, bool relance, uint64_t ms) {
    (void)ms;
    pthread_mutex_lock(&verrou);
    d.reco = reponse;
    if (relance) {
        d.relances++;
        evenement(ETAPE_ALERTE, TR("L’iPhone est relié mais se tait : la Vita va le rappeler",
            "iPhone connected but silent: calling it again"));
    }
    if (d.liaison == LIAISON_NORMALE || d.session != SESSION_AUCUNE) d.relances = 0;
    pthread_mutex_unlock(&verrou);
}

void diag_session(int etat, uint64_t ms) {
    pthread_mutex_lock(&verrou);
    if (etat != d.session) {
        int avant = d.session;
        d.session = etat;
        d.session_ms = ms;
        switch (etat) {
        case SESSION_OUVERTE: evenement(ETAPE_EN_COURS, TR("L’iPhone ouvre CarPlay sur la Vita", "The iPhone is opening CarPlay on the Vita")); break;
        case SESSION_VERIFIEE:
            evenement(ETAPE_OK, TR("CarPlay accepté par l’iPhone", "CarPlay accepted by the iPhone"));
            d.jumelage_refuse = false;
            break;
        case SESSION_IMAGE:
            evenement(ETAPE_OK, TR("CarPlay est en marche", "CarPlay is running"));
            d.a_diffuse = true;
            d.inc = INC_AUCUN;
            break;
        default:
            if (avant == SESSION_IMAGE) {
                incident_note(INC_COUPURE, 0, ms);
                evenement(ETAPE_ALERTE, TR("CarPlay s’est arrêté", "CarPlay stopped"));
            } else if (avant != SESSION_AUCUNE) {
                evenement(ETAPE_ALERTE, TR("L’iPhone a refermé CarPlay avant l’image", "The iPhone closed CarPlay before any picture"));
            }
            d.carplay_ms = ms; /* l'iPhone peut rappeler tout seul : on recompte l'attente */
        }
    }
    pthread_mutex_unlock(&verrou);
}

static bool a(const char *ligne, const char *motif) { return strstr(ligne, motif) != NULL; }

void diag_ligne_app(const char *l, uint64_t ms) {
    if (l[0] == ' ' || strncmp(l, "iAP2 tunnel", 11) == 0) return; /* headers, encrypted copy */
    pthread_mutex_lock(&verrou);
    if (a(l, "icmp #")) {
        bool ok = a(l, "reply from");
        if (ok && !d.ping_ok) evenement(ETAPE_OK, TR("L’iPhone répond sur le Wi-Fi de la Vita", "The iPhone answers on the Vita’s Wi-Fi"));
        if (ok) {
            d.ping_ms = ms;
            d.dhcp_vu = d.dhcp_ok = true;
        }
        /* The iPhone sometimes ignores a ping when it saves battery. */
        if (ok || ms - d.ping_ms > 40000) d.ping_ok = ok;
    } else if (a(l, "AP: DHCP REQUEST")) {
        if (!d.dhcp_ok) evenement(ETAPE_OK, TR("L’iPhone a rejoint le Wi-Fi VitaPlay-CP", "The iPhone joined the VitaPlay-CP Wi-Fi"));
        d.dhcp_vu = d.dhcp_ok = true;
        d.dhcp_ms = ms;
    } else if (a(l, "AP: DHCP DISCOVER")) {
        if (!d.dhcp_vu) evenement(ETAPE_EN_COURS, TR("L’iPhone arrive sur le Wi-Fi de la Vita", "The iPhone is joining the Vita’s Wi-Fi"));
        d.dhcp_vu = true;
        d.dhcp_ms = ms;
    } else if (a(l, "tx=0x1d01 identification")) {
        d.ident_envoyee = true;
    } else if (a(l, "AUTHENTICATION SUCCEEDED")) {
        d.ident_ok = true;
        d.ident_refusee = false;
        evenement(ETAPE_OK, TR("L’iPhone accepte la Vita comme accessoire", "The iPhone accepts the Vita as an accessory"));
    } else if (a(l, "AUTHENTICATION FAILED") || a(l, "identification REJECTED") || a(l, "MFi sign failed")) {
        d.ident_refusee = true;
        evenement(ETAPE_PANNE, TR("L’iPhone refuse la Vita comme accessoire", "The iPhone rejects the Vita as an accessory"));
    } else if (a(l, "tx=0x5703 wifi-config")) {
        if (!d.wifi_envoye) {
            d.wifi_ms = ms;
            evenement(ETAPE_EN_COURS, TR("La Vita donne son Wi-Fi à l’iPhone", "The Vita gives its Wi-Fi to the iPhone"));
        }
        d.wifi_envoye = true;
    } else if (a(l, "rx=0x4300")) {
        d.carplay_annonce = true;
    } else if (a(l, "tx=0x4301 carplay-start")) {
        d.carplay_demande = true;
        d.carplay_ms = ms;
        evenement(ETAPE_EN_COURS, TR("La Vita demande CarPlay à l’iPhone", "The Vita asks the iPhone for CarPlay"));
    } else if (strncmp(l, "pair-", 5) == 0) {
        if (a(l, "rejected") || a(l, "invalid") || a(l, "unknown controller")) {
            d.jumelage_refuse = true;
            evenement(ETAPE_PANNE, TR("L’échange du code CarPlay a échoué", "The CarPlay code exchange failed"));
        } else if (a(l, " M1") || a(l, "complete")) {
            d.jumelage_refuse = false;
        }
    } else if (a(l, "video decoder unavailable")) {
        d.video_absente = true;
        evenement(ETAPE_PANNE, TR("Le décodeur vidéo de la Vita n’a pas démarré", "The Vita’s video decoder did not start"));
    } else if (a(l, "phone sent HEVC")) {
        d.hevc = true;
        evenement(ETAPE_PANNE, TR("L’iPhone envoie une image que la Vita ne lit pas",
            "The iPhone sends video the Vita cannot play"));
    }
    pthread_mutex_unlock(&verrou);
}

void diag_ligne_bluetooth(const char *l, bool ancien, uint64_t ms) {
    pthread_mutex_lock(&verrou);
    relecture = ancien;
    if (!ancien) d.bt_journal = true; /* it writes, so it is loaded */
    const char *p;
    if (a(l, "l2capprobe loaded")) { /* the Vita rebooted: start from scratch */
        d.bt_journal = true;
        d.bt_eteint = d.bt_gele = d.bt_corrige = false;
        d.bt = BT_LIBRE;
        d.inc = INC_AUCUN;
        d.refus_de_suite = 0;
    } else if ((p = strstr(l, "bluetooth configuration: 0x"))) {
        d.bt_eteint = strtoul(p + 25, NULL, 16) == 0;
    } else if (a(l, "bluetooth disabled")) {
        d.bt_eteint = true;
    } else if (a(l, "] ready") || strncmp(l, "ready", 5) == 0) {
        d.bt_corrige = a(l, "fix reco");
    } else if (a(l, "BT-event id=0x")) {
        int id = (int)strtoul(strstr(l, "id=0x") + 5, NULL, 16);
        p = strstr(l, "raw=");
        int code = p ? (int)((strtoul(p + 4, NULL, 16) >> 8) & 0xff) : 0;
        d.bt_eteint = false; /* a Bluetooth that is off sends nothing */
        if (id == 0x05 && code == 0) {
            d.bt = BT_CONNECTE;
            d.bt_ms = ms;
            d.bt_gele = false;
            evenement(ETAPE_EN_COURS, TR("Bluetooth : l’iPhone se connecte", "Bluetooth: the iPhone is connecting"));
        } else if (id == 0x05) {
            d.bt = BT_LIBRE;
            d.bt_ms = ms;
            if (code == 0x05 || code == 0x06) {
                d.refus_de_suite++;
                incident_note(INC_REFUS, code, ms);
                evenement(ETAPE_PANNE, TR("Bluetooth refusé : jumelage oublié d’un côté", "Bluetooth refused: one side forgot the pairing"));
            } else {
                incident_note(INC_ECHEC, code, ms);
                if (code == 0x04) evenement(ETAPE_ALERTE, TR("L’iPhone n’a pas répondu à l’appel de la Vita", "The iPhone did not answer the Vita’s call"));
                else evenement(ETAPE_PANNE, TR("Connexion Bluetooth ratée (code %02x)", "Bluetooth connection failed (code %02x)"), code);
            }
        } else if (id == 0x06) {
            bool tenait = d.bt == BT_CONNECTE || d.bt == BT_TUYAU;
            d.bt = BT_LIBRE;
            d.bt_ms = ms;
            d.bt_raison = code;
            /* Right after a refusal the Vita hangs up: the useful explanation is still the refusal. */
            if (tenait && !(d.inc == INC_REFUS && ms - d.inc_ms < 5000)) {
                /* When the Vita hangs up in order to call again, it is not an incident. */
                if (d.reco < 0 || code != 0x16) incident_note(INC_PERDU, code, ms);
                evenement(ETAPE_ALERTE, TR("Bluetooth coupé : %s", "Bluetooth lost: %s"), raison_bt(code));
            }
        } else if (id == 0x08) {
            evenement(ETAPE_EN_COURS, TR("Bluetooth : l’iPhone appelle la Vita", "Bluetooth: the iPhone is calling the Vita"));
        } else if (id == 0x04) {
            d.refus_de_suite = 0;
            if (d.inc == INC_REFUS) d.inc = INC_AUCUN;
            evenement(ETAPE_OK, TR("Bluetooth : code de jumelage accepté", "Bluetooth: pairing code accepted"));
        }
    } else if (a(l, "reco: call the iPhone")) {
        evenement(ETAPE_EN_COURS, TR("La Vita appelle l’iPhone", "The Vita is calling the iPhone"));
    } else if (a(l, "reco: hang up")) {
        evenement(ETAPE_EN_COURS, TR("La Vita raccroche, puis rappelle l’iPhone", "The Vita hangs up, then calls the iPhone again"));
    } else if (a(l, "old pairing deleted")) {
        evenement(ETAPE_ALERTE, TR("Ancien jumelage effacé sur la Vita", "Old pairing deleted on the Vita"));
    } else if (a(l, "reco: iPhone seen")) {
        evenement(ETAPE_EN_COURS, TR("iPhone trouvé, jumelage", "iPhone found, pairing"));
    } else if (a(l, "byte pipe UP")) {
        d.bt = BT_TUYAU;
        d.bt_ms = ms;
        d.inc = INC_AUCUN;
        d.refus_de_suite = 0;
        d.bt_gele = false;
        evenement(ETAPE_OK, TR("Bluetooth relié à l’iPhone", "Bluetooth connected to the iPhone"));
    } else if (a(l, "gave up after retries")) {
        /* The original plugin then keeps the Bluetooth lock: nothing gets through any more. */
        if (!d.bt_corrige) {
            d.bt_gele = true;
            evenement(ETAPE_PANNE, TR("Le Bluetooth de la Vita est bloqué", "The Vita’s Bluetooth is stuck"));
        }
    } else if (a(l, "HOOK FAILED") || a(l, "SceBt not found")) {
        d.bt_journal = false;
    }
    relecture = false;
    pthread_mutex_unlock(&verrou);
}

void diag_ligne_reseau(const char *l, bool ancien, uint64_t ms) {
    (void)ms;
    pthread_mutex_lock(&verrou);
    relecture = ancien;
    if (!ancien) d.res_journal = true;
    if (a(l, "trigger accepted")) d.res_adaptateur = true;
    if (a(l, "softap loaded")) {
        d.res_journal = true;
        d.res_actif = d.res_muet = d.res_stop_sans_reponse = d.res_refus = d.res_adaptateur = false;
        d.res_essais = 0;
    } else if (strncmp(l, "adapter=", 8) == 0) { /* the Vita's Wi-Fi is in use */
        d.res_adaptateur = true;
    } else if (a(l, "BSS_START result=0")) {
        d.res_actif = true;
        d.res_muet = d.res_refus = false;
    } else if (a(l, "resp 0x80a9") || a(l, "opcode=0x00a9")) {
        /* The chip has just been reset (wake-up from sleep): the network created earlier is gone. */
        d.res_actif = d.res_muet = false;
    } else if (a(l, "opcode=0x00b2")) { /* the chip was asked to stop the network */
        d.res_actif = false;
        d.res_stop_sans_reponse = true;
    } else if (a(l, "resp 0x80b2")) {
        d.res_stop_sans_reponse = false;
    } else if (a(l, "alloc failed for cmd")) { /* command queue full: the chip no longer answers */
        if (!d.res_muet) evenement(ETAPE_PANNE, TR("La puce Wi-Fi ne répond plus", "The Wi-Fi chip stopped responding"));
        d.res_muet = true;
        d.res_actif = false;
    } else if (a(l, "=> UAP_SYS_CONFIG")) {
        d.res_actif = false;
        d.res_essais++;
        if (d.res_essais > 1) evenement(ETAPE_ALERTE, TR("Wi-Fi : nouvel essai (%d)", "Wi-Fi: trying again (%d)"), d.res_essais);
    } else if (a(l, "resp 0x80b0")) {
        /* The chip answered: it is not silent. */
        d.res_muet = false;
    } else if (a(l, "BSS_START skipped")) {
        d.res_refus = true;
    }
    relecture = false;
    pthread_mutex_unlock(&verrou);
}

void diag_fin_relecture(uint64_t ms) {
    pthread_mutex_lock(&verrou);
    d.inc = INC_AUCUN;
    d.refus_de_suite = 0;
    d.res_essais = 0;
    d.bt_ms = ms;
    pthread_mutex_unlock(&verrou);
}

/* ------------------------------------------------------------------ evaluation */

static message_id choisir(uint64_t ms) {
    bool mem = d.inc != INC_AUCUN && ms - d.inc_ms < DELAI_INCIDENT;

    if (d.session == SESSION_IMAGE) {
        if (d.hevc) return PANNE_HEVC;
        if (d.video_absente) return PANNE_VIDEO;
        return MSG_EN_MARCHE;
    }

    /* 1. The Vita's own network: without it, the rest is useless. */
    switch (d.reseau) {
    case RESEAU_ECHEC:
        if (d.res_muet) return PANNE_PUCE_MUETTE;
        if (d.echec == ECHEC_PAS_DE_REPONSE)
            return !d.res_journal ? PANNE_PLUGIN_RESEAU
                   : !d.res_adaptateur ? PANNE_WIFI_ETEINT
                   : d.res_essais ? PANNE_PUCE_MUETTE
                                  : PANNE_PLUGIN_RESEAU;
        return PANNE_RESEAU_REFUSE;
    case RESEAU_ATTENTE:
    case RESEAU_DEMANDE:
        if (d.res_muet) return PANNE_PUCE_MUETTE;
        if (d.reseau == RESEAU_DEMANDE && ms - d.reseau_ms > DELAI_RESEAU_LENT) return PANNE_RESEAU_LENT;
        return MSG_RESEAU_DEMARRE;
    case RESEAU_STATION: return MSG_WIFI_STATION;
    case RESEAU_PRET: break;
    }

    /* 2. CarPlay itself. */
    if (d.session == SESSION_VERIFIEE) {
        if (d.video_absente) return PANNE_VIDEO;
        if (d.hevc) return PANNE_HEVC;
        return ms - d.session_ms > DELAI_IMAGE ? PANNE_PAS_DE_CARPLAY : MSG_IMAGE;
    }
    if (d.session == SESSION_OUVERTE)
        return d.jumelage_refuse || ms - d.session_ms > DELAI_JUMELAGE ? PANNE_JUMELAGE : MSG_JUMELAGE;
    if (d.jumelage_refuse) return PANNE_JUMELAGE;

    /* 3. The conversation over Bluetooth. */
    if (d.bt_gele) return PANNE_BT_GELE;
    if (d.tuyau == 1) {
        if (d.liaison == LIAISON_MORTE) return PANNE_LIAISON_MORTE;
        if (d.liaison == LIAISON_NORMALE) {
            if (d.ident_refusee) return d.identite ? PANNE_IDENTITE_REFUSEE : PANNE_IDENTITE_ABSENTE;
            if (!d.ident_ok)
                return ms - d.liaison_ms > DELAI_DETECTION
                           ? (d.identite ? PANNE_IDENTITE_REFUSEE : PANNE_IDENTITE_ABSENTE)
                           : MSG_RECONNAISSANCE;
            if (!d.wifi_envoye) return MSG_RECONNAISSANCE;
            if (!d.dhcp_ok && !d.station) return ms - d.wifi_ms > DELAI_WIFI ? PANNE_PAS_DE_WIFI : MSG_REJOINT;
            uint64_t depuis = d.carplay_demande ? d.carplay_ms : d.wifi_ms;
            if (d.dhcp_ms > depuis) depuis = d.dhcp_ms < depuis + DELAI_CARPLAY ? d.dhcp_ms : depuis;
            return ms - depuis > DELAI_CARPLAY ? PANNE_PAS_DE_CARPLAY : MSG_JUMELAGE;
        }
        return ms - d.liaison_ms > DELAI_DETECTION || d.relances >= RELANCES_MAX ? PANNE_LIAISON_MUETTE : MSG_BT_RELIE;
    }

    /* 4. No link: why? */
    if (d.bt_eteint) return PANNE_BT_ETEINT;
    if (d.reco > 0) { /* the plugin calls the iPhone by itself */
        int e = RECO_ETAT(d.reco);
        if (e == RECO_INCONNU) return MSG_ATTENTE_IPHONE;
        if (e == RECO_ENTRANT) return MSG_BT_ENTRANT;
        if (d.reco & RECO_REJUMELER) return PANNE_A_REJUMELER;
        if (d.relances >= RELANCES_MAX) return PANNE_LIAISON_MUETTE;
        if (e == RECO_RELIE) return MSG_BT_RELIE;
        if ((d.inc == INC_PERDU || d.inc == INC_COUPURE) && ms - d.inc_ms < DELAI_COUPURE)
            return d.a_diffuse ? PANNE_COUPURE : PANNE_BT_PERDU;
        return RECO_ESSAIS(d.reco) >= ESSAIS_ABSENT ? PANNE_BT_ABSENT : MSG_RAPPEL;
    }
    if (d.bt == BT_CONNECTE) return ms - d.bt_ms > DELAI_BT_TUYAU ? PANNE_LIAISON_MUETTE : MSG_BT_RELIE;
    if (mem) switch (d.inc) {
        case INC_REFUS: return PANNE_BT_REFUS;
        case INC_ECHEC: return PANNE_BT_ECHEC;
        case INC_PERDU: return d.a_diffuse ? PANNE_COUPURE : PANNE_BT_PERDU;
        case INC_LIAISON_MORTE: return PANNE_LIAISON_MORTE;
        case INC_COUPURE: return PANNE_COUPURE;
        case INC_AUCUN: break;
        }
    return MSG_ATTENTE_IPHONE;
}

typedef struct {
    const char *nom, *titre, *explication, *actions[3];
} fiche;

static const fiche fiches[NB_MESSAGES] = {
    [MSG_RESEAU_DEMARRE] = {"reseau_demarre", TR("La Vita crée son réseau Wi-Fi", "The Vita is creating its Wi-Fi network"),
        TR("L’iPhone s’y connectera pour envoyer l’image de CarPlay. Ça prend en général une dizaine de secondes.",
            "The iPhone will join it to send the CarPlay picture. This usually takes about ten seconds."),
        {TR("Patiente, il n’y a rien à faire.", "Please wait, there is nothing to do.")}},
    [MSG_WIFI_STATION] = {"wifi_station", TR("En attente d’un réseau Wi-Fi", "Waiting for a Wi-Fi network"),
        TR("VitaPlay est réglé pour passer par une box ou un partage de connexion, et la Vita n’est reliée à aucun réseau.",
            "VitaPlay is set to use a router or a hotspot, and the Vita is not connected to any network."),
        {TR("Connecte la Vita au même Wi-Fi que l’iPhone.",
            "Connect the Vita to the same Wi-Fi as the iPhone.")}},
    [MSG_ATTENTE_IPHONE] = {"attente_iphone", TR("Connecte ton iPhone en Bluetooth", "Connect your iPhone over Bluetooth"),
        TR("La Vita est prête et attend ton téléphone. C’est à faire une seule fois : ensuite, elle le rappellera toute seule.",
            "The Vita is ready and waiting for your phone. You only do this once: after that, it will "
            "call the iPhone by itself."),
        {TR("iPhone : Réglages > Bluetooth, touche la PS Vita.",
            "iPhone: Settings > Bluetooth, tap PS Vita."), TR("Accepte le jumelage.", "Accept the pairing request."), TR("La suite est automatique.", "The rest is automatic.")}},
    [MSG_RAPPEL] = {"rappel", TR("La Vita appelle ton iPhone", "The Vita is calling your iPhone"),
        TR("Elle se reconnecte toute seule en Bluetooth. Tu n’as rien à toucher sur l’iPhone.",
            "It reconnects over Bluetooth by itself. You don’t need to touch the iPhone."),
        {TR("Garde l’iPhone à côté, Bluetooth allumé.", "Keep the iPhone nearby, with Bluetooth on.")}},
    [MSG_BT_ENTRANT] = {"bt_entrant", TR("L’iPhone se connecte", "The iPhone is connecting"),
        TR("Il demande à rejoindre la Vita en Bluetooth.",
            "It is asking to connect to the Vita over Bluetooth."),
        {TR("S’il affiche un code, accepte le jumelage.", "If it shows a code, accept the pairing."), TR("Sinon, patiente : la Vita prend le relais.", "Otherwise, wait: the Vita will take over.")}},
    [MSG_BT_RELIE] = {"bt_relie", TR("L’iPhone arrive", "The iPhone is almost there"),
        TR("Le Bluetooth est relié. Les deux appareils font connaissance.",
            "Bluetooth is connected. The two devices are getting to know each other."),
        {TR("Patiente quelques secondes.", "Wait a few seconds.")}},
    [MSG_RECONNAISSANCE] = {"reconnaissance", TR("L’iPhone vérifie la Vita", "The iPhone is checking the Vita"),
        TR("Il contrôle que la Vita est bien un accessoire CarPlay.",
            "It is making sure the Vita is a CarPlay accessory."),
        {TR("Déverrouille l’iPhone et accepte s’il pose une question.",
            "Unlock the iPhone and accept if it asks anything.")}},
    [MSG_REJOINT] = {"rejoint", TR("L’iPhone rejoint le Wi-Fi de la Vita", "The iPhone is joining the Vita’s Wi-Fi"),
        TR("La Vita lui a donné le nom et le mot de passe de son réseau, VitaPlay-CP.",
            "The Vita gave it the name and password of its network, VitaPlay-CP."),
        {TR("Garde l’iPhone déverrouillé, Wi-Fi activé.", "Keep the iPhone unlocked, with Wi-Fi on.")}},
    [MSG_JUMELAGE] = {"jumelage", TR("CarPlay démarre", "CarPlay is starting"),
        TR("L’iPhone est sur le Wi-Fi de la Vita et ouvre CarPlay.",
            "The iPhone is on the Vita’s Wi-Fi and is opening CarPlay."),
        {TR("Si l’iPhone demande un code : 3939.", "If the iPhone asks for a code: 3939.")}},
    [MSG_IMAGE] = {"image", TR("L’image arrive", "The picture is on its way"), TR("CarPlay est accepté, il ne manque que l’image.",
        "CarPlay is accepted, only the picture is missing."),
        {TR("Encore quelques secondes.", "Just a few more seconds.")}},
    [MSG_EN_MARCHE] = {"en_marche", TR("CarPlay est en marche", "CarPlay is running"), TR("Tout fonctionne. L’image s’affiche d’un instant à l’autre.",
        "Everything works. The picture will appear any moment now."), {NULL}},

    [PANNE_PLUGIN_RESEAU] = {"plugin_reseau", TR("Le module Wi-Fi ne répond pas", "The Wi-Fi module is not responding"),
        TR("VitaPlay a besoin d’un module, vitauap, chargé au démarrage de la Vita. Il ne répond pas.",
            "VitaPlay needs a module, vitauap, which loads when the Vita starts. It is not responding."),
        {TR("Éteins complètement la Vita, puis rallume-la.", "Turn the Vita off completely, then on again."), TR("Ne touche pas à L pendant l’allumage.", "Don’t touch the L button while it starts."),
         TR("Si ça revient : vérifie ur0:tai/vitauap.skprx",
             "If it happens again: check ur0:tai/vitauap.skprx")}},
    [PANNE_PUCE_MUETTE] = {"puce_muette", TR("La puce Wi-Fi ne répond plus", "The Wi-Fi chip stopped responding"),
        TR("Elle s’est bloquée. C’est déjà arrivé après plusieurs relances de VitaPlay. Seul un redémarrage de "
        "la Vita la remet à zéro.",
            "It is stuck. This can happen after starting VitaPlay several times. Only restarting the Vita"
            " resets it."),
        {TR("Éteins la Vita : bouton POWER pendant 2 s.", "Turn the Vita off: hold POWER for 2 s."), TR("Rallume-la et relance VitaPlay.", "Turn it on again and start VitaPlay.")}},
    [PANNE_RESEAU_LENT] = {"reseau_lent", TR("Le réseau Wi-Fi tarde à démarrer", "The Wi-Fi network is slow to start"),
        TR("D’habitude, c’est plus rapide. La Vita continue d’essayer, jusqu’à 70 secondes en tout.",
            "It is usually faster. The Vita keeps trying, for up to 70 seconds in total."),
        {TR("Attends la fin du compteur.", "Wait until the timer ends."), TR("Si ça échoue : redémarre la Vita.", "If it fails: restart the Vita.")}},
    [PANNE_RESEAU_REFUSE] = {"reseau_refuse", TR("La Vita n’a pas pu créer son réseau", "The Vita could not create its network"),
        TR("La puce Wi-Fi a répondu, mais elle a refusé de créer le réseau VitaPlay-CP.",
            "The Wi-Fi chip responded, but refused to create the VitaPlay-CP network."),
        {TR("Vérifie que le mode avion est désactivé.", "Make sure Flight Mode is off."), TR("Essaie de recréer le réseau avec le bouton triangle.",
            "Try creating the network again with the triangle button."),
         TR("Sinon, redémarre la Vita.", "Otherwise, restart the Vita.")}},
    [PANNE_WIFI_ETEINT] = {"wifi_eteint", TR("Le Wi-Fi de la Vita a l’air éteint", "The Vita’s Wi-Fi seems to be off"),
        TR("Sa puce Wi-Fi n’a donné aucun signe depuis l’allumage. C’est le cas en mode avion, ou quand le Wi-Fi est coupé dans les paramètres.",
            "Its Wi-Fi chip has shown no sign of life since startup. This happens in Flight Mode, or when"
            " Wi-Fi is turned off in the settings."),
        {TR("Paramètres > Réseau : active le Wi-Fi.", "Settings > Network: turn Wi-Fi on."), TR("Relance VitaPlay.", "Start VitaPlay again.")}},
    [PANNE_BT_ETEINT] = {"bt_eteint", TR("Le Bluetooth de la Vita est éteint", "The Vita’s Bluetooth is off"),
        TR("Sans Bluetooth, l’iPhone ne peut pas trouver la Vita.",
            "Without Bluetooth, the iPhone cannot find the Vita."),
        {TR("Vita : Paramètres > Périphériques Bluetooth.", "Vita: Settings > Devices > Bluetooth Devices."), TR("Active-le, puis redémarre la Vita.", "Turn it on, then restart the Vita.")}},
    [PANNE_BT_GELE] = {"bt_gele", TR("Le Bluetooth de la Vita est bloqué", "The Vita’s Bluetooth is stuck"),
        TR("L’iPhone a été refusé, et l’ancienne version du module Bluetooth reste alors bloquée : plus aucune "
        "connexion n’est possible jusqu’au redémarrage.",
            "The iPhone was refused, and the old version of the Bluetooth module then stays stuck: no "
            "connection is possible until you restart."),
        {TR("Redémarre la Vita.", "Restart the Vita."), TR("iPhone : Bluetooth > PS Vita (i) > Oublier.", "iPhone: Bluetooth > PS Vita (i) > Forget."), TR("Refais ensuite le jumelage.", "Then pair them again.")}},
    [PANNE_BT_REFUS] = {"bt_refus", TR("Jumelage oublié d’un côté", "One side forgot the pairing"),
        TR("La Vita ou l’iPhone a effacé le jumelage, l’autre s’en souvient encore : la connexion est refusée à "
        "chaque fois. Il faut l’effacer des deux côtés et recommencer.",
            "The Vita or the iPhone deleted the pairing while the other still remembers it: every "
            "connection is refused. Delete it on both sides and start over."),
        {TR("iPhone : Bluetooth > PS Vita (i) > Oublier.", "iPhone: Bluetooth > PS Vita (i) > Forget."),
         TR("Vita : Périphériques Bluetooth, efface l’iPhone.",
             "Vita: Bluetooth Devices, delete the iPhone."), TR("Jumelle-les à nouveau.", "Pair them again.")}},
    [PANNE_A_REJUMELER] = {"a_rejumeler", TR("Jumelage à refaire", "Pair again"),
        TR("L’iPhone a oublié la Vita. L’ancien jumelage est déjà effacé ici : la Vita cherche l’iPhone pour en "
        "faire un nouveau.",
            "The iPhone forgot the Vita. The old pairing is already deleted here: the Vita is looking for"
            " the iPhone to make a new one."),
        {TR("iPhone : ouvre Réglages > Bluetooth et restes-y.",
            "iPhone: open Settings > Bluetooth and stay there."), TR("Si la PS Vita est encore listée : (i) > Oublier.", "If PS Vita is still listed: (i) > Forget."),
         TR("Accepte la demande de jumelage.", "Accept the pairing request.")}},
    [PANNE_BT_ABSENT] = {"bt_absent", TR("L’iPhone ne répond pas", "The iPhone is not answering"),
        TR("La Vita l’appelle en Bluetooth, sans réponse. Elle continue d’essayer.",
            "The Vita is calling it over Bluetooth, with no answer. It keeps trying."),
        {TR("iPhone : vérifie que le Bluetooth est allumé.", "iPhone: make sure Bluetooth is on."), TR("Rapproche-le de la Vita.", "Move it closer to the Vita."),
         TR("S’il vient de redémarrer, déverrouille-le.", "If it has just restarted, unlock it.")}},
    [PANNE_BT_ECHEC] = {"bt_echec", TR("La connexion Bluetooth a raté", "The Bluetooth connection failed"),
        TR("L’iPhone a essayé de se connecter, mais ça n’a pas abouti.",
            "The iPhone tried to connect, but it did not go through."),
        {TR("Rapproche les deux appareils.", "Move the two devices closer together."), TR("iPhone : touche de nouveau la PS Vita dans Bluetooth.",
            "iPhone: tap PS Vita again in Bluetooth.")}},
    [PANNE_BT_PERDU] = {"bt_perdu", TR("Le Bluetooth s’est coupé", "Bluetooth disconnected"),
        "", {TR("iPhone : touche de nouveau la PS Vita dans Bluetooth.",
            "iPhone: tap PS Vita again in Bluetooth."),
             TR("Si ça recommence : coupe puis rallume le Bluetooth.",
                 "If it happens again: turn Bluetooth off and on.")}},
    [PANNE_LIAISON_MUETTE] = {"liaison_muette", TR("L’iPhone reste silencieux", "The iPhone stays silent"),
        TR("Il est connecté, mais il n’a pas commencé à parler CarPlay. Souvent, il croit que la connexion "
        "précédente est toujours ouverte.",
            "It is connected, but has not started talking CarPlay. Often, it thinks the previous "
            "connection is still open."),
        {TR("iPhone : Bluetooth coupé 5 s, puis rallumé.", "iPhone: turn Bluetooth off for 5 s, then on."), TR("Garde-le déverrouillé.", "Keep it unlocked."),
         TR("Si ça bloque encore : redémarre la Vita.", "If it is still stuck: restart the Vita.")}},
    [PANNE_LIAISON_MORTE] = {"liaison_morte", TR("L’iPhone a arrêté de répondre", "The iPhone stopped responding"),
        TR("La discussion par Bluetooth avait commencé, puis s’est interrompue.",
            "The Bluetooth conversation had started, then broke off."),
        {TR("iPhone : déconnecte puis reconnecte la PS Vita.",
            "iPhone: disconnect PS Vita, then reconnect it."), TR("Garde l’iPhone déverrouillé pendant la connexion.",
            "Keep the iPhone unlocked while it connects.")}},
    [PANNE_IDENTITE_ABSENTE] = {"identite_absente", TR("Il manque les fichiers d’identification", "The identification files are missing"),
        TR("L’iPhone demande à la Vita de prouver qu’elle est un accessoire, et les fichiers nécessaires sont "
        "absents ou illisibles (dossier offline-mfi).",
            "The iPhone asks the Vita to prove it is an accessory, and the files it needs are missing or "
            "unreadable (offline-mfi folder)."),
        {TR("Remets identity.pk8 et certificate.p7b dans ux0:data/VitaPlay/offline-mfi/",
            "Put identity.pk8 and certificate.p7b back in ux0:data/VitaPlay/offline-mfi/"), TR("Relance VitaPlay.", "Start VitaPlay again.")}},
    [PANNE_IDENTITE_REFUSEE] = {"identite_refusee", TR("L’iPhone n’accepte pas la Vita", "The iPhone does not accept the Vita"),
        TR("Il n’a pas validé la Vita comme accessoire CarPlay.",
            "It did not approve the Vita as a CarPlay accessory."),
        {TR("Déverrouille l’iPhone et regarde s’il pose une question.",
            "Unlock the iPhone and see if it asks anything."), TR("Déconnecte puis reconnecte le Bluetooth.", "Disconnect Bluetooth, then reconnect it.")}},
    [PANNE_PAS_DE_WIFI] = {"pas_de_wifi", TR("L’iPhone ne vient pas sur le Wi-Fi", "The iPhone is not joining the Wi-Fi"),
        TR("Il a reçu le nom et le mot de passe de VitaPlay-CP, mais il n’est jamais arrivé sur le réseau.",
            "It received the name and password of VitaPlay-CP, but never showed up on the network."),
        {TR("iPhone : Wi-Fi allumé, partage de connexion coupé.", "iPhone: Wi-Fi on, Personal Hotspot off."), TR("Regarde si VitaPlay-CP est dans la liste Wi-Fi.",
            "Check that VitaPlay-CP is in the Wi-Fi list."),
         TR("S’il n’y est pas : bouton triangle.", "If it is not there: triangle button.")}},
    [PANNE_PAS_DE_CARPLAY] = {"pas_de_carplay", TR("L’iPhone n’ouvre pas CarPlay", "The iPhone is not opening CarPlay"),
        TR("Il est bien sur le Wi-Fi de la Vita, mais CarPlay ne démarre pas.",
            "It is on the Vita’s Wi-Fi, but CarPlay does not start."),
        {TR("Déverrouille l’iPhone.", "Unlock the iPhone."), TR("iPhone : Réglages > Général > CarPlay, touche VitaPlay.",
            "iPhone: Settings > General > CarPlay, tap VitaPlay."),
         TR("Sinon, coupe puis rallume son Bluetooth.", "Otherwise, turn its Bluetooth off and on.")}},
    [PANNE_JUMELAGE] = {"jumelage_rate", TR("Le code CarPlay n’est pas passé", "The CarPlay code did not go through"),
        TR("L’iPhone et la Vita n’ont pas réussi à échanger leurs clés.",
            "The iPhone and the Vita could not exchange their keys."),
        {TR("Si l’iPhone demande un code : 3939.", "If the iPhone asks for a code: 3939."),
         TR("Sinon : Réglages > Général > CarPlay > VitaPlay > Oublier.",
             "Otherwise: Settings > General > CarPlay > VitaPlay > Forget."), TR("Puis reconnecte le Bluetooth.", "Then reconnect Bluetooth.")}},
    [PANNE_VIDEO] = {"video", TR("La Vita ne peut pas afficher l’image", "The Vita cannot show the picture"),
        TR("Son décodeur vidéo n’a pas démarré, souvent parce qu’une autre application l’utilise.",
            "Its video decoder did not start, often because another app is using it."),
        {TR("Ferme les autres applications.", "Close the other apps."), TR("Relance VitaPlay. Sinon, redémarre la Vita.",
            "Start VitaPlay again. If that fails, restart the Vita.")}},
    [PANNE_HEVC] = {"hevc", TR("Format d’image non pris en charge", "Unsupported video format"),
        TR("L’iPhone envoie une image au format HEVC, que la Vita ne sait pas lire.",
            "The iPhone is sending HEVC video, which the Vita cannot play."),
        {TR("Déconnecte puis reconnecte l’iPhone.", "Disconnect the iPhone, then reconnect it."), TR("Si ça revient, note-le : c’est un réglage de VitaPlay.",
            "If it happens again, take note: it is a VitaPlay setting.")}},
    [PANNE_COUPURE] = {"coupure", TR("CarPlay s’est coupé", "CarPlay disconnected"), "",
        {TR("iPhone : touche de nouveau la PS Vita dans Bluetooth.",
            "iPhone: tap PS Vita again in Bluetooth."), TR("La suite est automatique.", "The rest is automatic.")}},
};

const char *diag_nom_message(message_id m) { return m < NB_MESSAGES ? fiches[m].nom : "?"; }

static void etape(diag_vue *v, int i, etape_etat e, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static void etape(diag_vue *v, int i, etape_etat e, const char *fmt, ...) {
    v->etapes[i].etat = e;
    va_list l;
    va_start(l, fmt);
    vsnprintf(v->etapes[i].texte, sizeof(v->etapes[i].texte), fmt, l);
    va_end(l);
}

/* The step each failure blocks. */
static int etape_en_panne(message_id m) {
    if (m <= PANNE_WIFI_ETEINT) return ETAPE_RESEAU;
    if (m <= PANNE_LIAISON_MORTE) return ETAPE_BLUETOOTH;
    if (m <= PANNE_PAS_DE_WIFI) return ETAPE_IPHONE;
    if (m == PANNE_COUPURE) return ETAPE_BLUETOOTH;
    return ETAPE_CARPLAY;
}

static void remplir_etapes(diag_vue *v) {
    bool reseau = d.reseau == RESEAU_PRET || d.session != SESSION_AUCUNE;
    bool lie = d.tuyau == 1 || d.session != SESSION_AUCUNE;
    bool iphone = d.dhcp_ok || (d.station && d.wifi_envoye) || d.session != SESSION_AUCUNE;

    if (reseau) etape(v, ETAPE_RESEAU, ETAPE_OK, "%s", d.station ? TR("Connecté", "Connected") : TR("VitaPlay-CP allumé", "VitaPlay-CP is on"));
    else etape(v, ETAPE_RESEAU, ETAPE_EN_COURS, d.reseau == RESEAU_STATION ? TR("En attente", "Waiting") : TR("Démarrage", "Starting"));

    if (lie) etape(v, ETAPE_BLUETOOTH, ETAPE_OK, TR("Relié à l’iPhone", "Connected to iPhone"));
    else if (reseau && d.bt == BT_CONNECTE) etape(v, ETAPE_BLUETOOTH, ETAPE_EN_COURS, TR("Connexion", "Connecting"));
    else etape(v, ETAPE_BLUETOOTH, reseau ? ETAPE_EN_COURS : ETAPE_ATTENTE, reseau ? RECO_ETAT(d.reco) == RECO_APPELLE ? TR("Appel en cours", "Calling") : TR("À connecter", "Not connected yet") : TR("Ensuite", "Next"));

    if (iphone && lie) etape(v, ETAPE_IPHONE, ETAPE_OK, TR("Sur le Wi-Fi", "On the Wi-Fi"));
    else if (lie && reseau) etape(v, ETAPE_IPHONE, ETAPE_EN_COURS, d.wifi_envoye ? TR("Rejoint le Wi-Fi", "Joining the Wi-Fi") : TR("Vérification", "Checking"));
    else etape(v, ETAPE_IPHONE, ETAPE_ATTENTE, TR("Ensuite", "Next"));

    if (d.session == SESSION_IMAGE) etape(v, ETAPE_CARPLAY, ETAPE_OK, TR("En marche", "Running"));
    else if (d.session != SESSION_AUCUNE || (iphone && lie)) etape(v, ETAPE_CARPLAY, ETAPE_EN_COURS, TR("Ouverture", "Opening"));
    else etape(v, ETAPE_CARPLAY, ETAPE_ATTENTE, TR("Ensuite", "Next"));

    if (EST_PANNE(v->message)) {
        int i = etape_en_panne(v->message);
        v->etapes[i].etat = v->niveau;
        snprintf(v->etapes[i].texte, sizeof(v->etapes[i].texte), "%s",
                 v->message == PANNE_RESEAU_LENT ? TR("Plus long que prévu", "Slower than usual")
                 : v->message == PANNE_BT_ABSENT ? TR("Sans réponse", "No answer")
                 : v->message == PANNE_A_REJUMELER ? TR("À jumeler", "Needs pairing")
                 : v->message == PANNE_BT_PERDU || v->message == PANNE_COUPURE ? TR("Coupé", "Disconnected")
                                                                               : TR("Bloqué ici", "Stuck here"));
        for (int k = i + 1; k < NB_ETAPES; k++) etape(v, k, ETAPE_ATTENTE, TR("Ensuite", "Next"));
    }
}

void diag_evaluer(uint64_t ms, diag_vue *v) {
    pthread_mutex_lock(&verrou);
    memset(v, 0, sizeof(*v));
    message_id m = choisir(ms);
    if (m != d.dernier) {
        d.dernier = m;
        d.dernier_ms = ms;
    }
    const fiche *f = &fiches[m];
    v->message = m;
    v->niveau = m == MSG_EN_MARCHE ? ETAPE_OK
                : !EST_PANNE(m) ? ETAPE_EN_COURS
                : m == PANNE_RESEAU_LENT || m == PANNE_BT_ABSENT || m == PANNE_A_REJUMELER || m == PANNE_BT_PERDU || m == PANNE_BT_ECHEC || m == PANNE_COUPURE
                    ? ETAPE_ALERTE
                    : ETAPE_PANNE;
    snprintf(v->titre, sizeof(v->titre), "%s", f->titre);
    snprintf(v->explication, sizeof(v->explication), "%s", f->explication);
    for (int i = 0; i < 3 && f->actions[i]; i++) v->actions[v->nb_actions++] = f->actions[i];
    v->secondes = (int)((ms - d.dernier_ms) / 1000);
    v->progres = -1;

    if (d.reseau == RESEAU_DEMANDE && (m == MSG_RESEAU_DEMARRE || m == PANNE_RESEAU_LENT)) {
        uint64_t t = ms - d.reseau_ms;
        v->secondes = (int)(t / 1000);
        v->progres = t >= DELAI_RESEAU_MAX ? 1.0f : (float)t / DELAI_RESEAU_MAX;
    }
    if (m == PANNE_BT_PERDU || m == PANNE_COUPURE) {
        int code = d.inc == INC_PERDU ? d.inc_code : d.bt_raison;
        const char *suite = "";
        if (m == PANNE_COUPURE && d.inc == INC_COUPURE && d.tuyau == 1)
            suite = TR("L’iPhone a fermé CarPlay, mais le Bluetooth est toujours relié.",
                "The iPhone closed CarPlay, but Bluetooth is still connected.");
        else if (code == 0x08)
            suite = TR("La Vita n’entend plus l’iPhone : il s’est éloigné, éteint, ou son Bluetooth a été coupé.",
                "The Vita can no longer hear the iPhone: it moved away, was turned off, or its Bluetooth was "
                "turned off.");
        else if (code == 0x13)
            suite = TR("C’est l’iPhone qui a raccroché : Bluetooth coupé, ou PS Vita déconnectée dans ses réglages.",
                "The iPhone hung up: Bluetooth was turned off, or PS Vita was disconnected in its settings.");
        else if (code == 0x16)
            suite = TR("C’est la Vita qui a raccroché.", "The Vita hung up.");
        else if (code == 0x22)
            suite = TR("L’iPhone ne répondait plus à la Vita.", "The iPhone stopped answering the Vita.");
        else
            suite = TR("La liaison avec l’iPhone s’est interrompue.", "The connection with the iPhone was interrupted.");
        snprintf(v->explication, sizeof(v->explication), "%s", suite);
        if (d.reco > 0) { /* nothing left to do by hand */
            v->nb_actions = 1;
            v->actions[0] = TR("Patiente : la Vita rappelle l’iPhone toute seule.",
                "Wait: the Vita is calling the iPhone again by itself.");
        }
    }
    if (m == PANNE_BT_REFUS && d.refus_de_suite > 1)
        snprintf(v->explication, sizeof(v->explication),
                 TR("La Vita ou l’iPhone a effacé le jumelage, l’autre s’en souvient encore : la connexion a été "
                 "refusée %d fois. Il faut l’effacer des deux côtés et recommencer.",
                     "The Vita or the iPhone deleted the pairing while the other still remembers it: the "
                     "connection was refused %d times. Delete it on both sides and start over."), d.refus_de_suite);
    v->recreer_possible = m == PANNE_PAS_DE_WIFI || m == PANNE_RESEAU_REFUSE;
    remplir_etapes(v);
    pthread_mutex_unlock(&verrou);
}

int diag_evenements(diag_evenement *out, int max) {
    pthread_mutex_lock(&verrou);
    int n = d.nb_ev < MAX_EVENEMENTS ? d.nb_ev : MAX_EVENEMENTS;
    if (n > max) n = max;
    for (int i = 0; i < n; i++) out[i] = d.ev[(d.nb_ev - n + i) % MAX_EVENEMENTS];
    pthread_mutex_unlock(&verrou);
    return n;
}

static void fait(diag_fait *out, int *n, int max, const char *nom, etape_etat niv, const char *fmt, ...)
    __attribute__((format(printf, 6, 7)));
static void fait(diag_fait *out, int *n, int max, const char *nom, etape_etat niv, const char *fmt, ...) {
    if (*n >= max) return;
    diag_fait *f = &out[(*n)++];
    snprintf(f->nom, sizeof(f->nom), "%s", nom);
    f->niveau = niv;
    va_list l;
    va_start(l, fmt);
    vsnprintf(f->valeur, sizeof(f->valeur), fmt, l);
    va_end(l);
}

int diag_faits(diag_fait *o, int max, uint64_t ms) {
    pthread_mutex_lock(&verrou);
    int n = 0;
    fait(o, &n, max, TR("Module Wi-Fi", "Wi-Fi module"), d.res_muet ? ETAPE_PANNE : d.res_journal ? ETAPE_OK : ETAPE_ATTENTE, "%s",
         d.res_muet ? TR("puce bloquée, redémarrer", "chip stuck, restart") : d.res_journal ? TR("chargé", "loaded") : TR("aucun signe", "no sign of it"));
    if (d.station)
        fait(o, &n, max, TR("Wi-Fi de la box", "Wi-Fi network"), d.reseau == RESEAU_PRET ? ETAPE_OK : ETAPE_ATTENTE, "%s",
             d.reseau == RESEAU_PRET ? TR("connecté", "connected") : TR("pas encore", "not yet"));
    else if (d.reseau == RESEAU_PRET)
        fait(o, &n, max, TR("Réseau VitaPlay-CP", "VitaPlay-CP network"), ETAPE_OK, "%s", d.reutilise ? TR("allumé (gardé)", "on (kept)") : TR("allumé", "on"));
    else
        fait(o, &n, max, TR("Réseau VitaPlay-CP", "VitaPlay-CP network"), d.reseau == RESEAU_ECHEC ? ETAPE_PANNE : ETAPE_ATTENTE,
             TR("%s, essais : %d", "%s, attempts: %d"), d.reseau == RESEAU_ECHEC ? TR("échec", "failed") : TR("éteint", "off"), d.res_essais);
    fait(o, &n, max, TR("Module Bluetooth", "Bluetooth module"),
         !d.bt_journal || d.bt_gele || d.bt_eteint ? ETAPE_PANNE : ETAPE_OK, "%s",
         !d.bt_journal ? TR("aucun signe", "no sign of it") : d.bt_eteint ? TR("Bluetooth éteint", "Bluetooth is off") : d.bt_gele ? TR("bloqué, redémarrer", "stuck, restart")
         : d.reco > 0 ? TR("chargé (rappel auto)", "loaded (auto reconnect)") : d.bt_corrige ? TR("chargé (version corrigée)", "loaded (fixed version)") : TR("chargé (version d’origine)", "loaded (original version)"));
    static const char *bt[] = {TR("inconnue", "unknown"), TR("aucune", "none"), TR("en cours", "in progress"), TR("établie", "established")};
    int e = RECO_ETAT(d.reco);
    if (d.bt != BT_TUYAU && d.reco > 0 && e != RECO_INCONNU)
        fait(o, &n, max, TR("Connexion iPhone", "iPhone connection"), ETAPE_ATTENTE, TR("%s, essai %d", "%s, attempt %d"),
             d.reco & RECO_REJUMELER ? TR("à jumeler", "needs pairing") : e == RECO_ENTRANT ? TR("l’iPhone appelle", "the iPhone is calling") : TR("la Vita l’appelle", "the Vita is calling it"),
             RECO_ESSAIS(d.reco) + 1);
    else
        fait(o, &n, max, TR("Connexion iPhone", "iPhone connection"), d.bt == BT_TUYAU ? ETAPE_OK : ETAPE_ATTENTE, "%s", bt[d.bt]);
    static const char *li[] = {TR("au repos", "idle"), TR("attend l’iPhone", "waiting for the iPhone"), TR("négociation", "negotiating"), TR("établi", "established"), TR("interrompu", "interrupted")};
    fait(o, &n, max, TR("Dialogue iPhone", "iPhone dialogue"), d.liaison == LIAISON_NORMALE ? ETAPE_OK
         : d.liaison == LIAISON_MORTE ? ETAPE_PANNE : ETAPE_ATTENTE, "%s",
         d.liaison < 0 || d.liaison > LIAISON_MORTE ? TR("aucun", "none") : li[d.liaison]);
    fait(o, &n, max, "Identification", d.ident_refusee || !d.identite ? ETAPE_PANNE : d.ident_ok ? ETAPE_OK : ETAPE_ATTENTE,
         "%s", !d.identite ? TR("fichiers absents", "files missing") : d.ident_refusee ? TR("refusée", "rejected") : d.ident_ok ? TR("acceptée", "accepted") : TR("pas encore", "not yet"));
    if (d.ping_ms)
        fait(o, &n, max, TR("iPhone sur le Wi-Fi", "iPhone on the Wi-Fi"), ms - d.ping_ms < 45000 ? ETAPE_OK : ETAPE_ALERTE,
             ms - d.ping_ms < 45000 ? TR("oui, a répondu il y a %d s", "yes, answered %d s ago") : TR("plus de réponse depuis %d s", "no answer for %d s"),
             (int)((ms - d.ping_ms) / 1000));
    else
        fait(o, &n, max, TR("iPhone sur le Wi-Fi", "iPhone on the Wi-Fi"), d.dhcp_ok ? ETAPE_OK : ETAPE_ATTENTE, "%s",
             d.dhcp_ok ? TR("oui", "yes") : d.dhcp_vu ? TR("arrive", "joining") : TR("non", "no"));
    static const char *se[] = {TR("fermée", "closed"), TR("ouverte", "open"), TR("acceptée", "accepted"), TR("image reçue", "picture received")};
    fait(o, &n, max, TR("Session CarPlay", "CarPlay session"), d.session == SESSION_IMAGE ? ETAPE_OK : ETAPE_ATTENTE, "%s",
         d.session >= 0 && d.session <= SESSION_IMAGE ? se[d.session] : "?");
    pthread_mutex_unlock(&verrou);
    return n;
}
