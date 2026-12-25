// A second app for the AppKit focus test. It has no controller, WebKit,
// Apple Events or input injection. It is never copied into KazeBar.app.
#import <Cocoa/Cocoa.h>
#import <dispatch/dispatch.h>

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        NSWindow *window=[[NSWindow alloc] initWithContentRect:NSMakeRect(80,120,200,90)
                                                   styleMask:NSWindowStyleMaskTitled
                                                     backing:NSBackingStoreBuffered defer:NO];
        window.title=@"KazeBar · Focus test";
        window.releasedWhenClosed=NO;
        dispatch_async(dispatch_get_main_queue(),^{
            [window makeKeyAndOrderFront:nil];
            [NSApp activateIgnoringOtherApps:YES];
        });
        // Stop even if the parent test aborts.
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,15*NSEC_PER_SEC),dispatch_get_main_queue(),^{
            [NSApp terminate:nil];
        });
        [NSApp run];
    }
    return 0;
}
