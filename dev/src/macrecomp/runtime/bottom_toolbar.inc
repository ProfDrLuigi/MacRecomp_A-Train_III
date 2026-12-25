// Reuse the Mac toolbar's cells and selection state. Only the screen
// layout changes. The dock has no draggable header.
static void dock_reports(SDL_Rect body,int modern){
    MRToolbarLabel labels[32];
    int count=mr_editor_mode?0:mr_toolbar_labels(labels,32);
    for(int row=0;row<7;row++){
        Rect guest;
        if(!mr_toolbar_cell(row+8,0,&guest))continue;
        int selected=!dozer_active&&original_orange(guest),disabled=0;
        const char *title=hint_text(16+row);
        for(int i=0;i<count;i++){
            int y=(labels[i].box.top+labels[i].box.bottom)/2;
            if(y>=guest.top&&y<guest.bottom){
                title=mr_localized_message(labels[i].text,labels[i].length);
                disabled=(labels[i].argb&0xffffffu)>0x404040u;
                break;
            }
        }
        SDL_Rect box=report_region(body,row);
        uint32_t ink;
        if(modern){
            well(box,disabled?DISABLED:selected?PRIMARY:TEAL);
            ink=disabled?0xffbecdcb:selected?INK:CREAM;
        }else{
            classic_frame(box,1,selected?0xffdd5511:0xffccccaa);
            ink=disabled?0xff686854:0xff000000;
        }
        sat_caption(inset(box,SDL_max(1,box.h/8)),title,MR_TEXT_CENTER,ink);
    }
}
static void draw_status_strip(SDL_Rect bar){
    char date[16]="",time[8]="",assets[32],cash[32];
    mr_game_clock(date,time,1);
    format_funds(assets,mr_company_assets());
    format_funds(cash,(int32_t)m68k_r32(0xfaa10));
    // Fixed columns keep the clock and captions still as balances change.
    const char *values[]={date,time,funds_label(0),assets,funds_label(1),cash};
    const int columns[]={0,15,27,51,68,81,100};
    int edge=SDL_max(1,bar.h/22),gap=SDL_min(bar.h/4,bar.w/80);
    int h=SDL_min(bar.h*7/10,bar.w/21);
    fill_menu_rect(bar,0xff000000);
    fill_menu_rect((SDL_Rect){bar.x,bar.y,bar.w,edge},0xff49c6bd);
    for(int i=0;i<6;i++){
        int x=bar.x+bar.w*columns[i]/100,right=bar.x+bar.w*columns[i+1]/100;
        SDL_Rect box={x+gap,bar.y+(bar.h-h+edge)/2,right-x-2*gap,h};
        if(i==2||i==4)
            fill_menu_rect((SDL_Rect){x,bar.y+bar.h/5,edge,bar.h*3/5},0xff2a7776);
        int amount=i==3||i==5;
        sat_caption(box,values[i],i<2?MR_TEXT_CENTER:amount?MR_TEXT_RIGHT:MR_TEXT_LEFT,
                    amount?GOLD:CREAM);
    }
    if(getenv("MR_MENU_RENDER_TRACE")){
        static int traced;
        if(!traced&&*date){
            fprintf(stderr,"[status-strip] %s %s assets=%s cash=%s\n",date,time,assets,cash);
            traced=1;
        }
    }
}
static void dock_status(SDL_Rect body,int modern){
    // Use the same calendar and cash balance as the original status
    // display and the menu. Both keep ticking while a palette is open.
    int x=dock_controls_x()+DOCK_CONTROLS+8;
    SDL_Rect clock=dock_region(body,x,7,DOCK_STATUS,46);
    SDL_Rect funds=dock_region(body,x,55,DOCK_STATUS,46);
    int edge=SDL_max(1,body.h/64);
    uint32_t bg=modern?0xff00272e:0xff42443f;
    classic_frame(clock,edge,bg);
    classic_frame(funds,edge,bg);
    char date[16],time[8],stamp[40];
    if(mr_game_clock(date,time,0)){
        snprintf(stamp,sizeof stamp,"%s       %s",date,time);
        sat_caption(inset(clock,clock.h/5),stamp,MR_TEXT_CENTER,modern?CREAM:0xffffffff);
    }
    char cash[32];format_funds(cash,(int32_t)m68k_r32(0xfaa10));
    SDL_Rect label=inset(funds,funds.h/5),value=label;
    int gap=SDL_max(2,label.w/24);
    label.w=(label.w-gap)*2/5;
    value.x+=label.w+gap;value.w-=label.w+gap;
    sat_caption(label,funds_label(1),MR_TEXT_LEFT,modern?CREAM:0xffffffff);
    sat_caption(value,cash,MR_TEXT_RIGHT,modern?GOLD:0xffffffff);
}
// Only the icon scales. The full button face retains its original hit box.
static void dock_art(int i,SDL_Rect box,int selected){
    SDL_Rect src=icon_art(i);
    if(!dock_glyphs){
        SDL_Texture *active=selected?art_texture(2010+i):NULL;
        SDL_RenderCopy(ren,active?active:art_texture(2000),active?NULL:&src,&box);
        return;
    }
    well(box,selected?PRIMARY:PAPER);
    src.x+=24;src.w-=48;src.y+=8;src.h-=16;
    double scale=fmin(box.w/214.,box.h/(double)(src.h+16));
    int w=(int)lround(src.w*scale),h=(int)lround(src.h*scale);
    SDL_Rect dst={box.x+(box.w-w)/2,box.y+(box.h-h)/2,w,h};
    SDL_RenderCopy(ren,dock_glyphs,&src,&dst);
}
static void dock_classic(SDL_Rect src,SDL_Rect box,int selected){
    // Draw the original one-pixel bevel separately from the square pixels.
    if(src.w<=4||src.h<=4)return;
    double scale=fmin(box.w/(double)src.w,box.h/(double)src.h);
    int line=SDL_max(1,(int)scale);
    fill_art(box,selected?0xffffff:0x000000);
    fill_art((SDL_Rect){box.x,box.y,box.w-line,box.h-line},selected?0:0xffffff);
    SDL_Rect inside=inset(box,line);
    fill_art(inside,selected?0xdd5511:0xccccaa);
    src=inset(src,2);
    int w=(int)lround(src.w*scale),h=(int)lround(src.h*scale);
    SDL_Rect dst={box.x+(box.w-w)/2,box.y+(box.h-h)/2,w,h};
    SDL_RenderCopy(ren,tex,&src,&dst);
}
static void draw_bottom_toolbar(SDL_Rect body){
    int modern=modern_toolbar();
    int edge=SDL_max(1,body.h/64);
    fill_menu_rect(body,modern?0xff00353b:0xff999977);
    fill_menu_rect((SDL_Rect){0,body.y,body.w,edge},0xff00151d);
    fill_menu_rect((SDL_Rect){0,body.y+edge,body.w,edge},modern?0xff58cbc5:0xffffffff);
    fill_menu_rect((SDL_Rect){0,body.y+body.h-edge,body.w,edge},modern?0xff00151d:0xff000000);
    for(int i=0;i<16;i++){
        Rect guest;
        if(!mr_toolbar_cell(i/2,i%2,&guest))continue;
        SDL_Rect box=icon_region(body,i);
        if(modern){
            dock_art(i,box,!dozer_active&&original_orange(guest));
        }else{
            SDL_Rect src={guest.left,guest.top,guest.right-guest.left,guest.bottom-guest.top};
            dock_classic(src,box,original_orange(guest));
        }
    }
    if(!mr_editor_mode){
        if(modern){
            draw_dozer(site_button(body,0));
            draw_properties_button(site_button(body,1));
        }
    }
    dock_reports(body,modern);
}

// Most of the dock consists of bevels, icons and fixed text. Keep its
// buttons at the drawable resolution and draw the clock and balance live.
typedef struct {
    int w,h,pixel_w,pixel_h,language,zoom,speed,turn,dozer,properties;
    unsigned selected,disabled;
} DockState;
static SDL_Texture *dock_image;
static DockState last_dock;

static void reset_dock(void){
    if(dock_image)SDL_DestroyTexture(dock_image);
    dock_image=NULL;
}

static int draw_cached_dock(SDL_Rect body){
    if(mr_editor_mode||!modern_toolbar()||!SDL_RenderTargetSupported(ren))return 0;
    int ow,oh,lw,lh;
    if(SDL_GetRendererOutputSize(ren,&ow,&oh))return 0;
    SDL_RenderGetLogicalSize(ren,&lw,&lh);
    if(lw<=0||lh<=0||ow%lw||oh%lh)return 0;
    int pw=body.w*(ow/lw),ph=body.h*(oh/lh);
    DockState state={body.w,body.h,pw,ph,current_language,zoom_level,simulation_speed,
                     mr_map_turn,dozer_active,show_properties,0,0};
    for(int i=0;i<23;i++){
        Rect r;
        if(mr_toolbar_cell(i<16?i/2:i-8,i<16?i%2:0,&r)&&original_orange(r))
            state.selected|=1u<<i;
    }
    MRToolbarLabel labels[32];
    int count=mr_toolbar_labels(labels,32);
    for(int i=0;i<count;i++)if((labels[i].argb&0xffffffu)>0x404040u)
        state.disabled|=1u<<i;
    if(!dock_image||memcmp(&state,&last_dock,sizeof state)){
        if(dock_image&&(last_dock.pixel_w!=pw||last_dock.pixel_h!=ph))reset_dock();
        if(!dock_image) dock_image=SDL_CreateTexture(ren,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_TARGET,pw,ph);
        if(!dock_image||SDL_SetRenderTarget(ren,dock_image)!=0){
            reset_dock();
            return 0;
        }
        SDL_RenderSetLogicalSize(ren,body.w,body.h);
        SDL_Rect local={0,0,body.w,body.h};
        draw_bottom_toolbar(local);
        draw_toolbar_control(zoom_region(local),1);
        draw_turn_button(local);
        draw_toolbar_control(speed_region(local),0);
        draw_gear_button(local);
        SDL_SetRenderTarget(ren,NULL);
        SDL_RenderSetLogicalSize(ren,lw,lh);
        last_dock=state;
    }
    if(SDL_RenderCopy(ren,dock_image,NULL,&body)!=0)return 0;
    dock_status(body,1);
    return 1;
}
