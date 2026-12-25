// Connection to 5cdacd. Open only while the app is on screen.
#import <Foundation/Foundation.h>
extern NSString *const DaemonChanged;                 // object: the kind of line that arrived
@interface Daemon : NSObject
+ (instancetype)shared;
@property (nonatomic, readonly) BOOL reachable;
@property (nonatomic, readonly) NSMutableDictionary<NSString *, NSDictionary *> *state;   // last line of each kind
@property (nonatomic, copy) void (^onMeter)(int left, int right);
- (void)open;
- (void)close;
- (void)send:(NSString *)line;
- (NSString *)text:(NSString *)kind key:(NSString *)key;      // "" when missing
- (int)number:(NSString *)kind key:(NSString *)key;
- (BOOL)isOn;
- (BOOL)connected;
- (BOOL)playing;
- (double)position;                                           // seconds, moves while playing
@end
