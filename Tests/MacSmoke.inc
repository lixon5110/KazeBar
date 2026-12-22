// Compiled into a separate executable. It has no SMC or authorization path.
- (void)smokeFixtures:(int)n {
    _snapshot=(KzSnapshot){.count=n,.hottest=46,.thermal=0,.status=n?KZ_OK:KZ_FANLESS};
    for (int i=0;i<n;i++) {
        _snapshot.fans[i]=(KzFan){.rpm=2340+i*340,.minimum=1200+i*100,.maximum=6100+i*350,.target=3100+i*200};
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
    if (index==6) {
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
        exit(0);
    }
    NSArray *names=@[@"single-light",@"dual-light",@"dual-dark",@"single-dark",@"settings",@"fanless"];
    BOOL dark=index==2 || index==3;
    NSApp.appearance=[NSAppearance appearanceNamed:dark?NSAppearanceNameDarkAqua:NSAppearanceNameAqua];
    int fans=index==5?0:((index==1||index==2)?2:1);
    _phase=dark?Active:Idle;
    _remaining=878;
    [self smokeFixtures:fans];
    if (index==4) [_web evaluateJavaScript:@"document.getElementById('options').click()" completionHandler:nil];
    if (index==5) [_web evaluateJavaScript:@"document.getElementById('backBtn').click()" completionHandler:nil];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,400*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        NSString *probe=@"(()=>{const m=document.querySelector('main:not([hidden]),section:not([hidden])');"
             "return [document.querySelectorAll('.dial').length,m.scrollHeight-m.clientHeight,m.scrollWidth-m.clientWidth,"
             "document.getElementById('quit').getBoundingClientRect().height,matchMedia('(prefers-color-scheme: dark)').matches,"
             "!document.getElementById('settings').hidden]})()";
        [self->_web evaluateJavaScript:probe completionHandler:^(id response,NSError *err){
            NSArray *v=response;
            NSLog(@"Stage %@ -> %@, error %@",names[index],v,err);
            if (err || v.count!=6 || [v[0] intValue]!=fans || [v[1] intValue]>1 ||
                [v[2] intValue]>1 || [v[3] intValue]<20 || [v[4] boolValue]!=dark || [v[5] boolValue]!=(index==4)) exit(7);
            [self->_web takeSnapshotWithConfiguration:nil completionHandler:^(NSImage *image,NSError *error) {
                if (!image || error) { NSLog(@"WebKit snapshot failed: %@",error);exit(8); }
                NSString *dir=NSProcessInfo.processInfo.environment[@"KAZE_SCREEN_DIR"];
                NSString *file=[dir stringByAppendingPathComponent:[names[index] stringByAppendingString:@".png"]];
                NSBitmapImageRep *bitmap=[NSBitmapImageRep imageRepWithData:image.TIFFRepresentation];
                NSData *png=[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
                if (png.length<3000 || ![png writeToFile:file atomically:YES]) exit(9);
                [self smokeStage:index+1];
            }];
        }];
    });
}
