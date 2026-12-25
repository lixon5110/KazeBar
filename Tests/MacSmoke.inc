// Compiled into a separate executable. It has no SMC or authorization path.
- (void)smokeSettings {
    NSUserDefaults *temp=[[NSUserDefaults alloc] initWithSuiteName:@"io.github.lixon5110.KazeBar.TestSettings"];
    [temp removePersistentDomainForName:@"io.github.lixon5110.KazeBar.TestSettings"];
    [temp setObject:@[@{@"id":@"one",@"name":@"Legacy"},
                      @{@"id":@"blank",@"name":@"  "},
                      @{@"id":@"two",@"name":@"Editor",@"mode":@"performance"},
                      @{@"id":@"one",@"name":@"Duplicate"},
                      @{@"id":@"bad",@"name":@"Bad",@"mode":@"invalid"}] forKey:PrefRules];
    [temp setObject:@[@45,@46] forKey:PrefNodes];
    [temp setInteger:4294967596LL forKey:PrefDuration];
    [temp setInteger:4294967356LL forKey:PrefTurbo];
    [temp setObject:@"yes" forKey:PrefKeys];
    [temp setObject:@[] forKey:PrefVisible];
    registerSettings(temp);
    NSArray *rules=storedRules(temp);
    if (rules.count!=2 || ![rules[0][@"mode"] isEqual:@"maximum"] ||
        ![rules[1][@"mode"] isEqual:@"performance"] ||
        [temp integerForKey:PrefDuration]!=900 || [temp integerForKey:PrefTurbo]!=180 ||
        ![temp boolForKey:PrefVisible] || [temp boolForKey:PrefKeys] ||
        !decodeCurve([temp arrayForKey:PrefNodes],NULL)) exit(18);
    KzPlan plan=coolingPlan(temp,KZ_PERFORMANCE);
    if (!kz_plan_valid(&plan) || plan.profile!=KZ_PERFORMANCE) exit(19);
    if (![rules[0][@"when"] isEqual:@"running"]) exit(29);
    NSArray *cases=@[
        @{@"id":@"editor",@"name":@"剪辑",@"mode":@"performance",@"when":@"front"},
        @{@"id":@"render",@"name":@"渲染",@"mode":@"maximum",@"when":@"busy"},
        @{@"id":@"office",@"name":@"办公",@"mode":@"system",@"when":@"running"}];
    NSSet *pair=[NSSet setWithObjects:@"editor",@"render",nil];
    NSSet *all=[pair setByAddingObject:@"office"];
    if (matchingRule(cases,pair,nil,NO) || matchingRule(cases,pair,@"render",NO) ||
        matchingRule(cases,[NSSet set],@"editor",YES) ||
        matchingRule(cases,all,@"editor",NO)!=cases[0] ||
        matchingRule(cases,all,@"editor",YES)!=cases[1] ||
        matchingRule(cases,all,@"other",NO)!=cases[2] ||
        matchingRule(cases,all,nil,YES)!=cases[1]) exit(54);
    puts("PASS foreground fixtures: missing, inactive, foreground, busy and simultaneous rules");
    [temp setObject:rules forKey:PrefRules];
    [temp setObject:@[@[@2800,@3100],@[@3500,@3800]] forKey:PrefBands];
    [temp setBool:YES forKey:PrefNight];
    NSData *encoded=exportSettings(temp);
    if (!encoded || [importSettings(encoded)[@"profiles"] count]!=4) exit(30);
    if (!kz_test_profile_files(encoded)) exit(70);
    puts("PASS profile files: valid local JSON, directory, remote URL, symlink, FIFO, empty and oversized file");
    NSDictionary *file=importSettings(encoded);
    [temp setBool:NO forKey:PrefNight];
    applySettings(temp,file[@"current"]);
    if (![temp boolForKey:PrefNight] || ![profileSettings(temp) isEqual:file[@"current"]]) exit(31);
    if (importSettings([@"{}" dataUsingEncoding:NSUTF8StringEncoding]) ||
        importSettings([NSMutableData dataWithLength:KazeFileLimit+1])) exit(32);
    for (id bad in @[@-1,@1,@"yes",NSNull.null,@[],@{}]) {
        NSMutableDictionary *broken=[file mutableCopy];
        NSMutableDictionary *curr=[file[@"current"] mutableCopy];
        curr[PrefNight]=bad;
        broken[@"current"]=curr;
        if (importSettings([NSJSONSerialization dataWithJSONObject:broken options:0 error:NULL])) exit(33);
    }
    NSMutableDictionary *extra=file.mutableCopy;
    extra[PrefKeys]=@YES;
    if (importSettings([NSJSONSerialization dataWithJSONObject:extra options:0 error:NULL])) exit(34);
    [extra removeObjectForKey:PrefKeys];
    extra[@"duration"]=@30000;
    if (importSettings([NSJSONSerialization dataWithJSONObject:extra options:0 error:NULL])) exit(35);
    extra=file.mutableCopy;
    extra[@"profiles"]=@[file[@"profiles"][0],file[@"profiles"][0]];
    if (importSettings([NSJSONSerialization dataWithJSONObject:extra options:0 error:NULL])) exit(36);
    NSDictionary *custom=profileSettings(temp);
    NSArray *examples=profileLibrary(temp);
    if (!loadProfile(temp,examples[0][@"settings"]) || !canRecoverCustom(temp) ||
        !loadProfile(temp,examples[2][@"settings"]) || !recoverCustom(temp) ||
        ![profileSettings(temp) isEqual:custom] || canRecoverCustom(temp)) exit(43);
    puts("PASS custom settings: restoring unnamed preferences after two switches");
    puts("PASS config: app rule migration, JSON round trip, corrupt, duplicate, extra, oversized and invalid values");
    [temp removePersistentDomainForName:@"io.github.lixon5110.KazeBar.TestSettings"];
    KazeHistory *history=[KazeHistory new];
    KzSnapshot sample={.count=2,.hottest=54};
    for (NSInteger i=0;i<=4000;i++) [history record:&sample at:1800000000000LL+i*1000];
    if (history.points.count!=721 || [history.points.firstObject count]!=4) exit(20);
    [history record:&sample at:1700000000000LL];
    if (history.points.count!=1) exit(21);
    [history record:&sample at:1800000000000LL];
    if (history.points.count!=1) exit(22);
    sample.fans[0]=(KzFan){.minimum=1200,.maximum=6000,.rpm=2200};
    sample.fans[1]=(KzFan){.minimum=1300,.maximum=6450,.rpm=2300};
    sample.hottest=55;
    [history record:&sample at:1800000005000LL];
    plan=(KzPlan){.flags=KZ_CURVE,.profile=KZ_BALANCED,.curve=kz_default_curve(),.bands={{2600,2800}}};
    NSArray *preview=[history preview:plan device:&sample];
    if (preview.count!=2 || [preview[0][3] intValue]!=-1 ||
        [preview[1][3] intValue]!=2850 || [preview[1][5] intValue]!=2845) exit(37);
    [history log:@"activity" at:1800000005000LL];
    [history log:@"activity 2" at:1800000006000LL];
    if (history.events.count!=2) exit(38);
    [history record:&sample at:1800003607000LL];
    if (history.events.count) exit(39);
    [history log:@"pending" at:1800003607000LL];
    [history record:&sample at:1700000000000LL];
    if (history.events.count) exit(40);
    puts("PASS simulation and history: two-fan replay, acoustic correction, event retention and clock changes");
    KzMeter meter={0};
    KzMetrics actual=kz_metrics(&meter);
    if (actual.cpu!=-1 || actual.gpu>100 || actual.gpu< -1) exit(23);
    actual=kz_metrics(&meter);
    if (actual.cpu>100 || actual.cpu< -1 || actual.power>KzOnAC) exit(24);
    if (!kz_test_shortcuts()) exit(44);
    puts("PASS native shortcuts: conflict rollback, retry, four chords, duplicate suppression and local wheel steps");
    puts("PASS native settings: rule migration, preference validation, metrics and rolling history");
}

// These data are only used for the labeled README screenshots.
- (void)smokeHistory {
    int64_t end=(int64_t)(NSDate.date.timeIntervalSince1970*1000);
    for (int i=-300;i<=60;i++) {
        double load=i<0 ? .5+.35*sin(i/19.)+.13*cos(i/8.) :
            (i<12 ? 0 : i<24 ? (i-12)/12.0 : i<35 ? 1.0 : i<54 ? (54-i)/19.0 : 0);
        KzSnapshot sample={.count=2,.hottest=46+(int)(load*24+sin(i*1.31)+cos(i*.42))};
        sample.fans[0].rpm=2340+(int)(load*2190+65*sin(i*.44));
        sample.fans[1].rpm=2680+(int)(load*2550+74*cos(i*.53));
        [_history record:&sample at:end-(60-i)*5000];
    }
    [_history log:(KAZE_ENGLISH ? @"Balanced · Set 2690 / 2860 RPM" : @"均衡曲线 · 设定 2690 / 2860 RPM") at:end-220000];
    [_history log:(KAZE_ENGLISH ? @"Load increase · Raised to 3920 / 4130 RPM" : @"负载升高 · 提速 3920 / 4130 RPM") at:end-202000];
    [_history log:(KAZE_ENGLISH ? @"Final Cut Pro · Raised to 4780 / 5080 RPM" : @"Final Cut Pro · 提速 4780 / 5080 RPM") at:end-170000];
    [_history log:(KAZE_ENGLISH ? @"Cooldown · Reduced to 4120 / 4350 RPM" : @"延时散热 · 降速 4120 / 4350 RPM") at:end-112000];
    [_history log:(KAZE_ENGLISH ? @"Balanced · Reduced to 2940 / 3100 RPM" : @"均衡曲线 · 降速 2940 / 3100 RPM") at:end-70000];
    [_history log:(KAZE_ENGLISH ? @"Balanced · Returned to macOS" : @"均衡曲线 · 交还系统") at:end-36000];
    _historyDirty=YES;
}
- (void)smokeFixtures:(int)n {
    _sampleAt=_metricsAt=kz_millis();
    _snapshot=(KzSnapshot){.count=n,.hottest=46,.thermal=0,.status=n?KZ_OK:KZ_FANLESS};
    for (int i=0;i<n;i++) {
        int actual=_phase==Active?3086+i*209:2340+i*340;
        _snapshot.fans[i]=(KzFan){.rpm=actual,.minimum=1200+i*100,.maximum=6100+i*350,.target=i?3297:3100};
    }
    [self refreshStatus];[self render];
}

- (void)smokeHotFixture:(int)n {
    _sampleAt=kz_millis();
    _snapshot=(KzSnapshot){.count=n,.hottest=91,.thermal=0,.status=KZ_OK};
    for (int i=0;i<n;i++) {
        int actual=i?5111:4737;
        _snapshot.fans[i]=(KzFan){.rpm=actual,.minimum=2317,.maximum=7826,.target=actual};
    }
    [self refreshStatus];[self render];
}

// Run the native bridge and the unprivileged test guard together. Feed
// the same callbacks used by the mouse monitor and application delegate
// without synthesizing system-wide clicks or requesting accessibility.
- (void)smokeHot:(int)stage {
    static int tries=0,peer=-1;
    static uint64_t lastReply=0;
    static NSTask *focusPeer;
    if (++tries>140 || _issue!=KZ_OK) {
        fprintf(stderr,"Hot smoke stopped at stage %d, phase %d, issue %s\n",stage,_phase,kz_error_key(_issue));
        fprintf(stderr,"AppKit active=%d visible=%d monitor=%d otherRunning=%d otherActive=%d\n",
            NSApp.active,_panel.visible,_outsideClicks!=nil,focusPeer.running,
            focusPeer && [NSRunningApplication runningApplicationWithProcessIdentifier:focusPeer.processIdentifier].active);
        exit(80);
    }
    switch (stage) {
        case 0: {
            if (!_panel.visible || !_outsideClicks) exit(81);
            _picking=YES;
            [self dismissForOutsideClick];
            if (!_panel.visible || !_outsideClicks) exit(82);
            _picking=NO;_phase=Authorizing;
            NSNotification *resign=[NSNotification notificationWithName:NSApplicationDidResignActiveNotification object:NSApp];
            [self applicationDidResignActive:resign];
            if (!_panel.visible || !_outsideClicks) exit(83);
            _phase=Idle;
            [self applicationDidResignActive:resign];
            if (_panel.visible || _outsideClicks || !_hideTime) exit(84);
            [self showPanel:nil];
            if (!_panel.visible || !_outsideClicks || _hideTime) exit(85);
            [_prefs setBool:NO forKey:PrefLink];
            [_prefs setBool:YES forKey:PrefWheel];
            [_prefs setBool:YES forKey:PrefCurve];
            _rules=@[];
            [self smokeHotFixture:KAZE_TEST_FANS];
            if (![self canStartControl]) exit(86);
            [_web evaluateJavaScript:@"(()=>{const b=document.getElementById('apply');"
                "const en=document.documentElement.lang==='en';"
                "if (b.disabled||b.innerText!==(en?'Full Speed':'全速散热')) return false;"
                "const fields=[...document.querySelectorAll('#rows .number')];"
                "if (fields.some(n=>n.disabled||n.value!=='7826')) return false;"
                "const first=fields[0];first.focus();first.value='0';first.dispatchEvent(new Event('input'));"
                "if (!b.disabled) return false;first.blur();"
                "if (!b.disabled||first.value!=='0') return false;"
                "fields.forEach((n,i)=>{n.value=i?'6500':'6000';n.dispatchEvent(new Event('input'));});"
                "b.dispatchEvent(new Event('pointerdown'));"
                "first.value='6100';first.dispatchEvent(new Event('input'));"
                "b.dispatchEvent(new MouseEvent('click',{detail:1,bubbles:true}));"
                "if (b.disabled) return false;"
                "first.value='6000';first.dispatchEvent(new Event('input'));"
                "b.click();return true})()" completionHandler:^(id result,NSError *err){
                    if (err || ![result boolValue]) exit(87);
                    printf("PASS native invalid draft: %d fans, blur and changed target during press\n",KAZE_TEST_FANS);
                }];
            stage++;
            break;
        }
        case 1:
            if (_phase==Active) {
                if (_goals[0]!=6000 || (KAZE_TEST_FANS==2 && _goals[1]!=6500)) exit(88);
                _snapshot.status=KZ_IN_USE;
                for (int i=0;i<KAZE_TEST_FANS;i++)
                    _snapshot.fans[i].target=_snapshot.fans[i].rpm=_goals[i];
                uint32_t serial=_serial;
                [self wheelStep:-1 second:NO];
                if (_serial!=serial || ![self canChangeControl]) exit(89);
                peer=_peer;lastReply=_lastReply;
                [self dismissForOutsideClick];
                if (_panel.visible || _outsideClicks || !_hideTime || _phase!=Active) exit(90);
                stage++;
            }
            break;
        case 2:
            if (_lastReply>lastReply) {
                if (_panel.visible || _peer!=peer || _phase!=Active || _goals[0]!=6000) exit(91);
                [self showPanel:nil];
                stage=7;
            }
            break;
        case 7:
            // Transfer focus to an independent app. Just asking a menu
            // agent to deactivate leaves it active on some macOS desktops.
            if (NSApp.active && _panel.visible) {
                if (!_outsideClicks || _phase!=Active || _peer!=peer) exit(97);
                focusPeer=[NSTask new];
                NSString *dir=guardPath().stringByDeletingLastPathComponent;
                focusPeer.executableURL=[NSURL fileURLWithPath:[dir stringByAppendingPathComponent:@"FocusPeer"]];
                NSError *error=nil;
                if (![focusPeer launchAndReturnError:&error]) {
                    NSLog(@"Cannot launch focus peer: %@",error);
                    exit(98);
                }
                stage=8;
            }
            break;
        case 8: {
            if (!focusPeer.running) {
                fprintf(stderr,"Focus peer quit before the panel closed, active=%d visible=%d monitor=%d\n",
                    NSApp.active,_panel.visible,_outsideClicks!=nil);
                exit(99);
            }
            NSRunningApplication *other=[NSRunningApplication runningApplicationWithProcessIdentifier:focusPeer.processIdentifier];
            if (NSApp.active && other.finishedLaunching && !other.active)
                [other activateWithOptions:NSApplicationActivateIgnoringOtherApps];
            if (other.active && !NSApp.active && !_panel.visible) {
                if (_outsideClicks || !_hideTime || _phase!=Active || _peer!=peer) exit(100);
                printf("PASS native AppKit deactivation: %d fans, second app active, panel hidden, live session\n",KAZE_TEST_FANS);
                [focusPeer terminate];
                stage=9;
            }
            break;
        }
        case 9:
            if (!focusPeer.running) {
                focusPeer=nil;
                [self showPanel:nil];
                [_web evaluateJavaScript:@"document.getElementById('closeBtn').click()" completionHandler:nil];
                stage=3;
            }
            break;
        case 3:
            if (!_panel.visible) {
                if (_outsideClicks || _phase!=Active || _peer!=peer) exit(92);
                printf("PASS native outside dismissal: %d fans, focus loss, click-away, hidden heartbeat, close button, sheet and authorization exceptions\n",KAZE_TEST_FANS);
                // Exercise the same 30-second idle cleanup as a long hidden
                // session. Only the time since hiding is advanced.
                if (kz_millis()>30000) {
                    _hideTime=kz_millis()-30000;
                    [self tick:nil];
                    if (_panel || _web || _outsideClicks || _peer!=peer || _phase!=Active) exit(95);
                }
                [self showPanel:nil];
                stage=6;
            }
            break;
        case 6:
            if (_ready && _panel.visible) {
                if (!_outsideClicks || _peer!=peer || _goals[0]!=6000) exit(96);
                puts("PASS native panel reopen: active grant and confirmed target retained");
                [_prefs setBool:YES forKey:PrefLink];
                [self wheelStep:1 second:NO];
                if (_phase!=Starting || !_wanted.hotEdit) exit(101);
                stage=10;
            }
            break;
        case 10:
            if (_phase==Active) {
                if (_peer!=peer || _goals[0]!=6050 || (KAZE_TEST_FANS==2 && _goals[1]!=6550)) exit(102);
                printf("PASS native linked wheel: %d fans, 91 C, 50 RPM increase from distinct targets\n",KAZE_TEST_FANS);
                for (int i=0;i<KAZE_TEST_FANS;i++)
                    _snapshot.fans[i].target=_snapshot.fans[i].rpm=_goals[i];
                [self render];
                [_web evaluateJavaScript:@"(()=>{const fields=[...document.querySelectorAll('#rows .number')];"
                    "const button=document.getElementById('apply');"
                    "if (!fields.length || !button.disabled) return false;"
                    "fields[0].focus();"
                    "fields[0].dispatchEvent(new KeyboardEvent('keydown',{key:'ArrowUp',bubbles:true,cancelable:true}));"
                    "if (button.disabled || fields.some((n,i)=>+n.value!==(i?6600:6100))) return false;"
                    "button.click();return true})()" completionHandler:^(id result,NSError *err){
                        if (err || ![result boolValue]) exit(103);
                    }];
                stage=11;
            }
            break;
        case 11:
            if (_phase==Active && _goals[0]==6100) {
                if (_peer!=peer || (KAZE_TEST_FANS==2 && _goals[1]!=6600)) exit(104);
                printf("PASS native linked keys: %d fans, 91 C, 50 RPM draft and confirmed command\n",KAZE_TEST_FANS);
                for (int i=0;i<KAZE_TEST_FANS;i++)
                    _snapshot.fans[i].target=_snapshot.fans[i].rpm=_goals[i];
                _snapshot.hottest=95;
                [self render];
                [_web evaluateJavaScript:@"document.getElementById('apply').click()" completionHandler:nil];
                stage=4;
            }
            break;
        case 4:
            if (_phase==Active && _goals[0]==7826) {
                if (KAZE_TEST_FANS==2 && _goals[1]!=7826) exit(93);
                _snapshot.hottest=91;
                [self render];
                [_web evaluateJavaScript:@"document.querySelector('[data-preset=balanced]').click()" completionHandler:nil];
                stage++;
            }
            break;
        case 5:
            if (_phase==Active && _smart && _decision.percent==100) {
                if (_peer!=peer || _goals[0]!=7826 || (KAZE_TEST_FANS==2 && _goals[1]!=7826)) exit(94);
                printf("PASS native hot boost: %d fans, 91 C manual, 95 C full, balanced maximum and wheel floor\n",KAZE_TEST_FANS);
                quitUnderTest=YES;
                [_web evaluateJavaScript:@"document.getElementById('quit').click()" completionHandler:nil];
                return;
            }
            break;
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,200*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        [self smokeHot:stage];
    });
}

- (void)smokeStage:(int)index {
    static int waits=0;
    if (!_ready && waits++<60) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,200*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
            [self smokeStage:index];
        });
        return;
    }
    if (!_ready || !self->_panel.visible || NSApp.activationPolicy!=NSApplicationActivationPolicyAccessory) {
        fprintf(stderr,"Panel failed to start: ready %d, visible %d, policy %ld\n",_ready,_panel.visible,(long)NSApp.activationPolicy);
        exit(2);
    }
    if (KAZE_TEST_HOT) {
        [self smokeHot:0];
        return;
    }
    if (index==0 && KAZE_TEST_FANS==1) {
        _rules=@[];
        [_prefs setBool:YES forKey:PrefCurve];
        [_prefs setBool:NO forKey:PrefPower];
        [_prefs setBool:NO forKey:PrefPredict];
        [_prefs setInteger:0 forKey:PrefCooldown];
        [self smokeFixtures:1];
        [self smokeSession:0];
        return;
    }
    if (index==0) {
        [self smokeSettings];
        _modelID=(KAZE_ENGLISH ? @"Demo Mac" : @"演示机型");
        _metrics=(KzMetrics){.cpu=36,.gpu=14,.power=KzOnAC};
        [_prefs setBool:YES forKey:PrefPredict];
        [_prefs setBool:YES forKey:PrefPower];
    }
    if (index==17) {
        _phase=Idle; _boostLeft=0; _smart=NO;
        [self smokeFixtures:2];
        memset(_goals,0,sizeof(_goals));
        [_prefs setBool:NO forKey:PrefNight];
        [_prefs setObject:@[] forKey:PrefBands];
        [_prefs setBool:NO forKey:PrefWheel];
        [_prefs setBool:NO forKey:PrefIcon];
        [_prefs setBool:YES forKey:PrefTemp];[_prefs setBool:YES forKey:PrefRPM];
        [self refreshStatus];
        if (_item.button.image || ![_item.button.title isEqual:@"46° 2680"]) exit(25);
        [self report:KZ_UNCONFIRMED];
        [self report:KZ_OK];
        if (_issue!=KZ_UNCONFIRMED || _clearIssue || [self canStartControl] ||
            ![_item.button.title containsString:@"!"] || ![_item.button.toolTip containsString:KZL(tooltipUnconfirmed)]) exit(71);
        _issue=KZ_OK; // End this isolated failure fixture.
        puts("PASS sticky recovery warning: visible in menu, blocks control, cannot be silently dismissed");
        _snapshot=(KzSnapshot){.hottest=-1,.status=KZ_OFFLINE};
        [self refreshStatus];
        if (!_item.button.image.template) exit(26);
        [_prefs setBool:YES forKey:PrefIcon];
        [_prefs setBool:NO forKey:PrefTemp];[_prefs setBool:NO forKey:PrefRPM];
        puts("PASS menu content: icon, temperature + RPM, no-sensor fallback");
        [self hidePanel];
        if (_panel.visible) exit(3);
        [_prefs setBool:NO forKey:PrefVisible];
        [self configureStatus];
        if (_item) exit(4);
        [self applicationShouldHandleReopen:NSApp hasVisibleWindows:NO];
        if (!_panel.visible || _item) exit(5);
        [_prefs setBool:YES forKey:PrefVisible];
        [self configureStatus];
        if (!_item.button || !_item.button.image.template) exit(6);
        puts("PASS AppKit: accessory, close, hide icon, reopen and restore icon");
        [self profileCommand:@{@"op":@"save",@"name":@"工作"}];
        if (_profiles.count!=5 || ![_profileName isEqual:@"工作"]) exit(50);
        [self profileCommand:@{@"op":@"load",@"name":KZL(presetGaming)}];
        if (![_profileName isEqual:KZL(presetGaming)] || _rules.count) exit(51);
        [self profileCommand:@{@"op":@"save",@"name":@"游戏副本"}];
        [self refreshProfiles];
        if (![_profileName isEqual:@"游戏副本"] || _profiles.count!=6) exit(55);
        [self profileCommand:@{@"op":@"load",@"name":KZL(presetGaming)}];
        if (![_profileName isEqual:KZL(presetGaming)]) exit(56);
        [self profileCommand:@{@"op":@"load",@"name":@"游戏副本"}];
        if (![_profileName isEqual:@"游戏副本"]) exit(57);
        [self profileCommand:@{@"op":@"delete",@"name":@"游戏副本"}];
        if (![_profileName isEqual:KZL(presetGaming)]) exit(58);
        [self profileCommand:@{@"op":@"load",@"name":@"工作"}];
        if (![_profileName isEqual:@"工作"]) exit(52);
        [self profileCommand:@{@"op":@"delete",@"name":@"工作"}];
        if (_profiles.count!=4 || _phase!=Idle || _peer!=-1) exit(53);
        puts("PASS native named profiles: save, load, preserve duplicate-curve selections and delete without control");
        _rules=@[];
        _probe=(KzProbe){0};
        [_prefs setInteger:0 forKey:PrefCooldown];
        [_prefs setBool:NO forKey:PrefPower];
        [_prefs setBool:NO forKey:PrefPredict];
        [_prefs setBool:YES forKey:PrefCurve];
        [self smokeFixtures:2];
        [self smokeSession:0];
        return;
    }
    NSArray *names=@[@"single-light",@"dual-light",@"dual-dark",@"single-dark",@"settings",@"fanless",@"rules",@"curve",@"history",@"self-test",@"quiet",@"preview",@"profiles",@"shortcuts",@"events",@"boost",@"hot-boost"];
    BOOL dark=index==2 || index==3 || index==15;
    NSApp.appearance=[NSAppearance appearanceNamed:dark?NSAppearanceNameDarkAqua:NSAppearanceNameAqua];
    int fans=index==5?0:((index==1||index==2||index>=6)?2:1);
    _phase=dark?Active:Idle;
    _remaining=878;
    if (index==6) _rules=@[@{@"id":@"example.editor",@"name":@"Final Cut Pro",@"mode":@"performance",@"when":@"front"},
                           @{@"id":@"example.blender",@"name":@"Blender",@"mode":@"maximum",@"when":@"busy"}];
    if (index==8) [self smokeHistory];
    if (index==9) _probe=(KzProbe){.count=2,.passed=3,.restored=1,.before={2340,2680},
                                     .goal={3040,3380},.previous={3026,3398},.measured={3032,3392}};
    if (index==10) {
        [_prefs setBool:YES forKey:PrefNight];
        [_prefs setObject:@[@[@2800,@3100],@[@3200,@3500]] forKey:PrefBands];
    }
    if (index==15) {
        _boostLeft=107;_smart=YES;
        _goals[0]=6100; _goals[1]=6450;
    }
    if (index==16) {
        _boostLeft=0;_smart=NO;
        memset(_goals,0,sizeof(_goals));
        [_prefs setBool:YES forKey:PrefLink];
        [self smokeHotFixture:fans];
    } else [self smokeFixtures:fans];
    if (index==15) {
        _snapshot.fans[0].rpm=6065; _snapshot.fans[1].rpm=6420;
        _snapshot.hottest=71;
        [self render];
    }
    if (index==4) [_web evaluateJavaScript:@"document.getElementById('options').click()" completionHandler:nil];
    if (index==5) [_web evaluateJavaScript:@"document.getElementById('backBtn').click()" completionHandler:nil];
    if (index==6) [_web evaluateJavaScript:@"document.getElementById('rulesBtn').click()" completionHandler:nil];
    if (index==7) [_web evaluateJavaScript:@"document.getElementById('curveBtn').click()" completionHandler:nil];
    if (index==8) [_web evaluateJavaScript:@"['backBtn','backBtn','historyBtn'].forEach(id=>document.getElementById(id).click())" completionHandler:nil];
    if (index==9) [_web evaluateJavaScript:@"['backBtn','options','testBtn'].forEach(id=>document.getElementById(id).click())" completionHandler:nil];
    if (index>=10 && index<=15) {
        NSArray *clicks=@[@"backBtn backBtn rulesBtn quietBtn",@"backBtn curveBtn simulate",
            @"backBtn backBtn backBtn options profilesBtn",@"backBtn advancedBtn",
            @"backBtn backBtn historyBtn eventsBtn",@"backBtn backBtn"];
        NSString *js=[NSString stringWithFormat:@"'%@'.split(' ').forEach(id=>document.getElementById(id).click())",clicks[index-10]];
        [_web evaluateJavaScript:js completionHandler:nil];
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,550*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        NSString *probe=@"(()=>{const m=document.querySelector('main:not([hidden]),section:not([hidden])');"
             "return [document.querySelectorAll('.dial').length,m.scrollHeight-m.clientHeight,m.scrollWidth-m.clientWidth,"
             "document.getElementById('quit').getBoundingClientRect().height,matchMedia('(prefers-color-scheme: dark)').matches,"
             "!document.getElementById('settings').hidden,!document.getElementById('rulesPage').hidden,m.id]})()";
        [self->_web evaluateJavaScript:probe completionHandler:^(id response,NSError *err){
            NSArray *v=response;
            NSLog(@"Stage %@ -> %@, error %@",names[index],v,err);
            NSArray *pages=@[@"main",@"main",@"main",@"main",@"settings",@"main",@"rulesPage",@"curvePage",@"historyPage",@"testPage",@"quietPage",@"previewPage",@"profilesPage",@"advancedPage",@"eventsPage",@"main",@"main"];
            if (err || v.count!=8 || ![v[7] isEqual:pages[index]] || [v[0] intValue]!=fans || [v[1] intValue]>1 ||
                [v[2] intValue]>1 || [v[3] intValue]<20 || [v[4] boolValue]!=dark ||
                [v[5] boolValue]!=(index==4) || [v[6] boolValue]!=(index==6)) exit(7);
            WKSnapshotConfiguration *snapshot=[WKSnapshotConfiguration new];
            snapshot.snapshotWidth=@(panelWidth*2);
            [self->_web takeSnapshotWithConfiguration:snapshot completionHandler:^(NSImage *image,NSError *error) {
                if (!image || error) { NSLog(@"WebKit snapshot failed: %@",error);exit(8); }
                NSString *dir=NSProcessInfo.processInfo.environment[@"KAZE_SCREEN_DIR"];
                NSString *file=[dir stringByAppendingPathComponent:[names[index] stringByAppendingString:@".png"]];
                NSBitmapImageRep *bitmap=[NSBitmapImageRep imageRepWithData:image.TIFFRepresentation];
                NSData *png=[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
                if (bitmap.pixelsWide<720 || png.length<3000 || ![png writeToFile:file atomically:YES]) exit(9);
                [self smokeStage:index+1];
            }];
        }];
    });
}

- (void)smokeHandshake {
    const KzError reasons[]={KZ_IN_USE,KZ_READ_ONLY,KZ_OFFLINE,KZ_UNAUTHORIZED};
    for (size_t i=0;i<sizeof(reasons)/sizeof(*reasons);i++) {
        int pair[2];
        if (socketpair(AF_UNIX,SOCK_STREAM,0,pair)) exit(61);
        _peer=pair[0];
        uint32_t serial=_serial;
        _phase=Authorizing;_phaseTime=kz_millis();
        _lastPing=0;
        [self tick:nil];
        if (_phase!=Authorizing || _peer<0 || _serial!=serial) exit(62);
        if (reasons[i]==KZ_UNAUTHORIZED) {
            if (shutdown(pair[1],SHUT_WR)) exit(63);
        } else if (!kz_announce(pair[1],reasons[i])) exit(64);
        [self tick:nil];
        char byte;
        if (_phase!=Idle || _peer!=-1 || _serial!=serial || _issue!=reasons[i] ||
            recv(pair[1],&byte,1,MSG_DONTWAIT)!=0) exit(65);
        close(pair[1]);
        [self report:KZ_OK];
    }
    // Reproduce the guard completing just before the GUI's last write.
    int ended[2];
    if (socketpair(AF_UNIX,SOCK_STREAM,0,ended)) exit(72);
    _peer=ended[0];_phase=Active;
    KzReply finalReply={.protocol=KZ_PROTOCOL,.state=KZ_ENDED,.reason=KZ_EXPIRED,.serial=_serial};
    if (!kz_send(ended[1],&finalReply,sizeof(finalReply)) || shutdown(_peer,SHUT_WR)) exit(73);
    close(ended[1]);
    [self stop:KZ_OK];
    if (_phase!=Ending || _peer<0) exit(74);
    [self tick:nil];
    if (_phase!=Idle || _peer!=-1 || _issue!=KZ_EXPIRED) exit(75);
    [self report:KZ_OK];
    puts("PASS native late write: consumed the verified final reply after send failed");
    _sampleAt=0;
    if ([self canStartControl]) exit(66);
    [self smokeFixtures:KAZE_TEST_FANS];
    puts("PASS native guard startup: no targets or heartbeat before readiness, correct rejection reasons");
}

- (void)smokeSession:(int)stage {
    static int count=0;
    static int initialPeer=-1;
    static uint32_t before=0;
    static pid_t initialPID=0;
    if (++count>300 || (_issue!=KZ_OK && _issue!=KZ_SLEEP)) {
        fprintf(stderr,"Smoke test stopped at stage %d, phase %d, issue %s\n",stage,_phase,kz_error_key(_issue));
        exit(11);
    }
    switch(stage) {
        case 0:
            [self smokeHandshake];
            [_web evaluateJavaScript:@"['backBtn','backBtn','apply'].forEach(id=>document.getElementById(id).click())" completionHandler:nil];
            stage++;
            break;
        case 1:
            if (_phase==Active && _remaining>0 && kz_millis()-_phaseTime>1000) {
                [_web evaluateJavaScript:@"(()=>{let v=document.querySelector('#rows .range input');"
                    "v.value=3900;v.dispatchEvent(new Event('input'));document.getElementById('apply').click()})()" completionHandler:nil];
                stage++;
            }
            break;
        case 2:
            if (_phase==Active && _wanted.rpm[0]==3900 && kz_millis()-_phaseTime>650) {
                initialPeer=_peer; initialPID=_launcher.processIdentifier; before=_remaining;
                [_prefs setBool:YES forKey:PrefWheel]; [self configureStatus];
                if (!_wheel) exit(41);
                [self wheelStep:1 second:NO];
                stage=20;
            }
            break;
        case 20:
            if (_phase==Active && _wanted.rpm[0]==3950 && _goals[0]==3950) {
                [self shortcut:KazeTurbo];stage++;
            }
            break;
        case 21:
            if (_phase==Active && _boostLeft && _goals[0]>=6000) {
                [_web evaluateJavaScript:@"document.getElementById('resume').click()" completionHandler:nil];stage++;
            }
            break;
        case 22:
            if (_phase==Active && !_boostLeft && _goals[0]==3950) {
                [self shortcut:KazeBalanced];stage++;
            }
            break;
        case 23:
            if (_phase==Armed && _smart) {
                [self shortcut:KazePerformance];stage++;
            }
            break;
        case 24:
            if (_phase==Active && _smart && _decision.profile==KZ_PERFORMANCE) {
                [_web evaluateJavaScript:@"['manualBtn','apply'].forEach(id=>document.getElementById(id).click())" completionHandler:nil];
                stage++;
            }
            break;
        case 25:
            if (_phase==Active && !_smart) {
                if (_peer!=initialPeer || _launcher.processIdentifier!=initialPID || _remaining>before ||
                    !_history.events.count) exit(42);
                puts("PASS native switching: wheel, temporary turbo, manual resume, balanced, performance and manual on one grant");
                [self shortcut:KazeAutomatic];stage=3;
            }
            break;
        case 3:
            if (_phase==Idle && _peer<0 && !_activity) {
                puts("PASS native round trip: panel, AppleScript, authenticated socket, set, update, restore");
                [_web evaluateJavaScript:@"document.getElementById('backBtn').click();document.getElementById('apply').click()" completionHandler:nil];
                stage++;
            }
            break;
        case 4:
            if (_phase==Active && !_boostLeft) { [self shortcut:KazeTurbo];stage=26; }
            break;
        case 26:
            if (_phase==Active && _boostLeft) { [self willSleep:nil];stage=5; }
            break;
        case 5:
            if (_phase==Idle && _peer<0 && !_activity && _issue==KZ_SLEEP) {
                [self didWake:nil];
                if (_snapshot.status!=KZ_PREPARING || _sampleAt || _metricsAt || [self canStartControl]) exit(67);
                [self smokeFixtures:KAZE_TEST_FANS];
                puts("PASS native round trip: simulated sleep, invalidated samples and fresh monitoring after wake");
                [_web evaluateJavaScript:@"document.getElementById('rulesBtn').click();document.getElementById('arm').click()" completionHandler:nil];
                stage++;
            }
            break;
        case 6:
            if (_phase==Armed && _smart) {
                NSRunningApplication *fixture=nil;
                for (NSRunningApplication *app in NSWorkspace.sharedWorkspace.runningApplications) {
                    if (app.bundleIdentifier.length && !app.terminated) { fixture=app; break; }
                }
                if (!fixture.bundleIdentifier.length) exit(14);
                NSString *appID=fixture.bundleIdentifier;
                _rules=@[@{@"id":appID,@"name":@"测试应用",@"mode":@"maximum",@"when":@"busy"}];
                _loadGate=(KzLoadGate){0};
                KzSignals qualified=[self currentSignals];
                if (qualified.app!=KZ_NONE || _matchedApp) exit(45);
                _loadGate=(KzLoadGate){.ready=true,.high=true,.last=kz_millis()};
                _metrics=(KzMetrics){.cpu=92,.gpu=87,.power=KzOnAC};
                _metricsAt=0;
                qualified=[self currentSignals];
                if (qualified.app || qualified.cpu || qualified.gpu || qualified.power || qualified.sampledAt) exit(68);
                _metricsAt=kz_millis();
                qualified=[self currentSignals];
                if (qualified.cpu!=92 || qualified.gpu!=87 || qualified.sampledAt!=_metricsAt) exit(69);
                _metrics=(KzMetrics){.cpu=-1,.gpu=-1};
                if (qualified.app!=KZ_MAXIMUM || !_matchedApp) exit(46);
                _loadGate.last-=5000;
                qualified=[self currentSignals];
                if (qualified.app!=KZ_NONE || _matchedApp ||
                    qualified.cpu!=KZ_LOAD_UNKNOWN || qualified.gpu!=KZ_LOAD_UNKNOWN) exit(47);
                _loadGate=(KzLoadGate){0};
                puts("PASS native smart triggers: running app, load gate and stale sample");

                _rules=@[@{@"id":appID,@"name":@"系统",@"mode":@"system"},
                         @{@"id":appID,@"name":@"性能",@"mode":@"performance"},
                         @{@"id":appID,@"name":@"测试应用",@"mode":@"maximum"}];
                KzSignals signals=[self currentSignals];
                if (signals.app!=KZ_MAXIMUM || ![_matchedApp isEqual:@"测试应用"]) exit(27);
                stage++;
            }
            break;
        case 7:
            if (_phase==Active && _smart && _matchedApp) {
                _rules=@[];
                stage++;
            }
            break;
        case 8:
            if (_phase==Armed && _smart && !_matchedApp) {
                [_web evaluateJavaScript:@"document.getElementById('arm').click()" completionHandler:nil];
                stage++;
            }
            break;
        case 9:
            if (_phase==Idle && !_smart && _issue==KZ_OK) {
                puts("PASS native smart cooling: armed, matched app, released, stopped");
                [_web evaluateJavaScript:@"document.getElementById('backBtn').click();document.querySelector('[data-preset=maximum]').click()" completionHandler:nil];
                stage++;
            }
            break;
        case 10:
            if (_phase==Active && _smart && _decision.percent==100 && _wanted.action==KZ_TURBO &&
                _remaining>0 && _remaining<=180) {
                [_web evaluateJavaScript:@"document.querySelector('[data-preset=system]').click()" completionHandler:nil];
                stage++;
            }
            break;
        case 11:
            if (_phase==Idle && !_smart && _issue==KZ_OK) {
                puts("PASS native turbo: fixed limit, maximum cooling and return to system");
                [_web evaluateJavaScript:@"['options','testBtn','startTest'].forEach(id=>document.getElementById(id).click())" completionHandler:nil];
                stage++;
            }
            break;
        case 12:
            if (_phase==Active && _testing && _probe.count==KAZE_TEST_FANS) stage++;
            break;
        case 13:
            if (_phase==Idle && !_testing && _probe.restored && _probe.passed==(1u<<KAZE_TEST_FANS)-1u) {
                NSString *report=[self probeReport];
                if (![report containsString:(KAZE_ENGLISH ? @"Last two" : @"最近两次")] || ![report containsString:(KAZE_ENGLISH ? @"Automatic control confirmed" : @"恢复系统调速已确认")] ||
                    [report containsString:@"测试应用"] || [report containsString:(KAZE_ENGLISH ? @"Fan 2  " : @"风扇 2　")]!=(KAZE_TEST_FANS==2)) exit(28);
                printf("PASS native simulated self-test: %d fans, last two samples, verified restore and report\n",KAZE_TEST_FANS);
                [_web evaluateJavaScript:@"['backBtn','backBtn','apply'].forEach(id=>document.getElementById(id).click())" completionHandler:nil];
                stage++;
            }
            break;
        case 14:
            if (_phase==Active) {
                [self shortcut:KazeTurbo];stage++;
            }
            break;
        case 15:
            if (_phase==Active && _boostLeft) {
                quitUnderTest=YES;
                [_web evaluateJavaScript:@"document.getElementById('quit').click()" completionHandler:nil];
                return;
            }
            break;
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,250*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        [self smokeSession:stage];
    });
}
