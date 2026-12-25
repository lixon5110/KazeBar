#import <Cocoa/Cocoa.h>

#ifdef KAZE_SMOKE
BOOL kz_test_profile_files(NSData *encoded);
#endif

// Show a user-initiated file picker. The web panel cannot supply a path.
void presentProfileFile(NSWindow *parent,NSUserDefaults *prefs,BOOL importing,
                        void (^completion)(NSString *hint,BOOL changed,BOOL failed));
