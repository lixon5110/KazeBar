// Compiled into a separate executable. It has no SMC or authorization path.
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
    if (index==7) {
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
        [_prefs setBool:YES forKey:PrefCurve];
        [self smokeFixtures:2];
        [self smokeSession:0];
        return;
    }
    NSArray *names=@[@"single-light",@"dual-light",@"dual-dark",@"single-dark",@"settings",@"fanless",@"rules"];
    BOOL dark=index==2 || index==3;
    NSApp.appearance=[NSAppearance appearanceNamed:dark?NSAppearanceNameDarkAqua:NSAppearanceNameAqua];
    int fans=index==5?0:((index==1||index==2)?2:1);
    _phase=dark?Active:Idle;
    _remaining=878;
    [self smokeFixtures:fans];
    if (index==4) [_web evaluateJavaScript:@"document.getElementById('options').click()" completionHandler:nil];
    if (index==5) [_web evaluateJavaScript:@"document.getElementById('backBtn').click()" completionHandler:nil];
    if (index==6) [_web evaluateJavaScript:@"document.getElementById('rulesBtn').click()" completionHandler:nil];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,400*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        NSString *probe=@"(()=>{const m=document.querySelector('main:not([hidden]),section:not([hidden])');"
             "return [document.querySelectorAll('.dial').length,m.scrollHeight-m.clientHeight,m.scrollWidth-m.clientWidth,"
             "document.getElementById('quit').getBoundingClientRect().height,matchMedia('(prefers-color-scheme: dark)').matches,"
             "!document.getElementById('settings').hidden,!document.getElementById('rulesPage').hidden]})()";
        [self->_web evaluateJavaScript:probe completionHandler:^(id response,NSError *err){
            NSArray *v=response;
            NSLog(@"Stage %@ -> %@, error %@",names[index],v,err);
            if (err || v.count!=7 || [v[0] intValue]!=fans || [v[1] intValue]>1 ||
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
    if (++count>80 || (_issue!=KZ_OK && _issue!=KZ_SLEEP)) {
        fprintf(stderr,"Smoke test stopped at stage %d, phase %d, issue %s\n",stage,_phase,kz_error_key(_issue));
        exit(11);
    }
    switch(stage) {
        case 0:
            [_web evaluateJavaScript:@"document.getElementById('backBtn').click();document.getElementById('apply').click()" completionHandler:nil];
            stage++;
            break;
        case 1:
            if (_phase==Active && _remaining>0 && kz_millis()-_phaseTime>1000) {
                [_web evaluateJavaScript:@"(()=>{let v=document.querySelector('.range input');"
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
                _rules=@[@{@"id":fixture.bundleIdentifier,@"name":@"测试应用"}];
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
                [_web evaluateJavaScript:@"document.getElementById('backBtn').click();document.getElementById('apply').click()" completionHandler:nil];
                stage++;
            }
            break;
        case 10:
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
