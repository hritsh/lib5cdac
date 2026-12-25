// The two drawers behind the deck, and the pairing question.
#import "Kit.h"
@interface Drawer : UIView
- (instancetype)initWithTitle:(NSString *)title;
- (void)refresh;
- (void)show:(UIView *)on;
- (void)hide;
@property (nonatomic, readonly) BOOL shown;
@end
@interface EQDrawer : Drawer @end
@interface SourceDrawer : Drawer @end
@interface PairAsk : UIView
+ (void)updateIn:(UIView *)root;                 // shows or hides itself from the daemon's state
@end
