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
- (void)disable {
    for (int i=0;i<4;i++) {
        if (_registered[i]) UnregisterEventHotKey(_registered[i]);
        _registered[i]=NULL;
        _held[i]=NO;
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
