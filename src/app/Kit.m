#import "Kit.h"

UIImage *Picture(CGSize size, BOOL opaque, Paint paint) {
    UIGraphicsBeginImageContextWithOptions(size, opaque, 0);
    paint(UIGraphicsGetCurrentContext(), (CGRect){ CGPointZero, size });
    UIImage *i = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return i;
}
UIImageView *Panel(CGRect f, Paint paint) {              // room around the edge for highlights
    CGRect o = CGRectInset(f, -3, -3);
    UIImageView *v = [[UIImageView alloc] initWithFrame:o];
    v.image = Picture(o.size, NO, ^(CGContextRef c, CGRect r) { paint(c, CGRectInset(r, 3, 3)); });
    return v;
}
UILabel *Text(CGRect f, NSString *font, CGFloat size, UIColor *color, NSTextAlignment a) {
    UILabel *l = [[UILabel alloc] initWithFrame:f];
    l.font = [UIFont fontWithName:font size:size] ?: [UIFont systemFontOfSize:size];
    l.textColor = color; l.textAlignment = a; l.lineBreakMode = NSLineBreakByTruncatingTail;
    return l;
}
UIColor *LCDInk(void) { return [UIColor colorWithRed:0.10 green:0.15 blue:0.10 alpha:0.88]; }

@interface UIDevice (Private) - (id)_deviceInfoForKey:(NSString *)k; @end
@implementation Shell
static const struct { const char *name; rgb c; } shells[] = {
    { "WHITE", { 0.95, 0.95, 0.96 } }, { "PINK", { 0.98, 0.44, 0.44 } }, { "YELLOW", { 0.97, 0.89, 0.44 } },
    { "BLUE", { 0.36, 0.73, 0.89 } }, { "GREEN", { 0.63, 0.90, 0.50 } }, { "GRAPHITE", { 0.22, 0.23, 0.25 } } };
#define NSHELLS 6
+ (int)index {
    NSNumber *n = [[NSUserDefaults standardUserDefaults] objectForKey:@"shell"];
    if (n) return n.intValue % NSHELLS;
    NSString *hex = nil;                                  // first run: match the phone
    if ([UIDevice.currentDevice respondsToSelector:@selector(_deviceInfoForKey:)]) hex = [UIDevice.currentDevice _deviceInfoForKey:@"DeviceEnclosureColor"];
    unsigned v; int best = 0; double low = 9;
    if (![hex isKindOfClass:[NSString class]] || sscanf(hex.UTF8String, "#%x", &v) != 1) return 0;
    for (int i = 0; i < NSHELLS; i++) {
        double r = ((v >> 16) & 255) / 255.0 - shells[i].c.r, g = ((v >> 8) & 255) / 255.0 - shells[i].c.g, b = (v & 255) / 255.0 - shells[i].c.b, d = r * r + g * g + b * b;
        if (d < low) { low = d; best = i; }
    }
    return best;
}
+ (rgb)color { return shells[[self index]].c; }
+ (NSString *)name { return @(shells[[self index]].name); }
+ (rgb)ink { return art_is_dark([self color]) ? (rgb){ 0.92, 0.92, 0.93 } : (rgb){ 0.16, 0.16, 0.18 }; }
+ (rgb)key { return art_is_dark([self color]) ? (rgb){ 0.30, 0.31, 0.33 } : (rgb){ 0.87, 0.87, 0.89 }; }
+ (void)next { [[NSUserDefaults standardUserDefaults] setObject:@(([self index] + 1) % NSHELLS) forKey:@"shell"]; }
@end

@implementation Key { int symbol; NSString *title; BOOL accent; void (^action)(void); }
+ (instancetype)make:(int)s title:(NSString *)t frame:(CGRect)f accent:(BOOL)a action:(void (^)(void))act {
    Key *k = [self buttonWithType:UIButtonTypeCustom];
    k.frame = CGRectInset(f, -2, -2); k->symbol = s; k->title = t; k->accent = a; k->action = act;
    k.adjustsImageWhenHighlighted = NO; k.exclusiveTouch = YES;
    if (t) {
        k.titleLabel.font = [UIFont fontWithName:@"HelveticaNeue-CondensedBold" size:14];
        [k setTitle:t forState:UIControlStateNormal];
        k.titleEdgeInsets = UIEdgeInsetsMake(-3, 0, 0, 0);
    }
    [k addTarget:k action:@selector(tap) forControlEvents:UIControlEventTouchUpInside];
    [k repaint];
    return k;
}
+ (instancetype)symbol:(int)s frame:(CGRect)f accent:(BOOL)a action:(void (^)(void))act { return [self make:s title:nil frame:f accent:a action:act]; }
+ (instancetype)title:(NSString *)t frame:(CGRect)f accent:(BOOL)a action:(void (^)(void))act { return [self make:0 title:t frame:f accent:a action:act]; }
- (void)tap { if (action) action(); }
- (void)repaint {
    rgb face = accent ? (rgb){ 0.92, 0.42, 0.16 } : [Shell key], ink = accent ? (rgb){ 1, 1, 1 } : [Shell ink];
    for (int down = 0; down < 2; down++) {
        UIImage *i = Picture(self.bounds.size, NO, ^(CGContextRef c, CGRect r) { art_key(c, CGRectInset(r, 2, 2), face, down, self->symbol, ink); });
        for (NSNumber *s in down ? @[@(UIControlStateHighlighted), @(UIControlStateSelected), @(UIControlStateSelected | UIControlStateHighlighted)] : @[@(UIControlStateNormal)])
            [self setBackgroundImage:i forState:s.unsignedIntegerValue];
    }
    [self setTitleColor:[UIColor colorWithRed:ink.r green:ink.g blue:ink.b alpha:1] forState:UIControlStateNormal];
}
- (void)setLatched:(BOOL)l { self.selected = l; }
- (BOOL)latched { return self.selected; }
@end

@implementation Toggle { UIImageView *thumb; }
- (instancetype)initWithFrame:(CGRect)f {
    if ((self = [super initWithFrame:f])) {
        UIImageView *b = Panel(self.bounds, ^(CGContextRef c, CGRect r) { art_recess(c, r, 5, (rgb){ 0.16, 0.16, 0.17 }); });
        [self addSubview:b];
        CGFloat w = f.size.width / 2;
        thumb = Panel(CGRectMake(2, 2, w, f.size.height - 4), ^(CGContextRef c, CGRect r) { art_key(c, r, (rgb){ 0.80, 0.80, 0.82 }, false, SYM_NONE, (rgb){ 0, 0, 0 }); });
        [self addSubview:thumb];
    }
    return self;
}
- (void)setOn:(BOOL)on {
    _on = on;
    CGRect f = thumb.frame; f.origin.x = on ? self.bounds.size.width / 2 - 5 : -1;
    [UIView animateWithDuration:0.12 animations:^{ self->thumb.frame = f; }];
}
- (void)endTrackingWithTouch:(UITouch *)t withEvent:(UIEvent *)e {
    if (!CGRectContainsPoint(CGRectInset(self.bounds, -30, -30), [t locationInView:self])) return;
    self.on = !self.on; [self sendActionsForControlEvents:UIControlEventValueChanged];
}
- (UIView *)hitTest:(CGPoint)p withEvent:(UIEvent *)e { return CGRectContainsPoint(CGRectInset(self.bounds, -10, -12), p) && self.userInteractionEnabled ? self : nil; }
@end

@implementation Digits
- (instancetype)initWithFrame:(CGRect)f { if ((self = [super initWithFrame:f])) { self.opaque = NO; self.userInteractionEnabled = NO; } return self; }
- (void)setText:(NSString *)t { if ([t isEqual:_text]) return; _text = [t copy]; [self setNeedsDisplay]; }
- (void)drawRect:(CGRect)r {
    CGContextRef c = UIGraphicsGetCurrentContext();
    [LCDInk() setFill]; art_digits(c, CGPointMake(2, 1), self.bounds.size.height - 2, _text.UTF8String ?: "");
}
@end
