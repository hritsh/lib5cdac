#import "Daemon.h"
#import <QuartzCore/QuartzCore.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>

NSString *const DaemonChanged = @"DaemonChanged";
#define SOCKET_PATH "/var/run/lib5cdac.sock"

@implementation Daemon { int fd; dispatch_source_t source; NSMutableData *buffer; double playAt; BOOL wanted; }
+ (instancetype)shared { static Daemon *d; if (!d) d = [Daemon new]; return d; }
- (instancetype)init { if ((self = [super init])) { fd = -1; _state = [NSMutableDictionary dictionary]; } return self; }

- (void)open {
    wanted = YES;
    if (fd >= 0) return;
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    strlcpy(a.sun_path, SOCKET_PATH, sizeof a.sun_path);
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    int on = 1; setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
    _reachable = connect(fd, (struct sockaddr *)&a, sizeof a) == 0;
    if (!_reachable) {
        NSLog(@"5cdacd: %s", strerror(errno));
        close(fd); fd = -1; [self changed:@"power"]; [self retry]; return;
    }
    fcntl(fd, F_SETFL, O_NONBLOCK);
    buffer = [NSMutableData data];
    source = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, fd, 0, dispatch_get_main_queue());
    int s = fd;
    __weak Daemon *me = self;
    dispatch_source_set_event_handler(source, ^{ [me read]; });
    dispatch_source_set_cancel_handler(source, ^{ close(s); });
    dispatch_resume(source);
    [self changed:@"power"];
}
- (void)retry { dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ if (self->wanted && self->fd < 0) [self open]; }); }
- (void)drop { if (source) dispatch_source_cancel(source); source = nil; fd = -1; _reachable = NO; [_state removeAllObjects]; }
- (void)close { wanted = NO; [self drop]; }
- (void)send:(NSString *)line {
    if (fd < 0) return;
    const char *s = [line stringByAppendingString:@"\n"].UTF8String;
    if (write(fd, s, strlen(s)) < 0) NSLog(@"5cdacd write: %s", strerror(errno));
}
- (void)read {
    char b[8192]; ssize_t n = read(fd, b, sizeof b);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
    if (n <= 0) { [self drop]; [self changed:@"power"]; if (wanted) [self retry]; return; }
    [buffer appendBytes:b length:(NSUInteger)n];
    const char *start = buffer.bytes, *p = start, *end = start + buffer.length, *nl;
    NSMutableArray *lines = [NSMutableArray array];
    while (p < end && (nl = memchr(p, '\n', (size_t)(end - p)))) { [lines addObject:[NSData dataWithBytes:p length:(NSUInteger)(nl - p)]]; p = nl + 1; }
    [buffer replaceBytesInRange:NSMakeRange(0, (NSUInteger)(p - start)) withBytes:NULL length:0];
    for (NSData *l in lines) [self line:l];
}
- (void)line:(NSData *)data {
    int l, r; char small[64] = ""; memcpy(small, data.bytes, MIN(data.length, sizeof small - 1));
    if (sscanf(small, "{\"t\":\"vu\",\"l\":%d,\"r\":%d}", &l, &r) == 2) { if (self.onMeter) self.onMeter(l, r); return; }   // frequent: skip the parser
    NSDictionary *d = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
    NSString *kind = [d isKindOfClass:[NSDictionary class]] ? d[@"t"] : nil;
    if (![kind isKindOfClass:[NSString class]]) return;
    if ([kind isEqual:@"power"] && ![d[@"v"] isEqual:@"on"]) [_state removeAllObjects];
    if ([kind isEqual:@"play"]) playAt = CACurrentMediaTime();
    _state[kind] = d;
    [self changed:kind];
}
- (void)changed:(NSString *)kind { [[NSNotificationCenter defaultCenter] postNotificationName:DaemonChanged object:kind]; }

- (NSString *)text:(NSString *)kind key:(NSString *)key { id v = _state[kind][key]; return [v isKindOfClass:[NSString class]] ? v : @""; }
- (int)number:(NSString *)kind key:(NSString *)key { id v = _state[kind][key]; return [v isKindOfClass:[NSNumber class]] ? [v intValue] : 0; }
- (BOOL)isOn { return [[self text:@"power" key:@"v"] isEqual:@"on"]; }
- (BOOL)connected { return [[self text:@"link" key:@"v"] isEqual:@"connected"]; }
- (BOOL)playing { return [[self text:@"play" key:@"v"] isEqual:@"playing"]; }
- (double)position {
    double p = [self number:@"play" key:@"pos"] / 1000.0, d = [self number:@"track" key:@"dur"] / 1000.0;
    if ([self playing]) p += CACurrentMediaTime() - playAt;
    return d > 0 ? MIN(p, d) : p;
}
@end
