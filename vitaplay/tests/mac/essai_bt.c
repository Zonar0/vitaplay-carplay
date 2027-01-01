/*
 * Runs the real Bluetooth plugin against a fake Vita Bluetooth stack and a fake iPhone, which behave as
 * in the console's logs. Virtual clock: an hour goes by in an instant.
 * Built with -DORIGINAL, the same test measures the upstream plugin.
 */
#include <pthread.h>
#include <stdbool.h>
#include "faux_noyau.h"
SceInt64 T; /* microseconds */
#define ksceKernelGetSystemTimeLow() ((unsigned)T)
typedef unsigned SceUInt32;
#ifdef ORIGINAL
#include "original.c"
static int vpbt_keep(int q) { (void)q; return -1; }
#else
#include "../../btplugin/vitaplaybt.c"
#endif
#include "../../src/bt_reco.h"

#define P0 0x1a2b3c4du
#define P1 0x5e6fu
static int bavard;
static void dis(const char *f, ...) { if (!bavard) return; va_list a; va_start(a, f); printf("   %8.2f  ", T / 1e6); vprintf(f, a); puts(""); va_end(a); }

/* ---- threads, one at a time, in the order of the virtual clock ---- */
#define NF 4
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static SceInt64 reveil[NF]; static bool vivant[NF]; static int courant, nbf = 1; static _Thread_local int moi;
static SceKernelThreadEntry entree[NF];
static void passe(void) { int b = -1; for (int i = 0; i < nbf; i++) if (vivant[i] && (b < 0 || reveil[i] < reveil[b])) b = i; courant = b; if (reveil[b] > T) T = reveil[b]; pthread_cond_broadcast(&cv); }
static void dors(SceInt64 us) { reveil[moi] = T + (us > 0 ? us : 1); passe(); while (courant != moi) pthread_cond_wait(&cv, &m); }
static void *lance(void *a) { moi = (int)(intptr_t)a; pthread_mutex_lock(&m); while (courant != moi) pthread_cond_wait(&cv, &m); entree[moi](0, 0); vivant[moi] = false; passe(); pthread_mutex_unlock(&m); return 0; }
int ksceKernelCreateThread(const char *n, SceKernelThreadEntry f, int p, SceSize s, int a, int c, void *o) { (void)n;(void)p;(void)s;(void)a;(void)c;(void)o; entree[nbf] = f; return nbf++; }
int ksceKernelStartThread(int i, SceSize a, void *b) { (void)a;(void)b; vivant[i] = true; reveil[i] = T + 1; pthread_t t; return pthread_create(&t, 0, lance, (void *)(intptr_t)i); }
int ksceKernelWaitThreadEnd(int i, void *a, void *b) { (void)i;(void)a;(void)b; return 0; } int ksceKernelDeleteThread(int i) { return i; }
int ksceKernelDelayThread(unsigned u) { dors(u); return 0; } int ksceKernelDelayThreadCB(unsigned u) { dors(u); return 0; }
SceInt64 ksceKernelGetSystemTimeWide(void) { return T; }
int ksceKernelCreateCallback(const char *a, int b, void *c, void *d) { (void)a;(void)b;(void)c;(void)d; return 1; } int ksceKernelDeleteCallback(int a) { return a; }
int ksceKernelCopyToUser(void *d, const void *s, unsigned n) { memcpy(d, s, n); return 0; } int ksceKernelCopyFromUser(void *d, const void *s, unsigned n) { memcpy(d, s, n); return 0; }

/* ---- memory card ---- */
static char fichier[64]; static int nfichier = -1, pos, modif;
static char derniere[512];
static SceInt64 carte_prete;
int ksceIoOpen(const char *p, int f, int x) { (void)x; if (T < carte_prete) return -1; if (strstr(p, "bt_phone")) { if (f & SCE_O_TRUNC) { nfichier = 0; modif++; } else if (nfichier < 0) return -1; pos = 0; return 5; } return strstr(p, ".log") ? 6 : -1; }
int ksceIoRead(int d, void *b, unsigned n) { (void)d; int k = nfichier - pos < (int)n ? nfichier - pos : (int)n; memcpy(b, fichier + pos, k); pos += k; return k; }
int ksceIoWrite(int d, const void *b, unsigned n) { if (d == 5) { memcpy(fichier, b, n); nfichier = n; } else { snprintf(derniere, sizeof derniere, "%.*s", (int)n - 1, (const char *)b); if (bavard && (bavard > 1 || strstr(derniere, "reco:") || strstr(derniere, "pair:") || strstr(derniere, "pipe UP") || strstr(derniere, "BT-event id=0x05") || strstr(derniere, "id=0x06"))) printf("             plugin %.110s\n", derniere); } return n; }
int ksceIoClose(int d) { return d; } int ksceIoMkdir(const char *p, int x) { (void)p; return x; }

/* ---- the world: what is going to happen ---- */
typedef struct { SceInt64 t; void (*f)(int); int a, lien; } tache;
static tache file[256]; static int nft; static int lien_no; /* a task tied to a link dies with it */
static void apres(double s, void (*f)(int), int a, bool lie) { if (nft < 256) file[nft++] = (tache){T + (SceInt64)(s * 1e6), f, a, lie ? lien_no : 0}; }
static SceBtEvent ev[64]; static int nev;
static void emets(unsigned w0, unsigned w1, unsigned a, unsigned b) { SceBtEvent e; memset(&e, 0, sizeof e); *(unsigned *)&e.data[0] = w0; *(unsigned *)&e.data[4] = w1; e.mac0 = a; e.mac1 = b; if (nev < 64) ev[nev++] = e; }

/* iPhone and Vita */
static struct { bool ici, page, ancien_bloque; int cle_i, cle_v, n_cle; bool fige_appel, fige_jumelage, ferme_sourd, ignore_canal, raccroche_refus; double accepte; int choc; } W; /* choc: both sides call at once (1: the failure first, 2: the call first) */
static void en_meme_temps(int);
enum { RIEN, APPELLE, RELIE }; static int lien; static bool vu, inq, repondu, conn_visible; static int appels, appels_inconnu, raccroches, effaces, gestes, recherches;
static int dcid80, dcid81, n_dcid = 0x4000, donnees; static bool neuf; /* the iPhone expects a fresh dialogue */
static int objet[8];
/* SceBt's lock, re-entrant */
static int proprio = -1, prof; static void prends(void) { while (proprio >= 0 && proprio != moi) dors(5000); proprio = moi; prof++; } static void rends(void) { if (--prof == 0) proprio = -1; }
#define VERROU prends(); rends()
static void coupe(int raison) { if (lien == RIEN) return; lien = RIEN; lien_no++; conn_visible = false; dcid80 = dcid81 = 0; emets(0x06 | raison << 8, 0, P0, P1); }
static void ouvre(int services) { lien = RELIE; conn_visible = true; neuf = true; emets(0x05, services, P0, P1); }
static void rate(int st) { lien = RIEN; lien_no++; conn_visible = false; emets(0x05 | st << 8, 0, P0, P1); }
static void raccroche16(int a) { (void)a; emets(0x1606, 0, P0, P1); }
static void refuse(int a) { (void)a; rate(6); if (W.raccroche_refus) apres(.15, raccroche16, 0, false); }
static void cle_neuve(void) { W.cle_i = W.cle_v = ++W.n_cle; emets(7, 0, 0, 0); }
static void accepte_vita(int a) { (void)a; if (!repondu || !W.page) { rate(5); return; } cle_neuve(); apres(.2, ouvre, 0x236, true); }
static void code_vita(int a) { (void)a; repondu = false; emets(0x104, 794543, P0, P1); apres(W.accepte, accepte_vita, 0, true); }
int ksceBtStartConnect(unsigned a, unsigned b) { VERROU; if (a != P0 || b != P1) { appels_inconnu++; return (int)0x802F0202; } appels++;
    if (lien == RELIE) return (int)0x802F020A; if (lien == APPELLE) return (int)0x802F0204; if (!W.cle_v && !vu) return (int)0x802F0202;
    lien = APPELLE; lien_no++; vu = false;
    if (W.choc) { apres(.1, en_meme_temps, W.choc, true); W.choc = 0; return 0; }
    if (!W.ici) apres(5.1, rate, 4, true); else if (W.cle_v && W.cle_v == W.cle_i) apres(.9, ouvre, 0x236, true); else if (W.cle_v) apres(1, refuse, 0, true);
    else if (!W.page || (W.cle_i && W.ancien_bloque)) apres(1.2, rate, 5, true); else apres(.6, code_vita, 0, true);
    return 0; }
int ksceBtStartDisconnect(unsigned a, unsigned b) { VERROU; if (a != P0 || b != P1) { appels_inconnu++; return (int)0x802F0205; } raccroches++; if (lien == RIEN) return (int)0x802F0205; if (W.ferme_sourd) return 0; apres(.2, coupe, 0x16, true); return 0; }
int ksceBtDeleteRegisteredInfo(unsigned a, unsigned b) { VERROU; if (a != P0 || b != P1) { appels_inconnu++; return -1; } if (lien != RIEN) return (int)0x802F0109; if (!W.cle_v) return (int)0x802F0102; W.cle_v = 0; effaces++; emets(7, 0, 0, 0); return 0; }
static void voit(int n) { if (inq && n == recherches && W.ici && W.page) { vu = true; emets(0x0000c001, 0x7a020c, P0, P1); } }
static void voisin(int n) { if (inq && n == recherches) emets(0x0000bb01, 0x000a0104, 0x11223344, 0x5566); }
static void fin_inq(int n) { if (inq && n == recherches) { inq = false; emets(2, 0, 0, 0); } }
int ksceBtStartInquiry(void) { VERROU; if (inq) return (int)0x802F0201; inq = true; recherches++; apres(.5, voisin, recherches, false); apres(2, voit, recherches, false); apres(10.5, fin_inq, recherches, false); return 0; }
int ksceBtStopInquiry(void) { VERROU; if (inq) apres(.05, fin_inq, recherches, false); return 0; }
int ksceBtSetInquiryScan(int a) { (void)a; VERROU; return 0; } int ksceBtGetConfiguration(void) { return 9; }
int ksceBtReplyUserConfirmation(unsigned a, unsigned b, int c) { (void)b;(void)c; VERROU; if (a != P0) { appels_inconnu++; return 0; } if (lien == RIEN) return (int)0x802f0207; repondu = true; return 0; }
int ksceBtReplyPinCode(unsigned a, unsigned b, unsigned char *c, SceSize n) { (void)a;(void)b;(void)c;(void)n; VERROU; return 0; }
int ksceBtRegisterCallback(int a, int b, int c, int d) { (void)b;(void)c;(void)d; return a; } int ksceBtUnregisterCallback(int a) { return a; }
int ksceBtReadEvent(SceBtEvent *e, int n) { (void)n; VERROU; if (!nev) return 0; *e = ev[0]; memmove(ev, ev + 1, sizeof(ev[0]) * --nev); return 1; }

/* L2CAP/RFCOMM channels, modelled on the log */
static void trame(const unsigned char *p, int n) { prends(); hook_l2cap_sig(objet, p, n); rends(); }
static void sig(const unsigned char *b, int n) { unsigned char t[64] = {1, 0x20, n + 4, 0, n, 0, 1, 0}; memcpy(t + 8, b, n); trame(t, n + 8); }
static void data(int cid, const unsigned char *b, int n) { unsigned char t[64] = {1, 0x20, n + 4, 0, n, 0, cid, 0}; memcpy(t + 8, b, n); trame(t, n + 8); }
static void rsp(int s) { int d = s == 0x80 ? dcid80 : dcid81; sig((unsigned char[]){3, 6, 8, 0, d, d >> 8, s, 0, 0, 0, 0, 0}, 12); }
static void creq(int s) { sig((unsigned char[]){4, 7, 8, 0, s, 0, 0, 0, 1, 2, 0, 1}, 12); }
static void crsp(int s) { sig((unsigned char[]){5, 8, 10, 0, s, 0, 0, 0, 0, 0, 1, 2, 0xa0, 2}, 14); }
static void ua0(int a) { (void)a; data(0x80, (unsigned char[]){3, 0x73, 1, 0xd7}, 4); } static void ua2(int a) { (void)a; data(0x80, (unsigned char[]){0xb, 0x73, 1, 0x92}, 4); }
static void msc1(int a) { (void)a; data(0x80, (unsigned char[]){3, 0xef, 9, 0xe1, 5, 0xb, 0x8d, 0xaa}, 8); } static void msc3(int a) { (void)a; data(0x80, (unsigned char[]){3, 0xef, 9, 0xe3, 5, 0xb, 0x8d, 0xaa}, 8); }
static void iap(int a) { (void)a; data(0x80, (unsigned char[]){0xb, 0xff, 13, 255, 0xff, 0x55, 2, 0, 0xee, 0x10, 0x86}, 11); }
static int f_lock(void) { prends(); return 0; } static void f_unlock(void) { rends(); }
static void *f_get(void *s, int t, unsigned a, unsigned b) { (void)s;(void)t;(void)b; return a == P0 && conn_visible ? objet : 0; }
static unsigned char canal[0x80]; static void *f_chan(void *c, int t, unsigned k) { (void)c;(void)t;(void)k; return canal; }
static int f_req(void *c, void *ch, int u, int f) { (void)c;(void)u;(void)f; int s = *(unsigned short *)((char *)ch + 0x36); n_dcid += 0x101; if (s == 0x80) dcid80 = n_dcid; else dcid81 = n_dcid; if (W.ignore_canal) return 0; apres(.1, rsp, s, true); apres(.2, creq, s, true); apres(.3, crsp, s, true); return 0; }
static int f_send(void *c, int cid, const char *t, const void *p, int n) { (void)c;(void)t; const unsigned char *b = p; if (proprio != moi) abort(); if (lien != RELIE || cid != dcid80) return 0;
    if (b[0] == 3 && b[1] == 0x3f) apres(.1, ua0, 0, true); else if (b[0] == 0xb && b[1] == 0x3f) apres(.1, ua2, 0, true); else if (b[0] == 3 && b[3] == 0xe3) { apres(.1, msc1, 0, true); apres(.12, msc3, 0, true); apres(.25, iap, 0, true); } else if (b[0] == 0xb && n > 5) donnees++;
    return 0; }
int ksceBtSendL2capEchoRequestForTest(int a, int b, int c, int d) { (void)a;(void)b;(void)c;(void)d; VERROU; return 0; }
int taiGetModuleInfoForKernel(int a, const char *b, tai_module_info_t *c) { (void)a;(void)b; c->modid = 1; return 0; }
int taiHookFunctionOffsetForKernel(int a, tai_hook_ref_t *b, int c, int d, int e, int f, const void *g) { (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g; return 1; } int taiHookReleaseForKernel(int a, tai_hook_ref_t b) { (void)a; return b; }
int ksceKernelGetModuleInfo(int a, int b, SceKernelModuleInfo *c) { (void)a;(void)b;(void)c; return -1; }

/* ---- what the person does, on the iPhone ---- */
static void accepte_iphone(int a) { (void)a; if (!repondu) { coupe(5); return; } cle_neuve(); if (W.fige_jumelage) apres(33, coupe, 0x22, true); else { apres(.3, ouvre, 0, true); apres(3.5, coupe, 0x16, true); } }
static void code_iphone(int a) { (void)a; repondu = false; emets(0x104, 221703, P0, P1); apres(W.accepte, accepte_iphone, 0, true); }
static void touche_vita(int a) { (void)a; gestes++; W.page = true; if (lien != RIEN || !W.ici) return; lien = APPELLE; lien_no++; conn_visible = true; emets(8, 0x7a020c, P0, P1);
    if (W.cle_i && W.cle_i == W.cle_v) { if (W.fige_appel) apres(33, coupe, 0x22, true); else apres(.8, ouvre, 0x236, true); } else if (W.cle_i) apres(1.5, coupe, 5, true); else apres(1.3, code_iphone, 0, true); }
static void en_meme_temps(int ordre) { int g = gestes; if (ordre == 1) { rate(0x0d); touche_vita(0); } else { lien = RIEN; touche_vita(0); emets(0x0d05, 0, P0, P1); } gestes = g; }
static void oublie_sur_iphone(int a) { (void)a; gestes++; W.cle_i = 0; coupe(0x13); }
static void ouvre_page(int a) { gestes++; W.page = a; }

/* ---- the app ---- */
static bool app; static bt_suivi suivi; static int dialogue, dernier_tuyau; static SceInt64 tuyau_t; static int reponse; static double app_dt;
static void lance_app(void) { app = true; memset(&suivi, 0, sizeof suivi); dialogue = 0; dernier_tuyau = vpbt_status(); tuyau_t = T; dis("VitaPlay starts%s", dernier_tuyau ? " (link already open)" : ""); if (dernier_tuyau) neuf = false; }
static void ferme_app(bool propre) { app = false; if (propre) vpbt_keep(BT_FERMER); dis("VitaPlay is closed"); }
static void app_tour(void) { /* every 100 ms */
    if (!app) return; int t = vpbt_status();
    if (t != dernier_tuyau) { dernier_tuyau = t; tuyau_t = T; dialogue = 0; }
    if (t && neuf && lien == RELIE && dcid80 && g_dcid == (unsigned)dcid80 && T - tuyau_t > 800000 && !dialogue) { dialogue = 1; dis("dialogue established with the iPhone"); }
    if (t && lien != RELIE && T - tuyau_t > 30000000) dialogue = -1;
    app_dt += .1; if (app_dt >= .5) { app_dt = 0; reponse = vpbt_keep(bt_demande(&suivi, t, dialogue, false, T / 1000)); } }
static bool marche(void) { return app && dialogue == 1 && vpbt_status() && lien == RELIE && g_dcid == (unsigned)dcid80; }
static void attends(double s) { SceInt64 fin = T + (SceInt64)(s * 1e6); while (T < fin) { dors(20000); for (int i = 0; i < nft;) if (file[i].t <= T) { tache k = file[i]; file[i] = file[--nft]; if (!k.lien || k.lien == lien_no) k.f(k.a); } else i++; static SceInt64 d; if (T - d >= 100000) { d = T; app_tour(); } } }
static double jusqua(double max) { SceInt64 d = T; while (T - d < (SceInt64)(max * 1e6)) { attends(.1); if (marche()) return (T - d) / 1e6; } return -1; }

static void depart(bool connu) {
    W = (typeof(W)){.ici = true, .accepte = 3, .n_cle = 1, .raccroche_refus = true}; if (connu) { W.cle_i = W.cle_v = 1; strcpy(fichier, "1a2b3c4d 00005e6f\n"); nfichier = 18; }
    moi = 0; vivant[0] = true; lien_no = 1; pthread_mutex_lock(&m); module_start(0, 0);
    g_bt_lock = f_lock; g_bt_unlock = f_unlock; g_conn_get = f_get; g_conn_req = f_req; g_chan_create = f_chan; g_l2cap_send = f_send; g_state_block = objet; g_internals_ok = 1; attends(1); }
static int fautes; static void note(const char *q, double t, double max, int g) { bool ok = t >= 0 && t <= max && gestes <= g; if (!ok) fautes++; printf("%-5s %-58s %s", ok ? "ok" : "FAIL", q, t < 0 ? "never" : ""); if (t >= 0) printf("%5.1f s", t); printf("  user actions: %d\n", gestes); gestes = 0; }
static void exige(const char *q, bool c) { if (!c) fautes++; printf("%-5s %s\n", c ? "ok" : "FAIL", q); }

int main(int n, char **v) {
    int s = atoi(v[1]); bavard = n > 3 ? 2 : n > 2; unsigned graine = s; srand(graine);
    if (s == 17) carte_prete = 20000000;
    depart(s != 10);
    if (s == 1) { lance_app(); note("Launch, iPhone nearby", jusqua(90), 5, 0); }
    if (s == 2) { lance_app(); jusqua(90); attends(5); W.ici = false; coupe(8); attends(40); W.ici = true; note("Back after losing the signal for 40 s", jusqua(90), 14, 0); }
    if (s == 3) { lance_app(); jusqua(90); attends(5); coupe(0x13); note("The iPhone hangs up", jusqua(90), 6, 0); }
    if (s == 4) { lance_app(); jusqua(90); attends(5); oublie_sur_iphone(0); gestes = 0; attends(15); ouvre_page(1); note("Pairing forgotten on the iPhone, Bluetooth page open", jusqua(120), 30, 1); exige("   old pairing deleted only once on the Vita", effaces == 1); }
    if (s == 5) { W.ici = false; lance_app(); attends(300); W.ici = true; note("iPhone away for 5 min, then back", jusqua(90), 14, 0); }
    if (s == 6) { W.ici = false; lance_app(); attends(2.5); W.fige_appel = true; W.ici = true; attends(4.2); gestes = 0; while (lien != RIEN) attends(.05); touche_vita(0); note("PS Vita tapped on the iPhone, the call hangs", jusqua(90), 12, 1); }
    if (s == 7) { W.cle_i = W.cle_v = 0; lance_app(); attends(3); W.fige_jumelage = true; while (lien != RIEN) attends(.05); touche_vita(0); note("Pairing started from the iPhone, link hangs", jusqua(120), 16, 1); }
    if (s == 8) { lance_app(); jusqua(90); ferme_app(false); attends(6); lance_app(); note("VitaPlay relaunched, link still open", jusqua(90), 9, 0); }
    if (s == 9) { lance_app(); jusqua(90); ferme_app(true); attends(8); int a = appels; exige("VitaPlay closed: the link is released", lien == RIEN); attends(600); exige("VitaPlay closed: no call in 10 min", appels == a && !recherches); lance_app(); note("   then relaunched", jusqua(90), 5, 0); }
    if (s == 10) { lance_app(); attends(10); exige("Unknown iPhone: the Vita calls nobody", !appels && !recherches && !appels_inconnu); touche_vita(0); note("Very first pairing, from the iPhone", jusqua(120), 14, 1); attends(1); exige("   iPhone remembered from now on", nfichier == 18 && !memcmp(fichier, "1a2b3c4d 00005e6f\n", 18) && modif == 1); }
    if (s == 11) { lance_app(); jusqua(90); attends(2); emets(8, 0x7a020c, 0xaaaa, 0xbb); attends(1); emets(0x104, 123456, 0xaaaa, 0xbb); emets(7, 0, 0, 0); attends(1); emets(5, 0x236, 0xaaaa, 0xbb); attends(3); emets(0x1306, 0, 0xaaaa, 0xbb); attends(60); exige("Unknown phone or controller: not accepted, not called, CarPlay intact", !appels_inconnu && marche() && nfichier == 18 && !modif); }
    if (s == 12) { W.cle_v = 0; W.ancien_bloque = true; lance_app(); attends(20); oublie_sur_iphone(0); ouvre_page(1); note("Deleted on the Vita only, then forgotten on the iPhone", jusqua(120), 30, 2); }
    if (s == 13) { W.ignore_canal = true; lance_app(); attends(6); W.ignore_canal = false; note("Connected but the iPhone does not open the channel", jusqua(90), 12, 0); }
    if (s == 14) { lance_app(); jusqua(90); W.ferme_sourd = true; coupe(0x13); W.fige_appel = true; touche_vita(0); gestes = 0; note("Call hangs and the Vita cannot hang up", jusqua(120), 42, 0); }
    if (s == 15) { W.raccroche_refus = false; lance_app(); jusqua(90); W.cle_i = 0; coupe(8); attends(20); ouvre_page(1); note("The original deadlock: lost, then refused", jusqua(120), 30, 1); }
    if (s == 16) { lance_app(); double t = jusqua(90); attends(3600); exige("One hour of CarPlay, link left alone", t > 0 && marche() && raccroches == 0 && appels == 1); }
    if (s == 17) { attends(25); lance_app(); note("microSD card ready 20 s after the plugin", jusqua(90), 6, 0); }
    if (s == 18 || s == 19) { W.choc = s - 17; lance_app(); note(s == 18 ? "Both call at the same time" : "   same, in the other order", jusqua(90), 20, 0); }
    if (s == 20 || s == 21) { W.choc = s - 19; W.fige_appel = true; lance_app(); note(s == 20 ? "   same, and the iPhone's call hangs" : "   same, in the other order", jusqua(90), 20, 0); }
    if (s == 22) { W.cle_v = 0; W.cle_i = 0; W.page = true; W.choc = 1; W.fige_jumelage = true; lance_app(); note("   same, during a new pairing", jusqua(120), 30, 0); }
    if (s == 23) { W.fige_appel = true; touche_vita(0); gestes = 0; attends(4); lance_app(); note("The iPhone calls before VitaPlay is opened", jusqua(90), 15, 0); }
    if (s == 24) { W.fige_appel = W.ferme_sourd = true; touche_vita(0); gestes = 0; attends(4); lance_app(); note("   same, and the Vita cannot hang up", jusqua(90), 42, 0); }
    if (s >= 100) { /* at random: all of the above, mixed */
        W.page = true; lance_app(); double pire = 0; int ok = 0, tot = 15;
        for (int i = 0; i < tot; i++) { W.fige_appel = rand() & 1; W.fige_jumelage = rand() & 1; W.raccroche_refus = rand() & 1; W.ici = true; W.accepte = 1 + rand() % 8; W.choc = rand() % 4 == 0 ? 1 + (rand() & 1) : 0;
            switch (rand() % 8) { case 0: coupe(8); break; case 1: coupe(0x13); break; case 2: W.ici = false; coupe(8); attends(rand() % 60); W.ici = true; break; case 3: W.cle_i = 0; coupe(0x13); break; case 4: ferme_app(rand() & 1); attends(rand() % 20); lance_app(); break; case 5: coupe(0x13); attends(rand() % 3000 / 1000.0); touche_vita(0); break; case 6: W.cle_i = W.cle_v = 0; coupe(0x13); attends(rand() % 3000 / 1000.0); touche_vita(0); break; case 7: coupe(8); attends(rand() % 2000 / 1000.0); coupe(0x13); break; }
            double t = jusqua(150); if (t >= 0) ok++; if (t > pire) pire = t; attends(rand() % 4000 / 1000.0); }
        if (ok != tot) fautes++; printf("%s seed %d: %d/%d, longest %.1f s\n", ok == tot ? "ok" : "FAIL", s, ok, tot, pire); }
    if (proprio >= 0 && proprio != 0) { printf("FAIL  Bluetooth lock never released: everything is frozen\n"); fautes++; }
    fflush(stdout); _Exit(fautes != 0);
}
