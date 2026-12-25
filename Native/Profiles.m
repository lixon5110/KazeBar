#import "KazeStrings.h"
#import "Profiles.h"

// Always reconstruct a small allow-listed document. A shared configuration
// cannot enable login items, shortcuts, change visibility or grant control.
static BOOL shape(id obj,NSArray *keys) {
    if (![obj isKindOfClass:NSDictionary.class] || [obj count]!=keys.count) return NO;
    for (NSString *key in keys) if (!obj[key]) return NO;
    return YES;
}

static BOOL toggle(id n) {
    return [n isKindOfClass:NSNumber.class] && CFGetTypeID((__bridge CFTypeRef)n)==CFBooleanGetTypeID();
}

static BOOL validRules(id rows) {
    if (![rows isKindOfClass:NSArray.class] || [rows count]>RuleLimit) return NO;
    NSMutableSet *seen=[NSMutableSet set];
    for (id row in rows) {
        if (!shape(row,@[@"id",@"name",@"mode",@"when"]) ||
            !validRuleText(row[@"id"],255) || !validRuleText(row[@"name"],160) ||
            !ruleProfile(row[@"mode"]) || !validCondition(row[@"when"]) ||
            [seen containsObject:row[@"id"]]) return NO;
        [seen addObject:row[@"id"]];
    }
    return YES;
}

static BOOL validSettings(id values) {
    if (!shape(values,@[PrefNodes,PrefBands,PrefRules,PrefCurve,PrefPower,PrefPredict,
                        PrefCooldown,PrefNight,PrefStart,PrefEnd])) return NO;
    if (!toggle(values[PrefCurve]) || !toggle(values[PrefPower]) ||
        !toggle(values[PrefPredict]) || !toggle(values[PrefNight])) return NO;
    if (toggle(values[PrefStart]) || toggle(values[PrefEnd]) || toggle(values[PrefCooldown])) return NO;
    if (!validNight(values[PrefStart],values[PrefEnd]) || !validCooldown(values[PrefCooldown]) ||
        !decodeCurve(values[PrefNodes],NULL) || !decodeBands(values[PrefBands],NULL,NULL) ||
        !validRules(values[PrefRules])) return NO;
    for (NSArray *pair in values[PrefBands]) if (toggle(pair[0]) || toggle(pair[1])) return NO;
    return YES;
}

BOOL usableSettings(NSDictionary *settings) {
    return [settings[PrefCurve] boolValue] || [settings[PrefPower] boolValue] ||
           [settings[PrefNight] boolValue] || [settings[PrefRules] count]>0;
}

static BOOL validLibrary(id profiles) {
    if (![profiles isKindOfClass:NSArray.class] || [profiles count]>KazeProfileLimit) return NO;
    NSMutableSet *seen=[NSMutableSet set];
    for (id entry in profiles) {
        if (!shape(entry,@[@"name",@"settings"]) || !validRuleText(entry[@"name"],16) ||
            ![entry[@"name"] isEqual:[entry[@"name"] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet]] ||
            [seen containsObject:entry[@"name"]] || !validSettings(entry[@"settings"]) ||
            !usableSettings(entry[@"settings"])) return NO;
        [seen addObject:entry[@"name"]];
    }
    return YES;
}

NSDictionary *profileSettings(NSUserDefaults *prefs) {
    return @{PrefNodes:[prefs arrayForKey:PrefNodes] ?: encodeCurve(kz_default_curve()),
             PrefBands:[prefs arrayForKey:PrefBands] ?: @[],PrefRules:storedRules(prefs),
             PrefCurve:@([prefs boolForKey:PrefCurve]),PrefPower:@([prefs boolForKey:PrefPower]),
             PrefPredict:@([prefs boolForKey:PrefPredict]),PrefCooldown:@([prefs integerForKey:PrefCooldown]),
             PrefNight:@([prefs boolForKey:PrefNight]),PrefStart:@([prefs integerForKey:PrefStart]),
             PrefEnd:@([prefs integerForKey:PrefEnd])};
}

void applySettings(NSUserDefaults *prefs,NSDictionary *settings) {
    if (!validSettings(settings)) return;
    for (NSString *key in settings) [prefs setObject:settings[key] forKey:key];
}

// Loading a template must not silently discard a custom curve or app list.
// Only the last unnamed configuration stays here. It is never exported.
static NSString *const previousKey=@"lastCustomCooling";
BOOL loadProfile(NSUserDefaults *prefs,NSDictionary *settings) {
    if (!validSettings(settings)) return NO;
    NSDictionary *old=profileSettings(prefs);
    if (![old isEqual:settings] && validSettings(old) &&
        ![[profileLibrary(prefs) valueForKey:@"settings"] containsObject:old])
        [prefs setObject:old forKey:previousKey];
    applySettings(prefs,settings);
    return YES;
}

BOOL canRecoverCustom(NSUserDefaults *prefs) {
    return validSettings([prefs dictionaryForKey:previousKey]);
}

BOOL recoverCustom(NSUserDefaults *prefs) {
    NSDictionary *saved=[prefs dictionaryForKey:previousKey];
    if (!validSettings(saved)) return NO;
    forgetCustom(prefs);
    return loadProfile(prefs,saved);
}

void forgetCustom(NSUserDefaults *prefs) { [prefs removeObjectForKey:previousKey]; }

static NSDictionary *example(NSString *name,KzCurve curve,BOOL predict) {
    NSDictionary *values=@{PrefNodes:encodeCurve(curve),PrefBands:@[],PrefRules:@[],
        PrefCurve:@YES,PrefPower:@NO,PrefPredict:@(predict),PrefCooldown:@30,
        PrefNight:@NO,PrefStart:@1320,PrefEnd:@420};
    return @{@"name":name,@"settings":values};
}

NSArray *profileLibrary(NSUserDefaults *prefs) {
    NSArray *saved=[prefs arrayForKey:PrefProfiles];
    if (validLibrary(saved)) return saved;
    return @[example(KZL(presetGaming),(KzCurve){{45,54,63,72},{36,60,82,100}},YES),
             example(KZL(presetEditing),(KzCurve){{50,59,68,76},{32,55,80,100}},YES),
             example(KZL(presetOffice),kz_default_curve(),NO),
             example(KZL(presetNight),(KzCurve){{59,66,73,79},{22,42,70,100}},NO)];
}

NSData *exportSettings(NSUserDefaults *prefs) {
    NSDictionary *settings=profileSettings(prefs);
    if (!validSettings(settings)) return nil;
    NSDictionary *file=@{@"format":@"io.github.lixon5110.KazeBar",@"version":@1,
        @"current":settings,@"profiles":profileLibrary(prefs),
        @"duration":@([prefs integerForKey:PrefDuration]),@"turbo":@([prefs integerForKey:PrefTurbo])};
    NSData *data=[NSJSONSerialization dataWithJSONObject:file options:NSJSONWritingSortedKeys error:NULL];
    return data.length<=KazeFileLimit ? data : nil;
}

NSDictionary *importSettings(NSData *data) {
    if (!data.length || data.length>KazeFileLimit) return nil;
    id file=[NSJSONSerialization JSONObjectWithData:data options:0 error:NULL];
    if (!shape(file,@[@"format",@"version",@"current",@"profiles",@"duration",@"turbo"]) ||
        ![file[@"format"] isEqual:@"io.github.lixon5110.KazeBar"] ||
        toggle(file[@"version"]) || !validInteger(file[@"version"],1,1) ||
        !validInteger(file[@"duration"],300,1800) || !kz_duration_ok([file[@"duration"] unsignedIntValue]) ||
        !validInteger(file[@"turbo"],60,300) || !kz_turbo_duration_ok([file[@"turbo"] unsignedIntValue]) ||
        !validSettings(file[@"current"]) || !validLibrary(file[@"profiles"])) return nil;
    return file;
}
