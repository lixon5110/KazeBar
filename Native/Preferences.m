#import "Preferences.h"
#include <math.h>
#include <string.h>

BOOL validInteger(id obj,NSInteger lo,NSInteger hi) {
    if (![obj isKindOfClass:[NSNumber class]]) return NO;
    double v=[obj doubleValue];
    return isfinite(v) && trunc(v)==v && v>=lo && v<=hi;
}

BOOL validRuleText(id text, NSUInteger limit) {
    return [text isKindOfClass:NSString.class] && [text length]>0 && [text length]<=limit &&
        [[text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet] length]>0 &&
        [text rangeOfCharacterFromSet:NSCharacterSet.controlCharacterSet].location==NSNotFound;
}

BOOL validCondition(id value) {
    return [@[@"running",@"front",@"busy"] containsObject:value ?: @""];
}

BOOL validNight(id start,id end) {
    return validInteger(start,0,1439) && validInteger(end,0,1439) && [start intValue]!=[end intValue];
}

BOOL decodeBands(id bands,KzBand *values,const KzSnapshot *device) {
    if (![bands isKindOfClass:NSArray.class] || [bands count]>KZ_MAX_FANS ||
        (device && [bands count]!=(NSUInteger)device->count)) return NO;
    KzBand parsed[KZ_MAX_FANS]={0};
    for (NSUInteger i=0;i<[bands count];i++) {
        NSArray *pair=bands[i];
        if (![pair isKindOfClass:NSArray.class] || pair.count!=2 ||
            !validInteger(pair[0],0,KZ_MAX_RPM-1) || !validInteger(pair[1],0,KZ_MAX_RPM-1)) return NO;
        int low=[pair[0] intValue],high=[pair[1] intValue];
        if (!low && !high) continue;
        if (low<1 || low>=high) return NO;
        if (device && (low<device->fans[i].minimum || high>=device->fans[i].maximum)) return NO;
        parsed[i]=(KzBand){low,high};
    }
    if (values) memcpy(values,parsed,sizeof(parsed));
    return YES;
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

// Keep foreground, load and priority decisions independent of the workspace.
// A missing frontmost app must never turn a foreground rule into a launch rule.
NSDictionary *matchingRule(NSArray *rules, NSSet<NSString *> *running, NSString *front, BOOL busy) {
    NSDictionary *best=nil;
    KzProfile highest=KZ_NONE;
    for (NSDictionary *rule in rules) {
        NSString *identifier=rule[@"id"];
        if (![running containsObject:identifier]) continue;
        if ([rule[@"when"] isEqual:@"front"] && ![identifier isEqual:front]) continue;
        if ([rule[@"when"] isEqual:@"busy"] && !busy) continue;
        KzProfile profile=ruleProfile(rule[@"mode"]);
        if (profile>highest) {
            best=rule;
            highest=profile;
        }
    }
    return best;
}

NSString *profileName(KzProfile profile) {
    NSArray *names=@[@"",@"system",@"eco",@"balanced",@"performance",@"maximum"];
    return (unsigned)profile<names.count ? names[profile] : @"";
}

NSString *triggerName(KzTrigger trigger) {
    NSArray *names=@[@"base",@"app",@"power",@"load",@"rise",@"cooldown",@"night"];
    return (unsigned)trigger<names.count ? names[trigger] : @"base";
}

void registerSettings(NSUserDefaults *prefs) {
    [prefs registerDefaults:@{PrefVisible:@YES,PrefRPM:@NO,PrefTemp:@NO,PrefIcon:@YES,PrefLink:@YES,
        PrefDuration:@900,PrefCurve:@YES,PrefPredict:@YES,PrefPower:@NO,PrefCooldown:@30,PrefTurbo:@180,
        PrefNight:@NO,PrefStart:@1320,PrefEnd:@420,PrefBands:@[],PrefKeys:@NO,PrefWheel:@NO,PrefAlerts:@YES,
        PrefNodes:encodeCurve(kz_default_curve())}];
    if (!validNight([prefs objectForKey:PrefStart],[prefs objectForKey:PrefEnd])) {
        [prefs removeObjectForKey:PrefStart];
        [prefs removeObjectForKey:PrefEnd];
        [prefs setBool:NO forKey:PrefNight];
    }
    if (!decodeBands([prefs objectForKey:PrefBands],NULL,NULL)) [prefs removeObjectForKey:PrefBands];
    // Validate before narrowing. Corrupt values such as 2^32 + 300 would
    // otherwise pass the helper's duration check and break JSON round trips.
    if (!validInteger([prefs objectForKey:PrefDuration],300,1800) ||
        !kz_duration_ok((uint32_t)[prefs integerForKey:PrefDuration])) [prefs setInteger:900 forKey:PrefDuration];
    if (!validInteger([prefs objectForKey:PrefTurbo],60,300) ||
        !kz_turbo_duration_ok((uint32_t)[prefs integerForKey:PrefTurbo])) [prefs setInteger:180 forKey:PrefTurbo];
    for (NSString *key in @[PrefVisible,PrefRPM,PrefIcon,PrefTemp,PrefLink,PrefCurve,PrefPredict,
                            PrefPower,PrefNight,PrefKeys,PrefWheel,PrefAlerts])
        if (!validInteger([prefs objectForKey:key],0,1)) [prefs removeObjectForKey:key];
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
        NSString *when=record[@"when"] ?: @"running";
        if (!ruleProfile(mode) || !validCondition(when)) continue;
        [rules addObject:@{@"id":identifier,@"name":name,@"mode":mode,@"when":when}];
        if (rules.count==RuleLimit) break;
    }
    return rules.copy;
}

KzPlan coolingPlan(NSUserDefaults *prefs,KzProfile preset) {
    KzPlan plan={.profile=preset ?: KZ_BALANCED,.cooldown=(uint32_t)[prefs integerForKey:PrefCooldown]};
    if (preset || [prefs boolForKey:PrefCurve]) plan.flags|=KZ_CURVE;
    if ([prefs boolForKey:PrefPredict]) plan.flags|=KZ_PREDICT;
    if (!decodeCurve([prefs arrayForKey:PrefNodes],&plan.curve)) plan.curve=kz_default_curve();
    decodeBands([prefs arrayForKey:PrefBands],plan.bands,NULL);
    return plan;
}

@implementation KazeHistory {
    NSMutableArray<NSArray<NSNumber *> *> *_samples;
    NSMutableArray<NSArray *> *_log;
}
- (instancetype)init {
    self=[super init];
    if (self) { _samples=[NSMutableArray array]; _log=[NSMutableArray array]; }
    return self;
}
- (NSArray *)points { return _samples.copy; }
- (NSArray *)events { return _log.copy; }
- (void)pruneEvents:(int64_t)millis {
    if ([_log.lastObject.firstObject longLongValue]>millis) [_log removeAllObjects];
    while (_log.count && [_log.firstObject.firstObject longLongValue]<millis-3600000)
        [_log removeObjectAtIndex:0];
}
- (void)log:(NSString *)description at:(int64_t)millis {
    if (!description.length) return;
    [self pruneEvents:millis];
    if (_log.count>=3600) [_log removeObjectAtIndex:0];
    [_log addObject:@[@(millis),description.copy]];
}
// Evaluate only the draft base curve and its acoustic settings. Samples are
// observations, not a model of how much a different speed would cool the CPU.
- (NSArray *)preview:(KzPlan)plan device:(const KzSnapshot *)device {
    if (!kz_plan_valid(&plan) || device->count<1 || device->count>KZ_MAX_FANS) return @[];
    for (int i=0;i<device->count;i++) {
        const KzFan *f=&device->fans[i];
        if (f->minimum<=0 || f->maximum<=f->minimum || f->maximum>KZ_MAX_RPM) return @[];
    }
    plan.flags=KZ_CURVE;
    plan.profile=KZ_BALANCED;
    int64_t cutoff=_samples.lastObject.firstObject.longLongValue-1800000;
    uint64_t last=0;
    KzPolicy policy={0};
    NSMutableArray *rows=[NSMutableArray array];
    for (NSArray<NSNumber *> *sample in _samples) {
        if (sample[0].longLongValue<cutoff) continue;
        uint64_t at=sample[0].unsignedLongLongValue;
        if (at-last>12000) policy=(KzPolicy){0};
        last=at;
        int temp=sample[1].intValue;
        KzDecision d=kz_policy_step(&policy,&plan,(KzSignals){0},temp,at);
        NSMutableArray *values=[NSMutableArray arrayWithObjects:sample[0],sample[1],nil];
        for (int i=0;i<device->count;i++) {
            const KzFan *f=&device->fans[i];
            int goal=f->minimum+(f->maximum-f->minimum)*(int)d.percent/100;
            [values addObject:sample.count>(NSUInteger)i+2?sample[i+2]:@(-1)];
            [values addObject:d.percent ? @(kz_avoid(f,goal,plan.bands[i])) : @(-1)];
        }
        [rows addObject:values.copy];
    }
    return rows.copy;
}
- (BOOL)record:(const KzSnapshot *)snapshot at:(int64_t)millis {
    [self pruneEvents:millis];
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
