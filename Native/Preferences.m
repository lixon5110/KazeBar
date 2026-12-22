#import "Preferences.h"
#include <math.h>

BOOL validInteger(id obj,NSInteger lo,NSInteger hi) {
    if (![obj isKindOfClass:[NSNumber class]]) return NO;
    double v=[obj doubleValue];
    return isfinite(v) && trunc(v)==v && v>=lo && v<=hi;
}

BOOL validRuleText(id text, NSUInteger limit) {
    return [text isKindOfClass:NSString.class] && [text length]>0 && [text length]<=limit;
}

BOOL validCooldown(id number) {
    if (!validInteger(number,0,120)) return NO;
    NSInteger seconds=[number integerValue];
    return seconds==0 || seconds==30 || seconds==60 || seconds==120;
}

BOOL decodeCurve(id nodes,KzCurve *curve) {
    if (![nodes isKindOfClass:NSArray.class] || [nodes count]!=KZ_NODES) return NO;
    KzCurve draft={0};
    for (int i=0;i<KZ_NODES;i++) {
        NSArray *point=nodes[i];
        if (![point isKindOfClass:NSArray.class] || point.count!=2 ||
            !validInteger(point[0],40,80) || !validInteger(point[1],20,100)) return NO;
        draft.temperature[i]=[point[0] intValue];
        draft.percent[i]=[point[1] intValue];
    }
    if (!kz_curve_valid(&draft)) return NO;
    if (curve) *curve=draft;
    return YES;
}

NSArray *encodeCurve(KzCurve curve) {
    NSMutableArray *points=[NSMutableArray array];
    for (int i=0;i<KZ_NODES;i++) [points addObject:@[@(curve.temperature[i]),@(curve.percent[i])]];
    return points.copy;
}

KzProfile ruleProfile(NSString *name) {
    if ([name isEqual:@"system"]) return KZ_SYSTEM;
    if ([name isEqual:@"balanced"]) return KZ_BALANCED;
    if ([name isEqual:@"performance"]) return KZ_PERFORMANCE;
    if ([name isEqual:@"maximum"]) return KZ_MAXIMUM;
    return KZ_NONE;
}

NSString *profileName(KzProfile profile) {
    NSArray *names=@[@"",@"system",@"eco",@"balanced",@"performance",@"maximum"];
    return (unsigned)profile<names.count ? names[profile] : @"";
}

NSString *triggerName(KzTrigger trigger) {
    NSArray *names=@[@"base",@"app",@"power",@"load",@"rise",@"cooldown"];
    return (unsigned)trigger<names.count ? names[trigger] : @"base";
}

void registerSettings(NSUserDefaults *prefs) {
    [prefs registerDefaults:@{PrefVisible:@YES,PrefRPM:@NO,PrefTemp:@NO,PrefIcon:@YES,PrefLink:@YES,
        PrefDuration:@900,PrefCurve:@YES,PrefPredict:@YES,PrefPower:@NO,PrefCooldown:@30,PrefTurbo:@180,
        PrefNodes:encodeCurve(kz_default_curve())}];
    if (!kz_duration_ok((uint32_t)[prefs integerForKey:PrefDuration])) [prefs setInteger:900 forKey:PrefDuration];
    if (!kz_turbo_duration_ok((uint32_t)[prefs integerForKey:PrefTurbo])) [prefs setInteger:180 forKey:PrefTurbo];
    if (!validCooldown([prefs objectForKey:PrefCooldown])) [prefs removeObjectForKey:PrefCooldown];
    if (!decodeCurve([prefs arrayForKey:PrefNodes],NULL)) [prefs removeObjectForKey:PrefNodes];
    if (![prefs boolForKey:PrefIcon] && ![prefs boolForKey:PrefRPM] && ![prefs boolForKey:PrefTemp])
        [prefs setBool:YES forKey:PrefIcon];
}

NSArray<NSDictionary<NSString *,NSString *> *> *storedRules(NSUserDefaults *prefs) {
    NSMutableArray *rules=[NSMutableArray array];
    for (id record in [prefs arrayForKey:PrefRules]) {
        if (![record isKindOfClass:NSDictionary.class]) continue;
        NSString *identifier=record[@"id"], *name=record[@"name"];
        if (!validRuleText(identifier,255) || !validRuleText(name,160)) continue;
        if ([[rules valueForKey:@"id"] containsObject:identifier]) continue;
        // Version 0.2 records meant 'request maximum while open'.
        NSString *mode=record[@"mode"] ?: @"maximum";
        if (!ruleProfile(mode)) continue;
        [rules addObject:@{@"id":identifier,@"name":name,@"mode":mode}];
        if (rules.count==RuleLimit) break;
    }
    return rules.copy;
}

KzPlan coolingPlan(NSUserDefaults *prefs,KzProfile preset) {
    KzPlan plan={.profile=preset ?: KZ_BALANCED,.cooldown=(uint32_t)[prefs integerForKey:PrefCooldown]};
    if (preset || [prefs boolForKey:PrefCurve]) plan.flags|=KZ_CURVE;
    if ([prefs boolForKey:PrefPredict]) plan.flags|=KZ_PREDICT;
    if (!decodeCurve([prefs arrayForKey:PrefNodes],&plan.curve)) plan.curve=kz_default_curve();
    return plan;
}

@implementation KazeHistory {
    NSMutableArray<NSArray<NSNumber *> *> *_samples;
}
- (instancetype)init {
    self=[super init];
    if (self) _samples=[NSMutableArray array];
    return self;
}
- (NSArray *)points { return _samples.copy; }
- (BOOL)record:(const KzSnapshot *)snapshot at:(int64_t)millis {
    int64_t last=_samples.lastObject.firstObject.longLongValue;
    if (last>millis) [_samples removeAllObjects]; // wall clock adjusted backwards
    else if (last && millis-last<4900) return NO;
    while (_samples.count && (_samples.firstObject.firstObject.longLongValue<millis-3600000 || _samples.count>=736))
        [_samples removeObjectAtIndex:0];
    NSMutableArray *row=[NSMutableArray arrayWithObjects:@(millis),@(snapshot->hottest),nil];
    for (int i=0;i<snapshot->count;i++) [row addObject:@(snapshot->fans[i].rpm)];
    [_samples addObject:row.copy];
    return YES;
}
@end
