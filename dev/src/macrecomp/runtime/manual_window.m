// Standalone offline reader for bundled guides and locally imported manuals.
#include "macrecomp/language.h"
#import <AppKit/AppKit.h>
#import <WebKit/WebKit.h>
extern int plat_get_language(void);
extern int mr_editor_mode;
extern NSString *mr_host_menu_title(NSString *key);
static NSURL *manuals_folder(void){
    NSString *custom=NSProcessInfo.processInfo.environment[@"ATRAIN_DATA_ROOT"];
    NSURL *base=custom.length?[NSURL fileURLWithPath:custom isDirectory:YES]:
        [[NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject URLByAppendingPathComponent:@"A-Train III" isDirectory:YES];
    return [base URLByAppendingPathComponent:@"Manuals" isDirectory:YES];
}
static NSString *localized(NSString *en,NSString *de,NSString *fr,NSString *es){
    if(plat_get_language()<MR_JA)return @[en,de,fr,es][plat_get_language()];
    const char *key=en.UTF8String;
    return [NSString stringWithUTF8String:mr_extra_string(key,(int)strlen(key))];
}
@interface ATrainManual : NSObject <WKNavigationDelegate>
@end
@implementation ATrainManual {
    NSWindow *window;
    WKWebView *reader;
    NSURL *configuredSource;
    NSButton *zoomReset;
    NSInteger zoomPercent;
}
-(void)setGuideZoom:(NSInteger)percent{
    zoomPercent=MAX(60,MIN(200,percent));
    reader.pageZoom=(double)zoomPercent/100.0;
    zoomReset.title=[NSString stringWithFormat:@"%ld%%",(long)zoomPercent];
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[help] zoom=%ld%% actual=%.2f\n",(long)zoomPercent,reader.pageZoom);
}
-(void)zoomIn:(id)sender { [self setGuideZoom:zoomPercent+10]; }
-(void)zoomOut:(id)sender { [self setGuideZoom:zoomPercent-10]; }
-(void)resetZoom:(id)sender { [self setGuideZoom:100]; }
-(void)show:(id)sender{ [self openGuide:NO forcePrepared:NO]; }
-(void)showGuide:(id)sender{ [self openGuide:YES forcePrepared:NO]; }
-(void)showPrepared:(id)sender{ [self openGuide:NO forcePrepared:YES]; }
-(void)openGuide:(BOOL)forceGuide forcePrepared:(BOOL)forcePrepared {
    if(!window){
        window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,1030,688)
            styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskResizable|NSWindowStyleMaskMiniaturizable
            backing:NSBackingStoreBuffered defer:NO];
        window.releasedWhenClosed=NO;
        window.contentMinSize=NSMakeSize(780,450);
        window.collectionBehavior=NSWindowCollectionBehaviorFullScreenAuxiliary;
        [window center];[window setFrameAutosaveName:@"ATrainHelpReader"];
        WKWebViewConfiguration *config=[WKWebViewConfiguration new];
        config.websiteDataStore=WKWebsiteDataStore.nonPersistentDataStore;
        NSRect bounds=window.contentView.bounds;
        CGFloat barHeight=38;
        reader=[[WKWebView alloc] initWithFrame:NSMakeRect(0,0,bounds.size.width,bounds.size.height-barHeight)
                                  configuration:config];
        reader.autoresizingMask=NSViewHeightSizable|NSViewWidthSizable;
        reader.navigationDelegate=self;
        [window.contentView addSubview:reader];
        NSView *bar=[[NSView alloc] initWithFrame:NSMakeRect(0,bounds.size.height-barHeight,bounds.size.width,barHeight)];
        bar.autoresizingMask=NSViewWidthSizable|NSViewMinYMargin;
        [window.contentView addSubview:bar];
        NSButton *minus=[NSButton buttonWithTitle:@"−" target:self action:@selector(zoomOut:)];
        zoomReset=[NSButton buttonWithTitle:@"100%" target:self action:@selector(resetZoom:)];
        NSButton *plus=[NSButton buttonWithTitle:@"+" target:self action:@selector(zoomIn:)];
        NSArray *buttons=@[minus,zoomReset,plus];
        NSArray *keys=@[@"-",@"0",@"="];
        NSArray *accessibility=@[@"Zoom out",@"Actual size",@"Zoom in"];
        CGFloat widths[]={34,70,34},x=bounds.size.width-158;
        for(int i=0;i<3;i++){
            NSButton *button=buttons[i];
            button.frame=NSMakeRect(x,6,widths[i],26);
            button.autoresizingMask=NSViewMinXMargin;
            button.keyEquivalent=keys[i];
            button.keyEquivalentModifierMask=NSEventModifierFlagCommand;
            button.accessibilityLabel=mr_host_menu_title(accessibility[i]);
            button.toolTip=button.accessibilityLabel;
            [bar addSubview:button];
            x+=widths[i]+3;
        }
        [self setGuideZoom:100];
        const char *testZoom=getenv("MR_TEST_HIDDEN_WINDOW")?getenv("MR_TEST_MANUAL_ZOOM"):NULL;
        if(testZoom)[self setGuideZoom:atoi(testZoom)];
    }
    window.title=mr_editor_mode?localized(@"Construction Set Help",@"Construction-Set-Hilfe",@"Aide Construction Set",@"Ayuda de Construction Set"):
        localized(@"A-Train Help",@"A-Train-Hilfe",@"Aide A-Train",@"Ayuda de A-Train");
    NSArray *languages=@[@"EN",@"DE",@"FR",@"ES",@"JA",@"ZH",@"NL",@"EL",@"IT"];
    int language=plat_get_language();
    NSString *lang=languages[language];
    NSString *page=mr_editor_mode?@"construction-set.html":@"index.html";
    NSURL *folder=[NSURL fileURLWithPath:@"work/manual/help" isDirectory:YES].absoluteURL;
    NSURL *prepared=[manuals_folder() URLByAppendingPathComponent:@"Prepared" isDirectory:YES];
    BOOL found=[NSFileManager.defaultManager fileExistsAtPath:[prepared URLByAppendingPathComponent:page].path];
    if(!forceGuide&&found&&(forcePrepared||language<(mr_editor_mode?4:3))){
        folder=prepared;
        if(language>=(mr_editor_mode?4:3))lang=@"EN";
    }
    NSURLComponents *source=[NSURLComponents componentsWithURL:[folder URLByAppendingPathComponent:page] resolvingAgainstBaseURL:YES];
    source.fragment=lang;
    if(![configuredSource isEqual:source.URL]){
        configuredSource=source.URL;
        [reader loadFileURL:source.URL allowingReadAccessToURL:folder];
        if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[help] source=%s\n",source.URL.path.UTF8String);
    }
    if(!getenv("MR_TEST_HIDDEN_WINDOW")||getenv("MR_TEST_MANUAL_WINDOW"))[window makeKeyAndOrderFront:nil];
    [window makeFirstResponder:reader];
}
-(void)verify{[self show:nil];}
-(void)webView:(WKWebView *)web decidePolicyForNavigationAction:(WKNavigationAction *)action decisionHandler:(void (^)(WKNavigationActionPolicy))handler{
    NSURL *url=action.request.URL;
    if(action.navigationType==WKNavigationTypeLinkActivated&&[url.scheme isEqualToString:@"https"]){
        [[NSWorkspace sharedWorkspace] openURL:url];handler(WKNavigationActionPolicyCancel);return;
    }
    handler(url.isFileURL?WKNavigationActionPolicyAllow:WKNavigationActionPolicyCancel);
}
-(void)openManualNamed:(NSString *)name{
    NSURL *file=[manuals_folder() URLByAppendingPathComponent:name];
    if([NSFileManager.defaultManager isReadableFileAtPath:file.path]){
        [NSWorkspace.sharedWorkspace openURL:file];
        return;
    }
    NSOpenPanel *panel=NSOpenPanel.openPanel;
    panel.title=mr_host_menu_title(@"Choose your original PDF manual");
    panel.canChooseDirectories=NO;
    panel.allowedFileTypes=@[@"pdf"];
    if([panel runModal]==NSModalResponseOK)[NSWorkspace.sharedWorkspace openURL:panel.URL];
}
-(void)originalManual:(id)sender{
    [self openManualNamed:mr_editor_mode?@"CS_Manual.pdf":@"AT_Manual.pdf"];
}
-(void)addendum:(id)sender{
    [self openManualNamed:mr_editor_mode?@"CS_Addendum.pdf":@"AT_Addendum.pdf"];
}
-(void)frenchManual:(id)sender{
    [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:@"https://www.abandonware-france.org/ltf_abandon/ltf_jeu.php?fic=liens&id=354"]];
}
-(void)webView:(WKWebView *)web didFinishNavigation:(WKNavigation *)navigation{
    const char *path=getenv("MR_TEST_MANUAL");
    if(!path)return;
    NSString *base=[NSString stringWithUTF8String:path];
    if(![configuredSource.path containsString:@"/Prepared/"]){
        [reader evaluateJavaScript:@"document.title+' / '+document.querySelectorAll('[data-topic]').length+' / '+document.querySelectorAll('#language option').length" completionHandler:^(id result,NSError *error){
            fprintf(stderr,"[guide-html] %s\n",[[error description]?:[result description] UTF8String]);
        }];
        return;
    }
    if(mr_editor_mode){
        [reader evaluateJavaScript:@"document.title+' / '+document.querySelectorAll('section').length" completionHandler:^(id result,NSError *error){
            fprintf(stderr,"[editor-help] %s\n",[[error description]?:[result description] UTF8String]);
            [self->reader takeSnapshotWithConfiguration:nil completionHandler:^(NSImage *image,NSError *err){
                if(image){
                    NSBitmapImageRep *bmp=[[NSBitmapImageRep alloc] initWithData:image.TIFFRepresentation];
                    [[bmp representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:[base stringByAppendingString:@".png"] atomically:YES];
                }
            }];
        }];
        return;
    }
    [self checkView:base step:0];
}
-(void)checkView:(NSString *)base step:(int)index{
    NSArray *scripts=@[
        @"navigate({lang:'DE',id:-1}); document.querySelectorAll('.tile').length",
        @"document.querySelector('.tile').click(); document.querySelector('h1').innerText",
        @"['DE','EN','FR'].map((lang,i)=>{navigate({lang,id:-1});q.value=['Bahnhof','train','gare'][i];q.oninput();let n=main.querySelectorAll('.hit').length;main.querySelector('.hit').click();let ok=!!main.querySelector('mark');step(past,future);let back=state.id===-2;step(future,past);return [lang,n,ok,back,state.id>=0]}).join(' / ')"];
    [reader evaluateJavaScript:scripts[index] completionHandler:^(id result,NSError *error){
        fprintf(stderr,"[manual-html] step=%d %s\n",index,[[error description]?:[result description] UTF8String]);
        if(index==2)return;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,300*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
            [self->reader takeSnapshotWithConfiguration:nil completionHandler:^(NSImage *image,NSError *err){
                if(image){
                    NSBitmapImageRep *bmp=[[NSBitmapImageRep alloc] initWithData:image.TIFFRepresentation];
                    [[bmp representationUsingType:NSBitmapImageFileTypePNG properties:@{}]
                        writeToFile:[NSString stringWithFormat:@"%@-%d.png",base,index] atomically:YES];
                }
                [self checkView:base step:index+1];
            }];
        });
    }];
}
@end

static ATrainManual *manual;
static NSMenuItem *manualItem,*helpParent,*viewParent,*languageParent,*englishManual,*frenchManual,*guideItem,*preparedItem,*addendumItem;
void mr_menu_language_changed(void){
    if(!manualItem)return;
    languageParent.title=languageParent.submenu.title=mr_host_menu_title(@"Language");
    viewParent.title=viewParent.submenu.title=mr_host_menu_title(@"Display");
    helpParent.title=helpParent.submenu.title=mr_host_menu_title(@"Help");
    manualItem.title=mr_host_menu_title(mr_editor_mode?@"Construction Set Help…":@"A-Train Help…");
    guideItem.title=mr_host_menu_title(@"Modern guide…");
    preparedItem.title=mr_host_menu_title(@"Prepared OCR manuals…");
    englishManual.title=mr_host_menu_title(@"Original manual (PDF)…");
    addendumItem.title=mr_host_menu_title(@"Original addendum (PDF)…");
    frenchManual.title=mr_host_menu_title(@"French manual …");
    NSMenu *m=viewParent.submenu;
    m.itemArray[0].title=m.itemArray[0].submenu.title=mr_host_menu_title(@"Resolution");
    [m itemWithTag:5].title=mr_host_menu_title(@"Full screen");
    [m itemWithTag:6].title=mr_host_menu_title(@"Smooth zoom");
    [m itemWithTag:9].title=mr_host_menu_title(@"Smooth train motion");
    [m itemWithTag:10].title=mr_host_menu_title(@"Original graphics");
    [m itemWithTag:17].title=mr_host_menu_title(@"Original music");
    [m itemWithTag:18].title=mr_host_menu_title(@"Modern music");
    [m itemWithTag:14].title=mr_host_menu_title(@"Property lines");
    [m itemWithTag:11].title=mr_host_menu_title(@"Modern graphics");
    [m itemWithTag:16].title=mr_host_menu_title(@"Windows and Toolbar …");
}
void mr_install_manual(NSMenu *bar,NSMenuItem *view,NSMenuItem *lang){
    viewParent=view;languageParent=lang;
    manual=[ATrainManual new];
    NSMenu *help=NSApp.helpMenu;
    if(!help||[bar indexOfItemWithSubmenu:help]<0){
        help=[[NSMenu alloc]initWithTitle:@"Help"];
        [bar addItemWithTitle:@"Help" action:nil keyEquivalent:@""].submenu=help;
        NSApp.helpMenu=help;
    }
    helpParent=[bar itemAtIndex:[bar indexOfItemWithSubmenu:help]];
    manualItem=[help addItemWithTitle:@"A-Train" action:@selector(show:) keyEquivalent:@"?"];
    manualItem.target=manual;
    [manualItem setKeyEquivalentModifierMask:NSEventModifierFlagCommand|NSEventModifierFlagShift];
    guideItem=[help addItemWithTitle:@"Modern guide" action:@selector(showGuide:) keyEquivalent:@""];
    guideItem.target=manual;
    NSURL *prepared=[manuals_folder() URLByAppendingPathComponent:@"Prepared" isDirectory:YES];
    NSString *page=mr_editor_mode?@"construction-set.html":@"index.html";
    if([NSFileManager.defaultManager fileExistsAtPath:[prepared URLByAppendingPathComponent:page].path]){
        preparedItem=[help addItemWithTitle:@"Prepared OCR manuals" action:@selector(showPrepared:) keyEquivalent:@""];
        preparedItem.target=manual;
    }
    englishManual=[help addItemWithTitle:@"Original manual" action:@selector(originalManual:) keyEquivalent:@""];
    englishManual.target=manual;
    addendumItem=[help addItemWithTitle:@"Original addendum" action:@selector(addendum:) keyEquivalent:@""];
    addendumItem.target=manual;
    if(mr_editor_mode){
        frenchManual=[help addItemWithTitle:@"French manual" action:@selector(frenchManual:) keyEquivalent:@""];
        frenchManual.target=manual;
    }
    // Keep the native Help menu last, including SDL-created menus.
    if(bar.itemArray.lastObject!=helpParent){[bar removeItem:helpParent];[bar addItem:helpParent];}
    mr_menu_language_changed();
    if(getenv("MR_TEST_HIDDEN_WINDOW")&&getenv("MR_TEST_MANUAL"))
        dispatch_async(dispatch_get_main_queue(),^{ [manual verify]; });
}
