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
static NSString *const PrefNight=@"night";
static NSString *const PrefStart=@"nightStart";
static NSString *const PrefEnd=@"nightEnd";
static NSString *const PrefBands=@"bands";
static NSString *const PrefProfiles=@"profiles";
static NSString *const PrefSelection=@"selectedCoolingProfile";
static NSString *const PrefKeys=@"hotKeys";
static NSString *const PrefWheel=@"wheel";
static NSString *const PrefAlerts=@"alerts";
static const NSUInteger RuleLimit=12;

BOOL validInteger(id obj,NSInteger lo,NSInteger hi);
BOOL validRuleText(id text,NSUInteger limit);
BOOL validCooldown(id number);
BOOL validCondition(id value);
BOOL validNight(id start,id end);
BOOL decodeBands(id bands,KzBand *values,const KzSnapshot *device);
BOOL decodeCurve(id nodes,KzCurve *curve);
NSArray *encodeCurve(KzCurve curve);
KzProfile ruleProfile(NSString *name);
NSDictionary *matchingRule(NSArray *rules, NSSet<NSString *> *running, NSString *front, BOOL busy);
NSString *profileName(KzProfile profile);
NSString *triggerName(KzTrigger trigger);
void registerSettings(NSUserDefaults *prefs);
NSArray<NSDictionary<NSString *,NSString *> *> *storedRules(NSUserDefaults *prefs);
KzPlan coolingPlan(NSUserDefaults *prefs,KzProfile preset);

@interface KazeHistory : NSObject
@property (nonatomic,readonly) NSArray *points;
@property (nonatomic,readonly) NSArray *events;
- (void)log:(NSString *)description at:(int64_t)millis;
- (NSArray *)preview:(KzPlan)plan device:(const KzSnapshot *)device;
- (BOOL)record:(const KzSnapshot *)snapshot at:(int64_t)millis;
@end
