#import "KazeStrings.h"
#import <Cocoa/Cocoa.h>
#import <CommonCrypto/CommonDigest.h>
#import <QuartzCore/QuartzCore.h>
#import <WebKit/WebKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <dispatch/dispatch.h>
#import "Channel.h"
#import "Hardware.h"
#import <ServiceManagement/ServiceManagement.h>
#import "Session.h"
#import "Metrics.h"
#import "Preferences.h"
#import "Profiles.h"
#import "ProfileFiles.h"
#import "Shortcuts.h"
#import "Features.h"
#include <sys/sysctl.h>
#include <sys/socket.h>
#import "PanelPayload.h"

#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#if defined(__arm64__) || defined(__aarch64__)
#define KZ_ARCH @"arm64"
#else
#define KZ_ARCH @"x86_64"
#endif

#ifdef KAZE_SMOKE
static BOOL quitUnderTest=NO;
#endif
static const CGFloat panelWidth=360, panelHeight=564;
static NSString *statusName(KzError error) { return [NSString stringWithUTF8String:kz_error_key(error)]; }

static int64_t wallTime(void) { return (int64_t)(NSDate.date.timeIntervalSince1970*1000); }

static NSString *machineModel(void) {
    char value[128]={0};
    size_t len=sizeof(value);
    if (sysctlbyname("hw.model",value,&len,NULL,0) || !len || len>sizeof(value)) return KZL(unknownModel);
    value[sizeof(value)-1]=0;
    return [NSString stringWithUTF8String:value] ?: KZL(unknownModel);
}

static NSString *guardPath(void) {
#ifdef KAZE_SMOKE
    NSString *base=[NSProcessInfo.processInfo.environment[@"KAZE_SCREEN_DIR"] stringByDeletingLastPathComponent];
    return [base stringByAppendingPathComponent:@"Test Helper's Guard"];
#else
    return [NSBundle.mainBundle.bundlePath stringByAppendingPathComponent:@"Contents/MacOS/KazeGuard"];
#endif
}

// Check before even showing the system authorization dialog. LaunchGuard
// repeats the check on a private copy after the dialog has been dismissed.
static BOOL helperIntact(NSString *path) {
    NSFileManager *fs=NSFileManager.defaultManager;
    NSDictionary *attrs=[fs attributesOfItemAtPath:path error:NULL];
    if (![attrs.fileType isEqualToString:NSFileTypeRegular] || ![fs isExecutableFileAtPath:path] ||
        !attrs.fileSize || attrs.fileSize>8*1024*1024) return NO;
    NSData *data=[NSData dataWithContentsOfFile:path];
    if (data.length!=attrs.fileSize) return NO;
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    _Static_assert(sizeof(kz_guard_digest)==sizeof(digest),"wrong helper checksum size");
    CC_SHA256(data.bytes,(CC_LONG)data.length,digest);
    return memcmp(kz_guard_digest,digest,sizeof(digest))==0;
}

// One process for the GUI, with the same native menu item in light and dark mode.
static NSImage *menuIcon(void) {
    NSImage *icon=[NSImage imageWithSize:NSMakeSize(18,18) flipped:YES drawingHandler:^BOOL(NSRect rect) {
        (void)rect;
        NSBezierPath *blade=[NSBezierPath bezierPath];
        [blade moveToPoint:NSMakePoint(8.26,7.1)];
        [blade curveToPoint:NSMakePoint(7.52,1.36) controlPoint1:NSMakePoint(5.67,5.63) controlPoint2:NSMakePoint(5.3,2.47)];
        [blade curveToPoint:NSMakePoint(12.15,1.64) controlPoint1:NSMakePoint(8.82,.7) controlPoint2:NSMakePoint(11.04,.9)];
        [blade curveToPoint:NSMakePoint(12.25,3.59) controlPoint1:NSMakePoint(12.9,2.14) controlPoint2:NSMakePoint(13,2.94)];
        [blade curveToPoint:NSMakePoint(9.74,7.1) controlPoint1:NSMakePoint(10.67,5.07) controlPoint2:NSMakePoint(10.11,5.81)];
        [blade closePath];
        NSAffineTransform *rotate=[NSAffineTransform transform];
        [rotate translateXBy:9 yBy:9];
        [rotate rotateByDegrees:90];
        [rotate translateXBy:-9 yBy:-9];
        [[NSColor blackColor] setFill];
        for (int i=0;i<4;i++) { [blade fill]; [blade transformUsingAffineTransform:rotate]; }
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(7.82,7.82,2.36,2.36)] fill];
        return YES;
    }];
    icon.template=YES;
    return icon;
}

@interface KazePanel : NSPanel
@end
@implementation KazePanel
- (BOOL)canBecomeKeyWindow { return YES; }
- (BOOL)canBecomeMainWindow { return NO; }
@end

typedef enum { Idle, Authorizing, Starting, Active, Ending, Armed } Phase;
@interface KazeApp : NSObject <NSApplicationDelegate,NSWindowDelegate,WKScriptMessageHandler,WKNavigationDelegate> {
    NSStatusItem *_item;
    KazePanel *_panel;
    WKWebView *_web;
    NSUserDefaults *_prefs;
    NSTimer *_timer;
    NSTask *_launcher;
    id _activity, _outsideClicks;
    dispatch_queue_t _reader;
    KzHardware _hardware;
    KzSnapshot _snapshot;
    KzMeter _meter;
    KzMetrics _metrics;
    KazeHistory *_history;
    KazeKeys *_keys;
    KazeWheel *_wheel;
    KzLoadGate _loadGate;
    KzMonitor _monitor;
    NSString *_alert, *_keysHint, *_fileHint, *_modelID;
    BOOL _fileFailed;
    NSArray *_profiles;
    NSString *_profileName, *_lastEventReason;
    int32_t _goals[KZ_MAX_FANS];
    uint32_t _boostLeft, _serial;
    BOOL _eventActive, _canRecover;
    BOOL _showHistory, _historyDirty, _testing;
    KzProbe _probe;
    KzDecision _decision;
    KzError _probeIssue;
    NSString *_loginState, *_loginHint;
    NSImage *_icon;
    BOOL _reading, _ready, _terminating, _asleep, _waitingForQuit, _pendingStart, _smart, _picking;
    Phase _phase;
    KzError _issue, _stopReason;
    KzListener _listener;
    KzReply _incoming;
    KzRequest _wanted;
    size_t _received;
    int _peer;
    uint64_t _scanEpoch, _sampleAt, _metricsAt;
    uint64_t _phaseTime, _lastPing, _lastReply, _nextScan, _hideTime, _clearIssue;
    uint32_t _remaining;
    NSArray<NSDictionary<NSString *,NSString *> *> *_rules;
    NSString *_matchedApp;
}
@end

@implementation KazeApp
#ifdef KAZE_SMOKE
#include "../Tests/MacSmoke.inc"
#endif
- (void)applicationDidFinishLaunching:(NSNotification *)note {
    (void)note;
    _peer=-1;_listener.fd=-1;
    _reader=dispatch_queue_create("io.github.lixon5110.KazeBar.sensor",DISPATCH_QUEUE_SERIAL);
#ifdef KAZE_SMOKE
    NSString *suite=@"io.github.lixon5110.KazeBar.MockPanel";
    _prefs=[[NSUserDefaults alloc] initWithSuiteName:suite];
    [_prefs removePersistentDomainForName:suite];
#else
    _prefs=[NSUserDefaults standardUserDefaults];
#endif
    registerSettings(_prefs);
    _rules=storedRules(_prefs);
    [self refreshProfiles];
    _history=[KazeHistory new];
    _modelID=machineModel();
    _keys=[KazeKeys new];
    [self enableShortcuts:[_prefs boolForKey:PrefKeys]];
    _metrics=(KzMetrics){.cpu=-1,.gpu=-1};
    _icon=menuIcon();
    [self refreshLogin];
    _snapshot.status=KZ_PREPARING;
    _snapshot.hottest=-1;
    NSNotificationCenter *center=NSWorkspace.sharedWorkspace.notificationCenter;
    [center addObserver:self selector:@selector(willSleep:) name:NSWorkspaceWillSleepNotification object:nil];
    [center addObserver:self selector:@selector(didWake:) name:NSWorkspaceDidWakeNotification object:nil];
    [self configureEditMenu];
    [self configureStatus];
    // 'prdt' is keyAEPropData, 'lgit' is keyAELaunchedAsLogInItem.
    NSAppleEventDescriptor *event=NSAppleEventManager.sharedAppleEventManager.currentAppleEvent;
    BOOL login=[event paramDescriptorForKeyword:'prdt'].enumCodeValue=='lgit';
    if (!login) [self showPanel:nil];
    [self scan:YES];
    [self setPolling:NO];
#ifdef KAZE_SMOKE
    [self smokeStage:0];
#endif
}
- (void)refreshLogin {
    _loginState=@"off";
#ifndef KAZE_SMOKE
    SMAppServiceStatus status=SMAppService.mainAppService.status;
    if (status==SMAppServiceStatusEnabled) _loginState=@"on";
    if (status==SMAppServiceStatusRequiresApproval) _loginState=@"pending";
#endif
}
- (void)changeLogin:(BOOL)enable {
    _loginHint=nil;
#ifndef KAZE_SMOKE
    SMAppService *service=SMAppService.mainAppService;
    if (enable && service.status==SMAppServiceStatusRequiresApproval) {
        [SMAppService openSystemSettingsLoginItems];
    } else {
        NSError *error=nil;
        BOOL ok=enable ? [service registerAndReturnError:&error] : [service unregisterAndReturnError:&error];
        if (!ok) _loginHint=KZL(loginItemHelp);
    }
#else
    (void)enable;
#endif
    [self refreshLogin];[self render];
}
- (void)applicationDidBecomeActive:(NSNotification *)notification {
    (void)notification;
    [self refreshLogin];
    if ([_loginState isEqualToString:@"on"]) _loginHint=nil;
    [self render];
}
- (void)configureEditMenu {
    NSMenu *bar=[[NSMenu alloc] initWithTitle:@""];
    NSMenuItem *app=[bar addItemWithTitle:@"KazeBar" action:NULL keyEquivalent:@""];
    NSMenu *appMenu=[[NSMenu alloc] initWithTitle:@"KazeBar"];
    [appMenu addItemWithTitle:KZL(quitApp) action:@selector(terminate:) keyEquivalent:@"q"];
    app.submenu=appMenu;
    NSMenuItem *edit=[bar addItemWithTitle:KZL(edit) action:NULL keyEquivalent:@""];
    NSMenu *editMenu=[[NSMenu alloc] initWithTitle:KZL(edit)];
    [editMenu addItemWithTitle:KZL(cut) action:@selector(cut:) keyEquivalent:@"x"];
    [editMenu addItemWithTitle:KZL(copy) action:@selector(copy:) keyEquivalent:@"c"];
    [editMenu addItemWithTitle:KZL(paste) action:@selector(paste:) keyEquivalent:@"v"];
    [editMenu addItemWithTitle:KZL(selectAll) action:@selector(selectAll:) keyEquivalent:@"a"];
    edit.submenu=editMenu;
    NSApp.mainMenu=bar;
}

- (void)setPolling:(BOOL)fast {
    [_timer invalidate];
    _timer=[NSTimer timerWithTimeInterval:fast?.12:1.0 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
    _timer.tolerance=fast?.025:.15;
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
}

- (void)enableShortcuts:(BOOL)enable {
    _keysHint=nil;
    if (!enable) [_keys disable];
    else {
        __weak KazeApp *weakSelf=self;
        if (![_keys enable:^(KazeShortcut shortcut) { [weakSelf shortcut:shortcut]; }]) {
            enable=NO;
            _keysHint=KZL(shortcutConflict);
        }
    }
    [_prefs setBool:enable forKey:PrefKeys];
}

- (void)shortcut:(KazeShortcut)key {
    if (_terminating || _asleep || _picking) return;
    if (key==KazeAutomatic) { [self reset:nil];return; }
    if (![self canChangeControl]) { if (_phase==Idle) [self showPanel:nil];return; }
    KzProfile mode=key==KazeBalanced?KZ_BALANCED:key==KazePerformance?KZ_PERFORMANCE:KZ_MAXIMUM;
    [self startPreset:mode seconds:(uint32_t)[_prefs integerForKey:PrefTurbo]];
}

- (void)wheelStep:(int)step second:(BOOL)second {
    if (![_prefs boolForKey:PrefWheel] || ![self canChangeControl] || _phase!=Active ||
        _smart || _testing || _boostLeft || _wanted.action!=KZ_APPLY ||
        _wanted.count!=(uint32_t)_snapshot.count) return;
    BOOL link=[_prefs boolForKey:PrefLink];
    int index=!link && second && _snapshot.count>=2 ? 1 : 0;
    KzRequest updated=_wanted;
    // The guard can raise a manual target while the panel is hidden.
    memcpy(updated.rpm,_goals,sizeof(updated.rpm));
    if (!kz_nudge(&_snapshot,updated.rpm,index,step,link)) return;
    updated.hotEdit=kz_cooling(_snapshot.hottest,_snapshot.thermal)!=KZ_NORMAL;
    _wanted=updated;
    [self submit];
}

- (void)configureStatus {
    if (![_prefs boolForKey:PrefVisible]) {
        if (_item) [NSStatusBar.systemStatusBar removeStatusItem:_item];
        _item=nil;_wheel=nil;
        return;
    }
    if (!_item) {
        _item=[NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
        _item.button.image=_icon;
        _item.button.imagePosition=NSImageLeft;
        _item.button.target=self;
        _item.button.action=@selector(statusClick:);
        [_item.button sendActionOn:NSEventMaskLeftMouseUp|NSEventMaskRightMouseUp];
        [_item.button setAccessibilityLabel:KZL(accessibilityLabel)];
    }
    if ([_prefs boolForKey:PrefWheel] && !_wheel) {
        _wheel=[[KazeWheel alloc] initWithFrame:_item.button.bounds];
        _wheel.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;
        [_wheel setAccessibilityElement:NO];
        __weak KazeApp *weakSelf=self;
        _wheel.onStep=^(int step,BOOL second){ [weakSelf wheelStep:step second:second]; };
        [_item.button addSubview:_wheel];
    } else if (![_prefs boolForKey:PrefWheel]) {
        [_wheel removeFromSuperview];
        _wheel=nil;
    }
    [self refreshStatus];
}

- (void)refreshStatus {
    if (!_item) return;
    int top=-1;
    NSMutableString *tip=[NSMutableString stringWithString:@"KazeBar"];
    BOOL critical=_issue==KZ_RESTORE || _issue==KZ_UNCONFIRMED;
    if (critical) [tip appendString:KZL(tooltipUnconfirmed)];
    else if (_alert.length) [tip appendFormat:@" · %@",_alert];
    if (_boostLeft) [tip appendFormat:KZL(tooltipBoost),_boostLeft/60,_boostLeft%60];
    else if (_testing) [tip appendString:KZL(tooltipTest)];
    else if (_smart) [tip appendString:_wanted.action==KZ_TURBO?KZL(tooltipTurbo):KZL(tooltipSmart)];
    else if (_phase==Active) [tip appendString:KZL(tooltipManual)];
    for (int i=0;i<_snapshot.count;i++) {
        int speed=_snapshot.fans[i].rpm;
        if (speed>top) top=speed;
        if (speed>=0) [tip appendFormat:KZL(tooltipFan),i+1,speed];
    }
    if (_snapshot.hottest>0) [tip appendFormat:KZL(tooltipPeak),_snapshot.hottest];
    if (_snapshot.status==KZ_FANLESS) [tip appendString:KZL(tooltipFanless)];
    if (_snapshot.status==KZ_OFFLINE) [tip appendString:KZL(tooltipOffline)];
    if (_remaining) [tip appendFormat:KZL(tooltipTime),_remaining/60,_remaining%60];
    if (_wheel && _phase==Active && !_smart && !_testing && !_boostLeft)
        [tip appendString:KZL(tooltipWheel)];
    _item.button.toolTip=tip;
    NSMutableArray *parts=[NSMutableArray array];
    if (critical || _alert.length) [parts addObject:@"!"];
    if ([_prefs boolForKey:PrefTemp] && _snapshot.hottest>0)
        [parts addObject:[NSString stringWithFormat:@"%d°",_snapshot.hottest]];
    if ([_prefs boolForKey:PrefRPM] && top>=0)
        [parts addObject:[NSString stringWithFormat:@"%d",top]];
    // Always leave a clickable fallback when telemetry disappears.
    BOOL icon=[_prefs boolForKey:PrefIcon] || !parts.count || critical;
    if ((BOOL)(_item.button.image!=nil)!=icon) _item.button.image=icon?_icon:nil;
    NSString *title=[parts componentsJoinedByString:@" "];
    if (title.length && icon) title=[@" " stringByAppendingString:title];
    if (![_item.button.title isEqualToString:title]) _item.button.title=title;
}

- (void)statusClick:(id)sender {
    (void)sender;
    NSEvent *e=NSApp.currentEvent;
    if (e.type==NSEventTypeRightMouseUp || (e.modifierFlags & NSEventModifierFlagControl)) {
        NSMenu *menu=[[NSMenu alloc] initWithTitle:@"KazeBar"];
        [menu addItemWithTitle:KZL(openPanel) action:@selector(showPanel:) keyEquivalent:@""].target=self;
        if (_phase!=Idle) [menu addItemWithTitle:KZL(restoreAuto) action:@selector(reset:) keyEquivalent:@""].target=self;
        if (_boostLeft && [self canChangeControl])
            [menu addItemWithTitle:KZL(endBoost) action:@selector(resume:) keyEquivalent:@""].target=self;
        else if ([self canChangeControl] && _snapshot.hottest>0 && (_phase==Idle || _wanted.action!=KZ_TURBO)) {
            [menu addItem:[NSMenuItem separatorItem]];
            for (NSNumber *duration in @[@60,@180,@300]) {
                NSString *label=[NSString stringWithFormat:KZL(timedBoost),duration.intValue/60];
                NSMenuItem *choice=[menu addItemWithTitle:label action:@selector(quickTurbo:) keyEquivalent:@""];
                choice.target=self;
                choice.tag=duration.integerValue;
            }
        }
        [menu addItem:[NSMenuItem separatorItem]];
        [menu addItemWithTitle:_phase==Idle?KZL(quitApp):KZL(restoreQuit) action:@selector(terminate:) keyEquivalent:@"q"].target=NSApp;
        [NSMenu popUpContextMenu:menu withEvent:e forView:_item.button];
        return;
    }
    if (_panel.visible) [self hidePanel]; else [self showPanel:nil];
}

- (void)makePanel {
    NSRect bounds=NSMakeRect(0,0,panelWidth,panelHeight);
    _panel=[[KazePanel alloc] initWithContentRect:bounds styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    _panel.title=@"KazeBar";
    _panel.releasedWhenClosed=NO;
    _panel.delegate=self;
    _panel.floatingPanel=YES;
    _panel.hidesOnDeactivate=NO;
    _panel.hasShadow=YES;
    _panel.opaque=NO;
    _panel.backgroundColor=NSColor.clearColor;
    _panel.collectionBehavior=NSWindowCollectionBehaviorMoveToActiveSpace|NSWindowCollectionBehaviorFullScreenAuxiliary;
    NSView *root=[[NSView alloc] initWithFrame:bounds];
    root.wantsLayer=YES;
    root.layer.cornerRadius=18;
    root.layer.masksToBounds=YES;
    _panel.contentView=root;
    WKWebViewConfiguration *config=[[WKWebViewConfiguration alloc] init];
    config.websiteDataStore=[WKWebsiteDataStore nonPersistentDataStore];
    [config.userContentController addScriptMessageHandler:self name:@"kaze"];
    _web=[[WKWebView alloc] initWithFrame:bounds configuration:config];
    _web.navigationDelegate=self;
    _web.allowsBackForwardNavigationGestures=NO;
    [root addSubview:_web];
    [self loadPanel];
}
- (void)loadPanel {
    _ready=NO;_showHistory=NO;
    NSString *html=[[NSString alloc] initWithBytes:kz_panel length:sizeof(kz_panel) encoding:NSUTF8StringEncoding];
    [_web loadHTMLString:html baseURL:nil];
}
- (void)webViewWebContentProcessDidTerminate:(WKWebView *)webView {
    if (webView==_web) [self loadPanel];
}
- (void)webView:(WKWebView *)webView decidePolicyForNavigationAction:(WKNavigationAction *)action
    decisionHandler:(void (^)(WKNavigationActionPolicy))handler {
    (void)webView;
    BOOL local=action.targetFrame.mainFrame && [action.request.URL.absoluteString isEqualToString:@"about:blank"];
    handler(local?WKNavigationActionPolicyAllow:WKNavigationActionPolicyCancel);
}
- (void)stopWatchingOutsideClicks {
    if (!_outsideClicks) return;
    [NSEvent removeMonitor:_outsideClicks];
    _outsideClicks=nil;
}
- (void)dismissForOutsideClick {
    if (!_panel.visible || _phase==Authorizing || _picking || _terminating ||
        _panel.attachedSheet || NSApp.modalWindow) return;
    [self hidePanel];
}
- (void)watchOutsideClicks {
    if (_outsideClicks) return;
    // A floating panel may never become key (or stay key after clicking
    // the desktop). AppKit delivers clicks sent to other applications here.
    // No keystrokes, mouse movement, dragging, or input interception.
    __weak KazeApp *weakSelf=self;
    NSEventMask clicks=NSEventMaskLeftMouseDown|NSEventMaskRightMouseDown|NSEventMaskOtherMouseDown;
    _outsideClicks=[NSEvent addGlobalMonitorForEventsMatchingMask:clicks handler:^(NSEvent *event) {
        (void)event;
        [weakSelf dismissForOutsideClick];
    }];
}
- (void)showPanel:(id)sender {
    (void)sender;
    if (!_panel) [self makePanel];
    _hideTime=0;
    [self refreshLogin];
    NSWindow *window=_item.button.window;
    if (window && window.screen && window.visible) {
        NSRect area=window.screen.visibleFrame;
        NSRect button=[window convertRectToScreen:[_item.button convertRect:_item.button.bounds toView:nil]];
        CGFloat x=NSMidX(button)-panelWidth/2;
        x=MAX(NSMinX(area)+5,MIN(x,NSMaxX(area)-panelWidth-5));
        CGFloat y=MIN(NSMinY(button),NSMaxY(area))-panelHeight-5;
        [_panel setFrameOrigin:NSMakePoint(round(x),round(MAX(NSMinY(area)+4,y)))];
    } else [_panel center];
    [NSApp activateIgnoringOtherApps:YES];
    [_panel makeKeyAndOrderFront:nil];
    [self watchOutsideClicks];
    [self scan:NO];[self render];
}
- (BOOL)applicationShouldHandleReopen:(NSApplication *)app hasVisibleWindows:(BOOL)flag {
    (void)app;(void)flag;
    [self showPanel:nil];return YES;
}
- (void)hidePanel {
    [self stopWatchingOutsideClicks];
    if (!_panel.visible || _hideTime) return;
    _hideTime=kz_millis();
    [_panel orderOut:nil];
    [self refreshStatus];
}
- (void)applicationDidResignActive:(NSNotification *)notification {
    (void)notification;
    [self dismissForOutsideClick];
}
- (void)windowDidResignKey:(NSNotification *)notification {
    // An in-app pop-up menu or a click on our own status item can briefly
    // take key focus. The item's mouse-up action already toggles the panel.
    if (notification.object==_panel && !NSApp.active) [self dismissForOutsideClick];
}
- (BOOL)windowShouldClose:(NSWindow *)window {
    (void)window;[self hidePanel];return NO;
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender { (void)sender;return NO; }

- (void)invalidateReadings {
    ++_scanEpoch;
    _sampleAt=_metricsAt=0;
    _snapshot=(KzSnapshot){.status=KZ_PREPARING,.hottest=-1};
    _metrics=(KzMetrics){.cpu=-1,.gpu=-1};
    _loadGate=(KzLoadGate){0};
    _monitor=(KzMonitor){0};
    _alert=nil;
    [self refreshStatus];[self render];
}

- (void)scan:(BOOL)reopen {
    if (_asleep || _terminating) return;
    if (reopen) ++_scanEpoch;
#ifdef KAZE_SMOKE
    if (_snapshot.status!=KZ_PREPARING) _sampleAt=kz_millis();
    return;
#else
    // A reopen can arrive during a slow IOKit call or a sleep/wake pair.
    // The old completion discards its sample and services the newest request.
    if (_reading) return;
    uint64_t epoch=_scanEpoch;
    _reading=YES;
    BOOL frequent=_panel.visible || _phase!=Idle ||
        (_item && ([_prefs boolForKey:PrefRPM] || [_prefs boolForKey:PrefTemp]));
    _nextScan=kz_millis()+(frequent ? 950 : 4900);
    BOOL sampleLoad=_panel.visible || (_smart && _wanted.action==KZ_ARM);
    dispatch_async(_reader,^{
        @autoreleasepool {
            if (reopen) { kz_close(&self->_hardware);self->_meter.ready=false; }
            uint64_t sampledAt=kz_millis();
            KzSnapshot latest={.status=KZ_OFFLINE,.hottest=-1};
            if (kz_connect(&self->_hardware)) {
                KzBus bus=kz_bus(&self->_hardware);
                if (kz_scan(&bus,&latest)==KZ_OFFLINE) kz_close(&self->_hardware);
                if (kz_translated() && latest.count) latest.status=KZ_READ_ONLY;
            }
            KzMetrics metrics=sampleLoad ? kz_metrics(&self->_meter) : (KzMetrics){.cpu=-1,.gpu=-1};
            if (!sampleLoad) self->_meter.ready=false;
            dispatch_async(dispatch_get_main_queue(),^{
                self->_reading=NO;
                if (self->_asleep || self->_terminating) return;
                if (epoch!=self->_scanEpoch || kz_millis()-sampledAt>8500) {
                    [self scan:YES];
                    return;
                }
                self->_sampleAt=sampledAt;
                self->_metricsAt=sampleLoad?sampledAt:0;
                self->_snapshot=latest;
                self->_metrics=metrics;
                int64_t millis=wallTime();
                if ([self->_history record:&latest at:millis]) self->_historyDirty=YES;
                kz_load_step(&self->_loadGate,metrics.cpu,metrics.gpu,sampledAt);
                [self updateAlert];
                [self refreshStatus];[self render];
            });
        }
    });
#endif
}

- (void)event:(NSString *)text {
    [_history log:text at:wallTime()];
    _historyDirty=YES;
}

- (void)updateAlert {
    NSString *warning=nil;
    if ([_prefs boolForKey:PrefAlerts] && !_testing && (_phase==Idle || _phase==Active || _phase==Armed)) {
        KzAlert a=kz_monitor(&_monitor,&_snapshot,_phase==Active,kz_millis());
        if (a.symptom==KZ_STOPPED) warning=[NSString stringWithFormat:KZL(stopped),a.fan+1];
        if (a.symptom==KZ_DEVIATION) warning=[NSString stringWithFormat:KZL(deviation),a.fan+1];
        if (a.symptom==KZ_IMBALANCE) warning=KZL(imbalance);
    } else _monitor=(KzMonitor){0};
    if (warning && ![_alert isEqual:warning]) [self event:warning];
    _alert=warning;
}

// Record only changes in confirmed targets or their effective cause. Never
// keep a log of unrelated running applications, or write history to disk.
- (void)recordReply:(KzReply)reply {
    NSString *cause=KZL(manual);
    if (_testing) cause=KZL(fanTest);
    else if (reply.boostLeft || _wanted.action==KZ_TURBO) cause=KZL(boost);
    else if (_smart) {
        switch (reply.decision.trigger) {
            case KZ_APPLICATION: cause=_matchedApp.length ? _matchedApp : KZL(appRule);break;
            case KZ_POWER: cause=KZL(powerSource);break;
            case KZ_LOAD: cause=KZL(highLoad);break;
            case KZ_RISE: cause=KZL(temperatureRise);break;
            case KZ_COOLDOWN: cause=KZL(cooldown);break;
            case KZ_NIGHT: cause=KZL(nightMode);break;
            default:
                cause=!(_wanted.plan.flags & KZ_CURVE)?KZL(smart):
                    reply.decision.profile==KZ_PERFORMANCE?KZL(performanceCurve):KZL(balancedCurve);
                break;
        }
    }
    BOOL active=reply.state==KZ_ACTIVE;
    BOOL up=NO,down=NO;
    NSMutableArray *values=[NSMutableArray array];
    for (int i=0;i<KZ_MAX_FANS;i++) {
        int rpm=reply.goals[i];
        if (rpm>0) [values addObject:@(rpm).stringValue];
        if (rpm>_goals[i]) up=YES;
        if (rpm<_goals[i]) down=YES;
    }
    if (active!=_eventActive || ![_lastEventReason isEqual:cause] || up || down) {
        NSString *motion=!_eventActive?KZL(speedSet):up&&down?KZL(speedAdjust):up?KZL(speedUp):down?KZL(speedDown):KZL(speedHold);
        NSString *target=active ? [NSString stringWithFormat:@"%@ %@ RPM",motion,[values componentsJoinedByString:@" / "]] :
                                  (_eventActive ? KZL(released):KZL(standby));
        [self event:[NSString stringWithFormat:@"%@ · %@",cause,target]];
    }
    _eventActive=active;
    _lastEventReason=cause;
    memcpy(_goals,reply.goals,sizeof(_goals));
}

- (void)render {
    if (!_ready || !_panel.visible) return;
    NSMutableArray *fans=[NSMutableArray array];
    for (int i=0;i<_snapshot.count;i++) {
        const KzFan *fan=&_snapshot.fans[i];
        int goal=_phase==Active && _goals[i]>0 ? _goals[i] : fan->target;
        [fans addObject:@{@"rpm":@(fan->rpm),@"min":@(fan->minimum),@"max":@(fan->maximum),@"target":@(goal)}];
    }
    NSArray *phases=@[@"auto",@"authorizing",@"starting",@"active",@"ending",@"armed"];
    NSString *version=[NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"] ?: KZ_VERSION;
    NSMutableArray *results=[NSMutableArray array];
    for (uint32_t i=0;i<_probe.count && i<KZ_MAX_FANS;i++) {
        [results addObject:@{@"before":@(_probe.before[i]),@"goal":@(_probe.goal[i]),
            @"measured":@(_probe.measured[i]),@"passed":@((_probe.passed & (1u<<i))!=0)}];
    }
    NSString *preset=@"";
    if (_testing) preset=@"test";
    else if (_boostLeft) preset=@"maximum";
    else if (_smart) {
        if (_wanted.action==KZ_TURBO) preset=@"maximum";
        else preset=(_wanted.plan.flags & KZ_CURVE) ? profileName((KzProfile)_wanted.plan.profile) : @"rules";
    }
    NSMutableDictionary *model=[@{
        @"fans":fans,@"phase":phases[_phase],@"remaining":@(_boostLeft ?: _remaining),
        @"sessionLeft":@(_remaining),@"boostLeft":@(_boostLeft),@"resumeManual":@(!_smart && _boostLeft),
        @"serial":@(_serial),@"machine":_modelID ?: @"",
        @"canRecover":@(_canRecover),@"profiles":[_profiles valueForKey:@"name"] ?: @[],@"profile":_profileName ?: @"",
        @"fileHint":_fileHint ?: @"",@"fileFailed":@(_fileFailed),@"keysHint":_keysHint ?: @"",@"alert":_alert ?: @"",
        @"keys":@([_prefs boolForKey:PrefKeys]),@"wheel":@([_prefs boolForKey:PrefWheel]),
        @"alerts":@([_prefs boolForKey:PrefAlerts]),@"bands":[_prefs arrayForKey:PrefBands] ?: @[],
        @"night":@([_prefs boolForKey:PrefNight]),@"start":@([_prefs integerForKey:PrefStart]),
        @"end":@([_prefs integerForKey:PrefEnd]),@"busy":@(_loadGate.high),
        @"temp":@(_snapshot.hottest),@"thermal":@(_snapshot.thermal),
        @"raiseAt":@(KZ_RAISE_C),@"fullAt":@(KZ_FULL_C),@"maxTemp":@(KZ_MAX_TEMP_C),
        @"eligible":statusName(_snapshot.status),@"issue":statusName(_issue),
        @"visible":@([_prefs boolForKey:PrefVisible]),@"showRPM":@([_prefs boolForKey:PrefRPM]),
        @"linked":@([_prefs boolForKey:PrefLink]),@"duration":@([_prefs integerForKey:PrefDuration]),
        @"arch":KZ_ARCH,@"version":version,@"smart":@(_smart || _boostLeft),@"rules":_rules ?: @[],
        @"curve":@([_prefs boolForKey:PrefCurve]),@"matched":_matchedApp ?: @"",
        @"nodes":[_prefs arrayForKey:PrefNodes],@"defaults":encodeCurve(kz_default_curve()),
        @"predict":@([_prefs boolForKey:PrefPredict]),@"powerAware":@([_prefs boolForKey:PrefPower]),
        @"cooldown":@([_prefs integerForKey:PrefCooldown]),@"turbo":@([_prefs integerForKey:PrefTurbo]),
        @"showTemp":@([_prefs boolForKey:PrefTemp]),@"showIcon":@([_prefs boolForKey:PrefIcon]),
        @"login":_loginState ?: @"off",@"loginHint":_loginHint ?: @"",
        @"cpu":@(_metrics.cpu),@"gpu":@(_metrics.gpu),@"source":@(_metrics.power),
        @"preset":preset,@"effective":profileName((KzProfile)_decision.profile),
        @"trigger":triggerName((KzTrigger)_decision.trigger),@"percent":@(_decision.percent),
        @"coolLeft":@(_decision.delayLeft),@"testing":@(_testing),@"results":results,
        @"restored":@(_probe.restored!=0),@"probeIssue":statusName(_probeIssue)
    } mutableCopy];
    if (_showHistory && _historyDirty) {
        model[@"history"]=_history.points;
        model[@"events"]=_history.events;
        _historyDirty=NO;
    }
    NSData *json=[NSJSONSerialization dataWithJSONObject:model options:0 error:NULL];
    if (!json) return;
    NSString *arg=[[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding];
    [_web evaluateJavaScript:[NSString stringWithFormat:@"window.kazeRender(%@)",arg] completionHandler:nil];
}

- (void)addRule {
    if (_phase!=Idle || _picking || _rules.count>=RuleLimit) return;
    NSOpenPanel *picker=NSOpenPanel.openPanel;
    picker.allowedContentTypes=@[UTTypeApplication];
    picker.directoryURL=[NSURL fileURLWithPath:@"/Applications" isDirectory:YES];
    picker.canChooseDirectories=NO;
    picker.allowsMultipleSelection=YES;
    picker.prompt=KZL(add);
    _picking=YES;
    [picker beginSheetModalForWindow:_panel completionHandler:^(NSModalResponse response) {
        self->_picking=NO;
        if (response!=NSModalResponseOK) return;
        NSMutableArray *rules=[self->_rules mutableCopy];
        NSMutableSet *ids=[NSMutableSet setWithArray:[rules valueForKey:@"id"]];
        for (NSURL *url in picker.URLs) {
            if (rules.count>=RuleLimit) break;
            NSBundle *bundle=[NSBundle bundleWithURL:url];
            NSString *identifier=bundle.bundleIdentifier;
            NSString *name=url.URLByDeletingPathExtension.lastPathComponent;
            if (!validRuleText(identifier,255) || !validRuleText(name,160) || [ids containsObject:identifier] ||
                [identifier isEqualToString:NSBundle.mainBundle.bundleIdentifier]) continue;
            [rules addObject:@{@"id":identifier, @"name":name,@"mode":@"maximum",@"when":@"running"}];
            [ids addObject:identifier];
        }
        self->_rules=rules.copy;
        [self->_prefs setObject:self->_rules forKey:PrefRules];
        [self refreshProfiles];
        [self render];
    }];
}

- (KzSignals)currentSignals {
    KzSignals signals={0};
    if (!_smart || _wanted.action!=KZ_ARM) return signals;
    uint64_t now=kz_millis();
    BOOL fresh=_metricsAt && now>=_metricsAt && now-_metricsAt<=KZ_LOAD_GAP_MS;
    if (fresh && [_prefs boolForKey:PrefPower]) {
        if (_metrics.power==KzOnBattery) signals.power=KZ_ECO;
        if (_metrics.power==KzOnAC) signals.power=KZ_PERFORMANCE;
    }
    if ([_prefs boolForKey:PrefNight]) {
        NSDateComponents *time=[NSCalendar.currentCalendar components:NSCalendarUnitHour|NSCalendarUnitMinute fromDate:NSDate.date];
        signals.night=kz_night((int)(time.hour*60+time.minute),(int)[_prefs integerForKey:PrefStart],
                               (int)[_prefs integerForKey:PrefEnd]);
    }
    if (fresh) {
        signals.sampledAt=_metricsAt;
        signals.cpu=_metrics.cpu>=0?(uint32_t)_metrics.cpu:KZ_LOAD_UNKNOWN;
        signals.gpu=_metrics.gpu>=0?(uint32_t)_metrics.gpu:KZ_LOAD_UNKNOWN;
    }
    NSString *match=nil;
    if (_rules.count) {
        NSMutableSet *running=[NSMutableSet set];
        for (NSRunningApplication *app in NSWorkspace.sharedWorkspace.runningApplications) {
            if (!app.terminated && app.bundleIdentifier) [running addObject:app.bundleIdentifier];
        }
        NSString *front=NSWorkspace.sharedWorkspace.frontmostApplication.bundleIdentifier;
        BOOL busy=fresh && _loadGate.high && now>=_loadGate.last && now-_loadGate.last<=KZ_LOAD_GAP_MS;
        NSDictionary *chosen=matchingRule(_rules,running,front,busy);
        signals.app=ruleProfile(chosen[@"mode"]);
        match=chosen[@"name"];
    }
    _matchedApp=match;
    return signals;
}

- (BOOL)hasFreshSample {
    uint64_t now=kz_millis();
    return _sampleAt && now>=_sampleAt && now-_sampleAt<=8500;
}

- (BOOL)canStartControl {
    return [self hasFreshSample] && !_asleep && !_terminating && !_picking && _phase==Idle &&
        _snapshot.thermal>=0 && _snapshot.thermal<3 && _snapshot.hottest>0 && _snapshot.hottest<=KZ_MAX_TEMP_C &&
        _snapshot.status==KZ_OK && !kz_translated() &&
        _issue!=KZ_RESTORE && _issue!=KZ_UNCONFIRMED;
}

- (BOOL)canChangeControl {
    if (_phase==Idle) return [self canStartControl];
    return [self hasFreshSample] && !_asleep && !_terminating && !_picking && !_testing && _peer>=0 &&
        (_phase==Active || _phase==Armed) &&
        (_snapshot.status==KZ_OK || (_phase==Active && _snapshot.status==KZ_IN_USE)) &&
        _snapshot.thermal>=0 && _snapshot.thermal<3 && _snapshot.hottest>0 && _snapshot.hottest<=KZ_MAX_TEMP_C;
}

- (void)startPreset:(KzProfile)mode seconds:(uint32_t)duration {
    if (![self canChangeControl]) { [self render]; return; }
    if (_snapshot.hottest<=0) { [self report:KZ_SENSOR]; return; }
    _issue=KZ_OK;
    if (mode==KZ_MAXIMUM) {
        if (!kz_turbo_duration_ok(duration)) { [self report:KZ_INVALID]; return; }
        KzRequest turbo={.protocol=KZ_PROTOCOL,.action=KZ_TURBO,.seconds=duration};
        if (_phase!=Idle) {
            if (!_boostLeft && _wanted.action!=KZ_TURBO) [self submitRequest:turbo];
            else [self render];
            return;
        }
        _wanted=turbo;
    } else {
        KzPlan plan=coolingPlan(_prefs,mode);
        if (!kz_plan_valid(&plan) || (!(plan.flags & KZ_CURVE) && !_rules.count &&
            ![_prefs boolForKey:PrefNight] &&
            !([_prefs boolForKey:PrefPower] && _metrics.power!=KzNoBattery))) {
            [self report:KZ_INVALID];return;
        }
        _wanted=(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_ARM,.plan=plan,
                            .seconds=(uint32_t)[_prefs integerForKey:PrefDuration]};
    }
    _smart=YES;
    _matchedApp=nil;
    _boostLeft=0;
    if (_phase==Idle) [self requestControl]; else [self submit];
}

- (void)resume:(id)sender {
    (void)sender;
    if (!_boostLeft || ![self canChangeControl]) { [self render];return; }
    [self submitRequest:(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_RESUME}];
}

- (void)quickTurbo:(NSMenuItem *)choice {
    [self showPanel:nil];
    [self startPreset:KZ_MAXIMUM seconds:(uint32_t)choice.tag];
}

// Construct the report from the guard response, never from JavaScript or the
// workspace. Only measurement and version information go on the clipboard.
- (NSString *)probeReport {
    if (_testing || !_probe.count || _probe.count>KZ_MAX_FANS) return nil;
    NSOperatingSystemVersion os=NSProcessInfo.processInfo.operatingSystemVersion;
    NSMutableString *report=[NSMutableString stringWithFormat:
        KZL(reportHeader),
        KZ_VERSION,_modelID,KZ_ARCH,(long)os.majorVersion,(long)os.minorVersion,(long)os.patchVersion,_probe.count];
    for (unsigned i=0;i<_probe.count;i++) {
        NSString *previous=_probe.previous[i]<0 ? @"—" : [@(_probe.previous[i]) stringValue];
        NSString *measured=_probe.measured[i]<0 ? @"—" : [@(_probe.measured[i]) stringValue];
        NSString *delta=_probe.measured[i]<0 ? @"—" :
            [NSString stringWithFormat:@"%+d",_probe.measured[i]-_probe.goal[i]];
        [report appendFormat:KZL(reportFan),
            i+1,_probe.before[i],_probe.goal[i],previous,measured,delta,
            (_probe.passed & (1u<<i))?KZL(responsePassed):KZL(responseUnknown)];
    }
    [report appendFormat:KZL(reportRestore),_probe.restored?KZL(confirmed):KZL(unconfirmed),statusName(_probeIssue)];
    return report;
}

- (void)copyProbe {
    NSString *report=[self probeReport];
    if (!report) return;
    NSPasteboard *board=NSPasteboard.generalPasteboard;
    [board clearContents];
    BOOL success=[board setString:report forType:NSPasteboardTypeString];
    [_web evaluateJavaScript:success?@"window.kazeCopied(true)":@"window.kazeCopied(false)" completionHandler:nil];
}

- (void)startProbe {
    if (![self canStartControl]) { [self render];return; }
    _probe=(KzProbe){0};
    _probeIssue=KZ_OK;
    if (_snapshot.hottest<=0) { [self report:KZ_SENSOR];return; }
    if (_snapshot.hottest>=KZ_PROBE_LIMIT_C || _snapshot.thermal!=0) { [self report:KZ_HOT];return; }
    _issue=KZ_OK;
    _testing=YES;
    _wanted=(KzRequest){.protocol=KZ_PROTOCOL,.action=KZ_PROBE};
    [self requestControl];
}

- (void)refreshProfiles {
    _profiles=profileLibrary(_prefs);
    _canRecover=canRecoverCustom(_prefs);
    NSDictionary *current=profileSettings(_prefs);
    // Two names can legitimately share a curve (e.g. a saved copy of a
    // template). Preserve which one was selected, including across launches.
    NSString *selection=[_prefs stringForKey:PrefSelection];
    _profileName=nil;
    for (NSDictionary *item in _profiles) {
        if (![item[@"settings"] isEqual:current]) continue;
        if (!_profileName || [item[@"name"] isEqual:selection]) _profileName=item[@"name"];
    }
    if (_profileName && ![_profileName isEqual:selection]) [_prefs setObject:_profileName forKey:PrefSelection];
    if (!_profileName && selection) [_prefs removeObjectForKey:PrefSelection];
}

- (void)profileCommand:(NSDictionary *)command {
    NSString *op=command[@"op"];
    if (_picking || (![op isEqual:@"enable"] && _phase!=Idle)) { [self render];return; }
    _fileHint=nil;
    _fileFailed=NO;
    if ([op isEqual:@"export"] || [op isEqual:@"import"]) {
        _picking=YES;
        presentProfileFile(_panel,_prefs,[op isEqual:@"import"],^(NSString *hint,BOOL changed,BOOL failed) {
            self->_picking=NO;
            self->_fileHint=hint;
            self->_fileFailed=failed;
            if (changed) {
                self->_rules=storedRules(self->_prefs);
                [self refreshProfiles];
            }
            [self render];
        });
        return;
    }
    if ([op isEqual:@"recover"]) {
        if (recoverCustom(_prefs)) {
            _rules=storedRules(_prefs);
            _fileHint=KZL(recovered);
            [self refreshProfiles];
        }
        [self render];return;
    }
    if (!validRuleText(command[@"name"],16)) return;
    NSString *name=[command[@"name"] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if (!name.length) return;
    NSMutableArray *items=_profiles.mutableCopy;
    NSUInteger index=[[items valueForKey:@"name"] indexOfObject:name];
    if ([op isEqual:@"save"] || [op isEqual:@"replace"]) {
        NSDictionary *current=profileSettings(_prefs);
        if (!usableSettings(current)) { _fileHint=KZL(noSettings); _fileFailed=YES; }
        else if (index==NSNotFound && items.count>=KazeProfileLimit) { _fileHint=KZL(profileLimit); _fileFailed=YES; }
        else if (index!=NSNotFound && ![op isEqual:@"replace"]) { _fileHint=KZL(nameTaken); _fileFailed=YES; }
        else {
            NSDictionary *entry=@{@"name":name,@"settings":current};
            if (index==NSNotFound) [items addObject:entry]; else items[index]=entry;
            [_prefs setObject:items forKey:PrefProfiles];
            [_prefs setObject:name forKey:PrefSelection];
            _fileHint=[NSString stringWithFormat:KZL(profileSaved),name];
        }
    } else if (index!=NSNotFound && [op isEqual:@"delete"]) {
        [items removeObjectAtIndex:index];
        [_prefs setObject:items forKey:PrefProfiles];
        _fileHint=KZL(profileRemoved);
    } else if (index!=NSNotFound && ([op isEqual:@"load"] || [op isEqual:@"enable"])) {
        BOOL enable=[op isEqual:@"enable"];
        NSDictionary *settings=items[index][@"settings"];
        if (enable && (![self canChangeControl] || _snapshot.hottest<=0 ||
            (![settings[PrefCurve] boolValue] && ![settings[PrefNight] boolValue] &&
             ![settings[PrefRules] count] && _metrics.power==KzNoBattery))) {
            [self report:KZ_INVALID];return;
        }
        if (!loadProfile(_prefs,settings)) { [self report:KZ_INVALID];return; }
        [_prefs setObject:name forKey:PrefSelection];
        _rules=storedRules(_prefs);
        _fileHint=[NSString stringWithFormat:KZL(profileLoaded),name];
        if (enable) {
            [self refreshProfiles];
            [self startPreset:KZ_NONE seconds:0];return;
        }
    }
    [self refreshProfiles];
    [self render];
}

- (void)previewCurve:(id)nodes {
    KzPlan plan=coolingPlan(_prefs,KZ_BALANCED);
    if (!decodeCurve(nodes,&plan.curve)) return;
    NSArray *points=[_history preview:plan device:&_snapshot];
    NSData *data=[NSJSONSerialization dataWithJSONObject:points options:0 error:NULL];
    if (!data) return;
    NSString *json=[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    [_web evaluateJavaScript:[NSString stringWithFormat:@"window.kazePreview(%@)",json] completionHandler:nil];
}

- (void)userContentController:(WKUserContentController *)controller didReceiveScriptMessage:(WKScriptMessage *)message {
    (void)controller;
    if (message.webView!=_web || !message.frameInfo.mainFrame || ![message.body isKindOfClass:NSDictionary.class]) return;
    NSDictionary *body=message.body;
    NSString *type=body[@"type"];
    if (![type isKindOfClass:NSString.class]) return;
    if ([type isEqualToString:@"ready"]) { _ready=YES;[self render];return; }
    if (!_panel.visible || _terminating || _picking) return;
    if ([type isEqualToString:@"hide"]) [self hidePanel];
    else if ([type isEqualToString:@"quit"]) [NSApp terminate:nil];
    else if ([type isEqualToString:@"automatic"]) [self reset:nil];
    else if ([type isEqualToString:@"retry"]) [self scan:YES];
    else if ([type isEqual:@"profile"]) [self profileCommand:body];
    else if ([type isEqual:@"resume"]) [self resume:nil];
    else if ([type isEqual:@"preview"]) [self previewCurve:body[@"points"]];
    else if ([type isEqual:@"toggle"] && validInteger(body[@"enabled"],0,1)) {
        BOOL enabled=[body[@"enabled"] boolValue];
        if ([body[@"key"] isEqual:@"keys"]) [self enableShortcuts:enabled];
        else if ([body[@"key"] isEqual:@"wheel"]) [_prefs setBool:enabled forKey:PrefWheel];
        else if ([body[@"key"] isEqual:@"alerts"]) {
            [_prefs setBool:enabled forKey:PrefAlerts];
            [self updateAlert];
        }
        [self configureStatus];[self render];
    } else if ([type isEqual:@"quiet"] && _phase==Idle && validInteger(body[@"enabled"],0,1) &&
               validNight(body[@"start"],body[@"end"])) {
        if (!decodeBands(body[@"bands"],NULL,&_snapshot)) { [self report:KZ_INVALID];return; }
        if (_snapshot.count>0) [_prefs setObject:body[@"bands"] forKey:PrefBands];
        [_prefs setBool:[body[@"enabled"] boolValue] forKey:PrefNight];
        [_prefs setInteger:[body[@"start"] integerValue] forKey:PrefStart];
        [_prefs setInteger:[body[@"end"] integerValue] forKey:PrefEnd];
        [self refreshProfiles];[self render];

    }
    else if ([type isEqualToString:@"history"] && validInteger(body[@"shown"],0,1)) {
        _showHistory=[body[@"shown"] boolValue];
        _historyDirty=YES;
        if (_showHistory) [self render];
    } else if ([type isEqualToString:@"login"] && validInteger(body[@"enabled"],0,1)) {
        [self changeLogin:[body[@"enabled"] boolValue]];
    } else if ([type isEqualToString:@"probe"]) [self startProbe];
    else if ([type isEqualToString:@"copyProbe"]) [self copyProbe];
    else if ([type isEqualToString:@"addRule"]) [self addRule];
    else if (_phase==Idle && validRuleText(body[@"id"],255) &&
             (([type isEqual:@"ruleMode"] && ruleProfile(body[@"mode"])) ||
              ([type isEqual:@"condition"] && validCondition(body[@"when"])))) {
        NSMutableArray *rules=[_rules mutableCopy];
        for (NSUInteger i=0;i<rules.count;i++) {
            NSDictionary *old=rules[i];
            if (![old[@"id"] isEqual:body[@"id"]]) continue;
            NSString *field=[type isEqual:@"ruleMode"]?@"mode":@"when";
            NSMutableDictionary *entry=old.mutableCopy;
            entry[field]=body[field];
            rules[i]=entry.copy;
        }
        _rules=rules.copy;
        [_prefs setObject:_rules forKey:PrefRules];
        [self refreshProfiles];[self render];
    }
    else if ([type isEqualToString:@"removeRule"] && _phase==Idle && validRuleText(body[@"id"],255)) {
        NSMutableArray *rules=[_rules mutableCopy];
        [rules filterUsingPredicate:[NSPredicate predicateWithFormat:@"id != %@",body[@"id"]]];
        _rules=rules.copy;
        [_prefs setObject:_rules forKey:PrefRules];
        [self refreshProfiles];[self render];
    } else if ([type isEqualToString:@"curve"] && _phase==Idle && validInteger(body[@"enabled"],0,1)) {
        [_prefs setBool:[body[@"enabled"] boolValue] forKey:PrefCurve];
        [self refreshProfiles];[self render];
    } else if ([type isEqualToString:@"nodes"] && _phase==Idle) {
        KzCurve curve;
        if (!decodeCurve(body[@"points"],&curve)) { [self report:KZ_INVALID]; return; }
        [_prefs setObject:encodeCurve(curve) forKey:PrefNodes];
        [self refreshProfiles];[self render];
    } else if ([type isEqualToString:@"policy"] && _phase==Idle &&
               validInteger(body[@"predict"],0,1) && validInteger(body[@"powerAware"],0,1) &&
               validCooldown(body[@"cooldown"])) {
        [_prefs setBool:[body[@"predict"] boolValue] forKey:PrefPredict];
        [_prefs setBool:[body[@"powerAware"] boolValue] forKey:PrefPower];
        [_prefs setInteger:[body[@"cooldown"] integerValue] forKey:PrefCooldown];
        [self refreshProfiles];[self render];
    } else if ([type isEqualToString:@"arm"]) [self startPreset:KZ_NONE seconds:0];
    else if ([type isEqualToString:@"preset"]) {
        KzProfile mode=ruleProfile(body[@"mode"]);
        if (mode==KZ_SYSTEM) [self reset:nil];
        else if (mode) [self startPreset:mode seconds:(uint32_t)[_prefs integerForKey:PrefTurbo]];
    }
    else if ([type isEqualToString:@"preferences"]) {
        if (!validInteger(body[@"visible"],0,1) || !validInteger(body[@"showRPM"],0,1) ||
            !validInteger(body[@"showIcon"],0,1) || !validInteger(body[@"showTemp"],0,1) ||
            !validInteger(body[@"turbo"],60,300) || !kz_turbo_duration_ok([body[@"turbo"] unsignedIntValue]) ||
            !validInteger(body[@"linked"],0,1) || !validInteger(body[@"duration"],300,1800) ||
            !kz_duration_ok([body[@"duration"] unsignedIntValue])) return;
        [_prefs setBool:[body[@"visible"] boolValue] forKey:PrefVisible];
        [_prefs setBool:[body[@"showRPM"] boolValue] forKey:PrefRPM];
        BOOL icon=[body[@"showIcon"] boolValue] || !([body[@"showTemp"] boolValue] || [body[@"showRPM"] boolValue]);
        [_prefs setBool:icon forKey:PrefIcon];
        [_prefs setBool:[body[@"showTemp"] boolValue] forKey:PrefTemp];
        [_prefs setInteger:[body[@"turbo"] integerValue] forKey:PrefTurbo];
        [_prefs setBool:[body[@"linked"] boolValue] forKey:PrefLink];
        [_prefs setInteger:[body[@"duration"] integerValue] forKey:PrefDuration];
        [self configureStatus];[self render];
    } else if ([type isEqualToString:@"apply"]) {
        if (![self canChangeControl]) { [self render];return; }
        NSArray *rpm=body[@"rpm"];
        if (![rpm isKindOfClass:NSArray.class] || rpm.count==0 || rpm.count>KZ_MAX_FANS ||
            !validInteger(body[@"seconds"],300,1800) || !kz_duration_ok([body[@"seconds"] unsignedIntValue])) {
            [self report:KZ_INVALID];return;
        }
        KzRequest req={.protocol=KZ_PROTOCOL,.action=KZ_APPLY,.count=(uint32_t)rpm.count,
                       .seconds=[body[@"seconds"] unsignedIntValue]};
        for (NSUInteger i=0;i<rpm.count;i++) {
            if (!validInteger(rpm[i],1,KZ_MAX_RPM)) { [self report:KZ_INVALID];return; }
            req.rpm[i]=[rpm[i] intValue];
        }
        if (kz_validate(&_snapshot,req.rpm,(int)req.count)!=KZ_OK) { [self report:KZ_INVALID];return; }
        KzCooling cooling=kz_cooling(_snapshot.hottest,_snapshot.thermal);
        req.hotEdit=cooling!=KZ_NORMAL;
        if (cooling!=KZ_NORMAL) for (int i=0;i<_snapshot.count;i++) {
            const KzFan *fan=&_snapshot.fans[i];
            if (cooling==KZ_RAISE_ONLY && _phase==Active && req.rpm[i]==_goals[i]) continue;
            int floor=MAX(fan->target,fan->rpm);
            if (_phase==Active) floor=MAX(floor,_goals[i]);
            req.rpm[i]=cooling==KZ_FULL_ONLY ? fan->maximum : MIN(fan->maximum,MAX(floor,req.rpm[i]));
        }
        _wanted=req;
        _issue=KZ_OK;
        _smart=NO;_matchedApp=nil;_boostLeft=0;
        if (_phase==Idle) [self requestControl]; else [self submit];
    }
}

- (void)report:(KzError)issue {
    // A noncritical UI error or timer must not dismiss a failed recovery.
    if ((_issue==KZ_RESTORE || _issue==KZ_UNCONFIRMED) && issue!=_issue) { [self render];return; }
    _issue=issue;
    _clearIssue=issue==KZ_OK || issue==KZ_RESTORE || issue==KZ_UNCONFIRMED ? 0 : kz_millis()+16000;
    [self refreshStatus];[self render];
}
- (void)phase:(Phase)value {
    _phase=value;_phaseTime=kz_millis();
    [self render];[self refreshStatus];
}
- (void)requestControl {
    NSString *helper=guardPath();
    if (!helperIntact(helper)) { [self finish:KZ_INTEGRITY];return; }
    if (![NSFileManager.defaultManager isExecutableFileAtPath:@"/usr/bin/osascript"] || !kz_listen(&_listener)) {
        [self finish:KZ_UNAUTHORIZED];return;
    }
    // Fixed AppleScript. No command is taken from the panel. Every path or
    // identifier is a separate argument, quoted by Standard Additions.
    NSString *script=@"on run argv\n"
        "set toolPath to quoted form of (item 1 of argv)\n"
        "set channelPath to quoted form of (item 2 of argv)\n"
        "set ownerID to quoted form of (item 3 of argv)\n"
        "set clientID to quoted form of (item 4 of argv)\n"
        "set verifyScript to quoted form of (item 5 of argv)\n"
        "set expectedHash to quoted form of (item 6 of argv)\n"
        "set cmd to \"/usr/bin/env -i PATH=/usr/bin:/bin:/usr/sbin:/sbin /bin/sh -c \" & verifyScript & \" KazeBar \" & toolPath & \" \" & channelPath & \" \" & ownerID & \" \" & clientID & \" \" & expectedHash\n"
        "with timeout of 86400 seconds\n"
        "do shell script cmd with administrator privileges\n"
        "end timeout\nend run";
#ifdef KAZE_SMOKE
    // Test the exact argv quoting and socket handshake without elevating.
    NSString *base=[NSProcessInfo.processInfo.environment[@"KAZE_SCREEN_DIR"] stringByDeletingLastPathComponent];
    [script writeToFile:[base stringByAppendingPathComponent:@"auth.applescript"]
             atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    script=[script stringByReplacingOccurrencesOfString:@" with administrator privileges" withString:@""];
    if ([script containsString:@"administrator"]) exit(10);
#endif
    NSString *launch=[[NSString alloc] initWithBytes:kz_launch length:sizeof(kz_launch) encoding:NSUTF8StringEncoding];
    NSMutableString *pin=[NSMutableString stringWithCapacity:64];
    for (size_t i=0;i<sizeof(kz_guard_digest);++i) [pin appendFormat:@"%02x",(unsigned)kz_guard_digest[i]];
    _launcher=[[NSTask alloc] init];
    _launcher.executableURL=[NSURL fileURLWithPath:@"/usr/bin/osascript"];
    _launcher.arguments=@[@"-e",script,helper,[NSString stringWithUTF8String:_listener.path],
                          [NSString stringWithFormat:@"%u",getuid()],[NSString stringWithFormat:@"%d",getpid()],launch,pin];
    _launcher.standardOutput=NSFileHandle.fileHandleWithNullDevice;
#ifndef KAZE_SMOKE
    _launcher.standardError=NSFileHandle.fileHandleWithNullDevice;
#endif
    _launcher.standardInput=NSFileHandle.fileHandleWithNullDevice;
    if (![_launcher launchAndReturnError:NULL]) {
        [self finish:KZ_UNAUTHORIZED];return;
    }
    _activity=[NSProcessInfo.processInfo beginActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep reason:KZL(activityReason)];
    _stopReason=KZ_OK;
    [self phase:Authorizing];[self setPolling:YES];
}
- (void)writeFailed {
    // A deadline may close the guard's end just as the GUI sends a ping.
    // The final verified restore reply can still be buffered. Close only our
    // write direction so the guard sees EOF, and let tick consume the reply
    // or apply the same failure/timeout handling as an explicit stop.
    if (_phase==Authorizing) {
        // No complete command has been delivered yet.
        [self finish:KZ_DISCONNECTED];
        return;
    }
    if (_peer>=0) shutdown(_peer,SHUT_WR);
    _pendingStart=NO;
    [self phase:Ending];
}
- (void)submit { [self submitRequest:_wanted]; }
- (void)submitRequest:(KzRequest)request {
    _pendingStart=YES;
    _lastPing=_lastReply=kz_millis();
    request.serial=++_serial;
    request.signals=[self currentSignals];
    if (!kz_send(_peer,&request,sizeof(request))) { [self writeFailed];return; }
    [self phase:Starting];
}
- (void)reset:(id)sender {
    (void)sender;
    [self stop:KZ_OK];
}
- (void)stop:(KzError)reason {
    if (_phase==Idle || _phase==Ending) return;
    _stopReason=reason;
    if (_phase==Authorizing) {
        kz_unlisten(&_listener);
        if (_launcher.running) [_launcher terminate];
        [self finish:KZ_CANCELLED];
        return;
    }
    KzRequest cmd={.protocol=KZ_PROTOCOL,.action=KZ_STOP};
    if (!kz_send(_peer,&cmd,sizeof(cmd))) { [self writeFailed];return; }
    [self phase:Ending];
}
- (void)finish:(KzError)reason {
    kz_unlisten(&_listener);
    if (_peer>=0) close(_peer);
    _peer=-1;_received=0;_launcher=nil;_remaining=0;
    _smart=NO;_matchedApp=nil;_pendingStart=NO;_boostLeft=0;
    memset(_goals,0,sizeof(_goals));
    _eventActive=NO; _lastEventReason=nil;
    if (_activity) { [NSProcessInfo.processInfo endActivity:_activity];_activity=nil; }
    if ((reason==KZ_OK || reason==KZ_CANCELLED) && _stopReason==KZ_SLEEP) reason=KZ_SLEEP;
    if (_phase!=Idle && _phase!=Authorizing) {
        NSString *text=KZL(autoRestored);
        switch (reason) {
            case KZ_RESTORE: case KZ_UNCONFIRMED: text=KZL(restoreUnknown);break;
            case KZ_EXPIRED: text=KZL(expired);break;
            case KZ_SLEEP: text=KZL(sleep);break;
            case KZ_SENSOR: text=KZL(missing);break;
            case KZ_STALLED: text=KZL(stalled);break;
            case KZ_HOT: text=_testing?KZL(testTooHot):KZL(critical);break;
            case KZ_VERIFY: text=KZL(verify);break;
            case KZ_OK: case KZ_CANCELLED: break;
            default: text=KZL(stoppedControl);break;
        }
        [self event:text];
    }
    if (_testing) {
        _probeIssue=reason;
        _testing=NO;
    }
    _decision=(KzDecision){0};
    _stopReason=KZ_OK;
    [self setPolling:NO];
    [self phase:Idle];[self report:reason];
    if (reason==KZ_RESTORE || reason==KZ_UNCONFIRMED) {
        NSAlert *alert=[NSAlert new];
        alert.messageText=KZL(restoreWarning);
        alert.informativeText=KZL(restoreAdvice);
        alert.alertStyle=NSAlertStyleCritical;
        [alert addButtonWithTitle:KZL(ok)];
        [NSApp activateIgnoringOtherApps:YES];[alert runModal];
    }
    if (_waitingForQuit) {
        _waitingForQuit=NO;
        [NSApp replyToApplicationShouldTerminate:YES];
    } else if (!_terminating) [self scan:YES];
}

- (void)tick:(NSTimer *)timer {
    (void)timer;
    uint64_t now=kz_millis();
    if (_phase==Authorizing && _peer<0) {
        _peer=kz_accept_guard(&_listener);
        if (_peer>=0) {
            kz_unlisten(&_listener);
            _phaseTime=now;
        } else if (!_launcher.running || now-_phaseTime>90000) {
            if (_launcher.running) [_launcher terminate];
            [self finish:KZ_UNAUTHORIZED];return;
        }
    }
    if (_peer>=0) {
        for (int i=0;i<32;i++) {
            int n=kz_receive(_peer,&_incoming,sizeof(_incoming),&_received);
            if (!n) break;
            if (n<0 || _incoming.protocol!=KZ_PROTOCOL || _incoming.reason>=KZ_ERROR_COUNT ||
                _incoming.state<KZ_STARTING || _incoming.state>KZ_READY) {
                [self finish:_phase==Authorizing ? KZ_UNAUTHORIZED : KZ_UNCONFIRMED];return;
            }
            // Permission to launch is separate from ownership of the fan controller.
            // Never send targets (or heartbeats) before the guard accepts this session.
            if (_phase==Authorizing) {
                if (_incoming.state==KZ_ENDED && _incoming.reason!=KZ_OK) {
                    [self finish:(KzError)_incoming.reason];return;
                }
                if (_incoming.state!=KZ_READY || _incoming.reason!=KZ_OK) { [self finish:KZ_INTEGRITY];return; }
                [self submit];
                if (_peer<0) return;
                continue;
            }
            if (_incoming.state==KZ_READY) { [self finish:KZ_UNCONFIRMED];return; }
            _lastReply=now;
            // A queued progress reply may belong to the preceding mode.
            // Never let it acknowledge a switch or overwrite its targets.
            if (_incoming.state!=KZ_ENDED && _incoming.state!=KZ_ENDING && _incoming.serial!=_serial) continue;
            if (_testing) _probe=_incoming.probe;
            if (_smart) _decision=_incoming.decision;
            if (_incoming.state==KZ_ENDED) { [self finish:(KzError)_incoming.reason];return; }
            if (_incoming.state==KZ_ENDING && _phase!=Ending) [self phase:Ending];
            if (_incoming.state==KZ_STARTING) {
                _pendingStart=NO;
                if (_phase!=Ending && _phase!=Starting) [self phase:Starting];
            }
            if ((_incoming.state==KZ_ACTIVE || (_smart && _incoming.state==KZ_ARMED)) &&
                _phase!=Ending && !_pendingStart) {
                Phase next=_incoming.state==KZ_ACTIVE ? Active : Armed;
                _remaining=_incoming.secondsLeft;
                _boostLeft=_incoming.boostLeft;
                [self recordReply:_incoming];
                if (_phase!=next) { [self phase:next];[self scan:NO]; }
                else [self render];
            }
        }
        if (_phase==Authorizing) {
            if (now>=_phaseTime && now-_phaseTime>8500) [self finish:KZ_UNAUTHORIZED];
            return;
        }
        if (_phase!=Ending && now>=_lastPing && now-_lastPing>=950) {
            KzRequest ping={.protocol=KZ_PROTOCOL,.action=KZ_PING,.signals=[self currentSignals]};
            if (!kz_send(_peer,&ping,sizeof(ping))) { [self writeFailed];return; }
            _lastPing=now;
        }
        if ((_phase==Ending && now>=_phaseTime && now-_phaseTime>15000) ||
            ((_phase==Active || _phase==Armed) && now>=_lastReply && now-_lastReply>8500) ||
            (_phase==Starting && now>=_phaseTime && now-_phaseTime>30000)) {
            [self finish:KZ_UNCONFIRMED];return;
        }
    }
    if (_issue!=KZ_OK && _clearIssue && now>=_clearIssue) [self report:KZ_OK];
    if (_sampleAt && ![self hasFreshSample]) [self invalidateReadings];
    if (now>=_nextScan) [self scan:NO];
    // A hidden idle panel does not keep a web content process alive indefinitely.
    if (_hideTime && now>=_hideTime && now-_hideTime>=30000 && !_panel.visible) {
        [_web.configuration.userContentController removeScriptMessageHandlerForName:@"kaze"];
        _panel.delegate=nil;_showHistory=NO;
        [_panel close]; _web=nil; _panel=nil;_ready=NO;_hideTime=0;
    }
}

- (void)willSleep:(NSNotification *)note {
    (void)note;
    _asleep=YES;
    [_keys clearHeldKeys];
    [self invalidateReadings];
    [self stop:KZ_SLEEP];
    dispatch_async(_reader,^{ kz_close(&self->_hardware); self->_meter.ready=false; });
}
- (void)didWake:(NSNotification *)note {
    (void)note;
    _asleep=NO;_nextScan=0;
    [self scan:YES];
}
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)app {
    (void)app;
    _terminating=YES;
    if (_phase==Idle) return NSTerminateNow;
    [self stop:KZ_OK];
    if (_phase==Idle) return NSTerminateNow;
    _waitingForQuit=YES;
    return NSTerminateLater;
}
- (void)applicationWillTerminate:(NSNotification *)note {
    (void)note;
#ifdef KAZE_SMOKE
    if (!quitUnderTest || _phase!=Idle || _peer!=-1 || _activity || _issue!=KZ_OK) exit(12);
    puts("PASS native quit: released the controller before application termination");
    fflush(stdout);
#endif
    [self stopWatchingOutsideClicks];
    [_keys disable];
    [_timer invalidate];
    [NSWorkspace.sharedWorkspace.notificationCenter removeObserver:self];
    kz_unlisten(&_listener);
    if (_peer>=0) close(_peer);
}
@end

// Diagnostic mode is read-only and never asks for authentication.
static int diagnose(void) {
    if (!helperIntact(guardPath())) { puts("Bundled helper integrity check failed"); return 3; }
    puts("Bundled helper integrity OK");
    printf("Model %s | KazeBar %s\n",machineModel().UTF8String,KZ_VERSION.UTF8String);
    KzHardware hw={0};
    if (!kz_connect(&hw)) { puts("AppleSMC unavailable");return 2; }
    KzBus bus=kz_bus(&hw);
    KzSnapshot s;
    kz_scan(&bus,&s);
    printf("KazeBar %s | %s | fans %d | peak %d C | thermal %d\n",
        [KZ_ARCH UTF8String],kz_translated()?"translated":kz_error_key(s.status),s.count,s.hottest,s.thermal);
    for (int i=0;i<s.count;i++) {
        const KzFan *f=&s.fans[i];
        printf("fan %d: %d RPM, %d..%d, mode %d, target %d RPM\n",
               i+1,f->rpm,f->minimum,f->maximum,f->mode,f->target);
    }
    kz_close(&hw);
    return s.status==KZ_OFFLINE?2:0;
}

int main(int argc,const char *argv[]) {
    @autoreleasepool {
        signal(SIGPIPE,SIG_IGN);
        if (argc==2 && !strcmp(argv[1],"--diagnose")) return diagnose();
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        __attribute__((objc_precise_lifetime)) KazeApp *app=[[KazeApp alloc] init];
        NSApp.delegate=app;
        [NSApp run];
        return 0;
    }
}
