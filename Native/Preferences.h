#import <Foundation/Foundation.h>
#import "Session.h"

static NSString *const PrefVisible=@"menuBarVisible";
static NSString *const PrefRPM=@"menuBarRPM";
static NSString *const PrefIcon=@"menuBarIcon";
static NSString *const PrefTemp=@"menuBarTemp";
static NSString *const PrefLink=@"linkFans";
static NSString *const PrefDuration=@"seconds";
static NSString *const PrefRules=@"boostApplications";
static NSString *const PrefCurve=@"temperatureCurve";
static NSString *const PrefNodes=@"curveNodes";
static NSString *const PrefPredict=@"predict";
static NSString *const PrefPower=@"powerAware";
static NSString *const PrefCooldown=@"cooldown";
static NSString *const PrefTurbo=@"turboSeconds";
static const NSUInteger RuleLimit=12;

BOOL validInteger(id obj,NSInteger lo,NSInteger hi);
BOOL validRuleText(id text,NSUInteger limit);
BOOL validCooldown(id number);
BOOL decodeCurve(id nodes,KzCurve *curve);
NSArray *encodeCurve(KzCurve curve);
KzProfile ruleProfile(NSString *name);
NSString *profileName(KzProfile profile);
NSString *triggerName(KzTrigger trigger);
void registerSettings(NSUserDefaults *prefs);
NSArray<NSDictionary<NSString *,NSString *> *> *storedRules(NSUserDefaults *prefs);
KzPlan coolingPlan(NSUserDefaults *prefs,KzProfile preset);

@interface KazeHistory : NSObject
@property (nonatomic,readonly) NSArray *points;
- (BOOL)record:(const KzSnapshot *)snapshot at:(int64_t)millis;
@end
