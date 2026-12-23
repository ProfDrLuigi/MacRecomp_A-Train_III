// Standalone offline reader. Loads the wrapper quick start from the signed bundle.
#include "macrecomp/language.h"
#import <AppKit/AppKit.h>
#import <WebKit/WebKit.h>
extern int plat_get_language(void);
extern int mr_editor_mode;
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
    NSString *configuredLanguage;
}
-(void)show:(id)sender{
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
        reader=[[WKWebView alloc] initWithFrame:window.contentView.bounds configuration:config];
        reader.autoresizingMask=NSViewHeightSizable|NSViewWidthSizable;
        reader.navigationDelegate=self;
        [window.contentView addSubview:reader];
    }
    window.title=mr_editor_mode?localized(@"Construction Set Help",@"Construction-Set-Hilfe",@"Aide Construction Set",@"Ayuda de Construction Set"):
        localized(@"A-Train Help",@"A-Train-Hilfe",@"Aide A-Train",@"Ayuda de A-Train");
    NSString *lang=localized(@"EN",@"DE",@"FR",mr_editor_mode?@"ES":@"EN");
    if(![configuredLanguage isEqualToString:lang]){
        configuredLanguage=lang;
        NSURL *folder=[NSURL fileURLWithPath:@"work/manual/help" isDirectory:YES].absoluteURL;
        NSURLComponents *source=[NSURLComponents componentsWithURL:[folder URLByAppendingPathComponent:mr_editor_mode?@"construction-set.html":@"index.html"] resolvingAgainstBaseURL:YES];
        source.fragment=lang;
        [reader loadFileURL:source.URL allowingReadAccessToURL:folder];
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
-(void)originalManual:(id)sender{
    [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:@"https://amigaland.de/wp-content/uploads/2024/02/A-Train-Construction-Set-Manual-ENG.pdf"]];
}
-(void)frenchManual:(id)sender{
    [[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:@"https://www.abandonware-france.org/ltf_abandon/ltf_jeu.php?fic=liens&id=354"]];
}
-(void)webView:(WKWebView *)web didFinishNavigation:(WKNavigation *)navigation{
    const char *path=getenv("MR_TEST_MANUAL");
    if(!path)return;
    NSString *base=[NSString stringWithUTF8String:path];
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
static NSMenuItem *manualItem,*helpParent,*viewParent,*languageParent,*englishManual,*frenchManual;
void mr_menu_language_changed(void){
    if(!manualItem)return;
    languageParent.title=languageParent.submenu.title=localized(@"Language",@"Sprache",@"Langue",@"Idioma");
    viewParent.title=viewParent.submenu.title=localized(@"Display",@"Darstellung",@"Affichage",@"Pantalla");
    helpParent.title=helpParent.submenu.title=localized(@"Help",@"Hilfe",@"Aide",@"Ayuda");
    manualItem.title=mr_editor_mode?localized(@"Construction Set Help…",@"Construction-Set-Hilfe…",@"Aide Construction Set…",@"Ayuda de Construction Set…"):
        localized(@"A-Train Help…",@"A-Train-Hilfe…",@"Aide A-Train…",@"Ayuda de A-Train…");
    englishManual.title=localized(@"Original manual (English) …",@"Originalhandbuch (Englisch) …",@"Manuel original (anglais) …",@"Manual original (inglés) …");
    frenchManual.title=localized(@"French manual …",@"Französisches Handbuch …",@"Manuel français …",@"Manual francés …");
    NSMenu *m=viewParent.submenu;
    m.itemArray[0].title=m.itemArray[0].submenu.title=localized(@"Resolution",@"Auflösung",@"Résolution",@"Resolución");
    [m itemWithTag:5].title=localized(@"Full screen",@"Vollbild",@"Plein écran",@"Pantalla completa");
    [m itemWithTag:6].title=localized(@"Smooth zoom",@"Weiche Zoom-Skalierung",@"Lissage du zoom",@"Suavizar zoom");
    [m itemWithTag:9].title=localized(@"Smooth train motion",@"Flüssige Zugbewegung",@"Animation fluide des trains",@"Movimiento fluido de trenes");
    [m itemWithTag:10].title=localized(@"Original graphics",@"Grafik – Original",@"Graphismes d'origine",@"Gráficos originales");
    [m itemWithTag:17].title=localized(@"Original music",@"Musik – Original",@"Musique d’origine",@"Música original");
    [m itemWithTag:18].title=localized(@"Modern music",@"Musik – Modern",@"Musique moderne",@"Música moderna");
    [m itemWithTag:14].title=localized(@"Property lines",@"Grundstücksgrenzen",@"Limites des parcelles",@"Límites de parcelas");
    [m itemWithTag:11].title=localized(@"Modern graphics",@"Grafik – Modern",@"Graphismes modernes",@"Gráficos modernos");
    [m itemWithTag:16].title=localized(@"Windows and Toolbar …",@"Fenster und Werkzeugleiste …",@"Fenêtres et barre d’outils …",@"Ventanas y barra de herramientas …");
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
    if(mr_editor_mode){
        englishManual=[help addItemWithTitle:@"Original manual" action:@selector(originalManual:) keyEquivalent:@""];
        englishManual.target=manual;
        frenchManual=[help addItemWithTitle:@"French manual" action:@selector(frenchManual:) keyEquivalent:@""];
        frenchManual.target=manual;
    }
    // Keep the native Help menu last, including SDL-created menus.
    if(bar.itemArray.lastObject!=helpParent){[bar removeItem:helpParent];[bar addItem:helpParent];}
    mr_menu_language_changed();
    if(getenv("MR_TEST_HIDDEN_WINDOW")&&getenv("MR_TEST_MANUAL"))
        dispatch_async(dispatch_get_main_queue(),^{ [manual verify]; });
}
