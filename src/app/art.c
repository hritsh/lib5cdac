#include "art.h"
#include <math.h>
#include <string.h>

#define R CGRectMake
static void fill(CGContextRef c, CGFloat r, CGFloat g, CGFloat b, CGFloat a) { CGContextSetRGBFillColor(c, r, g, b, a); }
static void ink(CGContextRef c, CGFloat r, CGFloat g, CGFloat b, CGFloat a) { CGContextSetRGBStrokeColor(c, r, g, b, a); }
static CGFloat mix1(CGFloat a, CGFloat b, CGFloat t) { return a + (b - a) * t; }
static rgb mix(rgb a, rgb b, CGFloat t) { return (rgb){ mix1(a.r, b.r, t), mix1(a.g, b.g, t), mix1(a.b, b.b, t) }; }
static const rgb W = {1, 1, 1}, K = {0, 0, 0};
bool art_is_dark(rgb c) { return 0.3 * c.r + 0.59 * c.g + 0.11 * c.b < 0.4; }

static void round_path(CGContextRef c, CGRect r, CGFloat rad) {
    rad = fmin(rad, fmin(r.size.width, r.size.height) / 2);
    CGPathRef p = CGPathCreateWithRoundedRect(r, rad, rad, NULL); CGContextAddPath(c, p); CGPathRelease(p);
}
static void round_fill(CGContextRef c, CGRect r, CGFloat rad) { round_path(c, r, rad); CGContextFillPath(c); }
static void shade(CGContextRef c, CGRect r, CGFloat rad, rgb top, rgb bottom, CGFloat a1, CGFloat a2) {
    CGFloat v[8] = { top.r, top.g, top.b, a1, bottom.r, bottom.g, bottom.b, a2 }, at[2] = { 0, 1 };
    CGColorSpaceRef s = CGColorSpaceCreateDeviceRGB(); CGGradientRef g = CGGradientCreateWithColorComponents(s, v, at, 2);
    CGContextSaveGState(c); round_path(c, r, rad); CGContextClip(c);
    CGContextDrawLinearGradient(c, g, r.origin, CGPointMake(r.origin.x, CGRectGetMaxY(r)), 0);
    CGContextRestoreGState(c); CGGradientRelease(g); CGColorSpaceRelease(s);
}
static void cast_shadow(CGContextRef c, CGFloat dy, CGFloat blur, CGFloat a) {
    CGColorSpaceRef s = CGColorSpaceCreateDeviceRGB(); CGFloat v[4] = { 0, 0, 0, a }; CGColorRef k = CGColorCreate(s, v);
    CGFloat up = CGContextGetCTM(c).d, s1 = fabs(up);     // shadow offsets ignore the matrix
    CGContextSetShadowWithColor(c, CGSizeMake(0, (up < 0 ? -dy : dy) * s1), blur * s1, k); CGColorRelease(k); CGColorSpaceRelease(s);
}
static void inner_shadow(CGContextRef c, CGRect r, CGFloat rad, CGFloat dy, CGFloat blur, CGFloat a) {
    CGContextSaveGState(c); round_path(c, r, rad); CGContextClip(c);
    cast_shadow(c, dy, blur, a); fill(c, 0, 0, 0, 1);
    CGContextAddRect(c, CGRectInset(r, -40, -40)); round_path(c, r, rad); CGContextEOFillPath(c);
    CGContextRestoreGState(c);
}

void art_body(CGContextRef c, CGRect r, rgb s) {
    shade(c, r, 0, mix(s, W, 0.18), mix(s, K, 0.10), 1, 1);
    // Glossy polycarbonate: a broad sheen and dark, rounded edges.
    shade(c, R(0, 0, r.size.width, r.size.height * 0.42), 0, W, W, 0.28, 0.0);
    for (int i = 0; i < 7; i++) {
        ink(c, 0, 0, 0, 0.035); CGContextSetLineWidth(c, 2 + i * 2); round_path(c, CGRectInset(r, 0, 0), 10); CGContextStrokePath(c);
    }
    ink(c, 1, 1, 1, 0.5); CGContextSetLineWidth(c, 1); round_path(c, CGRectInset(r, 3, 3), 9); CGContextStrokePath(c);
}
void art_recess(CGContextRef c, CGRect r, CGFloat rad, rgb f) {
    fill(c, 1, 1, 1, 0.55); round_fill(c, CGRectOffset(r, 0, 1), rad);
    fill(c, 0, 0, 0, 0.35); round_fill(c, CGRectInset(r, -1, -1), rad + 1);
    shade(c, r, rad, mix(f, K, 0.25), mix(f, W, 0.06), 1, 1);
    inner_shadow(c, r, rad, 3, 6, 0.85);
}
void art_lcd(CGContextRef c, CGRect r) {
    art_recess(c, r, 7, (rgb){ 0.10, 0.11, 0.11 });
    CGRect g = CGRectInset(r, 4, 4);
    shade(c, g, 4, (rgb){ 0.66, 0.73, 0.55 }, (rgb){ 0.78, 0.83, 0.66 }, 1, 1);
    CGContextSaveGState(c); round_path(c, g, 4); CGContextClip(c);
    fill(c, 0.2, 0.3, 0.1, 0.045);
    for (CGFloat x = g.origin.x; x < CGRectGetMaxX(g); x += 2) CGContextFillRect(c, R(x, g.origin.y, 0.5, g.size.height));
    for (CGFloat y = g.origin.y; y < CGRectGetMaxY(g); y += 2) CGContextFillRect(c, R(g.origin.x, y, g.size.width, 0.5));
    CGContextMoveToPoint(c, CGRectGetMaxX(g) - 90, g.origin.y); CGContextAddLineToPoint(c, CGRectGetMaxX(g) - 30, g.origin.y);
    CGContextAddLineToPoint(c, CGRectGetMaxX(g) - 30 - g.size.height * 0.7, CGRectGetMaxY(g)); CGContextAddLineToPoint(c, CGRectGetMaxX(g) - 90 - g.size.height * 0.7, CGRectGetMaxY(g));
    fill(c, 1, 1, 1, 0.10); CGContextFillPath(c);
    CGContextRestoreGState(c);
    inner_shadow(c, g, 4, 2, 4, 0.45);
}
static void screw(CGContextRef c, CGFloat x, CGFloat y, CGFloat d) {
    shade(c, R(x - d / 2, y - d / 2, d, d), d / 2, (rgb){ 0.35, 0.35, 0.36 }, (rgb){ 0.75, 0.75, 0.76 }, 1, 1);
    ink(c, 0.12, 0.12, 0.12, 0.9); CGContextSetLineWidth(c, d * 0.16);
    CGContextMoveToPoint(c, x - d * 0.25, y - d * 0.25); CGContextAddLineToPoint(c, x + d * 0.25, y + d * 0.25);
    CGContextMoveToPoint(c, x + d * 0.25, y - d * 0.25); CGContextAddLineToPoint(c, x - d * 0.25, y + d * 0.25); CGContextStrokePath(c);
}
// Smoked shell, cream label with stripes, and a clear window. The window and the drive holes are
// left dark; tape and reels are separate layers that sit on top.
void art_cassette(CGContextRef c, CGRect r) {
    CGFloat k = r.size.width / 276;
    CGContextSaveGState(c); CGContextTranslateCTM(c, r.origin.x, r.origin.y); CGContextScaleCTM(c, k, k);
    CGRect s = R(0, 0, 276, 172);
    CGContextSaveGState(c); cast_shadow(c, 3, 6, 0.7); fill(c, 0.15, 0.15, 0.17, 1); round_fill(c, s, 9); CGContextRestoreGState(c);
    shade(c, s, 9, (rgb){ 0.30, 0.30, 0.33 }, (rgb){ 0.13, 0.13, 0.15 }, 1, 1);
    ink(c, 1, 1, 1, 0.22); CGContextSetLineWidth(c, 1); round_path(c, CGRectInset(s, 1, 1), 8); CGContextStrokePath(c);
    screw(c, 8, 8, 7); screw(c, 268, 8, 7); screw(c, 8, 164, 7); screw(c, 268, 164, 7);
    // label
    CGRect l = R(16, 10, 244, 122);
    shade(c, l, 6, (rgb){ 0.98, 0.96, 0.90 }, (rgb){ 0.92, 0.89, 0.81 }, 1, 1);
    CGContextSaveGState(c); round_path(c, l, 6); CGContextClip(c);
    static const rgb stripe[] = { { 0.93, 0.70, 0.22 }, { 0.90, 0.47, 0.16 }, { 0.80, 0.25, 0.18 }, { 0.45, 0.17, 0.24 } };
    for (int i = 0; i < 4; i++) { fill(c, stripe[i].r, stripe[i].g, stripe[i].b, 1); CGContextFillRect(c, R(16, 78 + i * 10, 244, 10)); }
    ink(c, 0.25, 0.35, 0.6, 0.35); CGContextSetLineWidth(c, 0.7);
    for (int i = 0; i < 2; i++) { CGContextMoveToPoint(c, 92, 37 + i * 22); CGContextAddLineToPoint(c, 250, 37 + i * 22); CGContextStrokePath(c); }
    CGContextRestoreGState(c);
    // tape window
    CGRect w = R(56, 74, 164, 48);
    fill(c, 0, 0, 0, 0.35); round_fill(c, CGRectInset(w, -2, -2), 12);
    shade(c, w, 10, (rgb){ 0.05, 0.05, 0.06 }, (rgb){ 0.16, 0.15, 0.15 }, 1, 1);
    // head block
    CGContextMoveToPoint(c, 52, 172); CGContextAddLineToPoint(c, 62, 139); CGContextAddLineToPoint(c, 214, 139); CGContextAddLineToPoint(c, 224, 172); CGContextClosePath(c);
    fill(c, 1, 1, 1, 0.07); CGContextFillPath(c);
    ink(c, 0, 0, 0, 0.5); CGContextSetLineWidth(c, 1);
    CGContextMoveToPoint(c, 52, 172); CGContextAddLineToPoint(c, 62, 139); CGContextAddLineToPoint(c, 214, 139); CGContextAddLineToPoint(c, 224, 172); CGContextStrokePath(c);
    const CGFloat hx[] = { 84, 110, 166, 192 };
    for (int i = 0; i < 4; i++) { CGFloat d = i == 0 || i == 3 ? 10 : 7; fill(c, 0.02, 0.02, 0.02, 1); round_fill(c, R(hx[i] - d / 2, 156 - d / 2, d, d), d / 2); }
    screw(c, 138, 151, 7);
    CGContextRestoreGState(c);
}
void art_reel(CGContextRef c, CGRect r) {
    CGFloat d = r.size.width, x = CGRectGetMidX(r), y = CGRectGetMidY(r);
    shade(c, r, d / 2, (rgb){ 0.97, 0.97, 0.95 }, (rgb){ 0.80, 0.80, 0.78 }, 1, 1);
    fill(c, 0.06, 0.06, 0.07, 1); round_fill(c, CGRectInset(r, d * 0.17, d * 0.17), d);
    fill(c, 0.93, 0.93, 0.91, 1);
    for (int i = 0; i < 6; i++) {
        CGContextSaveGState(c); CGContextTranslateCTM(c, x, y); CGContextRotateCTM(c, i * M_PI / 3);
        CGContextFillRect(c, R(-d * 0.045, -d * 0.36, d * 0.09, d * 0.17)); CGContextRestoreGState(c);
    }
    fill(c, 0.8, 0.3, 0.2, 1); round_fill(c, R(x - d * 0.04, r.origin.y + d * 0.045, d * 0.08, d * 0.08), d);   // a mark, so turning shows
}
void art_symbol(CGContextRef c, CGPoint m, CGFloat s, int sym) {
    CGFloat h = s / 2, x = m.x, y = m.y;
#define TRI(x0, x1) do { CGContextMoveToPoint(c, x0, y - h); CGContextAddLineToPoint(c, x1, y); CGContextAddLineToPoint(c, x0, y + h); CGContextClosePath(c); } while (0)
    switch (sym) {
        case SYM_PLAY:  TRI(x - h * 0.8, x + h); break;
        case SYM_PAUSE: CGContextAddRect(c, R(x - h * 0.8, y - h, h * 0.55, s)); CGContextAddRect(c, R(x + h * 0.25, y - h, h * 0.55, s)); break;
        case SYM_NEXT:  TRI(x - h * 1.3, x); TRI(x, x + h * 1.3); CGContextAddRect(c, R(x + h * 1.3, y - h, h * 0.3, s)); break;
        case SYM_PREV:  TRI(x + h * 1.3, x); TRI(x, x - h * 1.3); CGContextAddRect(c, R(x - h * 1.6, y - h, h * 0.3, s)); break;
        case SYM_EJECT: CGContextMoveToPoint(c, x - h * 1.1, y + h * 0.2); CGContextAddLineToPoint(c, x, y - h); CGContextAddLineToPoint(c, x + h * 1.1, y + h * 0.2); CGContextClosePath(c);
                        CGContextAddRect(c, R(x - h * 1.1, y + h * 0.5, h * 2.2, h * 0.45)); break;
        case SYM_LEFT:  TRI(x + h * 0.8, x - h); break;
        case SYM_RIGHT: TRI(x - h * 0.8, x + h); break;
        default: return;
    }
    CGContextFillPath(c);
}
void art_key(CGContextRef c, CGRect r, rgb f, bool down, int sym, rgb k) {
    CGFloat lip = down ? 1 : 4, rad = 6;
    fill(c, 0, 0, 0, 0.55); round_fill(c, CGRectInset(r, -1, -1), rad + 1);
    rgb side = mix(f, K, 0.45); fill(c, side.r, side.g, side.b, 1); round_fill(c, r, rad);
    CGRect t = R(r.origin.x, r.origin.y + (down ? 3 : 0), r.size.width, r.size.height - lip - (down ? 2 : 0));
    shade(c, t, rad, mix(f, W, down ? 0.02 : 0.35), mix(f, K, down ? 0.18 : 0.08), 1, 1);
    ink(c, 1, 1, 1, down ? 0.15 : 0.6); CGContextSetLineWidth(c, 1); round_path(c, CGRectInset(t, 1, 1), rad - 1); CGContextStrokePath(c);
    if (down) inner_shadow(c, t, rad, 2, 5, 0.5);
    if (!sym) return;
    CGPoint m = CGPointMake(CGRectGetMidX(t), CGRectGetMidY(t));
    fill(c, 1, 1, 1, art_is_dark(f) ? 0.12 : 0.7); art_symbol(c, CGPointMake(m.x, m.y + 1), 14, sym);
    fill(c, k.r, k.g, k.b, 1); art_symbol(c, m, 14, sym);
}
void art_fader(CGContextRef c, CGRect r) {
    CGContextSaveGState(c); cast_shadow(c, 3, 4, 0.6); fill(c, 0.3, 0.3, 0.3, 1); round_fill(c, r, 3); CGContextRestoreGState(c);
    CGFloat h = r.size.height;
    shade(c, r, 3, (rgb){ 0.95, 0.95, 0.96 }, (rgb){ 0.52, 0.52, 0.55 }, 1, 1);
    for (int i = 0; i < 5; i++) { fill(c, 0, 0, 0, 0.18); CGContextFillRect(c, R(r.origin.x + 2, r.origin.y + h * (0.16 + 0.17 * i), r.size.width - 4, 1)); }
    fill(c, 0.90, 0.35, 0.12, 1); CGContextFillRect(c, R(r.origin.x + 2, CGRectGetMidY(r) - 1, r.size.width - 4, 2));
}
void art_led(CGContextRef c, CGRect r, rgb k, bool on) {
    fill(c, 0, 0, 0, 0.5); round_fill(c, CGRectInset(r, -1.5, -1.5), 99);
    rgb a = on ? mix(k, W, 0.45) : mix(k, K, 0.72), b = on ? k : mix(k, K, 0.82);
    shade(c, r, 99, a, b, 1, 1);
    fill(c, 1, 1, 1, on ? 0.75 : 0.25); round_fill(c, R(r.origin.x + r.size.width * 0.25, r.origin.y + r.size.height * 0.15, r.size.width * 0.35, r.size.height * 0.25), 99);
}
void art_meter(CGContextRef c, CGRect r, int n, bool lit) {
    CGFloat w = r.size.width / n;
    for (int i = 0; i < n; i++) {
        rgb k = i >= n - 2 ? (rgb){ 1, 0.23, 0.15 } : i >= n - 5 ? (rgb){ 1, 0.72, 0.1 } : (rgb){ 0.35, 0.95, 0.35 };
        if (!lit) k = mix(k, K, 0.82);
        fill(c, k.r, k.g, k.b, 1); round_fill(c, R(r.origin.x + i * w + 1, r.origin.y, w - 2, r.size.height), 1.5);
        if (lit) { fill(c, 1, 1, 1, 0.35); CGContextFillRect(c, R(r.origin.x + i * w + 2, r.origin.y + 1, w - 4, 1.5)); }
    }
}
void art_digits(CGContextRef c, CGPoint at, CGFloat h, const char *s) {
    static const unsigned char on[] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };
    CGFloat w = h * 0.52, t = h * 0.13, x = at.x, y = at.y, g = t * 0.18, m = h / 2;
    CGContextSaveGState(c); CGContextConcatCTM(c, CGAffineTransformMake(1, 0, -0.08, 1, y * 0.08, 0));       // slant
    for (; *s; s++) {
        if (*s == ':') { CGContextFillRect(c, R(x + t * 0.4, y + h * 0.28, t, t)); CGContextFillRect(c, R(x + t * 0.4, y + h * 0.64, t, t)); x += t * 2.4; continue; }
        unsigned char b = *s >= '0' && *s <= '9' ? on[*s - '0'] : *s == '-' ? 0x40 : 0;
        CGRect seg[7] = { R(x + t + g, y, w - 2 * t - 2 * g, t), R(x + w - t, y + t / 2 + g, t, m - t / 2 - 2 * g), R(x + w - t, y + m + g, t, m - t / 2 - 2 * g), R(x + t + g, y + h - t, w - 2 * t - 2 * g, t),
            R(x, y + m + g, t, m - t / 2 - 2 * g), R(x, y + t / 2 + g, t, m - t / 2 - 2 * g), R(x + t + g, y + m - t / 2, w - 2 * t - 2 * g, t) };
        for (int i = 0; i < 7; i++) if (b & (1 << i)) round_fill(c, seg[i], t * 0.35);
        x += w + t * 0.9;
    }
    CGContextRestoreGState(c);
}
void art_icon(CGContextRef c, CGFloat s) {
    CGRect r = R(0, 0, s, s);
    shade(c, r, 0, (rgb){ 0.99, 0.55, 0.20 }, (rgb){ 0.85, 0.22, 0.20 }, 1, 1);
    shade(c, R(0, 0, s, s / 2), 0, W, W, 0.30, 0.02);
    CGRect k = R(s * 0.09, s * 0.244, s * 0.82, s * 0.511);
    art_cassette(c, k);
    CGFloat u = k.size.width / 276, d = 40 * u;
    for (int i = 0; i < 2; i++) art_reel(c, R(k.origin.x + (i ? 188 : 88) * u - d / 2, k.origin.y + 98 * u - d / 2, d, d));
}
