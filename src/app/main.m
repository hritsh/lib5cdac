// Phase 2 app shell: status text only. The designed UI comes after reception is proven.
#import <UIKit/UIKit.h>
#import "../core/pr_engine.h"
#import "../core/pr_output.h"
#import "../core/pr_pcm_server.h"
#ifdef PR_AIRPLAY
#import "../core/pr_airplay.h"
#endif

static pr_engine *engine;
static char source_name[96] = "idle";
static double source_rate;

static int status_json(void *ctx, char *buf, int len) {
    pr_stats s; char route[48]; double hw = 0, lat = 0;
    pr_engine_get_stats(engine, &s);
    pr_output_route(route, sizeof route, &hw, &lat);
    return snprintf(buf, len, "{\"source\":\"%s\",\"rate\":%.0f,\"route\":\"%s\",\"hw_rate\":%.0f,\"out_ms\":%.1f,"
        "\"playing\":%s,\"in\":%llu,\"out\":%llu,\"buffered\":%u,\"underruns\":%u,\"dropped\":%llu,\"ppm\":%d,\"peak\":%d}",
        source_name, source_rate, route, hw, lat, s.playing ? "true" : "false", s.frames_in, s.frames_out,
        s.buffered, s.underruns, s.frames_dropped, s.drift_ppm, s.peak);
}
static void begin(void *ctx, double rate, const char *peer) {
    snprintf(source_name, sizeof source_name, "%s", peer);
    source_rate = rate;
    pr_engine_flush(engine);
    int e = pr_output_start(engine, rate);
    NSLog(@"PR begin %s %.0f Hz -> %d", source_name, rate, e);
}
static void end(void *ctx) {
    char b[512]; int n = status_json(NULL, b, sizeof b); if (n > 0) NSLog(@"PR end %s", b);
    pr_engine_flush(engine);
    pr_output_stop();
    snprintf(source_name, sizeof source_name, "idle");
}

@interface PRAppDelegate : UIResponder <UIApplicationDelegate>
@property (nonatomic, strong) UIWindow *window;
@property (nonatomic, strong) UILabel *label;
@end
@implementation PRAppDelegate
- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)opts {
    engine = pr_engine_create(8192);
    pr_pcm_callbacks cb = { begin, end, status_json, NULL };
    int e = pr_pcm_server_start(engine, PR_PCM_PORT, &cb);
    NSLog(@"PR pcm server port %d -> %d", PR_PCM_PORT, e);
#ifdef PR_AIRPLAY
    pr_airplay_start("PocketReceiver");
#endif
    self.window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
    UIViewController *vc = [UIViewController new];
    self.label = [[UILabel alloc] initWithFrame:CGRectInset(self.window.bounds, 16, 40)];
    self.label.numberOfLines = 0;
    self.label.font = [UIFont fontWithName:@"Courier" size:13];
    vc.view.backgroundColor = [UIColor colorWithRed:0.75 green:0.80 blue:0.67 alpha:1];
    [vc.view addSubview:self.label];
    self.window.rootViewController = vc;
    [self.window makeKeyAndVisible];
    [NSTimer scheduledTimerWithTimeInterval:1 target:self selector:@selector(tick) userInfo:nil repeats:YES];
    return YES;
}
- (void)tick {
    if ([UIApplication sharedApplication].applicationState != UIApplicationStateActive) return;
    char b[512]; status_json(NULL, b, sizeof b);
    self.label.text = [NSString stringWithFormat:@"POCKETRECEIVER\n\n%@",
        [[NSString stringWithUTF8String:b] stringByReplacingOccurrencesOfString:@"," withString:@"\n"]];
}
@end

int main(int argc, char **argv) {
    // idevicedebug attaches a console that nobody reads. Once it is full, NSLog blocks forever
    // and takes the audio thread with it. The system log does not need stderr.
    freopen("/dev/null", "w", stdout);
    freopen("/dev/null", "w", stderr);
    @autoreleasepool { return UIApplicationMain(argc, argv, nil, @"PRAppDelegate"); }
}
