// Controls drawn with art.c. Everything static is drawn once into an image.
#import <UIKit/UIKit.h>
#include "art.h"
typedef void (^Paint)(CGContextRef c, CGRect r);
UIImage *Picture(CGSize size, BOOL opaque, Paint paint);
UIImageView *Panel(CGRect frame, Paint paint);
UILabel *Text(CGRect frame, NSString *font, CGFloat size, UIColor *color, NSTextAlignment align);
UIColor *LCDInk(void);

@interface Shell : NSObject                      // the case colour; starts as this phone's own
+ (rgb)color; + (rgb)ink; + (rgb)key; + (void)next; + (NSString *)name;
@end

@interface Key : UIButton                        // piano key; `latched` keeps it down
+ (instancetype)symbol:(int)symbol frame:(CGRect)f accent:(BOOL)accent action:(void (^)(void))action;
+ (instancetype)title:(NSString *)title frame:(CGRect)f accent:(BOOL)accent action:(void (^)(void))action;
@property (nonatomic) BOOL latched;
- (void)repaint;
@end

@interface Toggle : UIControl                    // slide switch
@property (nonatomic) BOOL on;
@end

@interface Digits : UIView
@property (nonatomic, copy) NSString *text;
@end
