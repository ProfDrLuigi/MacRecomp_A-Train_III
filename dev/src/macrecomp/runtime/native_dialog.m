#include "macrecomp/language.h"
#import <AppKit/AppKit.h>
#import <CoreText/CoreText.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "macrecomp/native_text.h"
#include "macrecomp/music.h"
extern int plat_get_language(void);
extern int mr_lot_boundaries,mr_editor_mode;
extern int plat_panel_percent(void),plat_toolbar_percent(void);
extern void plat_set_ui_sizes(int,int);
extern void mr_install_manual(NSMenu *,NSMenuItem *,NSMenuItem *);

static NSString *ui_label(NSArray<NSString *> *labels){
    if(plat_get_language()<MR_JA)return labels[plat_get_language()];
    const char *key=labels[0].UTF8String;
    return [NSString stringWithUTF8String:mr_extra_string(key,(int)strlen(key))];
}
#include "native_menu_text.inc"

int plat_system_dark_mode(void){
    @autoreleasepool {
        if(getenv("MR_TEST_HIDDEN_WINDOW")){
            const char *test=getenv("MR_TEST_MENU_APPEARANCE");
            if(test&&NSApp){
                /* Exercise the same effective-appearance lookup in tests
                 * without changing the Mac's global appearance preference. */
                static NSInteger previous=-1;
                static NSTimeInterval started;
                NSTimeInterval now=NSProcessInfo.processInfo.systemUptime;
                if(!started)started=now;
                NSInteger dark=strcmp(test,"dark")==0||(strcmp(test,"cycle")==0&&now-started>=3.0);
                if(dark!=previous){
                    NSApp.appearance=[NSAppearance appearanceNamed:dark?NSAppearanceNameDarkAqua:NSAppearanceNameAqua];
                    previous=dark;
                }
            }
        }
        NSAppearance *appearance=NSApp.effectiveAppearance;
        NSString *match=[appearance bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua,NSAppearanceNameDarkAqua]];
        return [match isEqualToString:NSAppearanceNameDarkAqua];
    }
}


int plat_choose_document(int save,const char *suggestion,char *path,unsigned capacity) {
    if(!NSApp)return 0;
    @autoreleasepool {
        NSSavePanel *panel=save?[NSSavePanel savePanel]:[NSOpenPanel openPanel];
        panel.title=ui_label(save?@[@"Save A-Train Scenario",@"Spiel speichern",@"Enregistrer le scénario",@"Guardar escenario"]:@[@"Open A-Train Scenario",@"Spiel laden",@"Ouvrir un scénario",@"Abrir escenario"]);
        if(save){
            NSString *name=suggestion&&*suggestion?[NSString stringWithCString:suggestion encoding:NSMacOSRomanStringEncoding]:@"New Town.atrain";
            if(mr_editor_mode){
                if(!name.length)name=@"New Scenario";
                if(!name.pathExtension.length)name=[name stringByAppendingPathExtension:@"atrain"];
            }
            panel.nameFieldStringValue=name?:@"New Town.atrain";
        }else{
            NSOpenPanel *open=(NSOpenPanel *)panel;
            open.canChooseDirectories=NO;open.allowsMultipleSelection=NO;
        }
        if([panel runModal]!=NSModalResponseOK)return 0;
        const char *file=panel.URL.fileSystemRepresentation;
        if(!file||strlen(file)>=capacity)return 0;
        memcpy(path,file,strlen(file)+1);return 1;
    }
}

int plat_preferences_path(char *path,unsigned capacity){
    @autoreleasepool {
        NSURL *support=[[NSFileManager defaultManager] URLForDirectory:NSApplicationSupportDirectory inDomain:NSUserDomainMask appropriateForURL:nil create:NO error:nil];
        NSURL *item=[[support URLByAppendingPathComponent:@"A-Train III" isDirectory:YES] URLByAppendingPathComponent:(mr_editor_mode?@"Construction Set Preferences":@"A-Train Preferences")];
        const char *file=item.fileSystemRepresentation;
        if(!file||strlen(file)>=capacity)return 0;
        strcpy(path,file);return 1;
    }
}

static NSURL *display_settings_url(void){
    const char *test=getenv("MR_DISPLAY_PREFS_PATH");
    if(test)return *test?[NSURL fileURLWithPath:[NSString stringWithUTF8String:test]]:nil;
    NSURL *support=[[NSFileManager defaultManager] URLForDirectory:NSApplicationSupportDirectory inDomain:NSUserDomainMask appropriateForURL:nil create:NO error:nil];
    return [[support URLByAppendingPathComponent:@"A-Train III" isDirectory:YES] URLByAppendingPathComponent:mr_editor_mode?@"Construction Set Display.plist":@"Display.plist"];
}
int plat_load_display_settings(int *width,int *height,int *zoom,int *smooth,int *fullscreen,int *german,int *toolbar_x,int *toolbar_y,int *speed,int *train_smoothing,int *modern_houses){
    @autoreleasepool {
        NSURL *url=display_settings_url();
        if(!url)return 0;
        NSDictionary *settings=[NSDictionary dictionaryWithContentsOfURL:url];
        if(!settings&&mr_editor_mode&&!getenv("MR_DISPLAY_PREFS_PATH"))
            settings=[NSDictionary dictionaryWithContentsOfURL:[[url URLByDeletingLastPathComponent] URLByAppendingPathComponent:@"Display.plist"]];
        if(!settings)return 0;
        int w=[settings[@"Width"] intValue],h=[settings[@"Height"] intValue],z=[settings[@"Zoom"] intValue];
        if(w<320||w>16384||h<240||h>16384||z<0||z>5)return 0;
        *width=w;*height=h;*zoom=z<1?1:z;
        if(settings[@"Fullscreen"])*fullscreen=[settings[@"Fullscreen"] boolValue];
        if(settings[@"SmoothZoom"])*smooth=[settings[@"SmoothZoom"] boolValue];
        if(settings[@"Language"]&&[settings[@"Language"] integerValue]>=0&&[settings[@"Language"] integerValue]<MR_LANGUAGES)*german=[settings[@"Language"] intValue];
        else if(settings[@"German"])*german=[settings[@"German"] boolValue];
        if(settings[@"ToolbarX"])*toolbar_x=[settings[@"ToolbarX"] intValue];
        if(settings[@"ToolbarY"])*toolbar_y=[settings[@"ToolbarY"] intValue];
        if(settings[@"GameSpeed"])*speed=[settings[@"GameSpeed"] intValue];
        plat_set_ui_sizes([settings[@"PanelScale"] intValue],[settings[@"ToolbarScale"] intValue]);
        if(settings[@"ModernHouses"])*modern_houses=[settings[@"ModernHouses"] boolValue];
        if(!mr_editor_mode&&settings[@"ModernMusic"])mr_music_choose([settings[@"ModernMusic"] boolValue]);
        mr_lot_boundaries=[settings[@"LotBoundaries"] boolValue];
        if(settings[@"SmoothTrains"])*train_smoothing=[settings[@"SmoothTrains"] boolValue];
        return 1;
    }
}
void plat_save_display_settings(int width,int height,int zoom,int smooth,int fullscreen,int german,int toolbar_x,int toolbar_y,int speed,int train_smoothing,int modern_houses){
    @autoreleasepool {
        NSURL *url=display_settings_url();if(!url)return;
        NSError *error=nil;
        if(![[NSFileManager defaultManager] createDirectoryAtURL:[url URLByDeletingLastPathComponent] withIntermediateDirectories:YES attributes:nil error:&error]){
            fprintf(stderr,"Display settings: %s\n",error.localizedDescription.UTF8String);return;
        }
        NSDictionary *settings=@{@"Width":@(width),@"Height":@(height),@"Zoom":@(zoom),@"SmoothZoom":@(smooth!=0),@"Fullscreen":@(fullscreen!=0),@"Language":@(german),@"German":@(german==1),@"PanelScale":@(plat_panel_percent()),@"ToolbarScale":@(plat_toolbar_percent()),@"ToolbarX":@(toolbar_x),@"ToolbarY":@(toolbar_y),@"GameSpeed":@(speed),@"SmoothTrains":@(train_smoothing!=0),@"ModernHouses":@(modern_houses!=0),@"ModernMusic":@(mr_music_modern()!=0),@"LotBoundaries":@(mr_lot_boundaries!=0)};
        NSData *data=[NSPropertyListSerialization dataWithPropertyList:settings format:NSPropertyListBinaryFormat_v1_0 options:0 error:&error];
        if(!data||![data writeToURL:url options:NSDataWritingAtomic error:&error]){
            fprintf(stderr,"Display settings: %s\n",error.localizedDescription.UTF8String);return;
        }
        if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[view] saved display %dx%d zoom=%d smooth=%d fullscreen=%d\n",width,height,zoom,smooth,fullscreen);
    }
}
int plat_page_setup(void){
    if(!NSApp)return 0;
    @autoreleasepool {
        NSPageLayout *layout=[NSPageLayout pageLayout];
        return [layout runModalWithPrintInfo:[NSPrintInfo sharedPrintInfo]]==NSModalResponseOK;
    }
}
int plat_print_map(const uint32_t *pixels,int width,int height){
    if(!NSApp||!pixels||width<=0||height<=0)return 0;
    @autoreleasepool {
        NSBitmapImageRep *rep=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:width pixelsHigh:height bitsPerSample:8 samplesPerPixel:3 hasAlpha:NO isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:width*3 bitsPerPixel:24];
        if(!rep)return 0;
        unsigned char *dst=rep.bitmapData;
        for(int i=0;i<width*height;i++){uint32_t c=pixels[i];dst[i*3]=c>>16;dst[i*3+1]=c>>8;dst[i*3+2]=c;}
        NSImage *image=[[NSImage alloc]initWithSize:NSMakeSize(width,height)];[image addRepresentation:rep];
        NSPrintInfo *info=[[NSPrintInfo sharedPrintInfo]copy];
        NSSize paper=info.paperSize;
        CGFloat w=paper.width-info.leftMargin-info.rightMargin,h=paper.height-info.topMargin-info.bottomMargin;
        CGFloat scale=MIN(w/width,h/height);
        NSImageView *view=[[NSImageView alloc]initWithFrame:NSMakeRect(0,0,width*scale,height*scale)];
        view.image=image;view.imageScaling=NSImageScaleAxesIndependently;
        NSPrintOperation *operation=[NSPrintOperation printOperationWithView:view printInfo:info];
        operation.showsPrintPanel=YES;operation.showsProgressPanel=YES;operation.jobTitle=@"A-Train Map";
        return [operation runOperation];
    }
}

/* Rasterize the bundled Noto Sans TrueType font with Core Text. The framebuffer is
 * ARGB8888 in native little-endian memory, matching the bitmap context. */
// Classic labels are MacRoman. The new catalog is UTF-8. Preserve original
// strings (including names of old saves) if their bytes are not UTF-8.
static CFStringRef ui_string(const char *text,int length){
    CFStringRef s=NULL;
    if(plat_get_language()>=MR_JA)s=CFStringCreateWithBytes(NULL,(const UInt8 *)text,length,kCFStringEncodingUTF8,false);
    return s?s:CFStringCreateWithBytes(NULL,(const UInt8 *)text,length,kCFStringEncodingMacRoman,false);
}
static CTFontRef native_ttf(void){
    static CTFontRef cjk[2];
    int language=plat_get_language();
    if(language==MR_JA||language==MR_ZH){
        int i=language-MR_JA;
        if(!cjk[i])cjk[i]=CTFontCreateWithName(i?CFSTR("PingFangSC-Regular"):CFSTR("HiraginoSans-W3"),13,NULL);
        return cjk[i];
    }
    static CTFontRef font;
    if(!font){
        NSURL *url=[NSURL fileURLWithPath:@"work/fonts/NotoSans-Regular.ttf" isDirectory:NO];
        CGDataProviderRef provider=CGDataProviderCreateWithURL((__bridge CFURLRef)url);
        CGFontRef cg=provider?CGFontCreateWithDataProvider(provider):NULL;
        font=cg?CTFontCreateWithGraphicsFont(cg,13,NULL,NULL):CTFontCreateWithName(CFSTR("Noto Sans"),13,NULL);
        if(!cg)fprintf(stderr,"Could not open bundled Noto Sans TrueType font.\n");
        if(cg)CGFontRelease(cg);if(provider)CGDataProviderRelease(provider);
        if(font){
            CFStringRef name=CTFontCopyPostScriptName(font);char display[128];
            if(name&&CFStringGetCString(name,display,sizeof display,kCFStringEncodingUTF8))fprintf(stderr,"Native TrueType: %s\n",display);
            if(name)CFRelease(name);
        }
    }
    return font;
}
void plat_ttf_text(uint32_t *frame,int width,int height,int x,int y,const char *text,int length,uint32_t argb){
    if(length<=0||!frame||!text)return;
    CTFontRef font=native_ttf();
    static CGColorSpaceRef space;
    if(!space)space=CGColorSpaceCreateDeviceRGB();
    if(!font||!space)return;
    CFStringRef str=ui_string(text,length);
    if(!str)return;
    CGFloat rgba[]={((argb>>16)&255)/255.0,((argb>>8)&255)/255.0,(argb&255)/255.0,1};
    CGColorRef fg=CGColorCreate(space,rgba);
    const void *keys[]={kCTFontAttributeName,kCTForegroundColorAttributeName};
    const void *vals[]={font,fg};
    CFDictionaryRef attrs=CFDictionaryCreate(NULL,keys,vals,2,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef attr=CFAttributedStringCreate(NULL,str,attrs);
    CTLineRef line=CTLineCreateWithAttributedString(attr);
    CGContextRef ctx=CGBitmapContextCreate(frame,width,height,8,width*4,space,kCGBitmapByteOrder32Little|kCGImageAlphaPremultipliedFirst);
    if(ctx){
        CGContextSetShouldAntialias(ctx,true);
        CGContextSetTextPosition(ctx,x,height-y-12);
        CTLineDraw(line,ctx);
        CGContextRelease(ctx);
    }
    CFRelease(line);CFRelease(attr);CFRelease(attrs);CGColorRelease(fg);CFRelease(str);
}

/* Render a label into a transparent texture at the drawable's actual size.
 * Core Text is applied once to each distinct label/size/color. */
int plat_ttf_aligned_box(uint32_t *frame,int width,int height,const char *text,int length,uint32_t argb,MRTextAlignment alignment){
    if(!frame||width<2||height<2||length<1)return 0;
    CTFontRef base=native_ttf();if(!base)return 0;
    CFStringRef str=ui_string(text,length);
    if(!str)return 0;
    CGColorSpaceRef space=CGColorSpaceCreateDeviceRGB();
    CGFloat rgba[]={((argb>>16)&255)/255.0,((argb>>8)&255)/255.0,(argb&255)/255.0,1.0};
    CGColorRef fg=CGColorCreate(space,rgba);
    CGFloat baseline=height*2.0/9.0;
    CGFloat baseSize=CTFontGetSize(base);
    CGFloat ascentRatio=CTFontGetAscent(base)/baseSize,descentRatio=CTFontGetDescent(base)/baseSize;
    CGFloat size=MIN(height*0.86,MIN((height-baseline-0.25)/MAX(ascentRatio,0.01),(baseline-0.25)/MAX(descentRatio,0.01)));
    CTFontRef font=CTFontCreateCopyWithAttributes(base,MAX(size,1.0),NULL,NULL);
    const void *keys[]={kCTFontAttributeName,kCTForegroundColorAttributeName};
    const void *values[]={font,fg};
    CFDictionaryRef attrs=CFDictionaryCreate(NULL,keys,values,2,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef attr=CFAttributedStringCreate(NULL,str,attrs);
    CTLineRef line=CTLineCreateWithAttributedString(attr);
    double advance=CTLineGetTypographicBounds(line,NULL,NULL,NULL);
    double horizontal=MIN(1.0,MAX(width-1.0,1.0)/MAX(advance,1.0));
    memset(frame,0,(size_t)width*height*4);
    CGContextRef ctx=CGBitmapContextCreate(frame,width,height,8,width*4,space,kCGBitmapByteOrder32Little|kCGImageAlphaPremultipliedFirst);
    if(ctx){
        CGContextSetShouldAntialias(ctx,true);
        CGFloat remaining=width-advance*horizontal;
        CGFloat offset=0;
        if(alignment==MR_TEXT_CENTER)offset=remaining/2;
        else if(alignment==MR_TEXT_RIGHT)offset=MAX(0,remaining-0.5);
        CGContextTranslateCTM(ctx,offset,0);
        CGContextScaleCTM(ctx,horizontal,1.0);
        CGContextSetTextPosition(ctx,0,baseline);
        CTLineDraw(line,ctx);
        CGContextRelease(ctx);
        /* SDL's ordinary blend mode expects straight (not premultiplied)
         * RGB. The glyph is a constant foreground, so retain its alpha. */
        for(size_t i=0;i<(size_t)width*height;i++)if(frame[i]>>24)frame[i]=(frame[i]&0xff000000u)|(argb&0xffffffu);
    }
    CFRelease(line);CFRelease(attr);CFRelease(attrs);CFRelease(font);CGColorRelease(fg);CGColorSpaceRelease(space);CFRelease(str);
    return ctx!=NULL;
}

int plat_ttf_textbox(uint32_t *frame,int width,int height,const char *text,int length,uint32_t argb){
    return plat_ttf_aligned_box(frame,width,height,text,length,argb,MR_TEXT_CENTER);
}
int plat_ttf_linebox(uint32_t *frame,int width,int height,const char *text,int length,uint32_t argb){
    return plat_ttf_aligned_box(frame,width,height,text,length,argb,MR_TEXT_LEFT);
}

/* Lay out entire TextEdit paragraphs using the same installed TrueType font
 * as the single-line labels. Core Text wraps words and keeps all lines in
 * the original text rectangle, including substantially longer translations. */
int plat_ttf_paragraph(uint32_t *frame,int width,int height,const char *text,int length,uint32_t argb,MRTextAlignment alignment,double font_size){
    if(!frame||width<2||height<2||length<1)return 0;
    CTFontRef base=native_ttf();if(!base)return 0;
    char *normalized=malloc((size_t)length);
    if(!normalized)return 0;
    int n=0,line_start=1;
    for(int i=0;i<length;i++){
        unsigned char c=text[i];
        if(c==0x7f)continue;
        if(c=='\r'||c=='\n'){
            if(c=='\r'&&i+1<length&&text[i+1]=='\n')i++;
            normalized[n++]='\n';line_start=1;continue;
        }
        if(alignment==MR_TEXT_LEFT&&line_start&&(c==' '||c=='\t'))continue;
        normalized[n++]=c;line_start=0;
    }
    CFStringRef str=ui_string(normalized,n);
    free(normalized);if(!str)return 0;
    CGColorSpaceRef space=CGColorSpaceCreateDeviceRGB();
    CGFloat rgba[]={((argb>>16)&255)/255.0,((argb>>8)&255)/255.0,(argb&255)/255.0,1.0};
    CGColorRef fg=CGColorCreate(space,rgba);
    CTTextAlignment align=alignment==MR_TEXT_CENTER?kCTTextAlignmentCenter:alignment==MR_TEXT_RIGHT?kCTTextAlignmentRight:kCTTextAlignmentLeft;
    CTLineBreakMode wrap=kCTLineBreakByWordWrapping;
    CTParagraphStyleSetting settings[]={
        {kCTParagraphStyleSpecifierAlignment,sizeof align,&align},
        {kCTParagraphStyleSpecifierLineBreakMode,sizeof wrap,&wrap}
    };
    CTParagraphStyleRef style=CTParagraphStyleCreate(settings,sizeof settings/sizeof settings[0]);
    CGPathRef path=CGPathCreateWithRect(CGRectMake(0,0,width,height),NULL);
    CTFrameRef layout=NULL;
    CFRange visible={0,0};
    double size=MAX(font_size,1.0);
    for(int attempt=0;attempt<24;attempt++){
        CTFontRef font=CTFontCreateCopyWithAttributes(base,size,NULL,NULL);
        const void *keys[]={kCTFontAttributeName,kCTForegroundColorAttributeName,kCTParagraphStyleAttributeName};
        const void *values[]={font,fg,style};
        CFDictionaryRef attrs=CFDictionaryCreate(NULL,keys,values,3,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
        CFAttributedStringRef attr=CFAttributedStringCreate(NULL,str,attrs);
        CTFramesetterRef setter=CTFramesetterCreateWithAttributedString(attr);
        if(layout)CFRelease(layout);
        layout=CTFramesetterCreateFrame(setter,CFRangeMake(0,0),path,NULL);
        visible=CTFrameGetVisibleStringRange(layout);
        CFRelease(setter);CFRelease(attr);CFRelease(attrs);CFRelease(font);
        if(visible.length==CFStringGetLength(str)||size<=1.0)break;
        size=MAX(1.0,size*0.94);
    }
    memset(frame,0,(size_t)width*height*4);
    CGContextRef ctx=CGBitmapContextCreate(frame,width,height,8,width*4,space,kCGBitmapByteOrder32Little|kCGImageAlphaPremultipliedFirst);
    if(ctx&&layout){
        CGContextSetShouldAntialias(ctx,true);
        CTFrameDraw(layout,ctx);
        for(size_t i=0;i<(size_t)width*height;i++)if(frame[i]>>24)frame[i]=(frame[i]&0xff000000u)|(argb&0xffffffu);
    }
    if(getenv("MR_TTF_TRACE"))fprintf(stderr,"[paragraph-ttf] %ld/%ld chars, %dx%d, font %.2f\n",(long)visible.length,(long)CFStringGetLength(str),width,height,size);
    if(ctx)CGContextRelease(ctx);if(layout)CFRelease(layout);
    CGPathRelease(path);CFRelease(style);CGColorRelease(fg);CGColorSpaceRelease(space);CFRelease(str);
    return ctx!=NULL;
}

extern void mr_queue_view_action(int action);
extern void plat_pause_for_editor(void);
extern int plat_get_zoom(void);
extern int plat_get_smoothing(void);
extern int plat_get_train_smoothing(void);
extern int plat_get_modern_houses(void);
extern int plat_is_fullscreen(void);
extern int plat_refresh_resolution_modes(void);
extern int plat_resolution_at(int index,int *width,int *height);
extern void plat_get_resolution(int *width,int *height);
extern void plat_select_resolution(int index);
extern void plat_set_language(int language);

static NSArray<NSString *> *language_names(void) {
    return @[@"English",@"Deutsch",@"Français",@"Español",@"日本語",@"简体中文",@"Nederlands",@"Ελληνικά",@"Italiano"];
}

// Keep the in-window View menu usable even when the macOS menu bar is
// hidden in full screen. Use the same choices and settings as the native menus.
void plat_choose_view_setting(int language) {
    @autoreleasepool {
        NSMutableArray<NSString *> *choices=[NSMutableArray array];
        NSInteger selected=0;
        NSString *title;
        if(language){
            title=ui_label(@[@"Language",@"Sprache",@"Langue",@"Idioma"]);
            [choices addObjectsFromArray:language_names()];
            selected=plat_get_language();
        }else{
            title=ui_label(@[@"Resolution",@"Auflösung",@"Résolution",@"Resolución"]);
            int current_width,current_height;
            plat_get_resolution(&current_width,&current_height);
            int count=plat_refresh_resolution_modes();
            for(int i=0;i<count;i++){
                int width,height;
                if(!plat_resolution_at(i,&width,&height))continue;
                if(width==current_width&&height==current_height)selected=choices.count;
                [choices addObject:[NSString stringWithFormat:@"%d × %d",width,height]];
            }
        }
        if(!choices.count)return;
        NSAlert *alert=[[[NSAlert alloc]init] autorelease];
        alert.messageText=title;
        NSPopUpButton *picker=[[[NSPopUpButton alloc]initWithFrame:NSMakeRect(0,0,290,30)
                                                           pullsDown:NO] autorelease];
        [picker addItemsWithTitles:choices];
        [picker selectItemAtIndex:selected];
        [picker setAccessibilityLabel:title];
        alert.accessoryView=picker;
        [alert addButtonWithTitle:ui_label(@[@"Apply",@"Übernehmen",@"Appliquer",@"Aplicar"])];
        [alert addButtonWithTitle:ui_label(@[@"Cancel",@"Abbrechen",@"Annuler",@"Cancelar"])];
        // Hidden-window regression tests drive the selection from the same
        // popup and then exercise the normal settings callbacks.
        const char *test=getenv("MR_TEST_HIDDEN_WINDOW")?getenv("MR_TEST_VIEW_CHOICE"):NULL;
        BOOL accepted=NO;
        if(test){
            NSInteger index=atoi(test);
            if(index>=0&&index<(NSInteger)choices.count){
                [picker selectItemAtIndex:index];
                accepted=YES;
            }
        }else accepted=[alert runModal]==NSAlertFirstButtonReturn;
        if(accepted){
            int index=(int)picker.indexOfSelectedItem;
            if(language)plat_set_language(index);
            else plat_select_resolution(index);
            if(getenv("MR_VIEW_TRACE"))
                fprintf(stderr,"[view] menu %s index=%d\n",language?"language":"resolution",index);
        }
    }
}
@interface ATrainScaleControl : NSSlider
@property(nonatomic,strong) NSTextField *readout;
@end
@implementation ATrainScaleControl
-(void)refresh:(id)sender {
    self.doubleValue=round(self.doubleValue);
    self.readout.stringValue=[NSString stringWithFormat:@"%ld %%",(long)self.integerValue];
}
@end
void plat_choose_ui_sizes(void){
    @autoreleasepool {
        NSAlert *alert=[[NSAlert alloc]init];
        alert.messageText=ui_label(@[@"Windows and Toolbar",@"Fenster und Werkzeugleiste",@"Fenêtres et barre d’outils",@"Ventanas y barra de herramientas"]);
        alert.informativeText=ui_label(@[@"Scale the modern interface from 100 to 150%. Resize Satellite using its corner.",
            @"Größe in der modernen Grafik von 100 bis 150 %. Die Satellitenkarte lässt sich direkt an der Ecke aufziehen.",
            @"Ajuster l’interface moderne de 100 à 150 %. Redimensionnez le satellite par son coin.",
            @"Ajusta la interfaz moderna del 100 al 150 %. Cambia el tamaño del satélite desde su esquina."]);
        NSView *body=[[NSView alloc]initWithFrame:NSMakeRect(0,0,350,84)];
        ATrainScaleControl *sliders[2];
        for(int i=0;i<2;i++){
            int y=i?6:48;
            NSArray *captions=i?@[@"Toolbar",@"Werkzeugleiste",@"Barre d’outils",@"Barra de herramientas"]:
                @[@"Windows",@"Spielfenster",@"Fenêtres",@"Ventanas"];
            NSTextField *caption=[NSTextField labelWithString:ui_label(captions)];
            caption.frame=NSMakeRect(0,y,112,22);
            ATrainScaleControl *s=[[ATrainScaleControl alloc]initWithFrame:NSMakeRect(112,y,172,26)];
            s.minValue=100;s.maxValue=150;s.altIncrementValue=1;s.continuous=YES;
            s.integerValue=i?plat_toolbar_percent():plat_panel_percent();
            s.readout=[NSTextField labelWithString:@""];
            s.readout.frame=NSMakeRect(285,y,62,22);s.readout.alignment=NSTextAlignmentRight;
            s.readout.font=[NSFont monospacedDigitSystemFontOfSize:13 weight:NSFontWeightMedium];
            s.target=s;s.action=@selector(refresh:);[s refresh:s];[s setAccessibilityLabel:caption.stringValue];
            [body addSubview:caption];[body addSubview:s];[body addSubview:s.readout];sliders[i]=s;
        }
        alert.accessoryView=body;
        [alert addButtonWithTitle:ui_label(@[@"Apply",@"Übernehmen",@"Appliquer",@"Aplicar"])];
        [alert addButtonWithTitle:ui_label(@[@"Cancel",@"Abbrechen",@"Annuler",@"Cancelar"])];
        if([alert runModal]==NSAlertFirstButtonReturn)plat_set_ui_sizes(sliders[0].intValue,sliders[1].intValue);
    }
}
// Each title has a separate 68K globals area and event loop. Launch the
// editor beside the game so either can close without losing the other.
void plat_launch_editor(void){
    static NSTask *editor;
    if(mr_editor_mode)return;
    @autoreleasepool {
        if(editor.running){
            NSRunningApplication *other=[NSRunningApplication runningApplicationWithProcessIdentifier:editor.processIdentifier];
            plat_pause_for_editor();
            [other activateWithOptions:NSApplicationActivateAllWindows];
            return;
        }
        [editor release];
        editor=nil;
        NSURL *bin=NSBundle.mainBundle.executableURL.URLByDeletingLastPathComponent;
        NSURL *url=[bin URLByAppendingPathComponent:@"A-Train Construction Set"];
        if(![NSFileManager.defaultManager isExecutableFileAtPath:url.path])
            url=[bin URLByAppendingPathComponent:@"atrain_editor"];
        NSTask *task=[[NSTask alloc]init];
        task.executableURL=url;
        NSMutableDictionary *environment=[NSProcessInfo.processInfo.environment mutableCopy];
        // Never replay the game's automatic input or share its preferences.
        for(NSString *key in environment.allKeys)
            if([key hasPrefix:@"MR"]&&![key isEqual:@"MR_TEST_HIDDEN_WINDOW"]&&![key isEqual:@"MR_VIEW_TRACE"])
                [environment removeObjectForKey:key];
        if(environment[@"MR_TEST_HIDDEN_WINDOW"]){
            environment[@"MR_TEST_QUIT_AFTER"]=@"3";
            environment[@"MRFILE"]=@"1";
            NSString *shot=NSProcessInfo.processInfo.environment[@"MR_EDITOR_SHOT"];
            if(shot)environment[@"MR_RENDER_SHOT"]=shot;
            environment[@"MR_PREFS_PATH"]=@"";
            environment[@"MR_DISPLAY_PREFS_PATH"]=@"";
        }
        task.environment=environment;
        [environment release];
        NSError *error=nil;
        if([task launchAndReturnError:&error]){
            editor=task;
            plat_pause_for_editor();
            if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[editor] launched pid=%d\n",task.processIdentifier);
        }else{
            [task release];
            if(!getenv("MR_TEST_HIDDEN_WINDOW"))[[NSAlert alertWithError:error] runModal];
            else NSLog(@"Editor launch failed %@",error);
        }
    }
}
@interface ATrainViewCommands : NSObject <NSMenuDelegate>
-(void)choose:(NSMenuItem *)sender;
-(void)menuNeedsUpdate:(NSMenu *)submenu;
@end
@implementation ATrainViewCommands
-(void)choose:(NSMenuItem *)sender { mr_queue_view_action((int)sender.tag); }
-(BOOL)validateMenuItem:(NSMenuItem *)item {
    NSInteger action=item.tag;
    BOOL checked=NO;
    if(action==5)checked=plat_is_fullscreen();
    if(action==6)checked=plat_get_smoothing();
    if(action==14)checked=mr_lot_boundaries&&plat_get_modern_houses();
    if(action==9)checked=plat_get_train_smoothing();
    if(action==10||action==11)checked=plat_get_modern_houses()==(action==11);
    if(action==17||action==18)checked=mr_music_modern()==(action==18);
    int language=mr_language_for_tag((int)action);
    if(language>=0)checked=plat_get_language()==language;
    if(action>=1000){
        int w,h,cw,ch;plat_get_resolution(&cw,&ch);
        checked=plat_resolution_at((int)action-1000,&w,&h)&&w==cw&&h==ch;
    }
    item.state=checked?NSControlStateValueOn:NSControlStateValueOff;
    return action!=14||plat_get_modern_houses();
}
-(void)menuNeedsUpdate:(NSMenu *)submenu {
    [submenu removeAllItems];
    int count=plat_refresh_resolution_modes();
    for(int i=0;i<count;i++){
        int w,h;if(!plat_resolution_at(i,&w,&h))continue;
        NSString *title=[NSString stringWithFormat:@"%d × %d",w,h];
        NSMenuItem *item=[[NSMenuItem alloc]initWithTitle:title action:@selector(choose:) keyEquivalent:@""];
        item.target=self;item.tag=1000+i;[submenu addItem:item];
    }
}
@end
// Cover a Construction Set instance opened separately from the running game.
static void observe_editor_activation(void){
    if(mr_editor_mode)return;
    NSNotificationCenter *center=NSWorkspace.sharedWorkspace.notificationCenter;
    for(NSString *name in @[NSWorkspaceDidLaunchApplicationNotification,
                            NSWorkspaceDidActivateApplicationNotification]){
        [center addObserverForName:name object:nil queue:NSOperationQueue.mainQueue
                       usingBlock:^(NSNotification *notice){
            NSRunningApplication *other=notice.userInfo[NSWorkspaceApplicationKey];
            NSURL *directory=NSBundle.mainBundle.executableURL.URLByDeletingLastPathComponent;
            NSURL *editorURL=[directory URLByAppendingPathComponent:@"A-Train Construction Set"];
            if([other.executableURL.URLByStandardizingPath isEqual:editorURL.URLByStandardizingPath])
                plat_pause_for_editor();
        }];
    }
}
void plat_install_view_menu(void) {
    if(!NSApp)return;
    @autoreleasepool {
        observe_editor_activation();
        static ATrainViewCommands *target;
        target=[[ATrainViewCommands alloc]init];
        NSMenu *bar=NSApp.mainMenu;
        if(!bar){
            bar=[[NSMenu alloc]initWithTitle:@""];
            NSMenuItem *appItem=[[NSMenuItem alloc]initWithTitle:@"A-Train" action:nil keyEquivalent:@""];
            NSMenu *appMenu=[[NSMenu alloc]initWithTitle:@"A-Train"];
            [appMenu addItemWithTitle:@"A-Train beenden" action:@selector(terminate:) keyEquivalent:@"q"];
            appItem.submenu=appMenu;[bar addItem:appItem];
            NSApp.mainMenu=bar;
        }
        localize_standard_menus(bar);
        // Keep any dynamic standard window-menu entries localized when Cocoa
        // updates the list of windows or toggles full screen.
        NSNotificationCenter *center=NSNotificationCenter.defaultCenter;
        NSMenu *standardMenus[]={bar.itemArray.firstObject.submenu,NSApp.windowsMenu};
        for(int i=0;i<2;i++)if(standardMenus[i]){
            [center addObserverForName:NSMenuDidBeginTrackingNotification object:standardMenus[i]
                                 queue:NSOperationQueue.mainQueue
                            usingBlock:^(NSNotification *notice){localize_standard_menus(NSApp.mainMenu);}];
        }
        NSMenuItem *parent=[[NSMenuItem alloc]initWithTitle:@"Darstellung" action:nil keyEquivalent:@""];
        NSMenu *menu=[[NSMenu alloc]initWithTitle:@"Darstellung"];
        NSMenuItem *resolutions=[[NSMenuItem alloc]initWithTitle:@"Auflösung" action:nil keyEquivalent:@""];
        NSMenu *resolutionMenu=[[NSMenu alloc]initWithTitle:@"Auflösung"];
        resolutionMenu.delegate=target;
        [target menuNeedsUpdate:resolutionMenu];
        resolutions.submenu=resolutionMenu;[menu addItem:resolutions];
        [menu addItem:[NSMenuItem separatorItem]];
        NSArray<NSString*> *titles=@[@"Vollbild",@"Weiche Zoom-Skalierung"];
        for(NSInteger i=0;i<titles.count;i++){
            NSMenuItem *item=[[NSMenuItem alloc]initWithTitle:titles[i] action:@selector(choose:) keyEquivalent:@""];
            item.target=target;item.tag=5+i;[menu addItem:item];
        }
        NSMenuItem *trainMotion=[[NSMenuItem alloc]initWithTitle:@"Flüssige Zugbewegung" action:@selector(choose:) keyEquivalent:@""];
        trainMotion.target=target;trainMotion.tag=9;[menu addItem:trainMotion];
        [menu addItem:[NSMenuItem separatorItem]];
        NSArray *houses=@[@"Grafik – Original",@"Grafik – Modern"];
        for(NSInteger i=0;i<houses.count;i++){
            NSMenuItem *item=[[NSMenuItem alloc]initWithTitle:houses[i] action:@selector(choose:) keyEquivalent:@""];
            item.target=target;item.tag=10+i;[menu addItem:item];
        }
        if(!mr_editor_mode){
            NSArray *music=@[@"Musik – Original",@"Musik – Modern"];
            for(NSInteger i=0;i<music.count;i++){
                NSMenuItem *item=[[NSMenuItem alloc]initWithTitle:music[i] action:@selector(choose:) keyEquivalent:@""];
                item.target=target;
                item.tag=17+i;
                [menu addItem:item];
                [item release];
            }
        }
        NSMenuItem *lots=[[NSMenuItem alloc]initWithTitle:@"Grundstücksgrenzen" action:@selector(choose:) keyEquivalent:@""];
        lots.target=target;lots.tag=14;[menu addItem:lots];
        NSMenuItem *sizes=[menu addItemWithTitle:@"Fenster und Werkzeugleiste …" action:@selector(choose:) keyEquivalent:@""];
        sizes.target=target;sizes.tag=16;
        parent.submenu=menu;[bar addItem:parent];
        NSMenuItem *language=[[NSMenuItem alloc]initWithTitle:@"Sprache" action:nil keyEquivalent:@""];
        NSMenu *languageMenu=[[NSMenu alloc]initWithTitle:@"Sprache"];
        NSArray *languages=language_names();
        for(NSInteger i=0;i<languages.count;i++){
            NSMenuItem *item=[[NSMenuItem alloc]initWithTitle:languages[i] action:@selector(choose:) keyEquivalent:@""];
            item.target=target;item.tag=mr_language_tag((int)i);[languageMenu addItem:item];
        }
        language.submenu=languageMenu;[bar addItem:language];
        mr_install_manual(bar,parent,language);
        if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[view] native Darstellung menu installed (%ld items)\n",(long)menu.numberOfItems);
        if(getenv("MR_TEST_HIDDEN_WINDOW")){
            if(getenv("MR_TEST_NATIVE_MENU_ONLY")){
                print_native_menu(bar);
                exit(0);
            }
            const char *selection=getenv("MR_TEST_NATIVE_VIEW_ACTION");
            if(selection){
                NSInteger tag=atoi(selection);
                NSInteger index=[menu indexOfItemWithTag:tag];
                if(index>=0)[menu performActionForItemAtIndex:index];
                else if(mr_language_for_tag((int)tag)>=0){index=[languageMenu indexOfItemWithTag:tag];if(index>=0)[languageMenu performActionForItemAtIndex:index];}
                else if(tag>=1000){index=[resolutionMenu indexOfItemWithTag:tag];if(index>=0)[resolutionMenu performActionForItemAtIndex:index];}
            }
        }
    }
}
