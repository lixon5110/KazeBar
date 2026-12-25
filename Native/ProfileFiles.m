#import "KazeStrings.h"
#import "ProfileFiles.h"
#import "Profiles.h"
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// Limit the read itself as well as the decoded object. Reject pipes, links,
// growing files and remote URLs before deserialization.
static NSDictionary *readDocument(NSURL *url) {
    if (!url.isFileURL || !url.fileSystemRepresentation) return nil;
    int fd=open(url.fileSystemRepresentation,O_RDONLY|O_CLOEXEC|O_NONBLOCK|O_NOFOLLOW);
    if (fd<0) return nil;
    struct stat info;
    NSMutableData *data=nil;
    if (!fstat(fd,&info) && S_ISREG(info.st_mode) && info.st_size>0 &&
        info.st_size<=(off_t)KazeFileLimit) {
        data=[NSMutableData dataWithLength:(NSUInteger)info.st_size];
        NSUInteger got=0;
        while (got<data.length) {
            ssize_t count=read(fd,(char *)data.mutableBytes+got,data.length-got);
            if (count<1) { data=nil;break; }
            got+=(NSUInteger)count;
        }
        char extra;
        if (read(fd,&extra,1)!=0) data=nil;
    }
    close(fd);
    return importSettings(data);
}

#ifdef KAZE_SMOKE
// Exercise the same file reader as the picker using only disposable data.
BOOL kz_test_profile_files(NSData *encoded) {
    NSFileManager *files=NSFileManager.defaultManager;
    NSURL *dir=[files.temporaryDirectory URLByAppendingPathComponent:NSUUID.UUID.UUIDString isDirectory:YES];
    if (![files createDirectoryAtURL:dir withIntermediateDirectories:NO attributes:nil error:NULL]) return NO;
    NSURL *plain=[dir URLByAppendingPathComponent:@"散热 '配置'.json"];
    NSURL *link=[dir URLByAppendingPathComponent:@"link.json"];
    NSURL *pipe=[dir URLByAppendingPathComponent:@"pipe.json"];
    BOOL ok=[encoded writeToURL:plain atomically:YES] && [readDocument(plain) isEqual:importSettings(encoded)] &&
        !readDocument(dir) && !readDocument([NSURL URLWithString:@"https://example.invalid/config"]) &&
        [files createSymbolicLinkAtURL:link withDestinationURL:plain error:NULL] && !readDocument(link) &&
        !mkfifo(pipe.fileSystemRepresentation,0600) && !readDocument(pipe) &&
        [[NSData data] writeToURL:plain atomically:YES] && !readDocument(plain) &&
        [[NSMutableData dataWithLength:KazeFileLimit+1] writeToURL:plain atomically:YES] && !readDocument(plain);
    return [files removeItemAtURL:dir error:NULL] && ok;
}
#endif

void presentProfileFile(NSWindow *parent,NSUserDefaults *prefs,BOOL importing,
                        void (^completion)(NSString *hint,BOOL changed,BOOL failed)) {
    NSSavePanel *picker;
    if (importing) {
        NSOpenPanel *open=NSOpenPanel.openPanel;
        open.allowsMultipleSelection=NO;
        open.canChooseDirectories=NO;
        open.resolvesAliases=NO;
        picker=open;
    } else {
        picker=NSSavePanel.savePanel;
        picker.nameFieldStringValue=@"KazeBar.json";
    }
    picker.allowedContentTypes=@[UTTypeJSON];
    picker.prompt=importing?KZL(reviewFile):KZL(exportFile);
    [picker beginSheetModalForWindow:parent completionHandler:^(NSModalResponse response) {
        if (response!=NSModalResponseOK) { completion(nil,NO,NO);return; }
        if (!importing) {
            BOOL saved=[exportSettings(prefs) writeToURL:picker.URL options:NSDataWritingAtomic error:NULL];
            completion(saved?KZL(exported):KZL(exportFailed),NO,!saved);
            return;
        }
        NSDictionary *file=readDocument(picker.URL);
        if (!file) { completion(KZL(importFailed),NO,YES);return; }
        NSAlert *confirm=[NSAlert new];
        confirm.messageText=KZL(replaceQuestion);
        confirm.informativeText=[NSString stringWithFormat:
            KZL(replaceDetail),
            (unsigned long)[file[@"profiles"] count],(unsigned long)[file[@"current"][PrefRules] count]];
        [confirm addButtonWithTitle:KZL(cancel)];
        [confirm addButtonWithTitle:KZL(replace)];
        [confirm beginSheetModalForWindow:parent completionHandler:^(NSModalResponse choice) {
            if (choice!=NSAlertSecondButtonReturn) { completion(nil,NO,NO);return; }
            forgetCustom(prefs);
            [prefs removeObjectForKey:PrefSelection];
            applySettings(prefs,file[@"current"]);
            [prefs setObject:file[@"profiles"] forKey:PrefProfiles];
            [prefs setObject:file[@"duration"] forKey:PrefDuration];
            [prefs setObject:file[@"turbo"] forKey:PrefTurbo];
            completion(KZL(imported),YES,NO);
        }];
    }];
}
