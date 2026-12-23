#include "macrecomp/language.h"
#include "macrecomp/m68k.h"
#include "macrecomp/toolbox.h"
#include "macrecomp/train_motion.h"
#include "macrecomp/residential.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <CommonCrypto/CommonDigest.h>
#include <mach-o/dyld.h>
#include <limits.h>
#include <unistd.h>
#include <sys/stat.h>

#ifdef ATCS
#include "../atcs/image_layout.h"
#else
#include "image_layout.h"
#endif
#include "macrecomp/color_pict.h"
#include "loaded_module_signature.h"
#include "list_definition_signature.h"

static unsigned verified_pictures;
static uint64_t verified_pixels;

static void fail(const char *message) {
    fprintf(stderr, "diagnostic: %s\n", message);
    exit(2);
}

static uint16_t get16(const uint8_t *b) {
    return (uint16_t)(((uint16_t)b[0] << 8) | b[1]);
}
static uint32_t get32(const uint8_t *b) {
    return ((uint32_t)get16(b) << 16) | get16(b+2);
}
static uint8_t *read_blob(const char *path, size_t *len) {
    FILE *f = fopen(path,"rb");
    if (!f) fail(path);
    if (fseek(f,0,SEEK_END)) fail("seek");
    long size = ftell(f);
    if (size < 0 || fseek(f,0,SEEK_SET)) fail("file size");
    *len = (size_t)size;
    uint8_t *b = malloc(*len ? *len : 1);
    if (!b || fread(b,1,*len,f) != *len) fail("read");
    fclose(f);
    return b;
}

/* STR# 129 starts with 24 Pascal strings, indexed by portfolio slot.
 * Replace them in the loaded copy only, before either renderer or the
 * List Manager can cache a name. Keep the remaining strings byte for byte. */
static uint32_t stock_names(uint8_t *strings, uint32_t size) {
    static const struct { const char *original, *display; } names[] = {
#include "stock_names.inc"
    };
    enum { count = sizeof names / sizeof names[0] };
    _Static_assert(count == 24, "A-Train stock table");
    if (size < 2 || get16(strings) < count) fail("stock string list");
    size_t read = 2, total = 2;
    for (unsigned i = 0; i < count; ++i) {
        size_t n = strlen(names[i].original), len = strlen(names[i].display);
        if (read + 1 + n > size || strings[read] != n ||
            memcmp(strings + read + 1, names[i].original, n) || !len || len > 23)
            fail("stock name or position");
        read += n + 1;
        total += len + 1;
    }
    if (total > read) fail("stock names exceed resource space");
    memmove(strings + total, strings + read, size - read);
    uint8_t *dest = strings + 2;
    for (unsigned i = 0; i < count; ++i) {
        size_t len = strlen(names[i].display);
        *dest++ = (uint8_t)len;
        memcpy(dest, names[i].display, len);
        dest += len;
    }
    return (uint32_t)(size - read + total);
}

static void install_resource_fork(const char *path, int refnum, int verify_color) {
    size_t size;
    uint8_t *b = read_blob(path, &size);
    if (size < 16) fail("resource header");
    uint32_t data = get32(b), map = get32(b+4), dlen = get32(b+8), mlen = get32(b+12);
    if ((uint64_t)data+dlen > size || (uint64_t)map+mlen > size || mlen < 28) fail("resource bounds");
    const uint8_t *m = b+map;
    uint32_t typeoff = get16(m+24), nameoff = get16(m+26);
    if (typeoff+2 > mlen || nameoff > mlen) fail("map offsets");
    uint32_t types = (uint32_t)get16(m+typeoff)+1;
    if (typeoff+2+types*8 > mlen) fail("resource types");
    for (uint32_t i=0; i<types; i++) {
        const uint8_t *t = m+typeoff+2+i*8;
        char type[5]; memcpy(type,t,4); type[4]=0;
        uint32_t count = (uint32_t)get16(t+4)+1;
        uint32_t refs = typeoff+get16(t+6);
        if (refs+count*12 > mlen) fail("reference list");
        for (uint32_t j=0; j<count; j++) {
            const uint8_t *r=m+refs+j*12;
            int id=(int16_t)get16(r);
            uint16_t n=get16(r+2);
            uint32_t offset=get32(r+4)&0xffffff;
            if (offset+4>dlen) fail("resource length");
            uint32_t length=get32(b+data+offset);
            if ((uint64_t)offset+4+length>dlen) fail("resource data");
            const uint8_t *name=0; int namelen=0;
            if (n!=0xffff) {
                if (nameoff+n>=mlen) fail("resource name");
                namelen=m[nameoff+n];
                if (nameoff+n+1+(uint32_t)namelen>mlen) fail("name length");
                name=m+nameoff+n+1;
            }
            if (verify_color && strcmp(type,"PICT")==0) {
                ClassicColorPicture picture;
                if (!classic_color_pict_decode(b+data+offset+4,length,&picture)) {
                    fprintf(stderr,"Color PICT %d could not be decoded\n",id);
                    exit(3);
                }
                verified_pictures++;
                verified_pixels+=(uint64_t)picture.width*picture.height;
                classic_color_pict_dispose(&picture);
            }
#ifndef ATCS
            // The fourth entry of the game's File menu is a separator.
            // Reuse it without renumbering any original menu commands.
            if(refnum==1&&id==129&&!strcmp(type,"MENU")){
                static const char command[]="Construction Set...";
                const uint8_t *src=b+data+offset+4;
                size_t at=15+src[14];
                for(int k=0;k<3&&at<length;k++)at+=5+src[at];
                if(at+6>length||src[at]!=1||src[at+1]!='-')fail("File menu layout");
                uint8_t *menu=malloc(length+sizeof command-2);
                if(!menu)fail("File menu allocation");
                memcpy(menu,src,at);menu[13]|=1u<<4;
                menu[at]=sizeof command-1;
                memcpy(menu+at+1,command,sizeof command-1);
                memcpy(menu+at+sizeof command,src+at+2,length-at-2);
                res_add_file_named(refnum,type,id,menu,(int)(length+sizeof command-2),name,namelen);
                continue;
            }
            if (refnum == 1 && id == 129 && !strcmp(type, "STR#"))
                length = stock_names(b + data + offset + 4, length);
#endif
            res_add_file_named(refnum,type,id,b+data+offset+4,(int)length,name,namelen);
        }
    }
    /* Resource manager retains pointers into the fork. */
}

/* A 36-byte buffer created by the original sound loader contains one
 * relocated absolute jump into the already verified audio module. */
#include "macrecomp/music.h"
static uint32_t sound_module_base;
static void sound_timer_trampoline(uint32_t entry) {
    (void)entry;
    m68k_jump(sound_module_base+0x1076);
}
static int resolve_static_module(uint32_t addr) {
    uint32_t base,length;
    if (!mr_handle_allocation(addr,&base,&length)) return 0;
    if(length==LIST_DEFINITION_SIZE&&addr==base){
        uint8_t digest[CC_SHA256_DIGEST_LENGTH];CC_SHA256(M.mem+base,length,digest);
        if(!memcmp(digest,list_definition_sha256,sizeof digest)){
            register_loaded_list_definition(base);
            fprintf(stderr,"Registered verified native list definition at %08x\n",base);
            return 1;
        }
    }
    if (length==AUDIO_DRIVER_SIZE && addr==base) {
        uint8_t digest[CC_SHA256_DIGEST_LENGTH];
        CC_SHA256(M.mem+base,length,digest);
        if (!memcmp(digest,audio_driver_sha256,sizeof digest)) {
            sound_module_base=base;
            register_loaded_audio_driver(base);
#ifndef ATCS
            mr_music_register_driver(base);
#endif
            fprintf(stderr,"Registered verified native sound module at %08x\n",base);
            return 1;
        }
    }
    if (sound_module_base && length==36 && addr==base &&
        m68k_r16(base)==0x4ef9 && m68k_r32(base+2)==sound_module_base+0x1076) {
        for(unsigned i=6;i<length;i++) if(m68k_r8(base+i)) return 0;
        m68k_register(base,base+6,sound_timer_trampoline);
        fprintf(stderr,"Registered verified native sound callback at %08x\n",base);
        return 1;
    }
    return 0;
}

static int enter_bundle_resources(void) {
    char executable[PATH_MAX],resolved[PATH_MAX];
    uint32_t size=sizeof executable;
    if(_NSGetExecutablePath(executable,&size)||!realpath(executable,resolved))return 0;
    char *end=strrchr(resolved,'/');
    if(!end)return 0;
    *end=0;
    const char suffix[]="/Contents/MacOS";
    size_t n=strlen(resolved);
    if(n<sizeof suffix-1||strcmp(resolved+n-(sizeof suffix-1),suffix))return 0;
    char *macos=strrchr(resolved,'/');
    *macos=0;
    if(strlen(resolved)+sizeof "/Resources">sizeof resolved)fail("bundle path");
    strcat(resolved,"/Resources");
    if(chdir(resolved))fail("bundle resources");
    return 1;
}

#ifdef AT_BUILD_DRIVER
#define game_path(x) (x)
#else
#include "../GameImport.h"
#endif

int main(int argc,char **argv) {
#ifndef AT_BUILD_DRIVER
#ifdef ATCS
    wrapper_start(argc,argv,1);
#else
    wrapper_start(argc,argv,0);
#endif
#endif
    int bundle=enter_bundle_resources();
    if (argc>1 && strcmp(argv[1],"--verify-color")==0) {
        install_resource_fork(game_path("work/atrain-color/forks/0.rsrc"),2,1);
        printf("Native color PICT decoder: %u pictures, %llu pixels\n",verified_pictures,(unsigned long long)verified_pixels);
        return verified_pictures ? 0 : 4;
    }
#ifdef ATCS
    mr_editor_mode=1;
    setenv("MRAPP","AT Construction Set",1);
    setenv("MR_COLOR_PROBE","1",1);
    setenv("SDL_RENDER_DRIVER","metal",0);
    int width=960,height=720,zoom=1,smooth=1,fullscreen=0,language=0;
    int toolbar_x=0,toolbar_y=-1,speed=-1,trains=1,modern=1;
    int display_settings=bundle||getenv("MR_DISPLAY_PREFS_PATH");
    if(display_settings)plat_load_display_settings(&width,&height,&zoom,&smooth,&fullscreen,&language,&toolbar_x,&toolbar_y,&speed,&trains,&modern);
    const char *resolution=getenv("MR_RESOLUTION");
    if(resolution&&(sscanf(resolution,"%dx%d",&width,&height)!=2||width<320||height<240||width>16384||height>16384))
        fail("unsupported editor resolution");
    const char *lang=getenv("MR_LANGUAGE");
    if(lang)language=mr_language_id(lang);
    const char *graphics=getenv("MR_MODERN_HOUSES");if(graphics)modern=atoi(graphics)!=0;
    const char *scale=getenv("MR_ZOOM");if(scale)zoom=atoi(scale);
    qd_width=width<640?640:width>QD_MAX_W?QD_MAX_W:(width+7)&~7;
    qd_height=height<480?480:height>QD_MAX_H?QD_MAX_H:height;
    plat_configure_display(width,height,fullscreen);
    plat_configure_toolbar(toolbar_x,toolbar_y);
    plat_set_language(language);
    if(plat_open("A-Train Construction Set 1.0",1))fail("editor window");
    plat_set_zoom(zoom);plat_set_smoothing(smooth);
    if(speed>=0)plat_set_simulation_speed(speed);
    plat_set_train_smoothing(trains);plat_set_modern_houses(modern);
    plat_enable_display_settings(display_settings);
#else
    const char *resolution=getenv("MR_RESOLUTION");
    int startup_zoom=1,startup_smooth=1,startup_fullscreen=0,startup_language=0,toolbar_x=0,toolbar_y=-1,startup_speed=-1,startup_train_smoothing=1,startup_houses=1;
    int display_settings=bundle||getenv("MR_DISPLAY_PREFS_PATH")!=NULL;
    int display_width=bundle?960:QD_W,display_height=bundle?600:QD_H;
    if(display_settings)plat_load_display_settings(&display_width,&display_height,&startup_zoom,&startup_smooth,&startup_fullscreen,&startup_language,&toolbar_x,&toolbar_y,&startup_speed,&startup_train_smoothing,&startup_houses);
    const char *language=getenv("MR_LANGUAGE");if(language)startup_language=mr_language_id(language);
    const char *smooth_trains=getenv("MR_SMOOTH_TRAINS");if(smooth_trains)startup_train_smoothing=atoi(smooth_trains)!=0;
    const char *zoom=getenv("MR_ZOOM");if(zoom)startup_zoom=atoi(zoom);
    const char *smooth=getenv("MR_SMOOTH_ZOOM");if(smooth)startup_smooth=atoi(smooth)!=0;
    const char *fullscreen=getenv("MR_FULLSCREEN");if(fullscreen)startup_fullscreen=atoi(fullscreen)!=0;
    if(resolution){
        if(sscanf(resolution,"%dx%d",&display_width,&display_height)!=2||display_width<320||display_height<240||
           display_width>16384||display_height>16384)fail("unsupported display resolution");
    }
    qd_width=display_width<640?640:display_width>QD_MAX_W?QD_MAX_W:(display_width+7)&~7;
    qd_height=display_height<480?480:display_height>QD_MAX_H?QD_MAX_H:display_height;
    plat_configure_display(display_width,display_height,startup_fullscreen);
    plat_configure_toolbar(toolbar_x,toolbar_y);
    if(bundle||(argc>1&&strcmp(argv[1],"--window")==0)) {
        setenv("MRAPP","A-Train",0);
        setenv("MR_COLOR_PROBE","1",0);
        setenv("SDL_RENDER_DRIVER","metal",0);
        plat_set_language(startup_language);
        if(plat_open("A-Train III",1))fail("native window");
        plat_set_zoom(startup_zoom);
        plat_set_smoothing(startup_smooth);
        if(startup_speed>=0)plat_set_simulation_speed(startup_speed);
        plat_set_train_smoothing(startup_train_smoothing);
        plat_set_modern_houses(startup_houses);
        plat_enable_display_settings(display_settings);
        fprintf(stderr,"Game desktop: %d x %d; resolution: %d x %d; zoom: %d; smooth: %d\n",QD_W,QD_H,display_width,display_height,startup_zoom,startup_smooth);
    }
#endif
    M.memsize=32u*1024u*1024u;
    M.mem=calloc(1,M.memsize);
    if (!M.mem) fail("memory allocation");
    M.a[5]=IMAGE_A5;
    SP=0x007ff000u;
    toolbox_init();
#ifdef ATCS
    mr_set_resize_entry(0x240da4);
    mr_set_text_alignment_entries(0x247c1e,0x247b9c);
    mr_set_indexed_map_source(0xf8574,0xf7b2c);
    mr_houses_configure(0xf85ee);
    mr_set_close_tool_entry(0x246646,0xf7b42);
    mr_set_toolbar_entry(0x24603c,0xfa6dc);
    mr_train_motion_configure(0x25d2ca,0x244788,0x2421e4,0xf8574,
                              0x25c9d0,0xfa1d4,0x24251a,0x25f12e,0xfa1a8,0x26c252);
#else
    mr_set_resize_entry(0x240cf2);
    mr_set_text_alignment_entries(0x247d54,0x247cd2);
    mr_set_indexed_map_source(0xf8ec8,0xf8568);
    mr_houses_configure(0xf8f3e);
    mr_set_close_tool_entry(0x246506,0xf8582);
    mr_set_toolbar_entry(0x245d80,0xfb1ea);
    mr_set_track_sound_entry(0x26e35e,0x4000);
    if(bundle||(argc>1&&strcmp(argv[1],"--window")==0))
        mr_set_simulation_timer(0x25538e,0x2554d6);
    mr_train_motion_configure(0x258fb6,0x244466,0x241f26,0xf8ec8,
                              0x2586bc,0xfac54,0x24225c,0x25aff2,0xfac34,0x26a298);
#endif
    m68k_module_resolver=resolve_static_module;
    m68k_w16(0x934,IMAGE_JT_OFFSET);
    for (size_t i=0; i<sizeof segments/sizeof segments[0]; i++) {
        char path[128]; size_t size;
#ifdef ATCS
        snprintf(path,sizeof path,"work/atcs/reloc/CODE_%u.bin",segments[i].id);
#else
        snprintf(path,sizeof path,"work/atrain-relocated/CODE_%u.bin",segments[i].id);
#endif
        uint8_t *b=read_blob(game_path(path),&size);
        if (size!=segments[i].size+4 || segments[i].base+segments[i].size>M.memsize)
            fail("segment layout mismatch");
        memcpy(M.mem+segments[i].base,b+4,size-4);
        free(b);
        segments[i].register_fns(segments[i].base);
    }
    for (size_t i=0; i<sizeof jump_entries/sizeof jump_entries[0];i++) {
        uint32_t offset=jump_entries[i].offset, target=jump_entries[i].target;
        m68k_w16(IMAGE_A5+offset,0x4ef9);
        m68k_w32(IMAGE_A5+offset+2,target);
        m68k_jt_set(offset,target);
    }
#ifdef ATCS
    install_resource_fork(game_path("work/atcs/ATCS.rsrc"),1,0);
    res_add_file(1,"MENU",133,example_menu,sizeof example_menu);
    // Register the original templates as read-only. User saves are separate.
    for(int i=1;i<=7;i++){
        struct stat st;
        char path[80],name[32];
        snprintf(path,sizeof path,"work/atcs/Examples/Example_%d.atrain",i);
        snprintf(name,sizeof name,"Example_%d",i);
        if(stat(game_path(path),&st)||st.st_size<=0||st.st_size>1024*1024)fail(path);
        fs_add(name,"ATrF","ATrn",NULL,0,game_path(path),(uint32_t)st.st_size);
    }
    if(!getenv("MR_OPEN_PATH"))mr_initial_document=plat_get_modern_houses()?"Example_7":"Example_1";
#else
    install_resource_fork(game_path("work/atrain-original/forks/0.rsrc"),1,0);
#endif
    fs_add("ATrainB&W.res","ATrB","ATrn",NULL,0,game_path("work/atrain-original/forks/1.rsrc"),163279);
    fs_add("ATrainColor.res","ATrC","ATrn",NULL,0,game_path("work/atrain-color/forks/0.rsrc"),581307);
    const char *prefs=getenv("MR_PREFS_PATH");
    char pref_path[512];
    if(prefs)fs_add_preferences(prefs);
    else if(bundle&&plat_preferences_path(pref_path,sizeof pref_path))fs_add_preferences(pref_path);
    uint32_t address=jump_entries[0].target;
    if (argc>1 && strcmp(argv[1],"--preloaded")==0)
        address=jump_entries[1].target;
    fprintf(stderr,"Static ARM64 diagnostic: entry=0x%06x A5=0x%06x\n",address,M.a[5]);
    m68k_call(address);
    fprintf(stderr,"Returned from entry, D0=%08x SP=%08x\n",M.d[0],SP);
    return 0;
}
