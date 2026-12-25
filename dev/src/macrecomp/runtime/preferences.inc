// Keep display options pending while the original dialog owns sound,
// music playback and day/night. Apply both sets only on its OK item.
enum { PR_FULL=1,PR_SMOOTH,PR_TRAINS,PR_LINES,PR_BOTTOM,PR_CURSOR,PR_SCROLL,PR_HIDE_MENU,PR_GRAPHIC,PR_MUSIC,
       PR_RES,PR_LANG,PR_PANELS,PR_TOOLS,PR_VSYNC,PR_FPS };
static struct {
    uint32_t owner;
    int result,full,smooth,trains,lines,modern,music,width,height,lang,panels,tools,bottom,cursor,hide,scroll;
    int vsync,fps,drag_fps;
    SDL_Rect fps_track;
} prefs;

static void preference_target(const Panel *p,SDL_Rect b,int action){
    if(hit_count<sizeof panel_hits/sizeof *panel_hits)
        panel_hits[hit_count++]=(PanelHit){b,{0},p->owner,action};
}
static void preference_fps_at(int x){
    SDL_Rect track=prefs.fps_track;
    if(prefs.vsync||track.w<2)return;
    int offset=SDL_clamp(x-track.x,0,track.w-1);
    prefs.fps=MR_MIN_FPS+(int)lround((double)offset*(MR_MAX_FPS-MR_MIN_FPS)/(track.w-1));
    presentation_pending=1;
}
static int preference_click(int x,int y){
    Rect modal;
    if(!prefs.owner||!mr_modal_bounds(&modal))return 0;
    for(int i=(int)hit_count-1;i>=0;i--){
        PanelHit h=panel_hits[i];
        if(h.owner!=prefs.owner||!inside_rect(h.screen,x,y))continue;
        int step=h.action<0?-1:1;
        switch(abs(h.action)){
        case PR_VSYNC:
            prefs.vsync^=1;
            prefs.drag_fps=0;
            break;
        case PR_FPS:
            if(!prefs.vsync){
                prefs.drag_fps=1;
                preference_fps_at(x);
            }
            break;
        case PR_FULL:prefs.full^=1;break;
        case PR_SMOOTH:prefs.smooth^=1;break;
        case PR_TRAINS:prefs.trains^=1;break;
        case PR_LINES:prefs.lines^=1;break;
        case PR_BOTTOM:prefs.bottom^=1;break;
        case PR_CURSOR:prefs.cursor^=1;break;
        case PR_SCROLL:prefs.scroll^=1;break;
        case PR_HIDE_MENU:prefs.hide^=1;break;
        case PR_GRAPHIC:prefs.modern=step>0;break;
        case PR_MUSIC:prefs.music=step>0;break;
        case PR_RES:{
            int index=0;
            SDL_DisplayMode current={.w=prefs.width,.h=prefs.height};
            while(index<resolution_count&&compare_modes(&resolution_modes[index],&current)<0)index++;
            if(step<0)index--;
            else if(index<resolution_count&&!compare_modes(&resolution_modes[index],&current))index++;
            if(resolution_count)plat_resolution_at((index+resolution_count)%resolution_count,&prefs.width,&prefs.height);
            break;
        }
        case PR_LANG:prefs.lang=(prefs.lang+step+MR_LANGUAGES)%MR_LANGUAGES;break;
        case PR_PANELS:case PR_TOOLS:{
            int *percent=abs(h.action)==PR_PANELS?&prefs.panels:&prefs.tools;
            *percent=SDL_clamp(*percent+step*5,100,150);
            break;
        }
        default:return 0;
        }
        presentation_pending=1;
        return 1;
    }
    return 0;
}
void plat_preference_hit(uint32_t owner,int item){
    // DialogSelect reports the actual button inside the game's modal
    // filter. The outer ModalDialog can then return 1 for either button.
    if(owner&&prefs.owner==owner&&!prefs.result&&(item==1||item==2))prefs.result=item;
}
void plat_finish_preferences(void){
    if(!prefs.owner)return;
    prefs.owner=0;
    prefs.drag_fps=0;
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[preferences] %s\n",prefs.result==2?"apply":"discard");
    if(prefs.result!=2)return;
    plat_set_frame_options(prefs.vsync,prefs.fps);
    if(current_language!=prefs.lang)plat_set_language(prefs.lang);
    if(panel_percent!=prefs.panels||toolbar_percent!=prefs.tools||toolbar_bottom!=prefs.bottom||
       rail_cursor!=prefs.cursor||auto_hide_menu!=prefs.hide||edge_scroll!=prefs.scroll)
        plat_set_ui_sizes(prefs.panels,prefs.tools,prefs.bottom,prefs.hide,prefs.cursor,prefs.scroll);
    if(!mr_editor_mode&&mr_music_modern()!=prefs.music)plat_set_modern_music(prefs.music);
    if(smooth_zoom!=prefs.smooth)plat_set_smoothing(prefs.smooth);
    if(train_smoothing_selected!=prefs.trains)plat_set_train_smoothing(prefs.trains);
    if(mr_lot_boundaries!=prefs.lines)plat_toggle_lot_boundaries();
    if(modern_houses_selected!=prefs.modern)plat_set_modern_houses(prefs.modern);
    if(fullscreen_selected&&!prefs.full)plat_fullscreen();
    if(prefs.width!=selected_width||prefs.height!=selected_height)
        plat_set_window_size(prefs.width,prefs.height);
    if(!fullscreen_selected&&prefs.full)plat_fullscreen();
    presentation_pending=1;
}
static const char *preference_language(int id){
    static const char *const names[]={"English","Deutsch","Français","Español","日本語","简体中文","Nederlands","Ελληνικά","Italiano"};
    static const char *const latin[][4]={
        {"Japanese","Japanisch","Japonais","Japon\216s"},
        {"Chinese","Chinesisch","Chinois","Chino"},
        {"Greek","Griechisch","Grec","Griego"}
    };
    if(current_language<MR_JA){
        if(id==MR_FR)return "Fran\215ais";
        if(id==MR_ES)return "Espa\226ol";
        if(id==MR_JA||id==MR_ZH||id==MR_EL)return ui_choice(latin[id==MR_JA?0:id==MR_ZH?1:2]);
    }
    return names[id];
}
// Both skins share the dialog layout, hit targets and pending changes.
static void classic_frame(SDL_Rect b,int stroke,uint32_t fill){
    fill_menu_rect(b,0xff000000);
    fill_menu_rect(inset(b,stroke),fill);
}
static void preference_button(SDL_Rect b,int style,const char *label,int classic){
    uint32_t ink=style==TEAL||style==DISABLED?CREAM:INK;
    if(classic){
        int selected=style==PRIMARY;
        classic_frame(b,b.h>=34?2:1,selected?0xff000000:0xffffffff);
        ink=selected?0xffffffff:style==DISABLED?0xff808080:0xff000000;
    }else well(b,style);
    sat_caption(inset(b,b.h/7),label,MR_TEXT_CENTER,ink);
}
static void preference_checkbox(SDL_Rect box,int checked,int classic){
    const uint32_t ink=classic?0xff000000:INK;
    if(classic){
        classic_frame(box,box.w>=24?2:1,0xffffffff);
        if(checked){
            int pad=box.w/5;
            for(int k=pad;k<box.w-pad;k++){
                int y0=box.y+k;
                int stroke=box.w>=24?2:1;
                fill_menu_rect((SDL_Rect){box.x+k,y0,stroke,stroke},ink);
                fill_menu_rect((SDL_Rect){box.x+box.w-k-stroke,y0,stroke,stroke},ink);
            }
        }
    }else well(box,checked?PRIMARY:PAPER);
    if(!classic&&checked){
        // A solid tick stays legible at all panel scales.
        static const float points[][2]={{.17,.51},{.28,.40},{.43,.56},{.73,.24},
                                          {.84,.35},{.43,.78}};
        static const int ix[]={0,1,2,0,2,5,5,2,3,5,3,4};
        SDL_Vertex mark[6];
        for(int j=0;j<6;j++)mark[j]=(SDL_Vertex){{box.x+box.w*points[j][0],
            box.y+box.h*points[j][1]},panel_color(INK),{0}};
        SDL_RenderGeometry(ren,NULL,mark,6,ix,12);
    }
}

static void preference_frame_row(const Panel *p,int top,int left,int right,int width,int classic){
    int mid=top+PREF_FRAME_ROW/2;
    uint32_t ink=classic?0xff000000:INK;
    uint32_t muted=classic?0xff888888:0xff7c857d;
    if(!classic){
        panel_table(p,6,top+2,left,PREF_FRAME_ROW-4);
        panel_table(p,right,top+2,width,PREF_FRAME_ROW-4);
    }else{
        fill_menu_rect(panel_box(p,6,top+1,PREF_W-12,1),0xff909090);
        fill_menu_rect(panel_box(p,left+5,top+2,1,PREF_FRAME_ROW-4),0xff909090);
    }
    preference_checkbox(panel_box(p,14,mid-8,16,16),prefs.vsync,classic);
    sat_caption(panel_box(p,36,mid-8,left-37,16),"VSync",MR_TEXT_LEFT,ink);
    preference_target(p,panel_box(p,7,top+2,left-2,PREF_FRAME_ROW-4),PR_VSYNC);

    char value[16];
    snprintf(value,sizeof value,"%d FPS",prefs.fps);
    uint32_t color=prefs.vsync?muted:ink;
    sat_caption(panel_box(p,right+5,mid-8,58,16),value,MR_TEXT_CENTER,color);
    SDL_Rect track=panel_box(p,right+72,mid-2,width-86,4);
    prefs.fps_track=track;
    if(track.w<2||track.h<1)return;
    int offset=(int)lround((double)(prefs.fps-MR_MIN_FPS)*(track.w-1)/(MR_MAX_FPS-MR_MIN_FPS));
    fill_menu_rect(track,prefs.vsync?0xffb7b9b2:classic?0xffaaaaaa:0xff8baba7);
    if(!prefs.vsync)fill_menu_rect((SDL_Rect){track.x,track.y,offset+1,track.h},classic?ink:0xff006d6e);
    SDL_Rect knob=panel_box(p,right+72,mid-8,12,16);
    knob.x=track.x+offset-knob.w/2;
    if(classic)classic_frame(knob,1,prefs.vsync?0xffcccccc:0xffffffff);
    else well(knob,prefs.vsync?DISABLED:PRIMARY);
    // Consume disabled clicks too. They must never reach the guest dialog.
    preference_target(p,panel_box(p,right+63,top+2,width-68,PREF_FRAME_ROW-4),PR_FPS);
}

static int preferences_panel(Panel *source){
    int classic=!mr_houses_enabled||!modern_toolbar();
    uint32_t ink=classic?0xff000000:INK;
    Panel expanded=*source,*p=&expanded;
    int w=p->src.w=PREF_W,h=p->src.h=PREF_H,rows=mr_editor_mode?2:3;
    Rect hit[5];
    int checked[11],count=rows+(mr_editor_mode?7:8);
    for(int i=0;i<rows+2;i++){
        int type;uint32_t handle;
        if(!dlg_get_item(p->owner,i+1,&type,&handle,&hit[i])||type!=(i<2?4:5)||!handle)return 0;
        if(i>=2)checked[i-2]=ctl_value(m68k_r32(handle))!=0;
    }
    if(prefs.owner!=p->owner){
        plat_refresh_resolution_modes();
        prefs.owner=p->owner;prefs.result=0;
        prefs.vsync=vsync_enabled;
        prefs.fps=frame_limit;
        prefs.drag_fps=0;
        prefs.full=fullscreen_selected;prefs.smooth=smooth_zoom;prefs.trains=train_smoothing_selected;
        prefs.lines=mr_lot_boundaries;prefs.modern=modern_houses_selected;prefs.music=mr_music_modern();
        prefs.lang=current_language;prefs.panels=panel_percent;prefs.tools=toolbar_percent;prefs.bottom=toolbar_bottom;
        prefs.cursor=rail_cursor;prefs.hide=auto_hide_menu;prefs.scroll=edge_scroll;
        prefs.width=selected_width?selected_width:window_width;
        prefs.height=selected_height?selected_height:window_height;
    }
    checked[rows]=prefs.full;checked[rows+1]=prefs.smooth;
    checked[rows+2]=prefs.trains;checked[rows+3]=prefs.lines;checked[rows+4]=prefs.bottom;
    checked[rows+5]=prefs.cursor;checked[rows+6]=prefs.scroll;checked[rows+7]=prefs.hide;
    static const char *const scroll_names[MR_LANGUAGES]={
        "Scroll at map edges","Am Kartenrand scrollen","D\216filement aux bords","Desplazar en los bordes",
        "画面端でスクロール","边缘滚动","Scrollen aan de rand","Κύλιση στα άκρα","Scorri ai bordi"
    };
    static const char *const cursor_names[MR_LANGUAGES]={
        "Railway cursor","Gleis-Mauszeiger","Curseur ferroviaire","Cursor ferroviario",
        "線路カーソル","铁轨光标","Spoorwegcursor","Δείκτης με ράγες","Cursore ferroviario"
    };
    static const char *const hide_names[MR_LANGUAGES]={
        "Auto-hide menu","Men\237 autom. ausblenden","Masquer le menu auto.","Ocultar men\234 autom.",
        "メニューを自動的に隠す","自动隐藏菜单","Menu autom. verbergen","Αυτόματη απόκρυψη μενού","Nascondi menu autom."
    };
    static const char *const dock_names[MR_LANGUAGES]={
        "Toolbar at bottom","Werkzeugleiste unten","Barre en bas","Barra inferior",
        "ツールバーを下に表示","底部工具栏","Werkbalk onderaan","Γραμμή εργαλείων κάτω","Barra in basso"
    };
    static const char *const labels[][4]={
        {"Preferences","Einstellungen","Pr\216f\216rences","Preferencias"},
        {"Use Sound Effects","Soundeffekte","Effets sonores","Efectos de sonido"},
        {"Use Music","Musik","Musique","M\234sica"},
        {"Do Day/Night Color Changes","Tag-/Nachtwechsel","Cycle jour/nuit","Ciclo de d\222a y noche"}
    };
    SDL_Rect title=panel_title(p->src,p->dst);
    if(classic){
        int edge=title.h>=32?2:1;
        classic_frame(p->dst,edge,0xffffffff);
        classic_frame(inset(p->dst,edge+2),edge,0xffffffff);
        sat_caption(panel_box(p,25,5,w-50,16),ui_choice(labels[0]),MR_TEXT_CENTER,ink);
    }else frame_panel(p->dst,title,ui_choice(labels[0]),0,1);
    panel_hit(p,p->dst,2,2,1,1);
    if(!classic)panel_hit(p,panel_close_box(title),hit[0].left+4,hit[0].top+4,1,1);
    int top=PANEL_CONTENT_TOP,space=h-33-top-PREF_FRAME_ROW,left=191,right=left+11;
    const char *options[]={"Full Screen","Smooth Zoom","Smooth Train Motion","Property lines"};
    if(classic)fill_menu_rect(panel_box(p,left+5,top,1,space),0xff909090);
    else panel_table(p,6,top,left,space);
    for(int i=0;i<count;i++){
        int y=top+i*space/count,bottom=top+(i+1)*space/count;
        if(i&&!classic)panel_rule(p,12,y,left-12);
        int mid=(y+bottom)/2;
        SDL_Rect box=panel_box(p,14,mid-8,16,16);
        preference_checkbox(box,checked[i],classic);
        int label=mr_editor_mode&&i==1?3:i+1;
        const char *name=i<rows?ui_choice(labels[label]):
                         i==rows+4?dock_names[current_language]:
                         i==rows+5?cursor_names[current_language]:
                         i==rows+6?scroll_names[current_language]:
                         i==rows+7?hide_names[current_language]:sat_string(options[i-rows]);
        sat_caption(panel_box(p,36,mid-8,left-37,16),name,MR_TEXT_LEFT,ink);
        SDL_Rect row=panel_box(p,7,y,left-2,bottom-y);
        if(i<rows){
            Rect b=hit[i+2];
            panel_hit(p,row,b.left+6,(b.top+b.bottom)/2,1,1);
        }else preference_target(p,row,PR_FULL+i-rows);
    }
    int rw=w-right-6,n=mr_editor_mode?1:2;
    if(!classic)panel_table(p,right,top,rw,space);
    for(int i=0;i<n;i++){
        int selected=i?prefs.music:prefs.modern;
        for(int j=0;j<2;j++){
            int bw=(rw-16)/2;
            SDL_Rect b=panel_box(p,right+6+j*(bw+4),top+6+30*i,bw,24);
            const char *name=i?(j?"Music - Modern":"Music - Original"):(j?"Graphics - Modern":"Graphics - Original");
            preference_button(b,selected==j?PRIMARY:PAPER,sat_string(name),classic);
            preference_target(p,b,(i?PR_MUSIC:PR_GRAPHIC)*(j?1:-1));
        }
    }
    char mode[32],panels[12],tools[12];
    snprintf(mode,sizeof mode,"%d x %d",prefs.width,prefs.height);
    snprintf(panels,sizeof panels,"%d%%",prefs.panels);
    snprintf(tools,sizeof tools,"%d%%",prefs.tools);
    const char *values[]={mode,preference_language(prefs.lang),panels,tools};
    static const char *const sizes[][4]={{"Windows","Fenster","Fen\220tres","Ventanas"},
                                        {"Toolbar","Werkzeugleiste","Barre d'outils","Barra de herramientas"}};
    int base=top+6+30*n,remaining=top+space-base;
    for(int i=0;i<4;i++){
        int y=base+i*remaining/4,mid=(y+base+(i+1)*remaining/4)/2;
        if(!classic)panel_rule(p,right+6,y,rw-12);
        const char *label=i<2?sat_string(i?"Language":"Resolution"):ui_choice(sizes[i-2]);
        sat_caption(panel_box(p,right+8,mid-8,rw-135,16),label,MR_TEXT_LEFT,ink);
        sat_caption(panel_box(p,right+rw-102,mid-8,72,16),values[i],MR_TEXT_CENTER,ink);
        for(int j=0;j<2;j++){
            SDL_Rect b=panel_box(p,right+rw-(j?28:126),mid-11,22,22);
            int pct=i==2?prefs.panels:prefs.tools;
            int blocked=i>=2?(j?pct==150:pct==100):i==0&&!resolution_count;
            preference_button(b,blocked?DISABLED:TEAL,i<2?(j?">":"<"):(j?"+":"-"),classic);
            preference_target(p,b,(PR_RES+i)*(j?1:-1));
        }
    }
    preference_frame_row(p,top+space,left,right,rw,classic);
    for(int i=0;i<2;i++){
        SDL_Rect button=panel_box(p,i?6:w-102,h-29,96,23);
        preference_button(button,i?PRIMARY:PAPER,sat_string(i?"OK":"Cancel"),classic);
        Rect b=hit[i];
        panel_hit(p,button,(b.left+b.right)/2,(b.top+b.bottom)/2,1,1);
    }
    return 1;
}
