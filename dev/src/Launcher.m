#import <AppKit/AppKit.h>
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
@property NSButton *play,*editor,*choose;
@property BOOL de;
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
    [self.window.contentView addSubview:button];
    return button;
}
- (void)refresh {
    NSString *error=nil;
    BOOL ready=disks_ready(&error);
    self.play.enabled=self.editor.enabled=ready;
    self.status.stringValue=ready?[self text:@"✓   All three disks verified" de:@"✓   Alle drei Disketten geprüft"]:
        [self text:@"Waiting for the three Macintosh disks" de:@"Die drei Macintosh-Disketten fehlen"];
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
- (void)help:(id)sender {
    NSString *url = [sender tag] == 1 ? @"https://macintoshgarden.org/games/a-train"
                                      : @"https://www.macintoshrepository.org/4768-a-train";
    [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:url]];
}
- (void)windowWillClose:(NSNotification *)note { [NSApp stopModalWithCode:0]; }
- (int)run {
    self.de=[NSLocale.preferredLanguages.firstObject hasPrefix:@"de"];
    self.window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,640,390)
        styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    self.window.title=@"A-Train III";
    self.window.releasedWhenClosed=NO;
    self.window.delegate=self;
    NSView *body=self.window.contentView;
    NSView *banner=[[ATBanner alloc] initWithFrame:NSMakeRect(0,254,640,136)];
    [body addSubview:banner];
    [self label:@"A-Train III" frame:NSMakeRect(25,66,290,51) size:38 weight:NSFontWeightBold view:banner].textColor=NSColor.whiteColor;
    [self label:@"Macintosh 1.0" frame:NSMakeRect(27,42,270,24) size:15 weight:NSFontWeightMedium view:banner].textColor=NSColor.whiteColor;
    NSString *version=[NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
    [self label:[@"Wrapper " stringByAppendingString:version] frame:NSMakeRect(27,21,270,20) size:13 weight:NSFontWeightMedium view:banner].textColor=[NSColor colorWithSRGBRed:1 green:.83 blue:.43 alpha:1];
    [self label:[self text:@"Game files" de:@"Spieldateien"] frame:NSMakeRect(26,201,250,30) size:20 weight:NSFontWeightSemibold view:body];
    NSArray *sources = @[@"Macintosh Repository ↗", @"Macintosh Garden ↗"];
    for (NSInteger i=0; i<sources.count; ++i) {
        NSButton *info=[NSButton buttonWithTitle:sources[i] target:self action:@selector(help:)];
        info.tag=i;
        info.bordered=NO;
        info.contentTintColor=NSColor.linkColor;
        info.frame=i ? NSMakeRect(463,205,158,26) : NSMakeRect(274,205,186,26);
        [body addSubview:info];
    }
    NSString *text=[self text:@"Import your copy of a-train.zip or the folder containing the three disk images. The game and Construction Set use a local copy."
                           de:@"Importiere deine Kopie von a-train.zip oder den Ordner mit den drei Disketten. Spiel und Construction Set verwenden eine lokale Kopie."];
    [self label:text frame:NSMakeRect(26,152,588,46) size:14 weight:NSFontWeightRegular view:body];
    NSTextField *files=[self label:@"BW.dsk      Color.dsk      ConstructionSet.dsk" frame:NSMakeRect(27,128,588,22) size:13 weight:NSFontWeightMedium view:body];
    files.font=[NSFont monospacedSystemFontOfSize:13 weight:NSFontWeightMedium];
    self.status=[self label:@"" frame:NSMakeRect(26,87,588,22) size:14 weight:NSFontWeightMedium view:body];
    NSBox *line=[[NSBox alloc] initWithFrame:NSMakeRect(26,69,588,2)];
    line.boxType=NSBoxSeparator;[body addSubview:line];
    self.choose=[self button:[self text:@"Import files…" de:@"Dateien importieren…"] x:22 w:184 action:@selector(selectMedia:)];
    self.editor=[self button:@"Construction Set" x:324 w:161 action:@selector(start:)];
    self.play=[self button:[self text:@"Play" de:@"Spielen"] x:490 w:127 action:@selector(start:)];
    [self refresh];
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
