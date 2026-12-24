#import <Cocoa/Cocoa.h>

typedef NS_ENUM(NSUInteger,KazeShortcut) {
    KazeBalanced=1, KazePerformance, KazeTurbo, KazeAutomatic
};

@interface KazeKeys : NSObject
- (BOOL)enable:(void (^)(KazeShortcut shortcut))perform;
- (void)disable;
- (void)clearHeldKeys;
@end

// Hit-tests only scroll events. All other hit tests go to the normal status
// button, including primary clicks, secondary clicks and VoiceOver actions.
@interface KazeWheel : NSView
@property(nonatomic,copy) void (^onStep)(int step,BOOL second);
@end
#ifdef KAZE_SMOKE
BOOL kz_test_shortcuts(void);
#endif
