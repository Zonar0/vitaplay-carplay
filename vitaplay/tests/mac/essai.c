/*
 * Checks the diagnosis without the Vita.
 *   essai ecrans <folder>             every situation: expected message + picture of the screen
 *   essai rejoue <l2capprobe.log>     replays a real Bluetooth log, session by session
 *   essai reseau <softap.log>         replays a real network log, launch by launch
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/bt_reco.h"
#include "../../src/diag.h"
#include "../../src/ecran.h"
#include "../../src/toile.h"

int toile_enregistrer(const char *chemin);
int toile_planche(const char *chemin, const char **images, int nb, int colonnes);
extern int debordements, oublis, ecran_fin_contenu;

static int horloge = 20 * 3600 + 41 * 60;
void diag_heure(char out[9]) {
    snprintf(out, 9, "%02d:%02d:%02d", horloge / 3600 % 24, horloge / 60 % 60, horloge % 60);
}

static uint64_t T;
static void plus(int s) { T += s * 1000ull; horloge += s; }
static int erreurs;

/* --- building blocks --- */
static void depart(void) {
    T = 1000;
    horloge = 20 * 3600 + 41 * 60;
    diag_debut(true, true, T);
    diag_ligne_reseau("---- softap loaded ----", true, T);
    diag_ligne_reseau("adapter=0x01dea240 after 2 enqueues", true, T);
    diag_ligne_bluetooth("[13.195] ---- l2capprobe loaded ----", true, T);
    diag_ligne_bluetooth("[13.216] bluetooth configuration: 0x9", true, T);
    diag_ligne_bluetooth("[13.300] ready (fix reco v1)", true, T);
    diag_fin_relecture(T);
}
static void reseau(void) { diag_reseau_demande(T); plus(4); diag_ligne_reseau("*** BSS_START result=0 - AP", false, T); diag_reseau_pret(false, T); }
static void bt(const char *l) { diag_ligne_bluetooth(l, false, T); }
static void tuyau(void) {
    plus(5);
    bt("[40.434] BT-event id=0x05 mac=1a2b3c4d:00005e6f raw=00000005 00000236 1a2b3c4d 00005e6f");
    plus(1);
    bt("[41.560]   *** iAP2 DLC byte pipe UP (granted 128 credits, txcred=255) ***");
    diag_liaison(1, 1, T);
}
static void dialogue(void) { plus(1); diag_liaison(1, 2, T); diag_liaison(1, 3, T); diag_ligne_app("iap2 tx=0x1d01 identification (405 bytes)", T); }
static void accepte(void) {
    plus(4);
    diag_ligne_app("iap2 *** MFi AUTHENTICATION SUCCEEDED (0xaa05) ***", T);
    diag_ligne_app("iap2 tx=0x5703 wifi-config ssid=VitaPlay-CP pass=set security=2 channel=6", T);
    diag_ligne_app("iap2 tx=0x4301 carplay-start ip=192.168.5.1 port=7000 ssid=VitaPlay-CP pass=set", T);
}
static void wifi(void) {
    plus(3);
    diag_ligne_app("AP: DHCP DISCOVER from 02:00:00:00:00:01 src=0.0.0.0 -> OFFER 192.168.5.2", T);
    diag_ligne_app("AP: DHCP REQUEST from 02:00:00:00:00:01 src=0.0.0.0 -> ACK 192.168.5.2", T);
    diag_ligne_app("icmp #3: reply from 192.168.5.2 (36 bytes) - Wi-Fi link is BIDIRECTIONAL", T);
}
static void session(int e) { plus(1); diag_session(e, T); }
static void tout(void) { reseau(); tuyau(); dialogue(); accepte(); wifi(); session(1); session(2); session(3); }

/* --- situations --- */
static void s_demarre(void) { diag_reseau_demande(T); plus(3); }
static void s_station(void) { diag_debut(false, true, T); plus(8); }
static void s_attente(void) { reseau(); plus(12); }
static void s_relie(void) { reseau(); tuyau(); plus(2); }
static void s_reconnait(void) { reseau(); tuyau(); dialogue(); plus(2); }
static void s_rejoint(void) { reseau(); tuyau(); dialogue(); accepte(); plus(6); }
static void s_jumelage(void) { reseau(); tuyau(); dialogue(); accepte(); wifi(); plus(2); }
static void s_image(void) { reseau(); tuyau(); dialogue(); accepte(); wifi(); session(1); session(2); }
static void s_marche(void) { tout(); plus(20); }
static void s_sans_plugin(void) { diag_debut(true, true, T); diag_reseau_demande(T); plus(70); diag_reseau_echec(ECHEC_PAS_DE_REPONSE, T); }
static void s_avion(void) {
    diag_debut(true, true, T);
    diag_ligne_reseau("---- softap loaded ----", true, T);
    diag_reseau_demande(T); plus(70); diag_reseau_echec(ECHEC_PAS_DE_REPONSE, T);
}
static void s_muette(void) {
    diag_reseau_demande(T);
    diag_ligne_reseau("  enq #41 opcode=0x00b2 len=0 seq=40 bss=00 00 00", false, T);
    plus(9);
    diag_ligne_reseau("  alloc failed for cmd 0x00b0", false, T);
}
static void s_lent(void) { diag_reseau_demande(T); diag_ligne_reseau("=> UAP_SYS_CONFIG (SET)", false, T); plus(31); }
static void s_refuse(void) {
    diag_reseau_demande(T);
    diag_ligne_reseau("  <= resp 0x80b0 result=1", false, T);
    diag_ligne_reseau("---- SYS_CONFIG not result=0; BSS_START skipped ----", false, T);
    plus(58);
    diag_reseau_echec(ECHEC_REFUSE, T);
}
static void s_bt_eteint(void) { diag_ligne_bluetooth("bluetooth configuration: 0x0", true, T); reseau(); plus(3); }
static void s_gele(void) {
    diag_ligne_bluetooth("[13.300] ready: pair+connect the iPhone and watch", true, T);
    reseau(); plus(4);
    bt("[372.297] BT-event id=0x05 mac=1a2b3c4d:00005e6f raw=00000605 00000000 1a2b3c4d 00005e6f");
    plus(1);
    bt("[373.459]   open gave up after retries (last rc=-1)");
    plus(4);
}
static void s_refus(void) {
    reseau();
    for (int i = 0; i < 3; i++) {
        plus(4);
        bt("[147.565] BT-event id=0x05 mac=1a2b3c4d:00005e6f raw=00000605 00000000 1a2b3c4d 00005e6f");
        bt("[147.753] BT-event id=0x06 mac=1a2b3c4d:00005e6f raw=00001606 00000000 1a2b3c4d 00005e6f");
    }
    plus(6);
}
static void s_echec(void) { reseau(); plus(4); bt("BT-event id=0x05 mac=1a2b3c4d:00005e6f raw=00000d05 0 0 0"); plus(6); }
static void s_perdu(void) {
    reseau(); tuyau(); dialogue(); plus(2);
    bt("[350.463] BT-event id=0x06 mac=1a2b3c4d:00005e6f raw=00000806 00000000 1a2b3c4d 00005e6f");
    diag_liaison(0, -1, T); plus(7);
}
static void s_muet(void) { reseau(); tuyau(); plus(18); }
static void s_morte(void) { reseau(); tuyau(); plus(3); diag_liaison(1, 4, T); plus(6); }
static void s_sans_mfi(void) { diag_debut(true, false, T); reseau(); tuyau(); dialogue(); plus(20); }
static void s_mfi_refus(void) { reseau(); tuyau(); dialogue(); plus(2); diag_ligne_app("iap2 MFi AUTHENTICATION FAILED (0xaa04)", T); plus(3); }
static void s_pas_wifi(void) { reseau(); tuyau(); dialogue(); accepte(); plus(36); }
static void s_pas_carplay(void) { reseau(); tuyau(); dialogue(); accepte(); wifi(); plus(34); }
static void s_code(void) { reseau(); tuyau(); dialogue(); accepte(); wifi(); session(1); diag_ligne_app("pair-setup M3: SRP proof rejected", T); plus(3); }
static void s_video(void) { diag_ligne_app("video decoder unavailable", T); tout(); }
static void s_hevc(void) { tout(); diag_ligne_app("phone sent HEVC config; only H.264 is supported", T); }
static void s_coupure(void) {
    tout(); plus(240);
    bt("[350.463] BT-event id=0x06 mac=1a2b3c4d:00005e6f raw=00000806 00000000 1a2b3c4d 00005e6f");
    diag_liaison(0, -1, T); diag_session(0, T); plus(5);
}

/* with the plugin that calls the iPhone */
static void reco(int etat, int essais) { diag_reco(etat | essais << 16, false, T); }
static void s_premier(void) { reseau(); reco(RECO_INCONNU, 0); plus(12); }
static void s_rappel(void) { reseau(); reco(RECO_APPELLE, 1); plus(3); }
static void s_rappel_refus(void) { reseau(); reco(RECO_APPELLE, 0); s_refus(); reco(RECO_PAUSE, 2); }
static void s_entrant(void) { reseau(); bt("BT-event id=0x08 mac=1a2b3c4d:00005e6f raw=00000008 007a020c"); reco(RECO_ENTRANT, 0); plus(3); }
static void s_rejumeler(void) { s_rappel_refus(); reco(RECO_CHERCHE | RECO_REJUMELER, 4); plus(8); }
static void s_absent(void) { reseau(); reco(RECO_APPELLE, 6); plus(48); }
static void s_perdu_reco(void) { reco(RECO_RELIE, 0); s_perdu(); T -= 4000; reco(RECO_PAUSE, 0); }
static void s_coupure_reco(void) { reco(RECO_RELIE, 0); s_coupure(); T -= 2000; reco(RECO_PAUSE, 0); }
static void s_muet_reco(void) { reseau(); for (int i = 0; i < 3; i++) { tuyau(); plus(6); diag_reco(RECO_RELIE, true, T); diag_liaison(0, -1, T); bt("BT-event id=0x06 mac=1a2b3c4d:00005e6f raw=00001606 0"); } reco(RECO_APPELLE, 0); plus(2); }
static void s_apres_perte(void) { s_perdu_reco(); plus(9); reco(RECO_APPELLE, 1); plus(5); }

static const struct { void (*f)(void); message_id attendu; } sit[] = {
    {s_demarre, MSG_RESEAU_DEMARRE}, {s_station, MSG_WIFI_STATION}, {s_attente, MSG_ATTENTE_IPHONE},
    {s_relie, MSG_BT_RELIE}, {s_reconnait, MSG_RECONNAISSANCE}, {s_rejoint, MSG_REJOINT},
    {s_jumelage, MSG_JUMELAGE}, {s_image, MSG_IMAGE}, {s_marche, MSG_EN_MARCHE},
    {s_sans_plugin, PANNE_PLUGIN_RESEAU}, {s_muette, PANNE_PUCE_MUETTE}, {s_lent, PANNE_RESEAU_LENT}, {s_avion, PANNE_WIFI_ETEINT},
    {s_refuse, PANNE_RESEAU_REFUSE}, {s_bt_eteint, PANNE_BT_ETEINT}, {s_gele, PANNE_BT_GELE},
    {s_refus, PANNE_BT_REFUS}, {s_echec, PANNE_BT_ECHEC}, {s_perdu, PANNE_BT_PERDU},
    {s_muet, PANNE_LIAISON_MUETTE}, {s_morte, PANNE_LIAISON_MORTE}, {s_sans_mfi, PANNE_IDENTITE_ABSENTE},
    {s_mfi_refus, PANNE_IDENTITE_REFUSEE}, {s_pas_wifi, PANNE_PAS_DE_WIFI}, {s_pas_carplay, PANNE_PAS_DE_CARPLAY},
    {s_code, PANNE_JUMELAGE}, {s_video, PANNE_VIDEO}, {s_hevc, PANNE_HEVC}, {s_coupure, PANNE_COUPURE},
    {s_premier, MSG_ATTENTE_IPHONE}, {s_rappel, MSG_RAPPEL}, {s_rappel_refus, MSG_RAPPEL}, {s_entrant, MSG_BT_ENTRANT},
    {s_rejumeler, PANNE_A_REJUMELER}, {s_absent, PANNE_BT_ABSENT}, {s_perdu_reco, PANNE_BT_PERDU},
    {s_coupure_reco, PANNE_COUPURE}, {s_muet_reco, PANNE_LIAISON_MUETTE}, {s_apres_perte, MSG_RAPPEL},
};
#define NB_SIT (int)(sizeof(sit) / sizeof(sit[0]))

static ecran_contexte contexte(void) {
    ecran_contexte c = {.ms = T, .batterie = 76};
    diag_heure(c.heure);
    return c;
}

static int ecrans(const char *dossier) {
    static char noms[NB_SIT + 4][512];
    static const char *liste[NB_SIT + 4];
    int nb = 0;
    bool vus[NB_MESSAGES] = {0};
    for (int i = 0; i < NB_SIT; i++) {
        depart();
        sit[i].f();
        diag_vue v, avant;
        /* the app evaluates continuously: do the same to get the right duration */
        diag_evaluer(T - 4000, &avant);
        diag_evaluer(T, &v);
        vus[v.message] = true;
        bool bon = v.message == sit[i].attendu;
        if (!bon) erreurs++;
        printf("%-4s %-18s %s\n", bon ? "ok" : "BAD", diag_nom_message(sit[i].attendu),
               bon ? "" : diag_nom_message(v.message));
        ecran_contexte c = contexte();
        c.station = sit[i].attendu == MSG_WIFI_STATION;
        ecran_accueil(&c, &v);
        if (strlen(v.titre) > 62 || strlen(v.explication) > 318) { erreurs++; printf("     TEXT CUT OFF\n"); }
        int limite = v.progres >= 0 ? 412 : v.secondes >= 5 ? 436 : 462;
        if (ecran_fin_contenu > limite) { debordements++; printf("     TOO LONG by %d px\n", ecran_fin_contenu - limite); }
        snprintf(noms[nb], sizeof(noms[nb]), "%s/%02d-%s.png", dossier, i, diag_nom_message(sit[i].attendu));
        toile_enregistrer(noms[nb]);
        liste[nb] = noms[nb];
        nb++;
    }
    for (int m = 0; m < NB_MESSAGES; m++)
        if (!vus[m]) printf("never shown: %s\n", diag_nom_message(m));

    /* other pages, from a full connection that then dropped */
    depart();
    s_coupure();
    for (const char *const *l = (const char *const[]){"reco: call the iPhone -> 0x0", "BT-event id=0x05 raw=00000405 0", "reco: call the iPhone -> 0x0", NULL}; *l; l++) { plus(3); bt(*l); }
    reco(RECO_APPELLE, 1);
    ecran_contexte c = contexte();
    diag_fait f[10];
    diag_evenement e[48];
    ecran_details(&c, f, diag_faits(f, 10, T), e, diag_evenements(e, 48));
    snprintf(noms[nb], 512, "%s/90-details.png", dossier); toile_enregistrer(noms[nb]); liste[nb] = noms[nb]; nb++;
    static char j[17][96];
    for (int i = 0; i < 17; i++) snprintf(j[i], 96, "AP: DHCP REQUEST from 02:00:00:00:00:01 src=0.0.0.0 -> ACK 192.168.5.2 (255.255.255.255=300");
    ecran_journal(&c, j, 17);
    snprintf(noms[nb], 512, "%s/91-log.png", dossier); toile_enregistrer(noms[nb]); liste[nb] = noms[nb]; nb++;
    ecran_commandes(&c);
    snprintf(noms[nb], 512, "%s/92-controls.png", dossier); toile_enregistrer(noms[nb]); liste[nb] = noms[nb]; nb++;

    for (int p = 0; p * 8 < nb; p++) {
        char pl[512];
        snprintf(pl, sizeof(pl), "%s/sheet%d.png", dossier, p + 1);
        toile_planche(pl, liste + p * 8, nb - p * 8 < 8 ? nb - p * 8 : 8, 2);
    }
    printf("%d situations, %d wrong, %d texts overflowing, %d left in French\n", NB_SIT, erreurs, debordements, oublis);
    return erreurs || debordements || oublis;
}

static void annonce(const char *quand) {
    static message_id dernier = NB_MESSAGES;
    diag_vue v;
    diag_evaluer(T, &v);
    if (v.message != dernier) printf("  %8.1f s  %-16s %s %s\n", T / 1000.0, diag_nom_message(v.message), v.titre, quand);
    dernier = v.message;
}

/* Pipe and dialogue are deduced from the Bluetooth log: open at "pipe UP", closed when it drops. */
static int rejoue(const char *chemin, bool corrige) {
    FILE *f = fopen(chemin, "r");
    if (!f) return 2;
    char l[2048];
    int n = 0;
    while (fgets(l, sizeof(l), f)) {
        l[strcspn(l, "\n")] = 0;
        bool charge = strstr(l, "l2capprobe loaded") != NULL;
        if (charge) {
            if (l[0] != '[') continue;
            printf("--- session %d\n", ++n);
            T = 1000;
            diag_debut(true, true, T);
            diag_reseau_demande(T);
            diag_reseau_pret(false, T);
        }
        if (!n) continue;
        double t;
        if (sscanf(l, "[%lf]", &t) == 1) {
            uint64_t but = (uint64_t)(t * 1000);
            while (T + 1000 < but) { T += 1000; annonce(""); }
            T = but;
        }
        diag_ligne_bluetooth(corrige && strstr(l, "] ready") ? "[13.3] ready (fix reco v1)" : l, false, T);
        if (strstr(l, "byte pipe UP")) { diag_liaison(1, 1, T); diag_liaison(1, 3, T); diag_ligne_app("iap2 *** MFi AUTHENTICATION SUCCEEDED (0xaa05) ***", T); diag_ligne_app("iap2 tx=0x5703 wifi-config", T); diag_ligne_app("AP: DHCP REQUEST", T); diag_session(3, T); }
        if (strstr(l, "BT-event id=0x06")) { diag_liaison(0, -1, T); diag_session(0, T); }
        annonce("");
    }
    fclose(f);
    return 0;
}

static int reseau_rejoue(const char *chemin) {
    FILE *f = fopen(chemin, "r");
    if (!f) return 2;
    char l[2048];
    int n = 0;
    while (fgets(l, sizeof(l), f)) {
        l[strcspn(l, "\n")] = 0;
        if (strstr(l, "softap loaded")) printf("--- Vita boot %d\n", ++n);
        bool inst = strstr(l, "softap instance") != NULL;
        if (inst) /* the app has just been launched: what would the log have told it? */
            printf("  launch: network still on=%s  chip stuck=%s\n", diag_reseau_encore_actif() ? "YES" : "no",
                   diag_puce_muette() ? "YES" : "no");
        diag_ligne_reseau(l, true, 0);
        if (strstr(l, "BSS_START result=0")) printf("     network created\n");
        if (strstr(l, "BSS_START skipped")) printf("     creation failed\n");
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    if (strcmp(argv[1], "ecrans") == 0) return toile_debut() != 0 ? 3 : ecrans(argv[2]);
    if (strcmp(argv[1], "rejoue") == 0) return rejoue(argv[2], argc > 3);
    if (strcmp(argv[1], "reseau") == 0) return reseau_rejoue(argv[2]);
    return 2;
}
