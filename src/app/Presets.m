#import "Presets.h"
const float EQBands[10] = { 31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
#define D [NSUserDefaults standardUserDefaults]
@implementation Presets
+ (NSArray *)builtIn {
    static NSArray *a;
    // The two headphone curves come from AutoEq by Jaakko Pasanen (MIT): oratory1990 and Rtings
    // measurements, 10-band versions, boosts limited to 6 dB to keep loudness.
    if (!a) a = @[ @{ @"n": @"FLAT", @"g": @[@0, @0, @0, @0, @0, @0, @0, @0, @0, @0] },
        @{ @"n": @"PORTA PRO", @"g": @[@6, @-1.1, @-3.9, @-3.4, @0, @0.2, @-0.6, @0.8, @4.9, @6] },
        @{ @"n": @"EARPODS", @"g": @[@6, @5.6, @0.4, @-0.7, @0.4, @1.8, @-2.3, @3.1, @-4.3, @-1.1] },
        @{ @"n": @"BASS", @"g": @[@5, @6, @4.5, @2, @0, @0, @0, @0, @0, @0] },
        @{ @"n": @"TREBLE", @"g": @[@0, @0, @0, @0, @0, @0, @1.5, @3, @4.5, @5] },
        @{ @"n": @"VOCAL", @"g": @[@-3, @-2.5, @-1.5, @0.5, @2, @3, @3, @2, @0, @-1] },
        @{ @"n": @"ROCK", @"g": @[@4, @3, @1.5, @-0.5, @-1.5, @-0.5, @1, @2.5, @3.5, @3.5] },
        @{ @"n": @"ELECTRO", @"g": @[@5, @4.5, @1.5, @0, @-2, @0.5, @0, @1.5, @3.5, @4] },
        @{ @"n": @"LATE NIGHT", @"g": @[@-5, @-4, @-2, @0, @1, @1.5, @1.5, @1, @0, @-1] } ];
    return a;
}
+ (NSArray *)own { NSArray *a = [D arrayForKey:@"presets"]; return a ?: @[]; }
+ (NSArray *)all { return [[self builtIn] arrayByAddingObjectsFromArray:[self own]]; }
+ (NSString *)name { return [D stringForKey:@"preset"] ?: @"FLAT"; }
+ (NSArray *)gains { NSArray *g = [D arrayForKey:@"gains"]; return g.count == 10 ? g : [self builtIn][0][@"g"]; }
+ (BOOL)enabled { return ![D boolForKey:@"eqoff"]; }
+ (void)setEnabled:(BOOL)on { [D setBool:!on forKey:@"eqoff"]; }
+ (NSDictionary *)find:(NSString *)name { for (NSDictionary *p in [self all]) if ([p[@"n"] isEqual:name]) return p; return nil; }
+ (void)select:(NSString *)name {
    NSDictionary *p = [self find:name]; if (!p) return;
    [D setObject:name forKey:@"preset"]; [D setObject:p[@"g"] forKey:@"gains"];
}
+ (void)setGain:(float)db band:(int)i {
    NSMutableArray *g = [[self gains] mutableCopy]; g[(NSUInteger)i] = @(roundf(db * 2) / 2);
    [D setObject:g forKey:@"gains"]; [D setObject:@"CUSTOM" forKey:@"preset"];
}
+ (void)saveAs:(NSString *)name {
    name = [[name stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]] uppercaseString];
    if (!name.length || [name isEqual:@"CUSTOM"]) return;
    for (NSDictionary *p in [self builtIn]) if ([p[@"n"] isEqual:name]) name = [name stringByAppendingString:@" 2"];
    NSMutableArray *a = [NSMutableArray array];
    for (NSDictionary *p in [self own]) if (![p[@"n"] isEqual:name]) [a addObject:p];
    [a addObject:@{ @"n": name, @"g": [self gains], @"own": @YES }];
    [D setObject:a forKey:@"presets"]; [D setObject:name forKey:@"preset"];
}
+ (void)remove:(NSString *)name {
    NSMutableArray *a = [NSMutableArray array];
    for (NSDictionary *p in [self own]) if (![p[@"n"] isEqual:name]) [a addObject:p];
    [D setObject:a forKey:@"presets"]; [self select:@"FLAT"];
}
+ (BOOL)isOwn:(NSString *)name { return [[self find:name][@"own"] boolValue]; }
+ (NSString *)command {
    NSMutableString *s = [NSMutableString stringWithString:@"eq"]; NSArray *g = [self gains];
    for (NSUInteger i = 0; i < 10 && [self enabled]; i++) if (fabsf([g[i] floatValue]) >= 0.05f) [s appendFormat:@" %.0f:%.1f:1.41", EQBands[i], [g[i] floatValue]];
    return s;
}
@end
