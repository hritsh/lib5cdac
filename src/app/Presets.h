#import <Foundation/Foundation.h>
extern const float EQBands[10];
@interface Presets : NSObject                     // graphic EQ curves: 10 gains in dB
+ (NSArray<NSDictionary *> *)all;                 // {n: name, g: gains, own: @YES if the user's}
+ (NSString *)name;                               // the current one, "CUSTOM" after a change
+ (NSArray<NSNumber *> *)gains;
+ (BOOL)enabled;
+ (void)setEnabled:(BOOL)on;
+ (void)select:(NSString *)name;
+ (void)setGain:(float)db band:(int)i;
+ (void)saveAs:(NSString *)name;
+ (void)remove:(NSString *)name;
+ (BOOL)isOwn:(NSString *)name;
+ (NSString *)command;                            // line for 5cdacd
@end
