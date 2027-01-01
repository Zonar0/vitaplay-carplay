/* Checks journaux.c on log files: essai_journaux <seconds since boot>, next to ux0:data/VitaPlay/softap.log and l2capprobe.log. */
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include "../../src/common.h"
#include "../../src/diag.h"
#include "../../src/journaux.h"
unsigned long long allumee_us = 3600ull * 1000000;
uint64_t now_us(void) { struct timeval t; gettimeofday(&t, 0); static long b; if (!b) b = t.tv_sec; return (t.tv_sec - b) * 1000000ull + t.tv_usec; }
void vp_log(const char *f, ...) { va_list a; va_start(a, f); printf("  log: "); vprintf(f, a); puts(""); va_end(a); }
int spawn_thread(void *(*fn)(void *), void *arg) { pthread_t t; return pthread_create(&t, 0, fn, arg); }
void diag_heure(char o[9]) { strcpy(o, "20:41:00"); }
static void ajoute(const char *f, const char *l) { char p[300]; snprintf(p, 300, APP_DIR "/%s", f); FILE *o = fopen(p, "a"); fputs(l, o); fclose(o); }
static void etat(const char *q) { diag_vue v; diag_evaluer(now_us() / 1000, &v); printf("%-42s on=%d silent=%d  %s\n", q, diag_reseau_encore_actif(), diag_puce_muette(), diag_nom_message(v.message)); }
int main(int c, char **v) {
    if (c > 1) allumee_us = strtoull(v[1], 0, 10) * 1000000;
    diag_debut(true, true, 0);
    journaux_debut();
    etat("after catching up");
    diag_reseau_demande(now_us() / 1000);
    ajoute("softap.log", "*** BSS_START result=0 - AP 'VitaPlay-CP' SH"); usleep(900000);
    etat("line half written");
    ajoute("softap.log", "OULD BE BEACONING ***\n"); usleep(900000);
    etat("line finished");
    diag_reseau_pret(false, now_us() / 1000);
    ajoute("l2capprobe.log", "[372.297] BT-event id=0x05 mac=1a2b3c4d:00005e6f raw=00000605 00000000 1a2b3c4d 00005e6f\n"); usleep(900000);
    etat("connection refused");
    ajoute("l2capprobe.log", "[373.459]   open gave up after retries (last rc=-1)\n"); usleep(900000);
    etat("upstream plugin stuck");
}
