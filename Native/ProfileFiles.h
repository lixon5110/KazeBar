#import <Cocoa/Cocoa.h>

// Show a user-initiated file picker. The web panel cannot supply a path.
void presentProfileFile(NSWindow *parent,NSUserDefaults *prefs,BOOL importing,
                        void (^completion)(NSString *hint,BOOL changed));
