#import "Shortcuts.h"
#import <Carbon/Carbon.h>
#include <math.h>

// Register four specific chords with the event dispatcher. No input tap,
// accessibility trust, keyboard monitoring or background daemon.
static const OSType signature='KzBr';
@interface KazeKeys ()
- (void)pressed:(UInt32)code down:(BOOL)down;
@end

static OSStatus dispatchHotKey(EventHandlerCallRef next,EventRef event,void *context) {
    (void)next;
    EventHotKeyID chord={0};
    if (GetEventParameter(event,kEventParamDirectObject,typeEventHotKeyID,NULL,
        sizeof(chord),NULL,&chord)!=noErr || chord.signature!=signature ||
        chord.id<KazeBalanced || chord.id>KazeAutomatic) return eventNotHandledErr;
    [(__bridge KazeKeys *)context pressed:chord.id down:GetEventKind(event)==kEventHotKeyPressed];
    return noErr;
}

@implementation KazeKeys {
    EventHotKeyRef _registered[4];
    EventHandlerRef _handler;
    void (^_perform)(KazeShortcut);
    BOOL _held[4];
}
- (void)pressed:(UInt32)code down:(BOOL)down {
    BOOL trigger=down && !_held[code-1];
    _held[code-1]=down;
    if (trigger && _perform) _perform((KazeShortcut)code);
}
- (BOOL)enable:(void (^)(KazeShortcut))perform {
    if (_handler) return YES;
    EventTypeSpec events[]={{kEventClassKeyboard,kEventHotKeyPressed},
                            {kEventClassKeyboard,kEventHotKeyReleased}};
    if (InstallApplicationEventHandler(&dispatchHotKey,2,events,(__bridge void *)self,&_handler)!=noErr)
        return NO;
    const UInt32 codes[]={kVK_ANSI_B,kVK_ANSI_P,kVK_ANSI_T,kVK_ANSI_R};
    for (UInt32 i=0;i<4;i++) {
        EventHotKeyID chord={signature,i+1};
        if (RegisterEventHotKey(codes[i],controlKey|optionKey|cmdKey,chord,
            GetApplicationEventTarget(),0,&_registered[i])!=noErr) {
            [self disable];
            return NO;
        }
    }
    _perform=[perform copy];
    return YES;
}
- (void)clearHeldKeys {
    // A key-up event may be lost when the computer sleeps.
    for (int i=0;i<4;i++) _held[i]=NO;
}
- (void)disable {
    [self clearHeldKeys];
    for (int i=0;i<4;i++) {
        if (_registered[i]) UnregisterEventHotKey(_registered[i]);
        _registered[i]=NULL;
    }
    if (_handler) RemoveEventHandler(_handler);
    _handler=NULL;
    _perform=nil;
}
- (void)dealloc { [self disable]; }
@end

@implementation KazeWheel {
    NSTimeInterval _last,_step;
    CGFloat _travel;
}
- (NSView *)hitTest:(NSPoint)point {
    if (NSApp.currentEvent.type!=NSEventTypeScrollWheel) return nil;
    return [super hitTest:point];
}
- (void)scrollWheel:(NSEvent *)event {
    CGFloat dy=event.scrollingDeltaY;
    if (!dy || !isfinite(dy) || event.momentumPhase!=NSEventPhaseNone ||
        fabs(dy)<fabs(event.scrollingDeltaX)) return;
    if (event.timestamp-_last>.35 || _travel*dy<0 || event.phase==NSEventPhaseBegan) _travel=0;
    _last=event.timestamp;
    _travel+=dy;
    if (fabs(_travel)<(event.hasPreciseScrollingDeltas?16:1) || _last-_step<.30) return;
    _step=_last;
    _travel=0;
    if (self.onStep) self.onStep(dy>0?1:-1,(event.modifierFlags & NSEventModifierFlagOption)!=0);
}
@end

#ifdef KAZE_SMOKE
// Dispatch test events only inside TestPanel. Do not generate system-wide
// keyboard input or move the pointer on the build machine.
BOOL kz_test_shortcuts(void) {
    KazeKeys *keys=[KazeKeys new];
    __block NSUInteger seen=0;
    // Reserve the third chord in this process. A failed enable must release
    // the first two and remove its handler, so an immediate retry works.
    EventHotKeyRef reserved=NULL;
    const EventHotKeyID other={'KzTs',9};
    if (RegisterEventHotKey(kVK_ANSI_T,controlKey|optionKey|cmdKey,other,
            GetApplicationEventTarget(),kEventHotKeyExclusive,&reserved)!=noErr) return NO;
    BOOL collided=[keys enable:^(KazeShortcut key){ seen+=key; }];
    OSStatus cleared=UnregisterEventHotKey(reserved);
    if (collided || cleared!=noErr) return NO;
    if (![keys enable:^(KazeShortcut key) { seen=seen*10+key; }]) return NO;
    for (UInt32 index=1;index<=4;index++) {
        EventHotKeyID chord={signature,index};
        for (int phase=0;phase<3;phase++) {
            EventRef event=NULL;
            UInt32 type=phase==2 ? kEventHotKeyReleased : kEventHotKeyPressed;
            if (CreateEvent(NULL,kEventClassKeyboard,type,GetCurrentEventTime(),kEventAttributeNone,&event)!=noErr)
                return NO;
            OSStatus status=SetEventParameter(event,kEventParamDirectObject,typeEventHotKeyID,sizeof(chord),&chord);
            if (status==noErr) status=SendEventToEventTarget(event,GetApplicationEventTarget());
            ReleaseEvent(event);
            if (status!=noErr) return NO;
        }
    }
    if (seen!=1234) return NO;
    [keys pressed:KazeAutomatic down:YES];
    [keys clearHeldKeys];
    [keys pressed:KazeAutomatic down:YES];
    [keys disable];
    if (seen!=123444) return NO;
    KazeWheel *wheel=[[KazeWheel alloc] initWithFrame:NSMakeRect(0,0,30,22)];
    __block int steps=0;
    wheel.onStep=^(int step,BOOL second) { steps+=second?step*10:step; };
    for (int i=0;i<3;i++) {
        CGEventRef event=CGEventCreateScrollWheelEvent(NULL,kCGScrollEventUnitLine,1,i==2?-2:2);
        if (!event) return NO;
        CGEventSetTimestamp(event,i==0?4000000000ULL:i==1?4100000000ULL:5000000000ULL);
        if (i==2) CGEventSetFlags(event,kCGEventFlagMaskAlternate);
        NSEvent *input=[NSEvent eventWithCGEvent:event];
        [wheel scrollWheel:input];
        CFRelease(event);
        if (steps!=(i==2?-9:1)) return NO;
    }
    return YES;
}
#endif
