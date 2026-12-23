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
    MRInfoLabel labels[16];
    int count=mr_info_labels(mr_game_map_owner(),labels,16);
    for(int i=0;i<count;i++){
        int month,day,hour,minute;
        if(sscanf(labels[i].text,"%d %d %d:%d",&month,&day,&hour,&minute)!=4)continue;
        char date[48];
        if(current_language==MR_EN||current_language==MR_JA||current_language==MR_ZH)
            snprintf(date,sizeof date,"%02d/%02d       %02d:%02d",month,day,hour,minute);
        else
            snprintf(date,sizeof date,"%02d.%02d.       %02d:%02d",day,month,hour,minute);
        sat_caption(inset(clock,clock.h/5),date,MR_TEXT_CENTER,modern?CREAM:0xffffffff);
        break;
    }
    static const char *const names[]={"Cash","Bargeld","Liquidit\216s","Efectivo"};
    char cash[32];format_funds(cash,(int32_t)m68k_r32(0xfaa10));
    SDL_Rect label=inset(funds,funds.h/5),value=label;
    label.w=label.w*2/5;
    value.x+=label.w;value.w-=label.w;
    sat_caption(label,ui_choice(names),MR_TEXT_LEFT,modern?CREAM:0xffffffff);
    sat_caption(value,cash,MR_TEXT_RIGHT,modern?GOLD:0xffffffff);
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
            SDL_Texture *active=!dozer_active&&original_orange(guest)?art_texture(2010+i):NULL;
            SDL_Rect neutral=icon_art(i);
            if(active)SDL_RenderCopy(ren,active,NULL,&box);
            else SDL_RenderCopy(ren,art_texture(2000),&neutral,&box);
        }else{
            SDL_Rect src={guest.left,guest.top,guest.right-guest.left,guest.bottom-guest.top};
            SDL_RenderCopy(ren,tex,&src,&box);
        }
    }
    if(!mr_editor_mode){
        if(modern){
            draw_dozer(site_button(body,0));
            draw_properties_button(site_button(body,1));
        }
        dock_status(body,modern);
    }
    dock_reports(body,modern);
}
