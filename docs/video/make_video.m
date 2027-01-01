/*
 * Makes docs/vitaplay-tutorial.mp4 on a Mac, with nothing to install: see make_video.sh.
 *
 * The VitaPlay screens are drawn by the app's own code (ecran.c, diag.c). Everything else (VitaShell,
 * settings, iPhone, CarPlay) is a simplified drawing, and the video says so.
 */
#define main essai_main
#include "../../vitaplay/tests/mac/essai.c"
#undef main
#include "../../vitaplay/tests/mac/toile_mac.m"
#import <AVFoundation/AVFoundation.h>

enum { W = 1920, H = 1080, FPS = 30 };
#define SCALE 2 /* of the app's screens, to keep them sharp */

static CGContextRef v; /* the frame, with y going down */
typedef struct { const char *caption, *spoken; } line;
typedef struct {
    int step;
    const char *title;
    void (*draw)(double t, const double *at); /* t: seconds in the scene; at[i]: when sentence i starts */
    line lines[6];
} scene;

/* ------------------------------------------------------------------ drawing */
#define RGB(h) ((h) >> 16 & 255) / 255.0, ((h) >> 8 & 255) / 255.0, ((h)&255) / 255.0
enum { BG = 0x0d0f14, CARD = 0x1a1e27, EDGE = 0x343b4a, INK = 0xf2f3f5, SOFT = 0xa4aab6, BLUE = 0x5aa9ff, GREEN = 0x4cc77b, AMBER = 0xffb84d, RED = 0xff6b5e, BODY = 0x23262e };

static double clamp(double x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static double ease(double t, double from, double len) { double x = clamp((t - from) / len); return x * x * (3 - 2 * x); }
static double mix(double a, double b, double k) { return a + (b - a) * k; }

static void fill(int rgb, double a) { CGContextSetRGBFillColor(v, RGB(rgb), a); }
static void stroke(int rgb, double a, double w) { CGContextSetRGBStrokeColor(v, RGB(rgb), a); CGContextSetLineWidth(v, w); CGContextSetLineCap(v, kCGLineCapRound); CGContextSetLineJoin(v, kCGLineJoinRound); }
static void path(double x, double y, double w, double h, double r) {
    r = fmin(r, fmin(w, h) / 2);
    CGPathRef p = CGPathCreateWithRoundedRect(CGRectMake(x, y, w, h), r, r, NULL);
    CGContextAddPath(v, p);
    CGPathRelease(p);
}
static void box(double x, double y, double w, double h, double r, int rgb, double a) { fill(rgb, a); path(x, y, w, h, r); CGContextFillPath(v); }
static void frame(double x, double y, double w, double h, double r, int rgb, double a, double e) { stroke(rgb, a, e); path(x, y, w, h, r); CGContextStrokePath(v); }
static void disc(double x, double y, double r, int rgb, double a) { fill(rgb, a); CGContextFillEllipseInRect(v, CGRectMake(x - r, y - r, 2 * r, 2 * r)); }
static void ring(double x, double y, double r, int rgb, double a, double e) { stroke(rgb, a, e); CGContextStrokeEllipseInRect(v, CGRectMake(x - r, y - r, 2 * r, 2 * r)); }
static void segment(double x0, double y0, double x1, double y1, int rgb, double a, double e) { stroke(rgb, a, e); CGContextMoveToPoint(v, x0, y0); CGContextAddLineToPoint(v, x1, y1); CGContextStrokePath(v); }

typedef enum { REG, MED, BOLD, MONO } face;
static CTLineRef text_line(NSString *s, face f, double size, int rgb, double a) {
    static NSMutableDictionary *fonts;
    if (!fonts) fonts = [NSMutableDictionary new];
    NSString *key = [NSString stringWithFormat:@"%d/%g", f, size];
    id font = fonts[key];
    if (!font) {
        NSString *n = @[@"AvenirNext-Regular", @"AvenirNext-Medium", @"AvenirNext-DemiBold", @"Menlo-Regular"][f];
        font = CFBridgingRelease(CTFontCreateWithName((__bridge CFStringRef)n, size, NULL));
        fonts[key] = font;
    }
    CGColorRef c = CGColorCreateSRGB(RGB(rgb), a);
    NSAttributedString *as = [[NSAttributedString alloc] initWithString:s attributes:@{(id)kCTFontAttributeName: font, (id)kCTForegroundColorAttributeName: (__bridge id)c}];
    CGColorRelease(c);
    return CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)as);
}
static double width(const char *s, face f, double size) { CTLineRef l = text_line(@(s), f, size, 0, 1); double w = CTLineGetTypographicBounds(l, NULL, NULL, NULL); CFRelease(l); return w; }
/* align: 0 left, 1 centre, 2 right */
static double text(const char *s, double x, double y, face f, double size, int rgb, double a, int align) {
    if (a <= 0) return 0;
    CTLineRef l = text_line(@(s), f, size, rgb, a);
    double w = CTLineGetTypographicBounds(l, NULL, NULL, NULL);
    CGContextSetTextMatrix(v, CGAffineTransformMakeScale(1, -1));
    CGContextSetTextPosition(v, x - w * align / 2, y);
    CTLineDraw(l, v);
    CFRelease(l);
    return w;
}
static int wrapped(const char *s, double x, double y, double max, face f, double size, double step, int rgb, double a, int align, bool dry) {
    NSMutableString *cur = [NSMutableString new];
    int n = 0;
    for (NSString *w in [@(s) componentsSeparatedByString:@" "]) {
        NSString *next = cur.length ? [NSString stringWithFormat:@"%@ %@", cur, w] : w;
        if (cur.length && width(next.UTF8String, f, size) > max) {
            if (!dry) text(cur.UTF8String, x, y + n * step, f, size, rgb, a, align);
            n++;
            [cur setString:w];
        } else [cur setString:next];
    }
    if (!dry) text(cur.UTF8String, x, y + n * step, f, size, rgb, a, align);
    return n + 1;
}
static void image(CGImageRef im, double x, double y, double w, double h) {
    CGContextSaveGState(v);
    CGContextTranslateCTM(v, x, y + h);
    CGContextScaleCTM(v, 1, -1);
    CGContextSetInterpolationQuality(v, kCGInterpolationHigh);
    CGContextDrawImage(v, CGRectMake(0, 0, w, h), im);
    CGContextRestoreGState(v);
}
static void tick(double x, double y, double r, double k) {
    if (k <= 0) return;
    disc(x, y, r * mix(.6, 1, k), GREEN, k);
    stroke(BG, k, r * .24);
    CGContextMoveToPoint(v, x - r * .42, y + r * .02); CGContextAddLineToPoint(v, x - r * .1, y + r * .34); CGContextAddLineToPoint(v, x + r * .44, y - r * .3);
    CGContextStrokePath(v);
}
static void arrow(double x0, double y, double x1, int rgb, double k) {
    if (k <= 0) return;
    double x = mix(x0, x1, k);
    segment(x0, y, x, y, rgb, 1, 7);
    stroke(rgb, 1, 7);
    CGContextMoveToPoint(v, x - 18, y - 18); CGContextAddLineToPoint(v, x, y); CGContextAddLineToPoint(v, x - 18, y + 18);
    CGContextStrokePath(v);
}
static void toggle(double x, double y, double k) {
    box(x, y - 18, 68, 36, 18, k > .5 ? GREEN : EDGE, 1);
    disc(mix(x + 18, x + 50, k), y, 14, INK, 1);
}

/* ------------------------------------------------------------------ the console */
typedef enum { NONE, CROSS, SQUARE, TRIANGLE, LEFT_L, SELECT_B } button;
/* Draws the Vita, then calls `screen` with the origin on its screen, 960 x 544. */
static void vita(double x, double y, double w, button b, double t, void (^screen)(void)) {
    double h = w * .459, u = w / 1560;
    int lit = b == LEFT_L ? RED : BLUE;
    double pulse = .55 + .45 * sin(t * 6);
    box(x + w * .035, y - 13 * u, w * .15, 70 * u, 30 * u, b == LEFT_L ? RED : EDGE, 1); /* L */
    box(x + w * .815, y - 13 * u, w * .15, 70 * u, 30 * u, EDGE, 1);                     /* R */
    box(x, y, w, h, h * .46, BODY, 1);
    frame(x, y, w, h, h * .46, EDGE, 1, 3);
    if (b == LEFT_L) ring(x + w * .11, y + 6 * u, 74 * u, RED, pulse, 6);
    double lx = x + w * .098, rx = x + w * .902, by = y + h * .36, r = 25 * u, d = 47 * u;
    box(lx - 19 * u, by - 62 * u, 38 * u, 124 * u, 9 * u, 0x3b404c, 1);
    box(lx - 62 * u, by - 19 * u, 124 * u, 38 * u, 9 * u, 0x3b404c, 1);
    double px[4] = {rx, rx - d, rx, rx + d}, py[4] = {by + d, by, by - d, by};
    for (int i = 0; i < 4; i++) disc(px[i], py[i], r, 0x3b404c, 1);
    double e = 3.4 * u, q = 10 * u;
    segment(rx - q, by + d - q, rx + q, by + d + q, 0x8fb4ff, 1, e); segment(rx + q, by + d - q, rx - q, by + d + q, 0x8fb4ff, 1, e);
    frame(rx - d - q, by - q, 2 * q, 2 * q, 1, 0xe79ad0, 1, e);
    stroke(0x6fd9b0, 1, e); CGContextMoveToPoint(v, rx, by - d - q * 1.2); CGContextAddLineToPoint(v, rx + q * 1.15, by - d + q * .8); CGContextAddLineToPoint(v, rx - q * 1.15, by - d + q * .8); CGContextClosePath(v); CGContextStrokePath(v);
    ring(rx + d, by, q * 1.1, 0xff8d85, 1, e);
    if (b >= CROSS && b <= TRIANGLE) { int i = b == CROSS ? 0 : b == SQUARE ? 1 : 2; ring(px[i], py[i], r + 9 * u, lit, pulse, 7 * u); }
    for (int i = 0; i < 2; i++) { double sx = i ? x + w * .885 : x + w * .115; disc(sx, y + h * .66, 42 * u, 0x14161b, 1); disc(sx, y + h * .66, 33 * u, 0x3b404c, 1); }
    box(x + w * .842, y + h * .84, 34 * u, 15 * u, 8 * u, 0x3b404c, 1); box(x + w * .872, y + h * .84, 34 * u, 15 * u, 8 * u, 0x3b404c, 1);
    if (b == SELECT_B) ring(x + w * .853, y + h * .85, 30 * u, BLUE, pulse, 6 * u);
    double sw = w * .608, sh = sw * 544 / 960, sx = x + (w - sw) / 2, sy = y + (h - sh) / 2;
    box(sx - 14 * u, sy - 14 * u, sw + 28 * u, sh + 28 * u, 14 * u, 0x050608, 1);
    CGContextSaveGState(v);
    CGContextClipToRect(v, CGRectMake(sx, sy, sw, sh));
    CGContextTranslateCTM(v, sx, sy);
    CGContextScaleCTM(v, sw / 960, sw / 960);
    screen();
    CGContextRestoreGState(v);
}
#define BIG 180, 168, 1560 /* x, y, width of the console when it is alone */

/* The real screen of the app, as it is now (T, diag_*). */
static void app_now(void) {
    diag_vue d;
    diag_evaluer(T, &d);
    ecran_contexte c = contexte();
    ecran_accueil(&c, &d);
    CGImageRef im = CGBitmapContextCreateImage(ctx);
    image(im, 0, 0, 960, 544);
    CGImageRelease(im);
}
typedef enum { A_START, A_WAIT, A_LINKED, A_CHECK, A_WIFI, A_CARPLAY, A_PICTURE, A_CALLING, A_FORGOT } app_state;
static void app(app_state s, double t) {
    depart();
    switch (s) {
    case A_START: diag_reseau_demande(T); break;
    case A_WAIT: reseau(); break;
    case A_LINKED: reseau(); tuyau(); break;
    case A_CHECK: reseau(); tuyau(); dialogue(); break;
    case A_WIFI: reseau(); tuyau(); dialogue(); accepte(); break;
    case A_CARPLAY: reseau(); tuyau(); dialogue(); accepte(); wifi(); break;
    case A_PICTURE: reseau(); tuyau(); dialogue(); accepte(); wifi(); session(1); session(2); break;
    case A_CALLING: reseau(); reco(RECO_APPELLE, 0); break;
    case A_FORGOT: s_refus(); break;
    }
    T += (uint64_t)(t * 1000);
    app_now();
}
/* A whole connection, from the iPhone's answer to the picture; returns true once CarPlay is there. */
static void carplay(double t); /* below */
static void connection(double t, double each) {
    static const app_state order[] = {A_LINKED, A_CHECK, A_WIFI, A_CARPLAY, A_PICTURE};
    int i = (int)(t / each);
    if (i < 5) app(order[i], t - i * each + .4); else carplay(t - 5 * each);
}
/* Not Apple's interface: tiles that suggest it. */
static void carplay(double t) {
    double k = ease(t, 0, .6);
    box(0, 0, 960, 544, 0, 0x10131b, 1);
    box(0, 0, 96, 544, 0, 0x1b2130, 1);
    for (int i = 0; i < 3; i++) box(20, 110 + i * 84, 56, 56, 14, (int[]){0x4cc77b, 0x5aa9ff, 0xff8d85}[i], k);
    text("20:41", 48, 54, BOLD, 24, INK, k, 1);
    ring(48, 486, 20, INK, k, 4);
    static const int colour[8] = {0x4cc77b, 0xff6b5e, 0x5aa9ff, 0xf2f3f5, 0xffb84d, 0x9a7bff, 0x36c5c0, 0x8a93a5};
    static const char *name[8] = {"Phone", "Music", "Maps", "Messages", "Podcasts", "Books", "Car", "Settings"};
    for (int i = 0; i < 8; i++) {
        double a = ease(t, .1 + i * .06, .4), x = 158 + (i % 4) * 198, y = 84 + (i / 4) * 216, z = mix(.8, 1, a);
        box(x + 59 * (1 - z), y + 59 * (1 - z), 118 * z, 118 * z, 28, colour[i], a);
        text(name[i], x + 59, y + 156, MED, 23, INK, a, 1);
    }
}
static void note(const char *s, double a) { text(s, W / 2, 908, REG, 22, SOFT, a, 1); }

/* A list as in VitaShell, simplified. */
typedef struct { const char *name; bool folder; } row;
static void shell(const char *where, const row *r, int n, int selected, unsigned marked, double a) {
    box(0, 0, 960, 544, 0, 0x0b0c10, a);
    box(0, 0, 960, 62, 0, 0x1b2029, a);
    text(where, 28, 42, MONO, 26, BLUE, a, 0);
    for (int i = 0; i < n; i++) {
        double y = 84 + i * 56;
        if (i == selected) box(14, y, 932, 52, 8, 0x2a4f7d, a);
        else if (marked >> i & 1) box(14, y, 932, 52, 8, 0x24503a, a);
        if (r[i].folder) { box(36, y + 15, 30, 22, 4, AMBER, a); box(36, y + 11, 14, 8, 3, AMBER, a); } else box(40, y + 11, 22, 30, 4, SOFT, a);
        text(r[i].name, 88, y + 35, MONO, 25, INK, a, 0);
        if (marked >> i & 1) tick(912, y + 26, 15, a);
    }
}
static void dialog(const char *title, const char *l1, const char *l2, const char *key, double a) {
    if (a <= 0) return;
    box(0, 0, 960, 544, 0, 0, .6 * a);
    box(170, 140, 620, 264, 20, 0x262c38, a);
    frame(170, 140, 620, 264, 20, EDGE, a, 2);
    text(title, 480, 202, BOLD, 32, INK, a, 1);
    text(l1, 480, 254, REG, 25, SOFT, a, 1);
    text(l2, 480, 290, REG, 25, SOFT, a, 1);
    text(key, 480, 362, BOLD, 27, BLUE, a, 1);
}
static void phone(double x, double y, double w, void (^screen)(void)) {
    double h = w * 2.05;
    box(x, y, w, h, w * .15, 0x2b2f3a, 1);
    frame(x, y, w, h, w * .15, 0x505868, 1, 3);
    CGContextSaveGState(v);
    path(x + 10, y + 10, w - 20, h - 20, w * .12);
    CGContextClip(v);
    CGContextTranslateCTM(v, x + 10, y + 10);
    CGContextScaleCTM(v, (w - 20) / 360, (w - 20) / 360);
    box(0, 0, 360, 760, 0, 0xf0f1f5, 1);
    box(130, 14, 100, 26, 13, 0x15171c, 1);
    screen();
    CGContextRestoreGState(v);
}

/* ------------------------------------------------------------------ scenes */
static void sc_intro(double t, const double *at) {
    vita(BIG, NONE, t, ^{ double s = t - .8; if (s < 0) app(A_WAIT, 1 + t); else connection(s, 1.0); });
    note("VitaPlay’s own screens are drawn by the app’s code, on a computer. Everything else is a simplified drawing.", ease(t, .6, .6));
}
static void card(double x, double y, double w, double h, double k, const char *title, const char *l1, const char *l2, int colour) {
    if (k <= 0) return;
    double dy = 24 * (1 - k);
    box(x, y + dy, w, h, 22, CARD, k);
    box(x, y + dy + 24, 7, h - 48, 3, colour, k);
    text(title, x + 46, y + dy + 72, BOLD, 40, INK, k, 0);
    text(l1, x + 46, y + dy + 132, REG, 30, SOFT, k, 0);
    text(l2, x + 46, y + dy + 176, REG, 30, SOFT, k, 0);
}
static void sc_need(double t, const double *at) {
    card(180, 220, 760, 280, ease(t, at[0], .5), "PS Vita or PS TV", "Firmware 3.65 only", "HENkaku, Ensō and VitaShell installed", BLUE);
    card(980, 220, 760, 280, ease(t, at[1], .5), "VitaControl", "A plugin by Hydr8gon", "github.com/Hydr8gon/VitaControl", BLUE);
    card(180, 540, 760, 280, ease(t, at[2], .5), "Your own MFi identity", "identity.pk8 and certificate.p7b", "Not included, never share them", AMBER);
    card(980, 540, 760, 280, ease(t, at[3], .5), "The VitaPlay release", "VitaPlay.vpk (both plugins are inside)", "config.txt", GREEN);
}
static void sc_check(double t, const double *at) {
    vita(BIG, NONE, t, ^{
        box(0, 0, 960, 544, 0, 0x0b0c10, 1);
        box(0, 0, 960, 70, 0, 0x1b2029, 1);
        text("Settings", 32, 46, BOLD, 30, INK, 1, 0);
        static const char *n[4] = {"Enable Unsafe Homebrew", "Flight Mode", "Wi-Fi", "Bluetooth"}, *s[4] = {"HENkaku Settings", "Settings", "Network > Wi-Fi Settings", "Devices > Bluetooth Devices"};
        for (int i = 0; i < 4; i++) {
            double y = 92 + i * 110, when = i == 0 ? at[0] + 3.2 : at[1] + (i - 1) * 1.0 + .3, k = ease(t, when, .4);
            box(24, y, 912, 96, 14, 0x191d26, 1);
            if (k > 0 && k < 1) frame(24, y, 912, 96, 14, BLUE, 1, 3);
            text(n[i], 52, y + 43, MED, 30, INK, 1, 0);
            text(s[i], 52, y + 76, REG, 21, SOFT, 1, 0);
            toggle(740, y + 48, i == 1 ? 1 - k : k);
            text(i == 1 ? (k > .5 ? "off" : "on") : (k > .5 ? "on" : "off"), 828, y + 57, MED, 26, SOFT, 1, 0);
            tick(900, y + 48, 15, ease(t, when + .3, .3));
        }
    });
    note("Simplified drawing of the Vita’s settings", 1);
}
static void sc_copy(double t, const double *at) {
    box(180, 190, 640, 690, 22, CARD, 1);
    text("On the computer", 220, 250, BOLD, 32, INK, 1, 0);
    box(1000, 190, 740, 690, 22, CARD, 1);
    text("Memory card (ux0:)", 1040, 250, BOLD, 32, INK, 1, 0);
    static const char *f[5] = {"VitaPlay.vpk", "vitacontrol.skprx", "config.txt", "identity.pk8", "certificate.p7b"};
    static const double to[5] = {316, 372, 540, 652, 708}, in[5] = {1080, 1080, 1140, 1200, 1200};
    double tree = ease(t, at[2] - .2, .4);
    text("data/VitaPlay/", 1080, 484, MONO, 28, AMBER, tree, 0);
    text("offline-mfi/", 1140, 596, MONO, 28, AMBER, tree, 0);
    for (int i = 0; i < 5; i++) {
        double y = 316 + i * 62, when = i < 2 ? at[1] + .2 + i * .5 : at[2] + .4 + (i - 2) * 1.5, k = ease(t, when, .8);
        text(f[i], 220, y, MONO, 28, INK, k > 0 ? .35 : 1, 0);
        if (k > 0) { text(f[i], mix(220, in[i], k), mix(y, to[i], k), MONO, 28, INK, 1, 0); tick(1690, to[i] - 9, 15, ease(t, when + .8, .3)); }
    }
    arrow(850, 480, 970, BLUE, ease(t, at[0] + 2, .6));
    text("USB or FTP", 910, 440, MED, 24, SOFT, ease(t, at[0] + 2, .6), 1);
    double p = ease(t, at[3], .4);
    if (p > 0) {
        box(180, 660, 640, 220, 22, 0x202632, p);
        frame(180, 660, 640, 220, 22, BLUE, p, 3);
        text("config.txt", 220, 712, BOLD, 26, SOFT, p, 0);
        text("ap_mode=1", 220, 772, MONO, 30, INK, p, 0);
        const char *pw = "wifi_pass=my-own-password";
        char b[64];
        snprintf(b, sizeof b, "%.*s", 10 + (int)(15 * clamp((t - at[3] - 1) / 2)), pw);
        text(b, 220, 826, MONO, 30, GREEN, p, 0);
    }
}
static CGImageRef icon;
static void sc_install(double t, const double *at) {
    double press = at[0] + 3, acc = at[0] + 5.2, home = at[1];
    vita(BIG, t > press - .8 && t < acc + 1 ? CROSS : NONE, t, ^{
        static const row r[] = {{"data/", true}, {"app/", true}, {"vitacontrol.skprx", false}, {"VitaPlay.vpk", false}};
        shell("ux0:", r, 4, t < at[0] + 1.6 ? 0 : 3, 0, 1);
        dialog("Install this app?", "It asks for extended permissions.", "That is expected.", "X  Yes", ease(t, press, .25) * (1 - ease(t, acc, .25)));
        double g = ease(t, acc + .2, .2) * (1 - ease(t, home - .2, .2));
        if (g > 0) { box(0, 0, 960, 544, 0, 0, .6 * g); box(170, 200, 620, 150, 20, 0x262c38, g); text("Installing", 480, 256, BOLD, 30, INK, g, 1); box(220, 292, 520, 12, 6, EDGE, g); box(220, 292, 520 * clamp((t - acc - .3) / (home - acc - .8)), 12, 6, BLUE, g); }
        double k = ease(t, home, .5);
        if (k > 0) {
            box(0, 0, 960, 544, 0, 0x16335c, k);
            for (int i = 0; i < 5; i++) disc((double[]){200, 480, 760, 340, 620}[i], i < 3 ? 160 : 384, 78, 0x4d6fa3, .55 * k);
            double s = ease(t, home + .4, .5) * 92;
            CGContextSaveGState(v);
            CGContextAddEllipseInRect(v, CGRectMake(480 - s, 160 - s, 2 * s, 2 * s)); CGContextClip(v);
            image(icon, 480 - s, 160 - s, 2 * s, 2 * s);
            CGContextRestoreGState(v);
            if (s > 1) ring(480, 160, s, INK, .9, 4);
            text("VitaPlay", 480, 286, MED, 26, INK, ease(t, home + .6, .4), 1);
        }
    });
    note("Simplified drawing of VitaShell and of the home screen", 1);
}
static void sc_plugins(double t, const double *at) {
    double copy = at[0] + 5, paste = at[1] + .6;
    vita(BIG, t > at[0] + 2.4 && t < copy - .2 ? SQUARE : t > copy - .2 && t < copy + 1.4 ? TRIANGLE : t > paste && t < paste + 1.2 ? TRIANGLE : NONE, t, ^{
        if (t < at[1]) {
            static const row r[] = {{"sce_sys/", true}, {"eboot.bin", false}, {"vitaplaybt.skprx", false}, {"vitauap.skprx", false}};
            unsigned m = (t > at[0] + 2.8 ? 4 : 0) | (t > at[0] + 3.8 ? 8 : 0);
            shell("ux0:app/VPLY00001/", r, 4, t < at[0] + 2 ? 0 : t < at[0] + 3.3 ? 2 : 3, m, 1);
            double k = ease(t, copy, .25);
            if (k > 0) { box(620, 62, 340, 482, 0, 0x262c38, k); static const char *o[] = {"Mark all", "Copy", "Move", "Delete"}; for (int i = 0; i < 4; i++) { if (i == 1) box(632, 138, 316, 52, 8, 0x2a4f7d, k); text(o[i], 656, 112 + i * 62, MED, 28, INK, k, 0); } }
        } else {
            static const row r[] = {{"config.txt", false}, {"henkaku.suprx", false}, {"vitaplaybt.skprx", false}, {"vitauap.skprx", false}, {"vitacontrol.skprx", false}};
            int n = 2 + (t > paste + 1 ? 2 : 0) + (t > at[1] + 5 ? 1 : 0);
            shell("ur0:tai/", r, n, -1, (t > paste + 1 ? 12 : 0) | (t > at[1] + 5 ? 16 : 0), 1);
        }
    });
    note("Simplified drawing of VitaShell", 1);
}
static void sc_config(double t, const double *at) {
    box(180, 190, 1000, 700, 22, 0x12151c, 1);
    frame(180, 190, 1000, 700, 22, EDGE, 1, 2);
    box(180, 190, 1000, 64, 22, CARD, 1);
    text("config.txt", 220, 233, MONO, 27, SOFT, 1, 0);
    double hl = ease(t, at[2] + .5, .4), y = 320;
    box(200, y - 36, 960, 52, 8, 0x2a4f7d, hl);
    text("*KERNEL", 230, y, MONO, 32, INK, 1, 0);
    text("(the lines that are already there)", 230, y + 62, MONO, 28, SOFT, .8, 0);
    static const char *l[3] = {"ur0:tai/vitacontrol.skprx", "ur0:tai/vitaplaybt.skprx", "ur0:tai/vitauap.skprx"};
    double add = at[2] + 4;
    for (int i = 0; i < 3; i++) {
        double k = clamp((t - add - i * 1.1) / .8);
        char b[64];
        snprintf(b, sizeof b, "%.*s", (int)(k * strlen(l[i])), l[i]);
        if (k > 0) text(b, 230, y + 124 + i * 62, MONO, 32, GREEN, 1, 0);
    }
    double down = ease(t, add, .4) * 186;
    text("*main", 230, y + 140 + down, MONO, 32, SOFT, 1, 0);
    text("ur0:tai/henkaku.suprx", 230, y + 202 + down, MONO, 28, SOFT, .8, 0);
    card(1230, 190, 510, 300, ease(t, at[0], .5), "Which file?", "ux0:tai/config.txt if it exists,", "otherwise ur0:tai/config.txt", BLUE);
    card(1230, 530, 510, 220, ease(t, at[1], .5), "Backup first", "Copy config.txt to ux0:data/", "", AMBER);
}
static void sc_restart(double t, const double *at) {
    double off = at[0] + 1.6, on = at[1] + 3.5;
    vita(300, 262, 1320, t > at[1] ? LEFT_L : NONE, t, ^{
        box(0, 0, 960, 544, 0, 0x050608, 1);
        double a = 1 - ease(t, off, .5);
        if (a > 0) { box(0, 0, 960, 544, 0, 0x16335c, a); box(230, 190, 500, 160, 20, 0x262c38, a); text("Power Off", 480, 286, BOLD, 36, INK, a, 1); }
        double b = ease(t, on, .8);
        if (b > 0) { box(0, 0, 960, 544, 0, 0x16335c, b); for (int i = 0; i < 5; i++) disc((double[]){200, 480, 760, 340, 620}[i], i < 3 ? 190 : 400, 78, 0x4d6fa3, .55 * b); }
    });
    double k = ease(t, at[1] + .2, .3);
    if (k > 0) { box(560, 168, 236, 58, 29, RED, k); text("Don’t hold L", 678, 207, BOLD, 30, 0x1a0d0c, k, 1); segment(556, 205, 508, 235, RED, k, 5); }
}
static void sc_first(double t, const double *at) { vita(BIG, NONE, t, ^{ if (t < at[2]) app(A_START, t * 1.1); else app(A_WAIT, 1 + t - at[2]); }); }
static void sc_pair(double t, const double *at) {
    double tap = at[1] + 2.8, pair = tap + 1, go = pair + 1.6, show = at[3];
    vita(120, 214, 1330, NONE, t, ^{
        if (t < go) app(A_WAIT, 8 + t);
        else if (t < show) { double s = t - go; app(s < 3 ? A_LINKED : A_CHECK, .5 + (s < 3 ? s : s - 3)); }
        else { double s = t - show, e = 1.05; static const app_state o[] = {A_WIFI, A_CARPLAY, A_PICTURE}; int i = (int)(s / e); if (i < 3) app(o[i], .5 + s - i * e); else carplay(s - 3 * e); }
    });
    phone(1500, 176, 330, ^{
        bool bt = t > at[1] - .1;
        text(bt ? "Bluetooth" : "Settings", 24, 100, BOLD, 34, 0x15171c, 1, 0);
        if (!bt) {
            static const char *n[3] = {"Wi-Fi", "Bluetooth", "Personal Hotspot"};
            for (int i = 0; i < 3; i++) { double y = 130 + i * 76; box(16, y, 328, 66, 14, 0xffffff, 1); text(n[i], 34, y + 42, MED, 23, 0x15171c, 1, 0); double k = i == 2 ? 1 - ease(t, at[0] + 1.4, .4) : 1; box(272, y + 17, 56, 32, 16, k > .5 ? GREEN : 0xc9ccd4, 1); disc(mix(288, 312, k), y + 33, 13, 0xffffff, 1); }
        } else {
            box(16, 130, 328, 66, 14, 0xffffff, 1); text("Bluetooth", 34, 172, MED, 23, 0x15171c, 1, 0); box(272, 147, 56, 32, 16, GREEN, 1); disc(312, 163, 13, 0xffffff, 1);
            text("DEVICES", 34, 244, MED, 17, 0x7b8190, 1, 0);
            box(16, 258, 328, 66, 14, t > tap - .2 && t < tap + .3 ? 0xd5dbe8 : 0xffffff, 1);
            text("PS Vita", 34, 300, MED, 23, 0x15171c, 1, 0);
            text(t > go ? "Connected" : "", 326, 300, REG, 19, 0x7b8190, 1, 2);
            double f = ease(t, tap - .9, .5) * (1 - ease(t, tap + .2, .2));
            disc(200, mix(400, 292, ease(t, tap - .9, .7)), 24, BLUE, .5 * f);
            double d = ease(t, pair - .4, .25) * (1 - ease(t, go - .2, .25));
            if (d > 0) { box(0, 0, 360, 760, 0, 0, .35 * d); box(40, 290, 280, 176, 20, 0xffffff, d); text("Pair with PS Vita?", 180, 340, BOLD, 23, 0x15171c, d, 1); text("Code 123456", 180, 374, REG, 20, 0x5a6070, d, 1); segment(40, 404, 320, 404, 0xd5d8e0, d, 1.5); text("Pair", 180, 444, BOLD, 24, 0x1c6fdc, d, 1); }
            double c = ease(t, at[2] + .3, .3) * (1 - ease(t, show - .2, .3));
            if (c > 0) { box(24, 520, 312, 176, 18, 0xffffff, c); text("If it asks:", 48, 560, BOLD, 21, 0x15171c, c, 0); text("Code: 3939", 48, 600, MED, 21, 0x15171c, c, 0); text("CarPlay: accept", 48, 634, MED, 21, 0x15171c, c, 0); text("CarPlay Ultra: decline", 48, 668, MED, 21, 0x15171c, c, 0); }
        }
    });
    note("Simplified drawings of the iPhone and of CarPlay", 1);
}
static void sc_sound(double t, const double *at) {
    vita(120, 320, 860, NONE, t, ^{ carplay(2); });
    text("Picture", 550, 790, BOLD, 32, GREEN, ease(t, at[0] + 1, .4), 1);
    phone(1090, 236, 270, ^{
        text("Control Center", 180, 100, BOLD, 28, 0x15171c, 1, 1);
        box(24, 140, 312, 170, 22, 0xffffff, 1);
        text("Music", 48, 190, BOLD, 24, 0x15171c, 1, 0);
        text("Output:", 48, 236, REG, 21, 0x5a6070, 1, 0);
        bool s = t > at[1] + 5.5;
        text(s ? "Speaker" : "iPhone", 130, 236, MED, 21, s ? 0x1c6fdc : 0x15171c, 1, 0);
        for (int i = 0; i < 3; i++) { stroke(0x1c6fdc, 1, 5); CGContextAddArc(v, 290, 226, 10 + i * 10, -2.5, -.64, 0); CGContextStrokePath(v); }
        disc(290, 228, 5, 0x1c6fdc, 1);
        if (t > at[1] + 4.4 && !s) ring(290, 218, 36, BLUE, .5 + .5 * sin(t * 7), 5);
    });
    box(1560, 330, 210, 330, 34, CARD, 1); frame(1560, 330, 210, 330, 34, EDGE, 1, 3);
    disc(1665, 540, 72, 0x0d0f14, 1); ring(1665, 540, 72, SOFT, 1, 5); disc(1665, 540, 26, SOFT, 1); disc(1665, 410, 30, 0x0d0f14, 1); ring(1665, 410, 30, SOFT, 1, 4);
    text("Speaker or car stereo", 1665, 720, MED, 26, SOFT, 1, 1);
    double k = ease(t, at[1] + 5.5, .5);
    arrow(1385, 495, 1535, GREEN, k);
    text("Sound", 1460, 455, BOLD, 30, GREEN, k, 1);
}
static void sc_daily(double t, const double *at) {
    vita(BIG, NONE, t, ^{ if (t < 2.6) app(A_CALLING, 1 + t); else connection(t - 2.6, .5); });
}
static void sc_stuck(double t, const double *at) { vita(BIG, NONE, t, ^{ app(A_FORGOT, 1 + t); }); }
static void sc_end(double t, const double *at) {
    image(icon, W / 2 - 75, 200, 150, 150);
    text("Full guide: docs/INSTALL.md", W / 2, 440, BOLD, 46, INK, ease(t, .2, .5), 1);
    static const char *l[] = {
        "Based on VitaPlay by ironmanx75 and the router-free fork by GonzaloCardona",
        "CarPlay protocol code from PlayPort, DiPlay and xcertplay. License: GPL-3.0",
        "Run on one PS Vita 1000, firmware 3.65, with French screens. The English app has not been run on a console yet.",
        "Not affiliated with Apple or Sony. Narration: macOS synthetic voice.",
    };
    for (int i = 0; i < 4; i++) text(l[i], W / 2, 540 + i * 58, REG, 29, SOFT, ease(t, .5 + i * .2, .5), 1);
}

static const scene scenes[] = {
    {0, "VitaPlay: wireless CarPlay on a PS Vita", sc_intro, {
        {"This is VitaPlay. It turns a hacked PS Vita into a wireless CarPlay screen for your iPhone.", "This is Vita Play. It turns a hacked PS Vita into a wireless CarPlay screen, for your iPhone."},
        {"No router, no computer in the car: the Vita creates its own Wi-Fi network.", "No router, no computer in the car. The Vita creates its own Wi-Fi network."},
        {"Here is the whole installation. It takes about half an hour.", NULL}}},
    {0, "What you need", sc_need, {
        {"A PS Vita or a PS TV on firmware 3.65, with HENkaku, Ensō and VitaShell. Other firmwares will not work.", "You need a PS Vita, or a PS TV, on firmware 3.65, with Henkaku, Enso, and Vita Shell. Other firmwares will not work."},
        {"A plugin called VitaControl, so that the Vita agrees to pair with a phone.", "A plugin called Vita Control, so that the Vita agrees to pair with a phone."},
        {"Your own MFi identity files. They are not included, and they must not be shared.", "Your own M F I identity files. They are not included, and they must not be shared."},
        {"And the VitaPlay release: the app, with two plugins inside, and a settings file.", "And the Vita Play release. The app, with two plugins inside, and a settings file."}}},
    {1, "Check the Vita", sc_check, {
        {"Open the Vita’s settings. In HENkaku Settings, turn on Enable Unsafe Homebrew.", "Open the Vita's settings. In Henkaku settings, turn on, Enable Unsafe Homebrew."},
        {"Turn Flight Mode off. Turn Wi-Fi and Bluetooth on.", "Turn flight mode off. Turn Wi-Fi, and Bluetooth, on."}}},
    {2, "Copy the files", sc_copy, {
        {"In VitaShell, press SELECT, then connect the Vita to your computer, over USB or FTP.", "In Vita Shell, press select. Then connect the Vita to your computer, over U S B, or F T P."},
        {"Copy the app and VitaControl anywhere on the memory card.", "Copy the app, and Vita Control, anywhere on the memory card."},
        {"The settings file goes in data/VitaPlay. Your two identity files go in the offline-mfi folder inside it.", "The settings file goes in the data, Vita Play, folder. Your two identity files go in the offline M F I folder, inside it."},
        {"Open the settings file and choose your own Wi-Fi password, with 8 characters or more.", "Open the settings file, and choose your own Wi-Fi password, with 8 characters or more."}}},
    {3, "Install the app", sc_install, {
        {"Back in VitaShell, highlight VitaPlay.vpk and press Cross. Accept the warning about extended permissions.", "Back in Vita Shell, highlight the Vita Play file, and press cross. Accept the warning about extended permissions."},
        {"The VitaPlay bubble appears on the home screen. Don’t open it yet.", "The Vita Play bubble appears on the home screen. Don't open it yet."}}},
    {4, "Copy the plugins", sc_plugins, {
        {"The app brought two plugins. Open its folder, mark them with Square, press Triangle and choose Copy.", "The app brought two plugins. Open its folder, mark them with square, press triangle, and choose copy."},
        {"Paste them in ur0:tai, the plugin folder in the Vita’s internal memory. Put VitaControl there too.", "Paste them in the tie folder, in the Vita's internal memory. Put Vita Control there too."}}},
    {5, "Turn the plugins on", sc_config, {
        {"The list of plugins is a file called config.txt. If ux0:tai has one, edit that one. Otherwise, edit the one in ur0:tai.", "The list of plugins is a file called config. If the memory card has one in its tie folder, edit that one. Otherwise, edit the one in the internal memory."},
        {"Make a backup copy first.", NULL},
        {"Find the line *KERNEL. Below it, after the lines that are already there, add these three lines. Then save.", "Find the line that says kernel, with a star. Below it, after the lines that are already there, add these three lines. Then save."}}},
    {6, "Restart the Vita", sc_restart, {
        {"Turn the Vita off completely. Sleep mode is not enough.", NULL},
        {"Turn it on again, and keep your finger off the L button while it starts. Holding L turns every plugin off.", "Turn it on again, and keep your finger off the L button while it starts. Holding L turns every plugin off."}}},
    {7, "First start", sc_first, {
        {"Now open VitaPlay. It shows the four steps of a connection, and what to do next.", "Now open Vita Play. It shows the four steps of a connection, and what to do next."},
        {"It starts by creating its Wi-Fi network. This usually takes about ten seconds.", "It starts by creating its Wi-Fi network. This usually takes about ten seconds."},
        {"When the first step has a green tick, it is the iPhone’s turn.", "When the first step has a green tick, it is the iPhone's turn."}}},
    {8, "Pair the iPhone, only once", sc_pair, {
        {"On the iPhone, turn Personal Hotspot off. Keep Wi-Fi and Bluetooth on.", "On the iPhone, turn personal hotspot off. Keep Wi-Fi and Bluetooth on."},
        {"Open Settings, then Bluetooth, and tap PS Vita. Accept the pairing request.", "Open settings, then Bluetooth, and tap PS Vita. Accept the pairing request."},
        {"Keep the iPhone unlocked. If it asks for a code, type 3939. If it offers CarPlay Ultra, decline.", "Keep the iPhone unlocked. If it asks for a code, type 39, 39. If it offers CarPlay Ultra, decline."},
        {"The ticks turn green one after the other, and CarPlay fills the screen.", NULL}}},
    {9, "Get the sound", sc_sound, {
        {"One thing is missing: the sound. VitaPlay only shows the picture.", "One thing is missing. The sound. Vita Play only shows the picture."},
        {"Connect the iPhone to a Bluetooth speaker, or to a receiver in the car stereo. Then choose it in Control Center.", "Connect the iPhone to a Bluetooth speaker, or to a receiver in the car stereo. Then choose it in control center."}}},
    {0, "Every day after that", sc_daily, {
        {"From now on, open VitaPlay and leave the iPhone alone. The Vita calls it by itself.", "From now on, open Vita Play, and leave the iPhone alone. The Vita calls it by itself."}}},
    {0, "If something is stuck", sc_stuck, {
        {"VitaPlay tells you which step is stuck, why, and how to fix it.", "If something is stuck, Vita Play tells you which step, why, and how to fix it."}}},
    {0, "", sc_end, {
        {"The written guide has all the details, a list of problems, and how to uninstall. Keep your eyes on the road.", NULL}}},
};
enum { NS = sizeof scenes / sizeof scenes[0] };
#define STEPS 9
#define LEAD .7  /* before the first sentence of a scene */
#define GAP .45  /* between sentences */
#define TAIL .9  /* after the last one */

static double at[NS][6], len[NS][6], start[NS], lasts[NS], total;

static void compose(double now) {
    int s = 0;
    while (s < NS - 1 && now >= start[s + 1]) s++;
    double t = now - start[s];
    fill(BG, 1);
    CGContextFillRect(v, CGRectMake(0, 0, W, H));
    const scene *c = &scenes[s];
    c->draw(t, at[s]);
    double x = 180;
    if (c->step) { disc(x + 32, 92, 32, BLUE, 1); char n[4]; snprintf(n, 4, "%d", c->step); text(n, x + 32, 107, BOLD, 40, BG, 1, 1); x += 88; }
    text(c->title, x, 110, BOLD, 50, INK, 1, 0);
    if (c->step) for (int i = 1; i <= STEPS; i++) box(W - 180 - (STEPS + 1 - i) * 34 + 8, 86, 26, 8, 4, i <= c->step ? BLUE : EDGE, 1);
    for (int i = 0; i < 6 && c->lines[i].caption; i++) {
        double a = ease(t, at[s][i] - .15, .2) * (1 - ease(t, at[s][i] + len[s][i] + .25, .2));
        if (i == 5 || !c->lines[i + 1].caption) a = ease(t, at[s][i] - .15, .2);
        if (a <= 0) continue;
        int n = wrapped(c->lines[i].caption, W / 2, 0, 1500, MED, 37, 50, INK, 1, 1, true);
        wrapped(c->lines[i].caption, W / 2, n == 1 ? 1000 : 972, 1500, MED, 37, 50, INK, a, 1, false);
    }
    double fade = fmin(s ? ease(t, 0, .25) : ease(t, 0, .5), 1 - ease(t, lasts[s] - .25, .25));
    if (fade < 1) { fill(BG, 1 - fade); CGContextFillRect(v, CGRectMake(0, 0, W, H)); }
}

static void narrate(NSString *dir, NSString *voice) {
    dispatch_group_t g = dispatch_group_create();
    dispatch_semaphore_t slots = dispatch_semaphore_create(4);
    for (int s = 0; s < NS; s++) for (int i = 0; i < 6 && scenes[s].lines[i].caption; i++) {
        NSString *f = [dir stringByAppendingFormat:@"/%02d-%d.wav", s, i];
        const line *l = &scenes[s].lines[i];
        dispatch_semaphore_wait(slots, DISPATCH_TIME_FOREVER);
        dispatch_group_async(g, dispatch_get_global_queue(0, 0), ^{
            NSTask *p = [NSTask launchedTaskWithLaunchPath:@"/usr/bin/say" arguments:@[@"-v", voice, @"-r", @"172", @"-o", f, @"--data-format=LEI16@44100", @(l->spoken ? l->spoken : l->caption)]];
            [p waitUntilExit];
            dispatch_semaphore_signal(slots);
        });
    }
    dispatch_group_wait(g, DISPATCH_TIME_FOREVER);
}

/* Lengths, then one sound track with every sentence in its place. */
static NSMutableData *track(NSString *dir) {
    NSMutableData *pcm = [NSMutableData new];
    for (int s = 0; s < NS; s++) {
        double t = LEAD;
        start[s] = total;
        for (int i = 0; i < 6 && scenes[s].lines[i].caption; i++) {
            AVAudioFile *f = [[AVAudioFile alloc] initForReading:[NSURL fileURLWithPath:[dir stringByAppendingFormat:@"/%02d-%d.wav", s, i]] commonFormat:AVAudioPCMFormatInt16 interleaved:YES error:nil];
            if (!f || f.length < 4410) { fprintf(stderr, "no narration for %d-%d\n", s, i); exit(1); }
            AVAudioPCMBuffer *b = [[AVAudioPCMBuffer alloc] initWithPCMFormat:f.processingFormat frameCapacity:(AVAudioFrameCount)f.length];
            [f readIntoBuffer:b error:nil];
            at[s][i] = t;
            len[s][i] = f.length / 44100.0;
            NSUInteger off = (NSUInteger)llround((total + t) * 44100) * 2, n = b.frameLength * 2;
            if (pcm.length < off + n) [pcm increaseLengthBy:off + n - pcm.length];
            memcpy((char *)pcm.mutableBytes + off, b.int16ChannelData[0], n);
            t += len[s][i] + GAP;
        }
        lasts[s] = t - GAP + TAIL;
        total += lasts[s];
    }
    NSUInteger end = (NSUInteger)(total * 44100) * 2;
    if (pcm.length < end) [pcm increaseLengthBy:end - pcm.length];
    return pcm;
}

static NSString *stamp(double t) { int ms = (int)llround(t * 1000); return [NSString stringWithFormat:@"%02d:%02d:%02d,%03d", ms / 3600000, ms / 60000 % 60, ms / 1000 % 60, ms % 1000]; }

static void save_png(NSString *f) {
    CGImageRef im = CGBitmapContextCreateImage(v);
    CGImageDestinationRef d = CGImageDestinationCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:f], CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(d, im, NULL);
    CGImageDestinationFinalize(d);
    CFRelease(d); CGImageRelease(im);
}

/* The picture that links to the video in the README. */
static void poster(void) {
    fill(BG, 1);
    CGContextFillRect(v, CGRectMake(0, 0, W, H));
    text("Install VitaPlay, step by step", W / 2, 110, BOLD, 58, INK, 1, 1);
    vita(180, 190, 1560, NONE, 0, ^{ app(A_PICTURE, 1); });
    double x = W / 2 + 132, y = 668;
    disc(x, y, 76, BLUE, 1);
    fill(BG, 1);
    CGContextMoveToPoint(v, x - 24, y - 40); CGContextAddLineToPoint(v, x + 44, y); CGContextAddLineToPoint(v, x - 24, y + 40);
    CGContextFillPath(v);
    char d[80];
    snprintf(d, sizeof d, "Video, %d min %02d s, with subtitles", (int)total / 60, (int)total % 60);
    text(d, W / 2, 1000, MED, 38, SOFT, 1, 1);
}

/* make_video <work folder> <out.mp4> <out.srt> [voice]     or     make_video <work folder> frames <folder> [voice] */
int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 4) return 2;
        bool stills = !strcmp(argv[2], "frames");
        NSString *dir = @(argv[1]), *voice = argc > 4 ? @(argv[4]) : @"Samantha";
        if (toile_debut()) return 3;
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRelease(ctx); /* the app's screens, larger */
        ctx = CGBitmapContextCreate(NULL, ECRAN_L * SCALE, ECRAN_H * SCALE, 8, 0, cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
        CGContextScaleCTM(ctx, SCALE, SCALE);
        CGImageSourceRef is = CGImageSourceCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:@"../../vitaplay/sce_sys/icon0.png"], NULL);
        icon = CGImageSourceCreateImageAtIndex(is, 0, NULL);
        if (!stills || ![[NSFileManager defaultManager] fileExistsAtPath:[dir stringByAppendingString:@"/00-0.wav"]]) narrate(dir, voice);
        NSMutableData *pcm = track(dir);
        printf("%d scenes, %.1f s\n", NS, total);
        CGBitmapInfo bi = (CGBitmapInfo)((uint32_t)kCGImageAlphaPremultipliedFirst | (uint32_t)kCGBitmapByteOrder32Little);
        if (stills) {
            v = CGBitmapContextCreate(NULL, W, H, 8, 0, cs, bi);
            CGContextTranslateCTM(v, 0, H); CGContextScaleCTM(v, 1, -1);
            poster();
            save_png([NSString stringWithFormat:@"%s/poster.png", argv[3]]);
            for (int s = 0; s < NS; s++) for (int i = 0; i < 6 && scenes[s].lines[i].caption; i++) {
                compose(start[s] + at[s][i] + len[s][i] - .05);
                save_png([NSString stringWithFormat:@"%s/%02d-%d.png", argv[3], s, i]);
            }
            return 0;
        }
        NSMutableString *srt = [NSMutableString new];
        int k = 0;
        for (int s = 0; s < NS; s++) for (int i = 0; i < 6 && scenes[s].lines[i].caption; i++)
            [srt appendFormat:@"%d\n%@ --> %@\n%s\n\n", ++k, stamp(start[s] + at[s][i]), stamp(start[s] + at[s][i] + len[s][i] + .2), scenes[s].lines[i].caption];
        [srt writeToFile:@(argv[3]) atomically:YES encoding:NSUTF8StringEncoding error:nil];

        NSURL *out = [NSURL fileURLWithPath:@(argv[2])];
        [[NSFileManager defaultManager] removeItemAtURL:out error:nil];
        AVAssetWriter *w = [AVAssetWriter assetWriterWithURL:out fileType:AVFileTypeMPEG4 error:nil];
        w.shouldOptimizeForNetworkUse = YES;
        AVAssetWriterInput *vi = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo outputSettings:@{AVVideoCodecKey: AVVideoCodecTypeH264, AVVideoWidthKey: @(W), AVVideoHeightKey: @(H),
            AVVideoColorPropertiesKey: @{AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2, AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2, AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2},
            AVVideoCompressionPropertiesKey: @{AVVideoAverageBitRateKey: @1500000, AVVideoMaxKeyFrameIntervalKey: @(FPS * 4), AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel, AVVideoExpectedSourceFrameRateKey: @(FPS)}}];
        AVAssetWriterInput *ai = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio outputSettings:@{AVFormatIDKey: @(kAudioFormatMPEG4AAC), AVSampleRateKey: @44100, AVNumberOfChannelsKey: @1, AVEncoderBitRateKey: @96000}];
        vi.expectsMediaDataInRealTime = ai.expectsMediaDataInRealTime = NO;
        AVAssetWriterInputPixelBufferAdaptor *ad = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput:vi sourcePixelBufferAttributes:@{(id)kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA), (id)kCVPixelBufferWidthKey: @(W), (id)kCVPixelBufferHeightKey: @(H)}];
        [w addInput:vi]; [w addInput:ai];
        if (![w startWriting]) { NSLog(@"%@", w.error); return 1; }
        [w startSessionAtSourceTime:kCMTimeZero];
        AudioStreamBasicDescription d = {44100, kAudioFormatLinearPCM, kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, 2, 1, 2, 1, 16, 0};
        CMAudioFormatDescriptionRef fd;
        CMAudioFormatDescriptionCreate(NULL, &d, 0, NULL, 0, NULL, NULL, &fd);
        __block size_t sent = 0;
        dispatch_semaphore_t done = dispatch_semaphore_create(0);
        [ai requestMediaDataWhenReadyOnQueue:dispatch_queue_create("audio", 0) usingBlock:^{
            while (ai.readyForMoreMediaData) {
                size_t n = MIN((size_t)44100, pcm.length / 2 - sent);
                if (!n) { [ai markAsFinished]; dispatch_semaphore_signal(done); return; }
                CMBlockBufferRef bb;
                CMBlockBufferCreateWithMemoryBlock(NULL, NULL, n * 2, NULL, NULL, 0, n * 2, kCMBlockBufferAssureMemoryNowFlag, &bb);
                CMBlockBufferReplaceDataBytes((const char *)pcm.bytes + sent * 2, bb, 0, n * 2);
                CMSampleBufferRef sb;
                CMAudioSampleBufferCreateReadyWithPacketDescriptions(NULL, bb, fd, n, CMTimeMake((int64_t)sent, 44100), NULL, &sb);
                [ai appendSampleBuffer:sb];
                CFRelease(sb); CFRelease(bb);
                sent += n;
            }
        }];
        int frames = (int)(total * FPS);
        for (int f = 0; f < frames; f++) @autoreleasepool {
            while (!vi.readyForMoreMediaData) usleep(1000);
            CVPixelBufferRef pb;
            CVPixelBufferPoolCreatePixelBuffer(NULL, ad.pixelBufferPool, &pb);
            CVPixelBufferLockBaseAddress(pb, 0);
            v = CGBitmapContextCreate(CVPixelBufferGetBaseAddress(pb), W, H, 8, CVPixelBufferGetBytesPerRow(pb), cs, bi);
            CGContextTranslateCTM(v, 0, H); CGContextScaleCTM(v, 1, -1);
            compose(f / (double)FPS);
            CGContextRelease(v);
            CVPixelBufferUnlockBaseAddress(pb, 0);
            [ad appendPixelBuffer:pb withPresentationTime:CMTimeMake(f, FPS)];
            CVPixelBufferRelease(pb);
        }
        [vi markAsFinished];
        dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
        [w finishWritingWithCompletionHandler:^{ dispatch_semaphore_signal(done); }];
        dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
        if (w.status != AVAssetWriterStatusCompleted) { NSLog(@"%@", w.error); return 1; }
        printf("%d frames written\n", frames);
    }
    return 0;
}
