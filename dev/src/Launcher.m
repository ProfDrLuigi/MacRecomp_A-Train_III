#import <AppKit/AppKit.h>
#include "MediaIndex.h"
extern BOOL work_ready(void);
extern NSURLSessionDownloadTask *download_work(void (^done)(NSString *error));
extern BOOL disks_ready(NSString **error);
extern BOOL import_disks(NSURL *url,NSString **error);

@interface ATBanner : NSView
@end
@implementation ATBanner
- (void)drawRect:(NSRect)dirty {
    NSColor *teal=[NSColor colorWithSRGBRed:.008 green:.20 blue:.24 alpha:1];
    [teal setFill]; NSRectFill(self.bounds);
    NSImage *scene=[[NSImage alloc] initWithContentsOfFile:[NSBundle.mainBundle pathForResource:@"Landscape" ofType:@"jpg"]];
    [scene drawInRect:self.bounds];
    NSGradient *fade=[[NSGradient alloc] initWithColorsAndLocations:teal,0.,teal,.29,
        [teal colorWithAlphaComponent:.86],.48,[teal colorWithAlphaComponent:0],.85,nil];
    [fade drawInRect:self.bounds angle:0];
    [[NSColor colorWithSRGBRed:1 green:.72 blue:.11 alpha:1] setFill];
    NSRectFill(NSMakeRect(0,0,self.bounds.size.width,3));
}
@end

@interface ATLauncher : NSObject<NSWindowDelegate>
@property NSWindow *window;
@property NSTextField *status;
@property NSView *files, *missingFiles, *importedFiles;
@property NSButton *play,*editor,*choose;
@property BOOL de;
@property NSURLSessionDownloadTask *download;
@property NSView *setup;
@property NSTextField *message;
@property NSProgressIndicator *progress;
@property NSTextField *progressText;
@property NSTimer *progressTimer;
@property int64_t packSize;
@property NSButton *retry;
@end

@implementation ATLauncher
- (NSString *)text:(NSString *)english de:(NSString *)german {return self.de?german:english;}
- (NSTextField *)label:(NSString *)text frame:(NSRect)frame size:(CGFloat)size weight:(CGFloat)weight view:(NSView *)view {
    NSTextField *label=[NSTextField wrappingLabelWithString:text];
    label.font=[NSFont systemFontOfSize:size weight:weight];
    label.frame=frame;
    [view addSubview:label];
    return label;
}
- (NSButton *)button:(NSString *)title x:(CGFloat)x w:(CGFloat)width action:(SEL)action {
    NSButton *button=[NSButton buttonWithTitle:title target:self action:action];
    button.frame=NSMakeRect(x,21,width,34);
    [self.files addSubview:button];
    return button;
}
- (void)updateProgress:(NSTimer *)timer {
    int64_t total=self.packSize;
    int64_t received=self.download.countOfBytesReceived;
    if(total<=0||received<0)return;
    double fraction=MIN(1.,(double)received/total);
    self.progress.doubleValue=fraction;
    self.progressText.stringValue=[NSString stringWithFormat:@"%.0f %%",floor(fraction*100)];
    if(received>=total)
        self.message.stringValue=[self text:@"Verifying and unpacking the files…"
                                         de:@"Die Dateien werden geprüft und entpackt …"];
}

- (void)startDownload:(id)sender {
    self.retry.hidden=YES;
    self.progress.hidden=self.progressText.hidden=NO;
    self.progress.doubleValue=0;
    self.progressText.stringValue=@"0 %";
    self.message.toolTip=nil;
    self.message.stringValue=[self text:@"Downloading graphics, music and guides from GitHub…"
                                     de:@"Grafik, Musik und Handbücher werden von GitHub geladen …"];
    if(NSProcessInfo.processInfo.environment[@"ATRAIN_LAUNCHER_PREVIEW"].length)return;
    // A chunked HTTP response can omit Content-Length. The signed
    // manifest already specifies the exact size of the archive.
    NSURL *url=[NSBundle.mainBundle URLForResource:@"Work" withExtension:@"plist"];
    self.packSize=[[NSDictionary dictionaryWithContentsOfURL:url][@"size"] longLongValue];
    self.progressTimer=[NSTimer timerWithTimeInterval:.2 target:self selector:@selector(updateProgress:)
                                            userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:self.progressTimer forMode:NSModalPanelRunLoopMode];
    self.download=download_work(^(NSString *error){
        dispatch_async(dispatch_get_main_queue(), ^{
            self.download=nil;
            [self.progressTimer invalidate];
            self.progress.hidden=self.progressText.hidden=YES;
            if(!error){
                [self refresh];
                return;
            }
            self.message.stringValue=[self text:@"Could not install work.zip. Check your connection and try again."
                                             de:@"work.zip konnte nicht installiert werden. Prüfe die Verbindung und versuche es erneut."];
            self.message.toolTip=error;
            self.retry.hidden=NO;
        });
    });
}

- (void)refresh {
    self.setup.hidden=YES;
    self.files.hidden=NO;
    NSString *error=nil;
    BOOL ready=disks_ready(&error);
    self.play.enabled=self.editor.enabled=ready;
    self.missingFiles.hidden=ready;
    self.importedFiles.hidden=!ready;
    NSSize size=NSMakeSize(640,ready?342:508);
    if(!NSEqualSizes(self.window.contentView.frame.size,size)){
        [self.files setFrameSize:NSMakeSize(size.width,size.height-136)];
        [self.window setContentSize:size];
        [self.window center];
    }
    self.status.stringValue=ready?[self text:@"✓   All three disks verified" de:@"✓   Alle drei Disketten geprüft"]:
        [self text:@"All three Macintosh disks are required" de:@"Alle drei Macintosh-Disketten werden benötigt"];
    self.status.textColor=ready?NSColor.systemGreenColor:NSColor.secondaryLabelColor;
    self.choose.keyEquivalent=ready?@"":@"\r";
    self.play.keyEquivalent=ready?@"\r":@"";
}
- (void)selectMedia:(id)sender {
    NSOpenPanel *panel=NSOpenPanel.openPanel;
    panel.canChooseDirectories=YES;
    panel.canChooseFiles=YES;
    panel.allowsMultipleSelection=NO;
    panel.message=[self text:@"Select a-train.zip, the extracted folder or one disk alongside the other two."
                         de:@"Wähle a-train.zip, den entpackten Ordner oder eine der drei Disketten im selben Ordner."];
    if([panel runModal]!=NSModalResponseOK)return;
    NSString *error=nil;
    if(!import_disks(panel.URL,&error)) {
        NSAlert *alert=[NSAlert new];
        alert.messageText=[self text:@"Import failed" de:@"Import fehlgeschlagen"];
        alert.informativeText=error;
        [alert runModal];
    }
    [self refresh];
}
- (void)start:(NSButton *)sender {
    [NSApp stopModalWithCode:sender==self.editor?2:1];
}
- (void)setupFiles:(NSView *)body {
    self.missingFiles=[[NSView alloc] initWithFrame:NSMakeRect(0,116,640,256)];
    self.missingFiles.hidden=YES;
    [body addSubview:self.missingFiles];
    NSString *title=[self text:@"Required game files" de:@"Benötigte Spieldateien"];
    [self label:title frame:NSMakeRect(26,209,588,30) size:20 weight:NSFontWeightSemibold view:self.missingFiles];
    NSString *hint=[self text:@"Search Google for “a-train.zip” or look for A-Train at Macintosh Repository or Macintosh Garden. Import your ZIP or a folder with all three disk images."
                           de:@"Suche bei Google nach „a-train.zip“ oder bei Macintosh Repository oder Macintosh Garden nach A-Train. Importiere dein ZIP oder den Ordner mit allen drei Disketten."];
    [self label:hint frame:NSMakeRect(26,145,588,58) size:14 weight:NSFontWeightRegular view:self.missingFiles];

    NSMutableArray<NSString *> *names=[NSMutableArray array];
    for(size_t i=0;i<sizeof disks/sizeof disks[0];i++){
        NSString *name=@(disks[i].name);
        [names addObject:name];
        CGFloat y=119-48*i;
        [self label:name frame:NSMakeRect(26,y,320,20) size:14 weight:NSFontWeightSemibold view:self.missingFiles];
        NSTextField *hash=[self label:@(disks[i].sha) frame:NSMakeRect(26,y-19,588,19) size:13
                               weight:NSFontWeightRegular view:self.missingFiles];
        hash.font=[NSFont monospacedSystemFontOfSize:13 weight:NSFontWeightRegular];
        hash.selectable=YES;
        hash.textColor=NSColor.secondaryLabelColor;
        hash.toolTip=@"SHA-256";
    }
    NSTextField *heading=[self label:@"SHA-256" frame:NSMakeRect(432,119,182,20) size:12
                             weight:NSFontWeightMedium view:self.missingFiles];
    heading.alignment=NSTextAlignmentRight;
    heading.textColor=NSColor.secondaryLabelColor;

    self.importedFiles=[[NSView alloc] initWithFrame:NSMakeRect(0,116,640,90)];
    [body addSubview:self.importedFiles];
    [self label:[self text:@"Game files" de:@"Spieldateien"] frame:NSMakeRect(26,38,588,30)
           size:20 weight:NSFontWeightSemibold view:self.importedFiles];
    NSTextField *files=[self label:[names componentsJoinedByString:@"      "] frame:NSMakeRect(27,12,588,22)
                            size:13 weight:NSFontWeightMedium view:self.importedFiles];
    files.font=[NSFont monospacedSystemFontOfSize:13 weight:NSFontWeightMedium];
}
- (void)windowWillClose:(NSNotification *)note {
    [self.progressTimer invalidate];
    [self.download cancel];
    [NSApp stopModalWithCode:0];
}
- (int)run {
    self.de=[NSLocale.preferredLanguages.firstObject hasPrefix:@"de"];
    self.window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,640,318)
        styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    self.window.title=@"A-Train III";
    self.window.releasedWhenClosed=NO;
    self.window.delegate=self;
    NSView *body=self.window.contentView;
    NSView *banner=[[ATBanner alloc] initWithFrame:NSMakeRect(0,182,640,136)];
    banner.autoresizingMask=NSViewMinYMargin;
    [body addSubview:banner];
    [self label:@"A-Train III" frame:NSMakeRect(25,66,290,51) size:38 weight:NSFontWeightBold view:banner].textColor=NSColor.whiteColor;
    [self label:@"Macintosh 1.0" frame:NSMakeRect(27,42,270,24) size:15 weight:NSFontWeightMedium view:banner].textColor=NSColor.whiteColor;
    NSString *version=[NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
    NSString *build=[NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleVersion"];
    [self label:[NSString stringWithFormat:@"Wrapper %@ · Build %@",version,build] frame:NSMakeRect(27,21,270,20) size:13 weight:NSFontWeightMedium view:banner].textColor=[NSColor colorWithSRGBRed:1 green:.83 blue:.43 alpha:1];
    // Keep the disk notices, divider and launch buttons on one screen.
    // The setup screen is visible until the work pack is installed.
    self.files=[[NSView alloc] initWithFrame:NSMakeRect(0,0,640,372)];
    self.files.hidden=YES;
    [body addSubview:self.files];
    [self setupFiles:self.files];
    self.status=[self label:@"" frame:NSMakeRect(26,87,588,22) size:14 weight:NSFontWeightMedium view:self.files];
    NSBox *line=[[NSBox alloc] initWithFrame:NSMakeRect(26,69,588,2)];
    line.boxType=NSBoxSeparator;[self.files addSubview:line];
    self.choose=[self button:[self text:@"Import files…" de:@"Dateien importieren…"] x:22 w:184 action:@selector(selectMedia:)];
    self.editor=[self button:@"Construction Set" x:324 w:161 action:@selector(start:)];
    self.play=[self button:[self text:@"Play" de:@"Spielen"] x:490 w:127 action:@selector(start:)];
    self.setup=[[NSView alloc] initWithFrame:NSMakeRect(0,0,640,182)];
    [body addSubview:self.setup];
    [self label:[self text:@"Preparing A-Train III" de:@"A-Train III wird vorbereitet"]
           frame:NSMakeRect(26,126,588,32) size:20 weight:NSFontWeightSemibold view:self.setup];
    self.message=[self label:@"" frame:NSMakeRect(26,76,588,42) size:15 weight:NSFontWeightRegular view:self.setup];
    self.message.textColor=NSColor.secondaryLabelColor;
    self.progress=[[NSProgressIndicator alloc] initWithFrame:NSMakeRect(26,51,588,18)];
    self.progress.indeterminate=NO;
    self.progress.maxValue=1;
    [self.setup addSubview:self.progress];
    self.progressText=[self label:@"" frame:NSMakeRect(26,20,588,22) size:13 weight:NSFontWeightMedium view:self.setup];
    self.progressText.alignment=NSTextAlignmentRight;
    self.progressText.textColor=NSColor.secondaryLabelColor;
    self.retry=[NSButton buttonWithTitle:[self text:@"Try again" de:@"Erneut versuchen"]
                                  target:self action:@selector(startDownload:)];
    self.retry.frame=NSMakeRect(20,21,195,34);
    self.retry.hidden=YES;
    [self.setup addSubview:self.retry];
    if(work_ready()) [self refresh];
    else [self startDownload:nil];
    [self.window center];
    [self.window layoutIfNeeded];
    NSString *snapshot=NSProcessInfo.processInfo.environment[@"ATRAIN_LAUNCHER_PREVIEW"];
    if(snapshot.length) {
        NSBitmapImageRep *image=[body bitmapImageRepForCachingDisplayInRect:body.bounds];
        [body cacheDisplayInRect:body.bounds toBitmapImageRep:image];
        [[image representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:snapshot atomically:YES];
        return 0;
    }
    NSApplication *application=NSApplication.sharedApplication;
    if (@available(macOS 14.0, *)) {
        [application activate];
    } else {
        [application activateIgnoringOtherApps:YES];
    }
    [self.window makeKeyAndOrderFront:nil];
    NSInteger action=[NSApp runModalForWindow:self.window];
    [self.window orderOut:nil];
    return action==1||action==2?(int)action:0;
}
@end

int show_launcher(void) {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    [NSApp finishLaunching];
    return [[ATLauncher new] run];
}
