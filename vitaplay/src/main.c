#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/rtc.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/power.h>
#include <psp2/sysmodule.h>
#include <psp2/touch.h>
#include <vita2d.h>

#include "apmode.h"
#include "btboot.h"
#include "common.h"
#include "crypto.h"
#include "diag.h"
#include "ecran.h"
#include "identity.h"
#include "journaux.h"
#include "langue.h"
#include "mdns.h"
#include "mfi.h"
#include "session.h"
#include "toile.h"
#include "video.h"
#include "wifi_setup.h"

int _newlib_heap_size_user = 128 * 1024 * 1024;

#define SCREEN_W 960
#define SCREEN_H 544
#define TOUCH_PANEL_W 1920
#define TOUCH_PANEL_H 1088

#define COLOR_BG COULEUR(0x0a, 0x0b, 0x0f, 0xff)

static char net_memory[1024 * 1024];

static void parse_relay(vp_config *c, const char *value) {
    const char *colon = strchr(value, ':');
    size_t host_len = colon ? (size_t)(colon - value) : strlen(value);
    if (host_len == 0 || host_len >= sizeof(c->relay_host)) return;
    memcpy(c->relay_host, value, host_len);
    c->relay_host[host_len] = 0;
    c->relay_port = colon ? atoi(colon + 1) : 7140;
}

static void load_config(void) {
    vp_config *c = &g_config;
    snprintf(c->name, sizeof(c->name), "VitaPlay");
    snprintf(c->model, sizeof(c->model), "VitaPlay");
    snprintf(c->manufacturer, sizeof(c->manufacturer), "VitaPlay");
    snprintf(c->source_version, sizeof(c->source_version), "366.0");
    identity_device_id(c->device_id);
    snprintf(c->bt_mac, sizeof(c->bt_mac), "%s", c->device_id);
    c->width = SCREEN_W;
    c->height = SCREEN_H;
    c->fps = 60;
    c->night_mode = -1;
    c->wifi_ssid[0] = 0; /* auto-read from the network when left blank */
    c->wifi_pass[0] = 0;
    c->wifi_channel = 0;    /* 0 = let the phone scan for the SSID */
    c->wifi_security = 2;   /* WPA/WPA2 */

    /* Optional overrides: name=, bt_mac= (the Bluetooth bootstrap helper's address), fps=,
     * iap_relay=<ip>:<port> (PlayPort's --vita-bootstrap relay), night_mode=auto|day|night */
    FILE *f = fopen(APP_DIR "/config.txt", "r");
    if (!f) return;
    char line[160];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '#') continue;
        if (strncmp(line, "name=", 5) == 0) snprintf(c->name, sizeof(c->name), "%s", line + 5);
        else if (strncmp(line, "bt_mac=", 7) == 0) snprintf(c->bt_mac, sizeof(c->bt_mac), "%s", line + 7);
        else if (strncmp(line, "fps=", 4) == 0) c->fps = atoi(line + 4);
        else if (strncmp(line, "iap_relay=", 10) == 0) parse_relay(c, line + 10);
        else if (strncmp(line, "wifi_ssid=", 10) == 0) snprintf(c->wifi_ssid, sizeof(c->wifi_ssid), "%s", line + 10);
        else if (strncmp(line, "wifi_pass=", 10) == 0) snprintf(c->wifi_pass, sizeof(c->wifi_pass), "%s", line + 10);
        else if (strncmp(line, "wifi_channel=", 13) == 0) c->wifi_channel = atoi(line + 13);
        else if (strncmp(line, "wifi_security=", 14) == 0) c->wifi_security = atoi(line + 14);
        else if (strncmp(line, "ap_mode=", 8) == 0) c->ap_mode = atoi(line + 8);
        else if (strncmp(line, "night_mode=", 11) == 0) {
            const char *v = line + 11;
            c->night_mode = strcmp(v, "night") == 0 ? 1 : strcmp(v, "day") == 0 ? 0 : -1;
        }
    }
    fclose(f);
}

/* Everything the Bluetooth bootstrap helper must hand the iPhone to point it at this Vita. */
static void write_bootstrap_file(void) {
    FILE *f = fopen(APP_DIR "/bootstrap.txt", "w");
    if (!f) return;
    fprintf(f, "ip=%s\nairplay_port=%d\ndevice_id=%s\npublic_key=%s\nsource_version=%s\nname=%s\nbt_mac=%s\n",
            g_config.ip, AIRPLAY_PORT, g_config.device_id, g_identity.public_key_hex,
            g_config.source_version, g_config.name, g_config.bt_mac);
    fclose(f);
}

static void net_init(bool ap_mode) {
    sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    SceNetInitParam param = {net_memory, sizeof(net_memory), 0};
    sceNetInit(&param);
    /* The station connection manager panics in AP mode (FINDINGS.md section 8): skip it
     * there; apmode.c talks to wlan0 through the SceNetPs syscalls instead. */
    if (!ap_mode) sceNetCtlInit();
}

static bool get_ip(char out[16]) {
    SceNetCtlInfo info;
    if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) < 0) return false;
    snprintf(out, 16, "%s", info.ip_address);
    return out[0] && strcmp(out, "0.0.0.0") != 0;
}

/* The SSID the Vita is joined to, for the wireless CarPlay handoff; config.txt can override it. */
static void fill_ssid(void) {
    if (g_config.wifi_ssid[0]) return; /* explicit wifi_ssid= wins */
    SceNetCtlInfo info;
    if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_SSID, &info) >= 0 && info.ssid[0])
        snprintf(g_config.wifi_ssid, sizeof(g_config.wifi_ssid), "%s", info.ssid);
}

void diag_heure(char out[9]) {
    SceDateTime t;
    if (sceRtcGetCurrentClockLocalTime(&t) < 0) memset(&t, 0, sizeof(t));
    snprintf(out, 9, "%02u:%02u:%02u", t.hour % 24u, t.minute % 60u, t.second % 60u);
}

static uint64_t ms_app(void) { return now_us() / 1000; }

/* Pages: 0 is the home screen (or the CarPlay picture), then SELECT goes round the others. */
enum { PAGE_ACCUEIL, PAGE_COMMANDES, PAGE_DETAILS, PAGE_JOURNAL, NB_PAGES };

static int next_page(int page, bool streaming) {
    page = (page + 1) % NB_PAGES;
    return page == PAGE_COMMANDES && !streaming ? PAGE_DETAILS : page; /* controls only matter in CarPlay */
}

static void draw_page(int page, bool streaming) {
    ecran_contexte c = {.ms = ms_app(), .station = !g_config.ap_mode, .par_dessus = streaming};
    diag_heure(c.heure);
    c.batterie = scePowerGetBatteryLifePercent();
    if (c.batterie > 100) c.batterie = -1;
    switch (page) {
    case PAGE_COMMANDES: ecran_commandes(&c); break;
    case PAGE_DETAILS: {
        diag_fait f[9];
        diag_evenement e[13];
        int nb_f = diag_faits(f, 9, c.ms), nb_e = diag_evenements(e, 13);
        ecran_details(&c, f, nb_f, e, nb_e);
        break;
    }
    case PAGE_JOURNAL: {
        char lines[18][96];
        ecran_journal(&c, lines, log_snapshot(lines, 18));
        break;
    }
    default: {
        diag_vue v;
        diag_evaluer(c.ms, &v);
        ecran_accueil(&c, &v);
    }
    }
}

/* The access point takes up to 70 s to come up: done aside, so that the screen stays alive. */
static volatile int ap_state; /* 0 idle, 1 working, 2 up, -1 failed */

static void *ap_thread(void *arg) {
    ap_state = apmode_start(arg != NULL) == 0 ? 2 : -1;
    if (ap_state == 2)
        vp_log("AP mode up: wlan0 %s, SSID %s, DHCP server running", g_config.ip, g_config.wifi_ssid);
    else
        vp_log("AP mode failed");
    return NULL;
}

static void start_ap(bool force) {
    if (ap_state == 1) return;
    ap_state = 1;
    if (spawn_thread(ap_thread, force ? (void *)1 : NULL) != 0) {
        vp_log("could not start the AP thread");
        ap_state = -1;
        diag_reseau_echec(ECHEC_INTERFACE, ms_app());
    }
}

/* What needs the network: started once, as soon as it is there. */
static void start_services(void) {
    if (video_init(g_config.width, g_config.height) != 0) vp_log("video decoder unavailable");
    write_bootstrap_file();
    mdns_start();
    session_server_start();
    /* On-device Bluetooth iAP2 bootstrap: replaces the Mac bridge. Needs the kernel plugin loaded
     * at boot (see README); it waits quietly for the iPhone otherwise. */
    btboot_start();
}

typedef struct {
    touch_contact contacts[TOUCH_CONTACTS];
} touch_frame;

/* A lifted finger keeps its last position: a release reported at (0,0) reads to iOS as a drag to
 * the corner, which cancels the tap, so buttons highlighted on press but never fired. */
static bool read_touch(touch_frame *out, const touch_frame *previous) {
    SceTouchData data;
    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &data, 1) < 1) return false;
    for (unsigned i = 0; i < TOUCH_CONTACTS; i++) {
        out->contacts[i] = previous->contacts[i];
        out->contacts[i].down = false;
    }
    for (unsigned i = 0; i < data.reportNum && i < TOUCH_CONTACTS; i++) {
        out->contacts[i].down = true;
        out->contacts[i].x = data.report[i].x * g_config.width / TOUCH_PANEL_W;
        out->contacts[i].y = data.report[i].y * g_config.height / TOUCH_PANEL_H;
    }
    return true;
}

#define WHEEL_FIRST_REPEAT_US 400000
#define WHEEL_REPEAT_US 150000

static void read_knob(const SceCtrlData *pad, knob_state *k) {
    memset(k, 0, sizeof(*k));
    k->select = pad->buttons & SCE_CTRL_CROSS;
    k->back = pad->buttons & SCE_CTRL_CIRCLE;
    k->home = pad->buttons & SCE_CTRL_TRIANGLE;
    /* Knob nudges on the left stick (the D-pad is media and day/night): held past half travel. */
    int dx = (int)pad->lx - 128, dy = (int)pad->ly - 128;
    if (dx < -64) k->x = -1;
    if (dx > 64) k->x = 1;
    if (dy < -64) k->y = -1;
    if (dy > 64) k->y = 1;
}

/* Knob wheel on the right stick: up/left is -1 (previous item), down/right +1, 0 near the centre. */
static int right_stick_wheel(const SceCtrlData *pad) {
    int dx = (int)pad->rx - 128, dy = (int)pad->ry - 128;
    if (abs(dx) < 64 && abs(dy) < 64) return 0;
    int toward_start = abs(dy) >= abs(dx) ? dy < 0 : dx < 0;
    return toward_start ? -1 : 1;
}

/* Night between 19:00 and 07:00 local time; the Vita has no light sensor. */
static bool clock_says_night(void) {
    SceDateTime now;
    if (sceRtcGetCurrentClockLocalTime(&now) < 0) return false;
    return now.hour >= 19 || now.hour < 7;
}

int main(void) {
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);

    sceIoMkdir(APP_DIR, 0777);
    sceIoMkdir(APP_DIR "/offline-mfi", 0777);
    log_init();
    vp_log("VitaPlay starting");

    vita2d_init();
    vita2d_set_clear_color(COLOR_BG);
    if (toile_debut() != 0) vp_log("no font available");
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG); /* both sticks drive the knob */
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);

    sceSysmoduleLoadModule(SCE_SYSMODULE_IME); /* on-screen keyboard for Wi-Fi setup */
    if (crypto_setup() != 0) vp_log("libsodium init failed");
    if (identity_load_or_create() != 0) vp_log("cannot write %s/identity.txt", APP_DIR);
    pairings_load();
    mfi_load();
    load_config();

    diag_debut(g_config.ap_mode != 0, mfi_ready(), ms_app());
    /* A first picture at once: reading the plugins' logs can take a moment. */
    vita2d_start_drawing();
    vita2d_clear_screen();
    draw_page(PAGE_ACCUEIL, false);
    vita2d_end_drawing();
    vita2d_swap_buffers();
    journaux_debut();
    net_init(g_config.ap_mode != 0);
    if (g_config.ap_mode) start_ap(false);

    bool services = false, was_streaming = false;
    int page = PAGE_ACCUEIL;
    uint32_t last_buttons = 0;
    touch_frame last_touch = {0};
    knob_state last_knob = {0};
    bool start_alone = false; /* START went down without SELECT: a tap opens Siri */
    int night_override = g_config.night_mode; /* D-pad up/down replaces config/clock until VitaPlay restarts */
    uint64_t next_night_check = 0;
    int wheel_dir = 0;       /* right-stick wheel direction last frame */
    uint64_t wheel_next = 0; /* when a held stick turns the wheel again */

    for (;;) {
        /* Resets every idle timer (suspend, dimming, screen off) so the screen stays on. */
        sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
        SceCtrlData pad;
        sceCtrlPeekBufferPositive(0, &pad, 1);
        if ((pad.buttons & SCE_CTRL_START) && (pad.buttons & SCE_CTRL_SELECT)) break;
        uint32_t pressed = pad.buttons & ~last_buttons;
        uint32_t last_buttons_before = last_buttons;
        last_buttons = pad.buttons;
        uint32_t released = last_buttons_before & ~pad.buttons;
        if (pressed & SCE_CTRL_START) start_alone = !(pad.buttons & SCE_CTRL_SELECT);
        if (pad.buttons & SCE_CTRL_SELECT) start_alone = false;

        /* Day/night: the D-pad override, else config, else the clock (checked once a minute). */
        uint64_t now = now_us();
        if (now >= next_night_check) {
            next_night_check = now + 60 * 1000000ULL;
            session_set_night_mode(night_override >= 0 ? night_override == 1 : clock_says_night());
        }

        if (!services && (g_config.ap_mode ? ap_state == 2 : get_ip(g_config.ip))) {
            if (!g_config.ap_mode) {
                vp_log("Wi-Fi up, IP %s", g_config.ip);
                fill_ssid();
                diag_reseau_pret(false, ms_app());
            }
            start_services();
            services = true;
        }

        session_state state = services ? session_current_state() : SESSION_IDLE;
        diag_session(state, ms_app());
        bool streaming = state == SESSION_STREAMING && video_front() != NULL;
        if (streaming != was_streaming) page = PAGE_ACCUEIL; /* the picture, or why it went away */
        was_streaming = streaming;
        if (pressed & SCE_CTRL_SELECT) page = next_page(page, streaming);
        if (state == SESSION_STREAMING) {
            if (pressed & SCE_CTRL_SQUARE) {
                if (session_call_active()) session_send_telephony(TELEPHONY_HOOK_SWITCH);
                else session_send_media(MEDIA_PLAY_PAUSE);
            }
            if ((released & SCE_CTRL_START) && start_alone) {
                session_request_siri();
                start_alone = false;
            }
            if (pressed & SCE_CTRL_LEFT) session_send_media(MEDIA_PREVIOUS);
            if (pressed & SCE_CTRL_RIGHT) session_send_media(MEDIA_NEXT);
            if (pressed & (SCE_CTRL_UP | SCE_CTRL_DOWN)) {
                night_override = (pressed & SCE_CTRL_UP) ? 1 : 0;
                session_set_night_mode(night_override == 1);
            }
            touch_frame touch;
            if (read_touch(&touch, &last_touch) && memcmp(&touch, &last_touch, sizeof(touch)) != 0) {
                session_send_touch(touch.contacts);
                last_touch = touch;
            }
            knob_state knob;
            read_knob(&pad, &knob);
            /* The wheel is a relative axis: each report with +-1 is one detent. Holding the stick
             * repeats, after a pause, like a wheel turned steadily. */
            int dir = right_stick_wheel(&pad);
            bool wheel_step = false;
            if (dir != 0 && (dir != wheel_dir || now >= wheel_next)) {
                knob.wheel = dir;
                wheel_step = true;
                wheel_next = now + (dir != wheel_dir ? WHEEL_FIRST_REPEAT_US : WHEEL_REPEAT_US);
            }
            wheel_dir = dir;
            if (wheel_step || memcmp(&knob, &last_knob, sizeof(knob)) != 0) {
                session_send_knob(&knob);
                last_knob = knob;
            }
        } else {
            /* Not streaming: Wi-Fi settings via the on-screen keyboard, or a fresh access point. */
            bool ask_name = !g_config.ap_mode && page == PAGE_ACCUEIL && (pressed & SCE_CTRL_SQUARE);
            bool ask_pass = g_config.ap_mode ? page == PAGE_DETAILS && (pressed & SCE_CTRL_SQUARE)
                                             : page == PAGE_ACCUEIL && (pressed & SCE_CTRL_TRIANGLE);
            if (ask_name) {
                char ssid[33];
                if (wifi_prompt(TR("Nom du réseau Wi-Fi", "Wi-Fi network name"), g_config.wifi_ssid, ssid, sizeof(ssid), false)) {
                    snprintf(g_config.wifi_ssid, sizeof(g_config.wifi_ssid), "%s", ssid);
                    wifi_save_config();
                }
                last_buttons = 0; /* the dialog consumed input; avoid a stale repeat */
            } else if (ask_pass) {
                char pass[64];
                if (wifi_prompt(g_config.ap_mode ? TR("Nouveau mot de passe (8 caractères minimum), au prochain lancement",
                    "New password (at least 8 characters), used from the next launch")
                                                 : TR("Mot de passe du Wi-Fi", "Wi-Fi password"),
                                g_config.wifi_pass, pass, sizeof(pass), true)) {
                    /* The running access point keeps its password until the next launch; WPA2
                     * needs at least 8 characters. */
                    char current[64];
                    snprintf(current, sizeof(current), "%s", g_config.wifi_pass);
                    if (!g_config.ap_mode || strlen(pass) >= 8) {
                        snprintf(g_config.wifi_pass, sizeof(g_config.wifi_pass), "%s", pass);
                        wifi_save_config();
                        if (g_config.ap_mode)
                            snprintf(g_config.wifi_pass, sizeof(g_config.wifi_pass), "%s", current);
                    }
                }
                last_buttons = 0;
            } else if (g_config.ap_mode && page == PAGE_ACCUEIL && (pressed & SCE_CTRL_TRIANGLE)) {
                diag_vue v;
                diag_evaluer(ms_app(), &v);
                if (v.recreer_possible) start_ap(true);
            }
        }

        vita2d_start_drawing();
        vita2d_clear_screen();
        vita2d_texture *frame = streaming ? video_front() : NULL;
        if (frame) vita2d_draw_texture(frame, 0, 0);
        if (!frame || page != PAGE_ACCUEIL) draw_page(page, streaming);
        vita2d_end_drawing();
        vita2d_swap_buffers();
    }

    if (ap_state == 1) apmode_cancel();
    btboot_stop();
    video_shutdown();
    vita2d_fini();
    sceKernelExitProcess(0);
    return 0;
}
