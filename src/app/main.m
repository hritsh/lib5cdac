// The deck. Shows what 5cdacd reports and sends it commands; holds no audio itself.
#import "Daemon.h"
#import "Kit.h"
#import "Panels.h"
#import "Presets.h"

static UIColor *color(rgb c, CGFloat a) { return [UIColor colorWithRed:c.r green:c.g blue:c.b alpha:a]; }
#define CX 22.0                                   // cassette position; art_cassette is 276 x 172
#define CY 140.0
#define HUB_Y (CY + 98)
#define HUB_L (CX + 88)
#define HUB_R (CX + 188)

@interface Deck : UIViewController - (void)wake; - (void)sleep; - (void)open:(BOOL)equaliser; @end
@implementation Deck {
    UIView *root; Toggle *power; UIImageView *led; UIImage *ledOn, *ledOff;
    UILabel *status, *detail, *corner, *title, *artist; Digits *time;
    UIImageView *cover, *cassette, *reel[2]; CALayer *tape[2]; UIView *tapeWindow, *progress;
    CALayer *meter[2]; UILabel *presetLabel, *sourceLabel; Key *play, *pause;
    EQDrawer *eq; SourceDrawer *sources; NSTimer *clock; BOOL awake, spinning; NSNumber *artShown;
}
- (BOOL)prefersStatusBarHidden { return YES; }
- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor = UIColor.blackColor;
    UIDevice.currentDevice.batteryMonitoringEnabled = YES;
    [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(daemon:) name:DaemonChanged object:nil];
    __weak Deck *me = self;
    [Daemon shared].onMeter = ^(int l, int r) { [me meterLeft:l right:r]; };
    [self build];
}
- (void)add:(UIView *)v { [root addSubview:v]; }
- (void)build {
    [root removeFromSuperview]; eq = nil; sources = nil; artShown = nil; spinning = NO;
    root = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 320, 568)];
    root.center = CGPointMake(CGRectGetMidX(self.view.bounds), CGRectGetMidY(self.view.bounds));
    root.layer.contents = (id)Picture(root.bounds.size, YES, ^(CGContextRef c, CGRect r) {
        rgb dark = { 0.13, 0.13, 0.14 };
        art_body(c, r, [Shell color]);
        art_lcd(c, CGRectMake(14, 50, 292, 72));
        art_recess(c, CGRectMake(14, 130, 292, 192), 10, dark);
        art_recess(c, CGRectMake(14, 332, 292, 34), 5, dark);
        art_meter(c, CGRectMake(38, 338, 262, 9), 24, false); art_meter(c, CGRectMake(38, 351, 262, 9), 24, false);
        art_lcd(c, CGRectMake(14, 516, 144, 32)); art_lcd(c, CGRectMake(162, 516, 144, 32));
    }).CGImage;
    [self.view addSubview:root];
    rgb ink = [Shell ink];

    UIButton *brand = [UIButton buttonWithType:UIButtonTypeCustom]; brand.frame = CGRectMake(16, 8, 170, 38);
    [brand addTarget:self action:@selector(nextShell) forControlEvents:UIControlEventTouchUpInside]; [self add:brand];
    UILabel *l = Text(CGRectMake(0, 2, 170, 22), @"HelveticaNeue-CondensedBlack", 21, color(ink, 1), NSTextAlignmentLeft); l.text = @"lib5cdac"; [brand addSubview:l];
    l = Text(CGRectMake(1, 23, 170, 11), @"HelveticaNeue-CondensedBold", 9, color(ink, 0.6), NSTextAlignmentLeft); l.text = @"BLUETOOTH CASSETTE RECEIVER"; [brand addSubview:l];
    l = Text(CGRectMake(188, 20, 36, 12), @"HelveticaNeue-CondensedBold", 9, color(ink, 0.7), NSTextAlignmentRight); l.text = @"POWER"; [self add:l];
    ledOn = Picture(CGSizeMake(14, 14), NO, ^(CGContextRef c, CGRect r) { art_led(c, CGRectInset(r, 2, 2), (rgb){ 0.3, 1, 0.3 }, true); });
    ledOff = Picture(CGSizeMake(14, 14), NO, ^(CGContextRef c, CGRect r) { art_led(c, CGRectInset(r, 2, 2), (rgb){ 0.3, 1, 0.3 }, false); });
    led = [[UIImageView alloc] initWithFrame:CGRectMake(229, 19, 14, 14)]; [self add:led];
    power = [[Toggle alloc] initWithFrame:CGRectMake(250, 13, 56, 26)]; [power addTarget:self action:@selector(switched) forControlEvents:UIControlEventValueChanged]; [self add:power];

    status = Text(CGRectMake(26, 58, 200, 16), @"Menlo-Bold", 12, LCDInk(), NSTextAlignmentLeft); [self add:status];
    corner = Text(CGRectMake(214, 58, 80, 16), @"Menlo-Bold", 10, LCDInk(), NSTextAlignmentRight); [self add:corner];
    time = [[Digits alloc] initWithFrame:CGRectMake(24, 80, 140, 24)]; [self add:time];
    detail = Text(CGRectMake(150, 78, 144, 28), @"Menlo-Bold", 10, LCDInk(), NSTextAlignmentRight); detail.numberOfLines = 2; [self add:detail];
    UIView *track = [[UIView alloc] initWithFrame:CGRectMake(26, 110, 268, 3)]; track.backgroundColor = [LCDInk() colorWithAlphaComponent:0.18]; [self add:track];
    progress = [[UIView alloc] initWithFrame:CGRectMake(26, 110, 0, 3)]; progress.backgroundColor = LCDInk(); [self add:progress];

    cassette = Panel(CGRectMake(CX, CY, 276, 172), ^(CGContextRef c, CGRect r) { art_cassette(c, r); }); [self add:cassette];
    tapeWindow = [[UIView alloc] initWithFrame:CGRectMake(CX + 56, CY + 74, 164, 48)];           // clips the tape packs
    tapeWindow.layer.cornerRadius = 10; tapeWindow.clipsToBounds = YES; [self add:tapeWindow];
    for (int i = 0; i < 2; i++) {
        tape[i] = [CALayer layer]; tape[i].backgroundColor = [UIColor colorWithRed:0.23 green:0.15 blue:0.11 alpha:1].CGColor;
        tape[i].borderColor = [UIColor colorWithRed:0.32 green:0.22 blue:0.16 alpha:1].CGColor; tape[i].borderWidth = 1.5;
        [tapeWindow.layer addSublayer:tape[i]];
        reel[i] = [[UIImageView alloc] initWithImage:Picture(CGSizeMake(40, 40), NO, ^(CGContextRef c, CGRect r) { art_reel(c, r); })];
        reel[i].center = CGPointMake(i ? HUB_R : HUB_L, HUB_Y); [self add:reel[i]];
    }
    cover = [[UIImageView alloc] initWithFrame:CGRectMake(CX + 22, CY + 14, 60, 60)];
    cover.layer.borderColor = UIColor.whiteColor.CGColor; cover.layer.borderWidth = 2; cover.transform = CGAffineTransformMakeRotation(-0.05);
    cover.layer.allowsEdgeAntialiasing = YES; cover.hidden = YES; [self add:cover];
    UIColor *pen = [UIColor colorWithRed:0.13 green:0.16 blue:0.36 alpha:1];
    title = Text(CGRectZero, @"MarkerFelt-Wide", 17, pen, NSTextAlignmentLeft); title.adjustsFontSizeToFitWidth = YES; title.minimumScaleFactor = 0.7; [self add:title];
    artist = Text(CGRectZero, @"MarkerFelt-Thin", 14, pen, NSTextAlignmentLeft); [self add:artist];

    UIImage *lit = Picture(CGSizeMake(262, 9), NO, ^(CGContextRef c, CGRect r) { art_meter(c, r, 24, true); });
    for (int i = 0; i < 2; i++) {
        l = Text(CGRectMake(20, 336 + i * 13, 14, 13), @"HelveticaNeue-CondensedBold", 10, [UIColor colorWithWhite:0.75 alpha:1], NSTextAlignmentCenter); l.text = i ? @"R" : @"L"; [self add:l];
        meter[i] = [CALayer layer]; meter[i].contents = (id)lit.CGImage; meter[i].anchorPoint = CGPointZero; meter[i].position = CGPointMake(38, 338 + i * 13); [root.layer addSublayer:meter[i]];
    }
    [self meterLeft:0 right:0];

    Daemon *d = [Daemon shared]; __weak Deck *me = self;
    [self add:[Key symbol:SYM_PREV frame:CGRectMake(14, 376, 56, 58) accent:NO action:^{ [d send:@"prev"]; }]];
    play = [Key symbol:SYM_PLAY frame:CGRectMake(73, 376, 56, 58) accent:YES action:^{ [d send:@"play"]; }]; [self add:play];
    pause = [Key symbol:SYM_PAUSE frame:CGRectMake(132, 376, 56, 58) accent:NO action:^{ [d send:@"pause"]; }]; [self add:pause];
    [self add:[Key symbol:SYM_NEXT frame:CGRectMake(191, 376, 56, 58) accent:NO action:^{ [d send:@"next"]; }]];
    [self add:[Key symbol:SYM_EJECT frame:CGRectMake(250, 376, 56, 58) accent:NO action:^{ [d send:@"disconnect"]; }]];
    [self add:[Key title:@"EQUALISER" frame:CGRectMake(14, 450, 144, 50) accent:NO action:^{ [me open:YES]; }]];
    [self add:[Key title:@"SOURCES / PAIR" frame:CGRectMake(162, 450, 144, 50) accent:NO action:^{ [me open:NO]; }]];
    presetLabel = Text(CGRectMake(22, 522, 128, 20), @"Menlo-Bold", 11, LCDInk(), NSTextAlignmentCenter); [self add:presetLabel];
    sourceLabel = Text(CGRectMake(170, 522, 128, 20), @"Menlo-Bold", 11, LCDInk(), NSTextAlignmentCenter); [self add:sourceLabel];
    [self refresh];
}
- (void)nextShell { [Shell next]; [self build]; }
- (void)open:(BOOL)equaliser {
    [eq hide]; [sources hide];
    if (equaliser) { if (!eq) eq = [EQDrawer new]; [eq show:root]; } else { if (!sources) sources = [SourceDrawer new]; [sources show:root]; }
}
- (void)switched { [[Daemon shared] send:power.on ? [NSString stringWithFormat:@"%@\non", [Presets command]] : @"off"]; if (![Daemon shared].reachable) power.on = NO; }

// ---- on screen or not: off screen the app does nothing at all ----
- (void)wake { awake = YES; [[Daemon shared] open]; [[Daemon shared] send:@"vu 1"]; [self refresh]; }
- (void)sleep { awake = NO; [[Daemon shared] close]; [self refresh]; }

- (void)daemon:(NSNotification *)n {
    NSString *kind = n.object;
    if ([kind isEqual:@"pairreq"] || [kind isEqual:@"power"]) [PairAsk updateIn:root];
    if ([kind isEqual:@"power"] && [[Daemon shared] isOn]) { [[Daemon shared] send:[Presets command]]; [[Daemon shared] send:@"vu 1"]; }
    if ([kind isEqual:@"power"]) { NSString *e = [[Daemon shared] text:@"power" key:@"error"]; if (e.length) [self complain:e]; }
    if ([kind isEqual:@"paired"] && ![[Daemon shared].state[@"paired"][@"ok"] boolValue]) [self complain:@"Pairing did not complete"];
    if (sources.shown && ![kind isEqual:@"stats"] && ![kind isEqual:@"play"]) [sources refresh];
    [self refresh];
}
- (void)complain:(NSString *)text {
    if (self.presentedViewController) return;
    UIAlertController *a = [UIAlertController alertControllerWithTitle:text message:nil preferredStyle:UIAlertControllerStyleAlert];
    [a addAction:[UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]];
    [self presentViewController:a animated:YES completion:nil];
}
- (void)refresh {
    Daemon *d = [Daemon shared]; NSString *p = [d text:@"power" key:@"v"], *link = [d text:@"link" key:@"v"], *name = [d text:@"link" key:@"name"]; BOOL on = [d isOn], up = on && [d connected];
    BOOL busy = [p isEqual:@"starting"] || [p isEqual:@"stopping"], want = on || [p isEqual:@"starting"];
    if (power.on != want) power.on = want;
    power.userInteractionEnabled = !busy; led.image = on ? ledOn : ledOff;
    status.text = !d.reachable ? @"NO RECEIVER SERVICE" : [p isEqual:@"starting"] ? @"STARTING..." : [p isEqual:@"stopping"] ? @"STOPPING..." : !on ? @"OFF" :
        [d.state[@"pair"][@"v"] boolValue] ? @"PAIRING..." : up ? (name.length ? name : @"CONNECTED") : [link isEqual:@"connecting"] ? @"CONNECTING..." : @"READY";
    float bat = UIDevice.currentDevice.batteryLevel;
    corner.text = bat < 0 ? @"" : [NSString stringWithFormat:@"BAT %.0f%%", bat * 100];
    NSDictionary *codec = d.state[@"codec"], *stats = d.state[@"stats"];
    if (up && codec) {
        int s = [d number:@"stats" key:@"rssi"];
        detail.text = [NSString stringWithFormat:@"%@ %@ %.1fk\n%@ %dkbps", codec[@"name"], codec[@"mode"], [codec[@"rate"] doubleValue] / 1000, !stats ? @"" : s >= -2 ? @"||||" : s >= -8 ? @"|||" : s >= -15 ? @"||" : @"|", [codec[@"kbps"] intValue]];
    } else detail.text = !d.reachable ? @"RUN THE JAILBREAK\nAGAIN" : on ? @"" : [Shell name];
    presetLabel.text = [Presets enabled] ? [Presets name] : @"EQ OFF";
    sourceLabel.text = up && name.length ? name : on ? @"NO SOURCE" : @"--";
    BOOL playing = up && [d playing];
    play.latched = playing; pause.latched = up && !playing && [[d text:@"play" key:@"v"] isEqual:@"paused"];

    NSString *t = [d text:@"track" key:@"title"], *a = [d text:@"track" key:@"artist"];
    title.text = up ? (t.length ? t : @"Unknown tape") : @"Blank tape"; artist.text = a;
    NSDictionary *art = d.state[@"art"];
    if (![artShown isEqual:art[@"id"]] || !artShown != !art[@"id"]) {
        artShown = art[@"id"];
        cover.image = artShown ? [UIImage imageWithData:[NSData dataWithContentsOfFile:art[@"path"]]] : nil;
        cover.hidden = !cover.image;
    }
    CGFloat x = cover.hidden ? CX + 26 : CX + 92, w = CX + 254 - x;
    title.frame = CGRectMake(x, CY + 16, w, 22); artist.frame = CGRectMake(x, CY + 40, w, 18);
    if (!up || !playing) [self meterLeft:0 right:0];
    [self spin:playing && awake];
    [self tick];
    if (playing && awake && !clock) clock = [NSTimer scheduledTimerWithTimeInterval:1 target:self selector:@selector(tick) userInfo:nil repeats:YES];
    if ((!playing || !awake) && clock) { [clock invalidate]; clock = nil; }
    clock.tolerance = 0.1;
}
- (void)tick {
    Daemon *d = [Daemon shared]; double pos = [d position], dur = [d number:@"track" key:@"dur"] / 1000.0; BOOL up = [d isOn] && [d connected];
    time.text = up ? [NSString stringWithFormat:@"%02d:%02d", (int)pos / 60, (int)pos % 60] : @"--:--";
    double f = up && dur > 0 ? pos / dur : 0;
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    progress.frame = CGRectMake(26, 110, 268 * f, 3);
    for (int i = 0; i < 2; i++) {                 // tape moves from the left reel to the right one
        double full = i ? f : 1 - f, r = sqrt(24 * 24 + full * (46 * 46 - 24 * 24));
        tape[i].frame = CGRectMake((i ? HUB_R : HUB_L) - (CX + 56) - r, HUB_Y - (CY + 74) - r, 2 * r, 2 * r); tape[i].cornerRadius = r;
    }
    [CATransaction commit];
}
- (void)spin:(BOOL)on {
    if (on == spinning) return;
    spinning = on;
    for (int i = 0; i < 2; i++) {
        CALayer *l = reel[i].layer;
        if (!on) { CATransform3D now = ((CALayer *)l.presentationLayer ?: l).transform; [l removeAllAnimations]; l.transform = now; continue; }
        // Discrete steps at 15 a second: the look of a motor, a quarter of the screen updates.
        double from = atan2(l.transform.m12, l.transform.m11); NSMutableArray *v = [NSMutableArray array]; int n = 60;
        for (int k = 0; k < n; k++) [v addObject:@(from + k * 2 * M_PI / n)];
        CAKeyframeAnimation *a = [CAKeyframeAnimation animationWithKeyPath:@"transform.rotation.z"];
        a.values = v; a.calculationMode = kCAAnimationDiscrete; a.duration = 4; a.repeatCount = HUGE_VALF; [l addAnimation:a forKey:@"spin"];
    }
}
- (void)meterLeft:(int)l right:(int)r {
    int v[2] = { l, r };
    [CATransaction begin]; [CATransaction setDisableActions:YES];
    for (int i = 0; i < 2; i++) {
        double db = v[i] > 0 ? 20 * log10(v[i] / 32767.0) : -99; int n = db < -46 ? 0 : (int)fmin(24, 1 + (db + 46) / 2);      // 2 dB a step
        meter[i].bounds = CGRectMake(0, 0, 262.0 * n / 24, 9); meter[i].contentsRect = CGRectMake(0, 0, n / 24.0, 1);
    }
    [CATransaction commit];
}
@end

@interface AppDelegate : UIResponder <UIApplicationDelegate> @property (nonatomic, strong) UIWindow *window; @end
@implementation AppDelegate { Deck *deck; }
- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)o {
    self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    self.window.rootViewController = deck = [Deck new];
    [self.window makeKeyAndVisible];
    return YES;
}
- (BOOL)application:(UIApplication *)a openURL:(NSURL *)u options:(NSDictionary *)o {      // lib5cdac:eq, lib5cdac:sources
    if ([u.resourceSpecifier isEqual:@"eq"] || [u.resourceSpecifier isEqual:@"sources"]) [deck open:[u.resourceSpecifier isEqual:@"eq"]];
    return YES;
}
- (void)applicationDidBecomeActive:(UIApplication *)a { [deck wake]; }
- (void)applicationDidEnterBackground:(UIApplication *)a { [deck sleep]; }
@end

int main(int argc, char **argv) { @autoreleasepool { return UIApplicationMain(argc, argv, nil, @"AppDelegate"); } }
