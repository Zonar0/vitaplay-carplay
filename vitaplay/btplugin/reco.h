/*
 * Keeping the iPhone connected.
 *
 * Every connection in this Vita's l2capprobe.log (40 of them, 2026-12 / 2027-01) follows one rule:
 * those the Vita starts work at the first try, in about a second; those the iPhone starts never
 * ended with a usable iAP2 pipe (the link hangs, then drops after 33 s with reason 0x22, or carries
 * no service). And once the iPhone has lost the pairing, the Vita's stale key makes every attempt
 * fail with status 0x06 until somebody deletes it on the Vita too.
 *
 * So while the app asks for it (vpbt_keep), the Vita does the calling:
 *   - it connects to the last iPhone that opened the pipe, and tries again until it answers;
 *   - a link that hangs or stays without a pipe is closed and reopened;
 *   - a pairing the iPhone refused three times in a row is deleted here, then made again as soon as
 *     the iPhone is visible (its Bluetooth settings page is open).
 * Everything runs in the Bluetooth event thread. Nothing is started unless the app is running.
 *
 * Event ids, as also used by ds4vita: 0x01 inquiry result, 0x02 inquiry stopped, 0x04 confirm the
 * pairing code, 0x05 connected (status in bits 8-15), 0x06 disconnected, 0x07 pairing list changed,
 * 0x08 a device is calling.
 */
#define PHONE_PATH "ux0:data/VitaPlay/bt_phone.txt"

enum { KEEP_OFF, KEEP_AUTO, KEEP_RESTART, KEEP_CLOSE }; /* what the app asks (vpbt_keep) */
/* What vpbt_keep answers: one of these, plus KEEP_REPAIR, plus failures in a row << 16. */
enum {
    RC_NO_PHONE = 1, /* no iPhone has ever opened the pipe: the first pairing is manual */
    RC_WAIT,         /* not connected, next try soon */
    RC_CONNECTING,   /* the Vita is calling the iPhone */
    RC_INCOMING,     /* the iPhone is calling, or pairing */
    RC_UP,           /* connected */
    RC_CLOSING,      /* hanging up before a new try */
    RC_SEARCH,       /* looking for the iPhone, to pair again */
    RC_FOUND,        /* seen: waiting for the search to stop */
};
#define KEEP_REPAIR 0x100

#define ERR_NOT_CONNECTED 0x802F0205u
#define ERR_NO_REG        0x802F0202u
#define ERR_BUSY          0x802F0204u
#define ERR_CONNECTED     0x802F020Au
#define ERR_DELETE_NO_ENTRY 0x802F0102u

#define SEC(s) ((SceInt64)((s) * 1000000))

static volatile int g_keep_mode;
static volatile unsigned g_keep_at;         /* when it last asked (1024 us units): it may be closed anytime */
static volatile int g_keep_restart, g_keep_close;

static volatile int g_rc = RC_WAIT, g_repair, g_fails;
static SceInt64 g_rc_since, g_rc_next, g_saved_at, g_code_at;
static unsigned g_ph0, g_ph1;   /* the iPhone to call */
static unsigned g_in0, g_in1;   /* the device calling us */
static int g_in_phone;          /* ... is a phone, by its class of device */
static int g_refusals, g_stale_key, g_phone_read, g_busy;
static unsigned g_written0, g_written1;

static void rc_set(int s, SceInt64 now) {
    g_rc = s;
    g_rc_since = now;
}

static void rc_wait(SceInt64 now, SceInt64 delay) {
    rc_set(RC_WAIT, now);
    g_rc_next = now + delay;
}

static int is_phone(unsigned m0, unsigned m1) { return (m0 || m1) && m0 == g_ph0 && m1 == g_ph1; }

static int app_asks(SceInt64 now) { return g_keep_mode != KEEP_OFF && (unsigned)(now >> 10) - g_keep_at < 3000; }

static unsigned hex_field(const char *s) {
    unsigned v = 0;
    for (int i = 0; i < 8; i++) {
        char c = s[i];
        unsigned d = c >= '0' && c <= '9' ? (unsigned)(c - '0') : c >= 'a' && c <= 'f' ? (unsigned)(c - 'a' + 10) : 16;
        if (d > 15) return 0;
        v = v << 4 | d;
    }
    return v;
}

/* "1a2b3c4d 00005e6f": the two address words SceBt uses. */
static void phone_read(void) {
    char b[17];
    SceUID fd = ksceIoOpen(PHONE_PATH, SCE_O_RDONLY, 0);
    if (fd < 0) return;
    int n = ksceIoRead(fd, b, sizeof(b));
    ksceIoClose(fd);
    if (n != (int)sizeof(b)) return;
    unsigned m0 = hex_field(b), m1 = hex_field(b + 9);
    if (!m0 || g_ph0 || g_ph1) return;
    g_ph0 = g_written0 = m0;
    g_ph1 = g_written1 = m1;
}

/* The pipe is up: this device is an iPhone, and the one to call from now on. */
static void phone_learn(void) {
    unsigned m0 = g_link0, m1 = g_link1;
    if (!g_pipe_up || (!m0 && !m1)) return;
    if (!is_phone(m0, m1)) { /* the first iPhone, or a new one */
        g_ph0 = m0;
        g_ph1 = m1;
        g_fails = g_refusals = g_repair = g_stale_key = 0;
        rc_set(RC_UP, ksceKernelGetSystemTimeWide());
    }
    if (m0 == g_written0 && m1 == g_written1) return;
    char b[24];
    int n = snprintf(b, sizeof(b), "%08x %08x\n", m0, m1);
    SceUID fd = ksceIoOpen(PHONE_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd >= 0) {
        ksceIoWrite(fd, b, n);
        ksceIoClose(fd);
    }
    g_written0 = m0; /* once per address, even when the card refuses */
    g_written1 = m1;
}

/* Hang up, then call again: the cure for a link that is open but useless. */
static void rc_cycle(SceInt64 now, const char *why) {
    g_pipe_up = 0;
    int r = ksceBtStartDisconnect(g_ph0, g_ph1);
    log_line("reco: hang up (%s) -> 0x%x", why, (unsigned)r);
    if (r < 0) rc_wait(now, (unsigned)r == ERR_NOT_CONNECTED ? SEC(0.5) : SEC(2));
    else rc_set(RC_CLOSING, now);
}

static void rc_failed(SceInt64 now) {
    static const unsigned char pause[] = {1, 2, 3, 5};
    g_fails++;
    rc_wait(now, SEC(pause[g_fails <= 4 ? g_fails - 1 : 3]));
}

static void rc_call(SceInt64 now) {
    int r = ksceBtStartConnect(g_ph0, g_ph1);
    log_line("reco: call the iPhone -> 0x%x", (unsigned)r);
    g_code_at = 0;
    g_busy = (unsigned)r == ERR_BUSY ? g_busy + 1 : 0;
    if (r >= 0) rc_set(RC_CONNECTING, now);
    else if ((unsigned)r == ERR_CONNECTED) rc_cycle(now, "already connected");
    else if (g_busy >= 3) { /* a call we lost track of */
        g_busy = 0;
        rc_cycle(now, "line busy");
    }
    else {
        if ((unsigned)r == ERR_NO_REG) g_repair = 1; /* deleted on the Vita: has to be seen first */
        rc_failed(now);
    }
}

static void rc_search(SceInt64 now) {
    if (g_stale_key) { /* only now: SceBt refuses to delete a device that is still connecting */
        int d = ksceBtDeleteRegisteredInfo(g_ph0, g_ph1);
        log_line("reco: the iPhone forgot this Vita; old pairing deleted -> 0x%x", (unsigned)d);
        if (d >= 0 || (unsigned)d == ERR_DELETE_NO_ENTRY) g_stale_key = 0;
    }
    int r = ksceBtStartInquiry();
    log_line("reco: search for the iPhone -> 0x%x", (unsigned)r);
    if (r >= 0) rc_set(RC_SEARCH, now);
    else rc_failed(now);
}

static void rc_event(const SceBtEvent *ev, SceInt64 now) {
    unsigned m0 = ev->mac0, m1 = ev->mac1;
    unsigned status = (*(const uint32_t *)&ev->data[0] >> 8) & 0xff;
    int ours = is_phone(m0, m1);
    switch (ev->id) {
    case 0x01:
        if (g_rc == RC_SEARCH && ours) {
            log_line("reco: iPhone seen");
            rc_set(RC_FOUND, now);
            ksceBtStopInquiry();
        }
        break;
    case 0x02:
        if (g_rc == RC_FOUND) rc_call(now);
        else if (g_rc == RC_SEARCH) rc_failed(now);
        break;
    case 0x08:
        if (g_rc == RC_UP && g_pipe_up && ours) break; /* already talking */
        g_in0 = m0;
        g_in1 = m1;
        g_in_phone = ((*(const uint32_t *)&ev->data[4] >> 8) & 0x1f) == 2;
        g_saved_at = g_code_at = 0;
        if (ours || !(g_ph0 || g_ph1)) rc_set(RC_INCOMING, now);
        break;
    case 0x04: {
        /* Confirm the code for the iPhone we know, or for the first one. Anybody else has to be
         * accepted by hand in the Vita's settings. */
        int known = g_ph0 || g_ph1;
        if (!ours && known) break;
        g_code_at = now;
        int r = ksceBtReplyUserConfirmation(m0, m1, 1);
        log_line("pair: code confirmed -> 0x%x", (unsigned)r);
        if (g_rc != RC_CONNECTING) {
            if (g_rc != RC_INCOMING) rc_set(RC_INCOMING, now);
            g_in0 = m0;
            g_in1 = m1;
        }
        break;
    }
    case 0x07:
        if (g_rc == RC_INCOMING && g_code_at && !g_saved_at) {
            g_saved_at = now;
            if (!(g_ph0 || g_ph1) && g_in_phone) { /* first pairing: this is the iPhone to call back */
                g_ph0 = g_in0;
                g_ph1 = g_in1;
            }
            g_repair = g_refusals = g_stale_key = 0;
        }
        break;
    case 0x05:
        if (!ours) break; /* a controller, or a phone we do not know yet: see phone_learn */
        if (status == 0) {
            g_fails = g_refusals = g_repair = g_stale_key = 0;
            rc_set(RC_UP, now);
        } else if (status == 0x05 || status == 0x06) {
            g_refusals++;
            g_fails++;
            if (g_refusals >= 3) g_repair = g_stale_key = 1;
            rc_wait(now, SEC(1.5));
        } else if (status == 0x0d && g_rc == RC_INCOMING) {
            /* Both called at once: ours was dropped, the iPhone's goes on. */
        } else {
            rc_failed(now);
        }
        break;
    case 0x06:
        if (!ours) break;
        if (g_rc == RC_WAIT) { /* the hang-up that follows a refusal */
            if (g_rc_next < now + SEC(1)) g_rc_next = now + SEC(1);
        } else if (g_rc != RC_SEARCH && g_rc != RC_FOUND) {
            rc_wait(now, SEC(1.5));
        }
        break;
    default:
        break;
    }
}

static void rc_tick(SceInt64 now) {
    /* At boot the memory card may not be there yet: read again once the app runs, as it lives on it. */
    if (g_phone_read < 2 && (!g_phone_read || app_asks(now))) {
        g_phone_read++;
        if (!(g_ph0 || g_ph1)) phone_read();
    }
    phone_learn();
    if (g_keep_close) {
        g_keep_close = 0;
        if (g_rc == RC_UP) rc_cycle(now, "VitaPlay closes");
    }
    if (!app_asks(now)) {
        g_keep_restart = 0;
        if (g_rc == RC_SEARCH || g_rc == RC_FOUND) { /* the app went away while searching */
            ksceBtStopInquiry();
            rc_wait(now, SEC(1));
        } else if (g_rc != RC_UP && g_rc != RC_WAIT && now - g_rc_since > SEC(45)) {
            rc_wait(now, SEC(1));
        }
        return;
    }
    if (!(g_ph0 || g_ph1) || !(ksceBtGetConfiguration() & 0x8)) return;
    SceInt64 t = now - g_rc_since;
    switch (g_rc) {
    case RC_WAIT:
        g_keep_restart = 0;
        if (now < g_rc_next) break;
        if (g_repair) rc_search(now);
        else rc_call(now);
        break;
    case RC_CONNECTING:
        if (t > (g_code_at ? SEC(45) : SEC(20))) rc_cycle(now, "no answer");
        break;
    case RC_INCOMING:
        if (g_saved_at ? now - g_saved_at > SEC(3) : t > (g_code_at ? SEC(40) : SEC(6)))
            rc_cycle(now, g_saved_at ? "paired, but the link hangs" : "the iPhone's call hangs");
        break;
    case RC_UP:
        if (g_keep_restart) {
            g_keep_restart = 0;
            rc_cycle(now, "asked by VitaPlay");
        } else if (!g_pipe_up && t > SEC(7)) {
            rc_cycle(now, "no iAP2 pipe");
        }
        break;
    case RC_CLOSING:
        if (t > SEC(4)) rc_wait(now, 0);
        break;
    case RC_SEARCH:
        if (t > SEC(12)) {
            ksceBtStopInquiry();
            rc_failed(now);
        }
        break;
    case RC_FOUND:
        if (t > SEC(4)) rc_call(now);
        break;
    default:
        break;
    }
}

/* Syscall (library VitaPlayBtKeep). The app repeats KEEP_AUTO while it wants the iPhone connected;
 * without news from it for 3 s, the plugin stops calling. */
int vpbt_keep(int what) {
    if (what == KEEP_RESTART) g_keep_restart = 1;
    if (what == KEEP_CLOSE) g_keep_close = 1;
    g_keep_at = (unsigned)(ksceKernelGetSystemTimeWide() >> 10);
    g_keep_mode = what == KEEP_AUTO || what == KEEP_RESTART ? KEEP_AUTO : KEEP_OFF;
    int phone = g_ph0 || g_ph1;
    return (phone ? g_rc : g_rc == RC_INCOMING ? RC_INCOMING : RC_NO_PHONE) | (g_repair ? KEEP_REPAIR : 0) |
           (g_fails > 255 ? 255 : g_fails) << 16;
}
