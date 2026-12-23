#import "Preferences.h"

static const NSUInteger KazeProfileLimit=12;
static const NSUInteger KazeFileLimit=512*1024;
NSArray *profileLibrary(NSUserDefaults *prefs);
NSDictionary *profileSettings(NSUserDefaults *prefs);
void applySettings(NSUserDefaults *prefs,NSDictionary *settings);
BOOL usableSettings(NSDictionary *settings);
NSData *exportSettings(NSUserDefaults *prefs);
NSDictionary *importSettings(NSData *bytes);
