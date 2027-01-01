/* Same drawing as toile_vita.c, but into a PNG picture. Uses the Vita's fonts if you copy them from
 * your own console (they belong to Sony, so they are not in this repository), or else Helvetica. */
#import <Foundation/Foundation.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>

#include <math.h>

#include "../../src/toile.h"

static const struct { int gras; double taille; } styles[NB_TXT] = {
    [TXT_TITRE] = {1, 31}, [TXT_SOUS_TITRE] = {1, 25}, [TXT_NORMAL] = {0, 23},
    [TXT_GRAS] = {1, 21},  [TXT_PETIT] = {0, 18},      [TXT_MINI] = {0, 15},
};
static CTFontRef polices[NB_TXT];
static CGContextRef ctx;
int debordements; /* texts that run off the screen */

int toile_debut(void) {
    const char *dossier = getenv("POLICES");
    CGFontRef f[2];
    for (int i = 0; i < 2; i++) {
        char chemin[1024];
        snprintf(chemin, sizeof(chemin), "%s/%s", dossier ? dossier : ".", i ? "ltn4.pvf" : "ltn0.pvf");
        NSData *d = [NSData dataWithContentsOfFile:@(chemin)];
        if (d) {
            CGDataProviderRef p = CGDataProviderCreateWithCFData((__bridge CFDataRef)d);
            f[i] = CGFontCreateWithDataProvider(p);
        } else {
            fprintf(stderr, "%s not found: using Helvetica, widths will differ from the Vita\n", chemin);
            f[i] = CGFontCreateWithFontName(i ? CFSTR("Helvetica-Bold") : CFSTR("Helvetica"));
        }
        if (!f[i]) return -1;
    }
    for (int i = 0; i < NB_TXT; i++)
        polices[i] = CTFontCreateWithGraphicsFont(f[styles[i].gras], styles[i].taille, NULL, NULL);
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    ctx = CGBitmapContextCreate(NULL, ECRAN_L, ECRAN_H, 8, 0, cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    return ctx ? 0 : -1;
}

static void couleur(uint32_t c) {
    CGContextSetRGBFillColor(ctx, (c & 255) / 255.0, (c >> 8 & 255) / 255.0, (c >> 16 & 255) / 255.0,
                             (c >> 24) / 255.0);
}
void toile_rect(float x, float y, float l, float h, uint32_t c) {
    couleur(c);
    CGContextFillRect(ctx, CGRectMake(x, ECRAN_H - y - h, l, h));
}
void toile_disque(float x, float y, float r, uint32_t c) {
    couleur(c);
    CGContextFillEllipseInRect(ctx, CGRectMake(x - r, ECRAN_H - y - r, 2 * r, 2 * r));
}
void toile_trait(float x0, float y0, float x1, float y1, float e, uint32_t c) {
    float dx = x1 - x0, dy = y1 - y0, n = sqrtf(dx * dx + dy * dy);
    if (n <= 0) return;
    dx *= e / (2 * n);
    dy *= e / (2 * n);
    couleur(c);
    CGContextMoveToPoint(ctx, x0 - dy, ECRAN_H - (y0 + dx));
    CGContextAddLineToPoint(ctx, x0 + dy, ECRAN_H - (y0 - dx));
    CGContextAddLineToPoint(ctx, x1 + dy, ECRAN_H - (y1 - dx));
    CGContextAddLineToPoint(ctx, x1 - dy, ECRAN_H - (y1 + dx));
    CGContextFillPath(ctx);
}

/* Advances rounded letter by letter, like the Vita's library. */
static int ecrire(texte_style s, int x, int y, uint32_t c, const char *t, int dessiner) {
    NSString *n = [NSString stringWithUTF8String:t];
    int depart = x;
    if (dessiner) couleur(c);
    for (NSUInteger i = 0; i < n.length; i++) {
        UniChar u = [n characterAtIndex:i];
        CGGlyph g = 0;
        if (!CTFontGetGlyphsForCharacters(polices[s], &u, &g, 1))
            fprintf(stderr, "MISSING LETTER U+%04X dans \"%s\"\n", u, t);
        CGSize a;
        CTFontGetAdvancesForGlyphs(polices[s], kCTFontOrientationDefault, &g, &a, 1);
        if (dessiner) {
            CGPoint p = CGPointMake(x, ECRAN_H - y);
            CTFontDrawGlyphs(polices[s], &g, &p, 1, ctx);
        }
        x += (int)lround(a.width);
    }
    return x - depart;
}
/* English version: spots a text left in French (accent, or a common little word). */
int oublis;
static void cherche_francais(const char *t) {
#ifdef ANGLAIS
    static const char *mots[] = {" la ", " le ", " les ", " de ", " du ", " est ", " sur ", " par ", " et ", " : "};
    bool fr = false;
    for (const unsigned char *p = (const unsigned char *)t; *p; p++) {
        if (*p < 0x80) continue;
        if (p[0] == 0xe2 && p[1] == 0x80 && p[2] == 0x99) p += 2; /* the apostrophe */
        else fr = true;
    }
    char phrase[600];
    snprintf(phrase, sizeof(phrase), " %s ", t);
    for (unsigned i = 0; i < sizeof(mots) / sizeof(mots[0]); i++) fr |= strcasestr(phrase, mots[i]) != NULL;
    if (fr) { oublis++; fprintf(stderr, "LEFT IN FRENCH: \"%s\"\n", t); }
#else
    (void)t;
#endif
}
void toile_texte(texte_style s, int x, int y, uint32_t c, const char *t) {
    cherche_francais(t);
    int l = ecrire(s, x, y, c, t, 1);
    if (x < 0 || x + l > ECRAN_L - 20 || y > ECRAN_H) {
        debordements++;
        fprintf(stderr, "OVERFLOWS by %d px: \"%s\"\n", x + l - (ECRAN_L - 20), t);
    }
}
int toile_largeur(texte_style s, const char *t) { return ecrire(s, 0, 0, 0, t, 0); }

int toile_enregistrer(const char *chemin) {
    CGImageRef im = CGBitmapContextCreateImage(ctx);
    NSURL *u = [NSURL fileURLWithPath:@(chemin)];
    CGImageDestinationRef d = CGImageDestinationCreateWithURL((__bridge CFURLRef)u, CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(d, im, NULL);
    int ok = CGImageDestinationFinalize(d);
    CFRelease(d);
    CGImageRelease(im);
    return ok ? 0 : -1;
}

/* Several screens on one sheet, to proofread them at a glance. */
int toile_planche(const char *chemin, const char **images, int nb, int colonnes) {
    int l = 720, h = 408, m = 16, lignes = (nb + colonnes - 1) / colonnes;
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef p = CGBitmapContextCreate(NULL, colonnes * (l + m) + m, lignes * (h + m) + m, 8, 0, cs,
                                           (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGContextSetRGBFillColor(p, 0.45, 0.45, 0.47, 1);
    CGContextFillRect(p, CGRectMake(0, 0, CGBitmapContextGetWidth(p), CGBitmapContextGetHeight(p)));
    for (int i = 0; i < nb; i++) {
        CGImageSourceRef s = CGImageSourceCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:@(images[i])], NULL);
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
        int c = i % colonnes, r = i / colonnes;
        CGContextDrawImage(p, CGRectMake(m + c * (l + m), m + (lignes - 1 - r) * (h + m), l, h), im);
        CGImageRelease(im);
        CFRelease(s);
    }
    CGContextRef garde = ctx;
    ctx = p;
    int rc = toile_enregistrer(chemin);
    ctx = garde;
    return rc;
}
