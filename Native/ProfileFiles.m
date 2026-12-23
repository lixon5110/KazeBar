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

void presentProfileFile(NSWindow *parent,NSUserDefaults *prefs,BOOL importing,
                        void (^completion)(NSString *hint,BOOL changed)) {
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
    picker.prompt=importing?@"查看配置":@"导出";
    [picker beginSheetModalForWindow:parent completionHandler:^(NSModalResponse response) {
        if (response!=NSModalResponseOK) { completion(nil,NO);return; }
        if (!importing) {
            BOOL saved=[exportSettings(prefs) writeToURL:picker.URL options:NSDataWritingAtomic error:NULL];
            completion(saved?@"已导出本机配置。":@"无法导出，请检查保存位置。",NO);
            return;
        }
        NSDictionary *file=readDocument(picker.URL);
        if (!file) { completion(@"无法读取配置。请选择有效的 KazeBar JSON 文件，最大 512 KB。",NO);return; }
        NSAlert *confirm=[NSAlert new];
        confirm.messageText=@"替换当前散热配置？";
        confirm.informativeText=[NSString stringWithFormat:
            @"文件包含 %lu 个方案、当前曲线和 %lu 条当前应用规则，还会替换定时时长。导入后保持系统自动调速。建议先导出旧配置。",
            (unsigned long)[file[@"profiles"] count],(unsigned long)[file[@"current"][PrefRules] count]];
        [confirm addButtonWithTitle:@"取消"];
        [confirm addButtonWithTitle:@"替换配置"];
        [confirm beginSheetModalForWindow:parent completionHandler:^(NSModalResponse choice) {
            if (choice!=NSAlertSecondButtonReturn) { completion(nil,NO);return; }
            forgetCustom(prefs);
            [prefs removeObjectForKey:PrefSelection];
            applySettings(prefs,file[@"current"]);
            [prefs setObject:file[@"profiles"] forKey:PrefProfiles];
            [prefs setObject:file[@"duration"] forKey:PrefDuration];
            [prefs setObject:file[@"turbo"] forKey:PrefTurbo];
            completion(@"已导入。请检查应用规则和本机风扇范围。",YES);
        }];
    }];
}
