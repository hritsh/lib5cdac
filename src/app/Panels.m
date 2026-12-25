#import "Panels.h"
#import "Daemon.h"
#import "Presets.h"
#include "../core/pr_eq.h"

static UIColor *color(rgb c) { return [UIColor colorWithRed:c.r green:c.g blue:c.b alpha:1]; }
static UIViewController *top(void) { return UIApplication.sharedApplication.keyWindow.rootViewController; }

@implementation Drawer
- (instancetype)initWithTitle:(NSString *)title {
    if ((self = [super initWithFrame:CGRectMake(0, 0, 320, 568)])) {
        self.layer.contents = (id)Picture(self.bounds.size, YES, ^(CGContextRef c, CGRect r) { art_body(c, r, [Shell color]); }).CGImage;
        UILabel *l = Text(CGRectMake(16, 14, 200, 30), @"HelveticaNeue-CondensedBlack", 22, color([Shell ink]), NSTextAlignmentLeft);
        l.text = title; [self addSubview:l];
        __weak Drawer *me = self;
        [self addSubview:[Key title:@"DONE" frame:CGRectMake(240, 12, 66, 34) accent:NO action:^{ [me hide]; }]];
    }
    return self;
}
- (void)refresh {}
- (void)show:(UIView *)on {
    _shown = YES; [self refresh]; [on addSubview:self];
    self.transform = CGAffineTransformMakeTranslation(0, 568);
    [UIView animateWithDuration:0.28 delay:0 options:UIViewAnimationOptionCurveEaseOut animations:^{ self.transform = CGAffineTransformIdentity; } completion:nil];
}
- (void)hide {
    if (!_shown) return;
    _shown = NO;
    [UIView animateWithDuration:0.24 delay:0 options:UIViewAnimationOptionCurveEaseIn animations:^{ self.transform = CGAffineTransformMakeTranslation(0, 568); } completion:^(BOOL f) { if (!self->_shown) [self removeFromSuperview]; }];
}
@end

// ---- equaliser ----
@interface Curve : UIView @end
@implementation Curve
- (void)drawRect:(CGRect)r {
    CGContextRef c = UIGraphicsGetCurrentContext(); CGFloat w = r.size.width, h = r.size.height;
    pr_eq e = {0}; pr_eq_band b[10]; NSArray *g = [Presets gains];
    for (int i = 0; i < 10; i++) b[i] = (pr_eq_band){ EQBands[i], [Presets enabled] ? [g[(NSUInteger)i] floatValue] : 0, 1.41f };
    pr_eq_set(&e, b, 10, 44100);
    CGContextSetRGBStrokeColor(c, 0.1, 0.15, 0.1, 0.18); CGContextSetLineWidth(c, 0.5);
    for (int i = -1; i <= 1; i++) { CGContextMoveToPoint(c, 0, h * (0.5 - i * 0.375)); CGContextAddLineToPoint(c, w, h * (0.5 - i * 0.375)); }
    for (int i = 0; i < 10; i++) { CGFloat x = w * (log10(EQBands[i] / 20) / 3); CGContextMoveToPoint(c, x, 0); CGContextAddLineToPoint(c, x, h); }
    CGContextStrokePath(c);
    double lift = -20 * log10(e.pre);
    for (int x = 0; x <= (int)w; x += 2) {
        double db = pr_eq_response_db(&e, 20 * pow(1000, x / w), 44100) + lift;
        CGFloat y = h * (0.5 - db / 32); if (x) CGContextAddLineToPoint(c, x, y); else CGContextMoveToPoint(c, x, y);
    }
    CGContextSetRGBStrokeColor(c, 0.1, 0.15, 0.1, 0.9); CGContextSetLineWidth(c, 2); CGContextStrokePath(c);
}
@end

@interface Faders : UIView @property (nonatomic, copy) void (^changed)(int band, float db); - (void)refresh; @end
@implementation Faders { NSMutableArray<UIImageView *> *caps; int grabbed; }
#define TRAVEL 180.0
- (instancetype)initWithFrame:(CGRect)f {
    if ((self = [super initWithFrame:f])) {
        rgb k = [Shell ink];
        self.layer.contents = (id)Picture(f.size, NO, ^(CGContextRef c, CGRect r) {
            for (int i = 0; i < 10; i++) {
                CGFloat x = 14.6 + i * 29.2;
                CGContextSetRGBFillColor(c, k.r, k.g, k.b, 0.35);
                for (int t = -4; t <= 4; t++) CGContextFillRect(c, CGRectMake(x - (t ? 8 : 11), 16 + TRAVEL / 2 + t * TRAVEL / 8 - 0.5, t ? 16 : 22, 1));
                art_recess(c, CGRectMake(x - 2.5, 10, 5, TRAVEL + 12), 2.5, (rgb){ 0.08, 0.08, 0.08 });
            }
        }).CGImage;
        caps = [NSMutableArray array];
        UIImage *cap = Picture(CGSizeMake(44, 60), NO, ^(CGContextRef c, CGRect r) { art_fader(c, CGRectMake(10, 13, 24, 34)); });
        for (int i = 0; i < 10; i++) {
            UIImageView *v = [[UIImageView alloc] initWithImage:cap]; [self addSubview:v]; [caps addObject:v];
            UILabel *l = Text(CGRectMake(i * 29.2, TRAVEL + 28, 29.2, 14), @"HelveticaNeue-CondensedBold", 11, color(k), NSTextAlignmentCenter);
            l.text = EQBands[i] < 1000 ? [NSString stringWithFormat:@"%.0f", EQBands[i]] : [NSString stringWithFormat:@"%.0fK", EQBands[i] / 1000];
            [self addSubview:l];
        }
        [self refresh];
    }
    return self;
}
- (void)refresh {
    NSArray *g = [Presets gains];
    for (int i = 0; i < 10; i++) caps[(NSUInteger)i].center = CGPointMake(14.6 + i * 29.2, 17 + TRAVEL * (0.5 - [g[(NSUInteger)i] doubleValue] / 24));
}
- (void)move:(UITouch *)t {
    float db = (float)((0.5 - ([t locationInView:self].y - 16) / TRAVEL) * 24);
    db = fminf(12, fmaxf(-12, db)); if (fabsf(db) < 0.7f) db = 0;                 // catches at the centre
    self.changed(grabbed, db);
}
- (void)touchesBegan:(NSSet *)s withEvent:(UIEvent *)e { UITouch *t = s.anyObject; grabbed = (int)fmin(9, fmax(0, [t locationInView:self].x / 29.2)); [self move:t]; }
- (void)touchesMoved:(NSSet *)s withEvent:(UIEvent *)e { [self move:s.anyObject]; }
@end

@implementation EQDrawer { UILabel *name, *note; Curve *curve; Faders *faders; Key *save, *power; BOOL sending; }
- (instancetype)init {
    if ((self = [super initWithTitle:@"EQUALISER"])) {
        [self addSubview:Panel(CGRectMake(14, 58, 292, 126), ^(CGContextRef c, CGRect r) { art_lcd(c, r); })];
        name = Text(CGRectMake(26, 66, 180, 20), @"Menlo-Bold", 15, LCDInk(), NSTextAlignmentLeft); [self addSubview:name];
        note = Text(CGRectMake(206, 66, 88, 20), @"Menlo-Bold", 10, LCDInk(), NSTextAlignmentRight); [self addSubview:note];
        curve = [[Curve alloc] initWithFrame:CGRectMake(24, 90, 272, 84)]; curve.opaque = NO; [self addSubview:curve];
        __weak EQDrawer *me = self;
        [self addSubview:[Key symbol:SYM_LEFT frame:CGRectMake(14, 198, 52, 42) accent:NO action:^{ [me step:-1]; }]];
        [self addSubview:[Key symbol:SYM_RIGHT frame:CGRectMake(70, 198, 52, 42) accent:NO action:^{ [me step:1]; }]];
        save = [Key title:@"SAVE" frame:CGRectMake(134, 198, 84, 42) accent:NO action:^{ [me save]; }]; [self addSubview:save];
        power = [Key title:@"EQ ON" frame:CGRectMake(222, 198, 84, 42) accent:YES action:^{ [Presets setEnabled:![Presets enabled]]; [me apply]; }]; [self addSubview:power];
        faders = [[Faders alloc] initWithFrame:CGRectMake(14, 262, 292, 226)]; [self addSubview:faders];
        faders.changed = ^(int i, float db) { [Presets setGain:db band:i]; [Presets setEnabled:YES]; [me apply]; };
        UILabel *l = Text(CGRectMake(14, 508, 292, 32), @"HelveticaNeue-CondensedBold", 11, color([Shell ink]), NSTextAlignmentCenter);
        l.numberOfLines = 2; l.alpha = 0.6; l.text = @"Boosts lower the overall level so nothing distorts.\nHold SAVE to delete one of your presets."; [self addSubview:l];
        [save addGestureRecognizer:[[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(held:)]];
    }
    return self;
}
- (void)refresh {
    name.text = [Presets name]; [curve setNeedsDisplay]; [faders refresh];
    power.latched = [Presets enabled]; [power setTitle:[Presets enabled] ? @"EQ ON" : @"EQ OFF" forState:UIControlStateNormal];
    pr_eq e = {0}; pr_eq_band b[10]; for (int i = 0; i < 10; i++) b[i] = (pr_eq_band){ EQBands[i], [[Presets gains][(NSUInteger)i] floatValue], 1.41f };
    pr_eq_set(&e, b, 10, 44100);
    note.text = [Presets enabled] ? [NSString stringWithFormat:@"LEVEL %d dB", (int)lround(20 * log10(e.pre))] : @"BYPASS";
}
- (void)apply {
    [self refresh];
    if (sending) return;                                  // at most ten updates a second while dragging
    sending = YES;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{ self->sending = NO; [[Daemon shared] send:[Presets command]]; });
}
- (void)step:(int)d {
    NSArray *a = [Presets all]; NSInteger n = (NSInteger)a.count, at = d > 0 ? -1 : 0;
    for (NSInteger i = 0; i < n; i++) if ([a[(NSUInteger)i][@"n"] isEqual:[Presets name]]) at = i;
    [Presets select:a[(NSUInteger)((at + d + n) % n)][@"n"]]; [self apply];
}
- (void)save {
    UIAlertController *a = [UIAlertController alertControllerWithTitle:@"Save preset" message:nil preferredStyle:UIAlertControllerStyleAlert];
    [a addTextFieldWithConfigurationHandler:^(UITextField *t) { t.placeholder = @"Name"; t.autocapitalizationType = UITextAutocapitalizationTypeAllCharacters; if ([Presets isOwn:[Presets name]]) t.text = [Presets name]; }];
    [a addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    [a addAction:[UIAlertAction actionWithTitle:@"Save" style:UIAlertActionStyleDefault handler:^(UIAlertAction *x) { [Presets saveAs:a.textFields[0].text ?: @""]; [self refresh]; }]];
    [top() presentViewController:a animated:YES completion:nil];
}
- (void)held:(UIGestureRecognizer *)g {
    NSString *n = [Presets name];
    if (g.state != UIGestureRecognizerStateBegan || ![Presets isOwn:n]) return;
    UIAlertController *a = [UIAlertController alertControllerWithTitle:[NSString stringWithFormat:@"Delete %@?", n] message:nil preferredStyle:UIAlertControllerStyleAlert];
    [a addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    [a addAction:[UIAlertAction actionWithTitle:@"Delete" style:UIAlertActionStyleDestructive handler:^(UIAlertAction *x) { [Presets remove:n]; [self apply]; }]];
    [top() presentViewController:a animated:YES completion:nil];
}
@end

// ---- sources ----
@interface SourceDrawer () <UITableViewDataSource, UITableViewDelegate> @end
@implementation SourceDrawer { UITableView *table; UILabel *head, *foot; Key *pair, *cut; NSTimer *timer; NSTimeInterval until; }
- (instancetype)init {
    if ((self = [super initWithTitle:@"SOURCES"])) {
        [self addSubview:Panel(CGRectMake(14, 58, 292, 336), ^(CGContextRef c, CGRect r) { art_lcd(c, r); })];
        head = Text(CGRectMake(26, 66, 268, 18), @"Menlo-Bold", 12, LCDInk(), NSTextAlignmentLeft); [self addSubview:head];
        table = [[UITableView alloc] initWithFrame:CGRectMake(20, 90, 280, 296)];
        table.backgroundColor = UIColor.clearColor; table.separatorColor = [LCDInk() colorWithAlphaComponent:0.25]; table.rowHeight = 46;
        table.dataSource = self; table.delegate = self; table.tableFooterView = [UIView new]; [self addSubview:table];
        __weak SourceDrawer *me = self;
        pair = [Key title:@"PAIR NEW" frame:CGRectMake(14, 410, 144, 56) accent:YES action:^{ [me pairTap]; }]; [self addSubview:pair];
        cut = [Key title:@"DISCONNECT" frame:CGRectMake(162, 410, 144, 56) accent:NO action:^{ [[Daemon shared] send:@"disconnect"]; }]; [self addSubview:cut];
        foot = Text(CGRectMake(20, 480, 280, 64), @"HelveticaNeue-CondensedBold", 13, color([Shell ink]), NSTextAlignmentCenter);
        foot.numberOfLines = 4; foot.alpha = 0.7; [self addSubview:foot];
    }
    return self;
}
- (BOOL)pairing { return [[Daemon shared].state[@"pair"][@"v"] boolValue]; }
- (void)pairTap { [[Daemon shared] send:[self pairing] ? @"pair 0" : @"pair 1"]; }
- (NSArray *)list { NSArray *l = [Daemon shared].state[@"devices"][@"list"]; return [l isKindOfClass:[NSArray class]] ? l : @[]; }
- (void)refresh {
    Daemon *d = [Daemon shared]; BOOL on = [d isOn];
    pair.enabled = cut.enabled = on; pair.alpha = on ? 1 : 0.5; cut.alpha = on && [d connected] ? 1 : 0.5;
    pair.latched = [self pairing]; [pair setTitle:[self pairing] ? @"STOP PAIRING" : @"PAIR NEW" forState:UIControlStateNormal];
    head.text = !on ? @"RECEIVER IS OFF" : [self pairing] ? @"PAIRING: VISIBLE TO OTHERS" : [self list].count ? @"TAP TO CONNECT" : @"NO SOURCES YET";
    foot.text = [self pairing] ? @"On your phone or computer, open Bluetooth settings and choose \"iPhone 5c DAC\". You approve it here."
        : @"Swipe a source to forget it. Nobody can find or pair with this phone unless you tap PAIR NEW.";
    [table reloadData];
}
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { return (NSInteger)[self list].count; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)p {
    UITableViewCell *c = [t dequeueReusableCellWithIdentifier:@"c"] ?: [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleValue1 reuseIdentifier:@"c"];
    NSDictionary *d = [self list][(NSUInteger)p.row];
    c.backgroundColor = UIColor.clearColor; c.textLabel.font = [UIFont fontWithName:@"Menlo-Bold" size:14]; c.detailTextLabel.font = [UIFont fontWithName:@"Menlo-Bold" size:11];
    c.textLabel.textColor = c.detailTextLabel.textColor = LCDInk();
    c.textLabel.text = [d[@"n"] length] ? d[@"n"] : @"Unnamed source"; c.detailTextLabel.text = [d[@"on"] boolValue] ? @"CONNECTED" : @"";
    UIView *b = [UIView new]; b.backgroundColor = [LCDInk() colorWithAlphaComponent:0.15]; c.selectedBackgroundView = b;
    return c;
}
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)p {
    [t deselectRowAtIndexPath:p animated:YES]; [[Daemon shared] send:[@"connect " stringByAppendingString:[self list][(NSUInteger)p.row][@"a"]]];
}
- (NSString *)tableView:(UITableView *)t titleForDeleteConfirmationButtonForRowAtIndexPath:(NSIndexPath *)p { return @"Forget"; }
- (void)tableView:(UITableView *)t commitEditingStyle:(UITableViewCellEditingStyle)e forRowAtIndexPath:(NSIndexPath *)p {
    [[Daemon shared] send:[@"forget " stringByAppendingString:[self list][(NSUInteger)p.row][@"a"]]];
}
- (void)hide { if (self.shown && [self pairing]) [[Daemon shared] send:@"pair 0"]; [super hide]; }
@end

// ---- "someone wants to pair" ----
@implementation PairAsk
+ (void)updateIn:(UIView *)root {
    static PairAsk *shown; NSDictionary *r = [Daemon shared].state[@"pairreq"]; NSString *code = r[@"code"];
    [shown removeFromSuperview]; shown = nil;
    if (!code) return;
    shown = [[PairAsk alloc] initWithName:[r[@"name"] length] ? r[@"name"] : @"A device" code:code]; [root addSubview:shown];
}
- (instancetype)initWithName:(NSString *)n code:(NSString *)code {
    if ((self = [super initWithFrame:CGRectMake(0, 0, 320, 568)])) {
        self.backgroundColor = [UIColor colorWithWhite:0 alpha:0.6];
        [self addSubview:Panel(CGRectMake(20, 150, 280, 252), ^(CGContextRef c, CGRect r) {
            CGContextSaveGState(c); CGPathRef p = CGPathCreateWithRoundedRect(r, 14, 14, NULL); CGContextAddPath(c, p); CGContextClip(c); CGPathRelease(p);
            CGContextTranslateCTM(c, r.origin.x, r.origin.y); art_body(c, CGRectMake(0, 0, r.size.width, r.size.height), [Shell color]); CGContextRestoreGState(c); })];
        [self addSubview:Panel(CGRectMake(34, 164, 252, 150), ^(CGContextRef c, CGRect r) { art_lcd(c, r); })];
        UILabel *a = Text(CGRectMake(44, 176, 232, 40), @"Menlo-Bold", 13, LCDInk(), NSTextAlignmentCenter); a.numberOfLines = 2; a.text = [n stringByAppendingString:@"\nwants to pair"]; [self addSubview:a];
        Digits *d = [[Digits alloc] initWithFrame:CGRectMake(84, 226, 170, 42)]; d.text = code; [self addSubview:d];
        UILabel *b = Text(CGRectMake(44, 280, 232, 24), @"Menlo-Bold", 10, LCDInk(), NSTextAlignmentCenter); b.text = @"SAME CODE ON THE OTHER DEVICE?"; [self addSubview:b];
        [self addSubview:[Key title:@"REFUSE" frame:CGRectMake(34, 328, 122, 56) accent:NO action:^{ [[Daemon shared] send:@"reject"]; }]];
        [self addSubview:[Key title:@"ALLOW" frame:CGRectMake(164, 328, 122, 56) accent:YES action:^{ [[Daemon shared] send:@"accept"]; }]];
    }
    return self;
}
@end
