/* Follows the plugins' logs. See journaux.h. */
#include "journaux.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>

#include "common.h"
#include "diag.h"

#define BLOC (64 * 1024)
#define RELECTURE_MAX (4 * 1024 * 1024) /* beyond this, give up looking for the last boot */
#define SUIVI_US (400 * 1000)

typedef struct {
    const char *chemin, *allumage; /* line the plugin writes when the Vita boots */
    void (*ligne)(const char *, bool, uint64_t);
    SceOff lu;
    char reste[512]; /* start of a line that is not finished yet */
    size_t nb_reste;
    bool saute; /* line too long: ignore the rest */
} journal;

static journal suivis[] = {
    {.chemin = APP_DIR "/softap.log", .allumage = "---- softap loaded", .ligne = diag_ligne_reseau},
    {.chemin = APP_DIR "/l2capprobe.log", .allumage = "---- l2capprobe loaded", .ligne = diag_ligne_bluetooth},
};
#define NB_SUIVIS (sizeof(suivis) / sizeof(suivis[0]))

static uint64_t ms_app(void) { return now_us() / 1000; }

static void avaler(journal *j, const char *p, size_t n, bool ancien) {
    uint64_t ms = ms_app();
    for (size_t i = 0; i < n; i++) {
        if (p[i] == '\n') {
            j->reste[j->nb_reste] = 0;
            if (j->nb_reste) j->ligne(j->reste, ancien, ms);
            j->nb_reste = 0;
            j->saute = false;
        } else if (!j->saute) {
            if (j->nb_reste + 1 < sizeof(j->reste)) j->reste[j->nb_reste++] = p[i];
            else j->saute = true; /* the beginning is enough to recognise the line */
        }
    }
}

/* The file is kept open as briefly as possible: the plugin writes to it at the same time. */
static int lire_a(const char *chemin, SceOff pos, void *buf, unsigned n) {
    SceUID fd = sceIoOpen(chemin, SCE_O_RDONLY, 0);
    if (fd < 0) return fd;
    int r = sceIoLseek(fd, pos, SCE_SEEK_SET) == pos ? sceIoRead(fd, buf, n) : -1;
    sceIoClose(fd);
    return r;
}

static SceOff taille(const char *chemin) {
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    return sceIoGetstat(chemin, &st) < 0 ? -1 : st.st_size;
}

static bool tick(const char *chemin, uint64_t *t) {
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    SceRtcTick r;
    if (sceIoGetstat(chemin, &st) < 0 || sceRtcConvertDateTimeToTick(&st.st_mtime, &r) < 0) return false;
    *t = r.tick;
    return true;
}

/* A plugin that has written nothing since boot is not loaded: its old log says nothing about today.
 * Compared with a file written just now, so as not to depend on the clock. */
static bool ecrit_depuis_allumage(const char *chemin) {
    static const char temoin[] = APP_DIR "/heure.tmp";
    uint64_t t, maintenant;
    SceUID fd = sceIoOpen(temoin, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return true;
    sceIoWrite(fd, "x", 1);
    sceIoClose(fd);
    bool ok = tick(temoin, &maintenant) && tick(chemin, &t);
    sceIoRemove(temoin);
    if (!ok) return false;
    uint64_t allumee = (uint64_t)sceKernelGetSystemTimeWide();
    return t + allumee + 5000000ull >= maintenant; /* 5 s of margin */
}

static void relire(journal *j, char *buf) {
    SceOff fin = taille(j->chemin);
    j->lu = fin > 0 ? fin : 0;
    if (fin <= 0) {
        vp_log("journal %s: absent", j->chemin);
        return;
    }
    if (!ecrit_depuis_allumage(j->chemin)) {
        vp_log("journal %s: nothing written since power-on, plugin not loaded?", j->chemin);
        return;
    }
    /* Goes back block by block to the last boot line; blocks overlap a little. */
    SceOff debut = -1, pos = fin;
    size_t marque = strlen(j->allumage);
    while (pos > 0 && fin - pos < RELECTURE_MAX && debut < 0) {
        SceOff avant = pos > BLOC ? pos - BLOC : 0;
        unsigned n = (unsigned)(pos - avant) + (pos < fin ? (unsigned)marque : 0);
        if (avant + n > fin) n = (unsigned)(fin - avant);
        int r = lire_a(j->chemin, avant, buf, n);
        if (r <= 0) break;
        for (int i = r - (int)marque; i >= 0; i--)
            if (memcmp(buf + i, j->allumage, marque) == 0) {
                debut = avant + i;
                break;
            }
        pos = avant;
    }
    if (debut < 0) {
        vp_log("journal %s: power-on line not found", j->chemin);
        return;
    }
    for (SceOff p = debut; p < fin;) {
        unsigned n = fin - p > BLOC ? BLOC : (unsigned)(fin - p);
        int r = lire_a(j->chemin, p, buf, n);
        if (r <= 0) break;
        avaler(j, buf, (size_t)r, true);
        p += r;
    }
    vp_log("journal %s: replayed %lld bytes", j->chemin, (long long)(fin - debut));
}

static void *suivre(void *arg) {
    char *buf = arg;
    for (;;) {
        for (unsigned i = 0; i < NB_SUIVIS; i++) {
            journal *j = &suivis[i];
            SceOff t = taille(j->chemin);
            if (t < 0) continue;
            if (t < j->lu) j->lu = 0, j->nb_reste = 0; /* log started again */
            while (j->lu < t) {
                unsigned n = t - j->lu > BLOC ? BLOC : (unsigned)(t - j->lu);
                int r = lire_a(j->chemin, j->lu, buf, n);
                if (r <= 0) break;
                avaler(j, buf, (size_t)r, false);
                j->lu += r;
            }
        }
        sceKernelDelayThread(SUIVI_US);
    }
    return NULL;
}

void journaux_debut(void) {
    char *buf = malloc(BLOC + 64);
    if (!buf) return;
    for (unsigned i = 0; i < NB_SUIVIS; i++) relire(&suivis[i], buf);
    diag_fin_relecture(ms_app());
    spawn_thread(suivre, buf);
}
