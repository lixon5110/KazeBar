// Compiled into a separate executable. It has no SMC or authorization path.
- (void)smokeSettings {
    NSUserDefaults *temp=[[NSUserDefaults alloc] initWithSuiteName:@"io.github.lixon5110.KazeBar.TestSettings"];
    [temp setObject:@[@{@"id":@"one",@"name":@"Legacy"},
                      @{@"id":@"two",@"name":@"Editor",@"mode":@"performance"},
                      @{@"id":@"one",@"name":@"Duplicate"},
                      @{@"id":@"bad",@"name":@"Bad",@"mode":@"invalid"}] forKey:PrefRules];
    [temp setObject:@[@45,@46] forKey:PrefNodes];
    [temp setInteger:6000 forKey:PrefTurbo];
    registerSettings(temp);
    NSArray *rules=storedRules(temp);
    if (rules.count!=2 || ![rules[0][@"mode"] isEqual:@"maximum"] ||
        ![rules[1][@"mode"] isEqual:@"performance"] ||
        [temp integerForKey:PrefTurbo]!=180 ||
        !decodeCurve([temp arrayForKey:PrefNodes],NULL)) exit(18);
    KzPlan plan=coolingPlan(temp,KZ_PERFORMANCE);
    if (!kz_plan_valid(&plan) || plan.profile!=KZ_PERFORMANCE) exit(19);
    [temp removePersistentDomainForName:@"io.github.lixon5110.KazeBar.TestSettings"];
    KazeHistory *history=[KazeHistory new];
    KzSnapshot sample={.count=2,.hottest=54};
    for (NSInteger i=0;i<=4000;i++) [history record:&sample at:1800000000000LL+i*1000];
    if (history.points.count!=721 || [history.points.firstObject count]!=4) exit(20);
    [history record:&sample at:1700000000000LL];
    if (history.points.count!=1) exit(21);
    [history record:&sample at:1800000000000LL];
    if (history.points.count!=1) exit(22);
    KzMeter meter={0};
    KzMetrics actual=kz_metrics(&meter);
    if (actual.cpu!=-1 || actual.gpu>100 || actual.gpu< -1) exit(23);
    actual=kz_metrics(&meter);
    if (actual.cpu>100 || actual.cpu< -1 || actual.power>KzOnAC) exit(24);
    puts("PASS native settings: rule migration, preference validation, metrics and rolling history");
}

// These data are only used for the labeled README screenshots.
- (void)smokeHistory {
    int64_t end=(int64_t)(NSDate.date.timeIntervalSince1970*1000);
    for (int i=0;i<=60;i++) {
        double load=(i<12 ? 0 : i<24 ? (i-12)/12.0 : i<35 ? 1.0 : i<54 ? (54-i)/19.0 : 0);
        KzSnapshot sample={.count=2,.hottest=46+(int)(load*24+sin(i*1.31)+cos(i*.42))};
        sample.fans[0].rpm=2340+(int)(load*2190+65*sin(i*.44));
        sample.fans[1].rpm=2680+(int)(load*2550+74*cos(i*.53));
        [_history record:&sample at:end-(60-i)*5000];
    }
    _historyDirty=YES;
}
- (void)smokeFixtures:(int)n {
    _snapshot=(KzSnapshot){.count=n,.hottest=46,.thermal=0,.status=n?KZ_OK:KZ_FANLESS};
    for (int i=0;i<n;i++) {
        int actual=_phase==Active?3086+i*209:2340+i*340;
        _snapshot.fans[i]=(KzFan){.rpm=actual,.minimum=1200+i*100,.maximum=6100+i*350,.target=i?3297:3100};
    }
    [self refreshStatus];[self render];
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
        _metrics=(KzMetrics){.cpu=36,.gpu=14,.power=KzOnAC};
        [_prefs setBool:YES forKey:PrefPredict];
        [_prefs setBool:YES forKey:PrefPower];
    }
    if (index==10) {
        [_prefs setBool:NO forKey:PrefIcon];
        [_prefs setBool:YES forKey:PrefTemp];[_prefs setBool:YES forKey:PrefRPM];
        [self refreshStatus];
        if (_item.button.image || ![_item.button.title isEqual:@"46° 2680"]) exit(25);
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
    NSArray *names=@[@"single-light",@"dual-light",@"dual-dark",@"single-dark",@"settings",@"fanless",@"rules",@"curve",@"history",@"self-test"];
    BOOL dark=index==2 || index==3;
    NSApp.appearance=[NSAppearance appearanceNamed:dark?NSAppearanceNameDarkAqua:NSAppearanceNameAqua];
    int fans=index==5?0:((index==1||index==2||index>=6)?2:1);
    _phase=dark?Active:Idle;
    _remaining=878;
    if (index==6) _rules=@[@{@"id":@"example.editor",@"name":@"Final Cut Pro",@"mode":@"performance"},
                           @{@"id":@"example.blender",@"name":@"Blender",@"mode":@"maximum"}];
    if (index==8) [self smokeHistory];
    if (index==9) _probe=(KzProbe){.count=2,.passed=3,.restored=1,.before={2340,2680},
                                     .goal={3040,3380},.previous={3026,3398},.measured={3032,3392}};
    [self smokeFixtures:fans];
    if (index==4) [_web evaluateJavaScript:@"document.getElementById('options').click()" completionHandler:nil];
    if (index==5) [_web evaluateJavaScript:@"document.getElementById('backBtn').click()" completionHandler:nil];
    if (index==6) [_web evaluateJavaScript:@"document.getElementById('rulesBtn').click()" completionHandler:nil];
    if (index==7) [_web evaluateJavaScript:@"document.getElementById('curveBtn').click()" completionHandler:nil];
    if (index==8) [_web evaluateJavaScript:@"['backBtn','backBtn','historyBtn'].forEach(id=>document.getElementById(id).click())" completionHandler:nil];
    if (index==9) [_web evaluateJavaScript:@"['backBtn','options','testBtn'].forEach(id=>document.getElementById(id).click())" completionHandler:nil];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,400*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        NSString *probe=@"(()=>{const m=document.querySelector('main:not([hidden]),section:not([hidden])');"
             "return [document.querySelectorAll('.dial').length,m.scrollHeight-m.clientHeight,m.scrollWidth-m.clientWidth,"
             "document.getElementById('quit').getBoundingClientRect().height,matchMedia('(prefers-color-scheme: dark)').matches,"
             "!document.getElementById('settings').hidden,!document.getElementById('rulesPage').hidden,m.id]})()";
        [self->_web evaluateJavaScript:probe completionHandler:^(id response,NSError *err){
            NSArray *v=response;
            NSLog(@"Stage %@ -> %@, error %@",names[index],v,err);
            NSArray *pages=@[@"main",@"main",@"main",@"main",@"settings",@"main",@"rulesPage",@"curvePage",@"historyPage",@"testPage"];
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

- (void)smokeSession:(int)stage {
    static int count=0;
    if (++count>180 || (_issue!=KZ_OK && _issue!=KZ_SLEEP)) {
        fprintf(stderr,"Smoke test stopped at stage %d, phase %d, issue %s\n",stage,_phase,kz_error_key(_issue));
        exit(11);
    }
    switch(stage) {
        case 0:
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
                [_web evaluateJavaScript:@"document.getElementById('automatic').click()" completionHandler:nil];
                stage++;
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
            if (_phase==Active) { [self willSleep:nil];stage++; }
            break;
        case 5:
            if (_phase==Idle && _peer<0 && !_activity && _issue==KZ_SLEEP) {
                [self didWake:nil];
                puts("PASS native round trip: simulated sleep and fresh monitoring after wake");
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
                if (![report containsString:@"最近两次"] || ![report containsString:@"恢复系统调速已确认"] ||
                    [report containsString:@"测试应用"] || [report containsString:@"风扇 2　"]!=(KAZE_TEST_FANS==2)) exit(28);
                printf("PASS native simulated self-test: %d fans, last two samples, verified restore and report\n",KAZE_TEST_FANS);
                [_web evaluateJavaScript:@"['backBtn','backBtn','apply'].forEach(id=>document.getElementById(id).click())" completionHandler:nil];
                stage++;
            }
            break;
        case 14:
            if (_phase==Active) {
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
