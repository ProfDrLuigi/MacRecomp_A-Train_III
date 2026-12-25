// Camera and pointer handling for the modern map.
static void select_ride(int id){
    int leave=ride_id==id;
    end_ride();
    if(leave||id<0||!ride_available(id))return;
    ride_id=id;
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[ride] following train=%d\n",id+1);
}
static int ride_focus(int id,double *x,double *y){
    int ox=content_bounds.left-(int16_t)m68k_r16((mr_editor_mode?0xfa09e:0xfab2c))*32;
    int oy=content_bounds.top-(int16_t)m68k_r16((mr_editor_mode?0xfa09c:0xfab2a))*8;
    return mr_train_focus(id,ox,oy,x,y);
}
static void follow_train(void){
    if(ride_id<0||paused||!mr_can_pan()||modal_pan||right_drag||!mr_map_frame_ready())return;
    SatLayout sat;
    if(front_sat(&sat))return;
    double x,y;
    if(!ride_focus(ride_id,&x,&y)){end_ride();return;}
    double left=x-view_area.w*.5,top=y-view_area.h*.5;
    // Keep at most one outstanding scroll request at the backing-map
    // boundary. Re-evaluate the exact world target after every scroll.
    int target_x=(int)lround(left),target_y=(int)lround(top);
    view_area.x=(int)fmax(content_bounds.left,fmin(target_x,content_bounds.right-view_area.w));
    view_area.y=(int)fmax(content_bounds.top,fmin(target_y,content_bounds.bottom-view_area.h));
    ride_dx=fmax(-.5,fmin(.5,left-view_area.x));
    ride_dy=fmax(-.5,fmin(.5,top-view_area.y));
    pan_x_steps=pan_y_steps=pan_x_remainder=pan_y_remainder=0;
    if(!syn_pan){
        int rx=target_x-view_area.x,ry=target_y-view_area.y;
        pan_x_steps=(rx>=16)-(rx<=-16);
        pan_y_steps=(ry>=8)-(ry<=-8);
    }
    if(getenv("MR_FOLLOW_TRACE"))
        fprintf(stderr,"[camera] train=%d focus=%.1f,%.1f center=%.1f,%.1f\n",ride_id+1,x,y,
                view_area.x+view_area.w*.5,view_area.y+view_area.h*.5);
}
static SDL_Rect ride_box(void){
    int h=(int)(25*ui_scale),w=(int)fmin(window_width-12,7.8*h);
    int x=(window_width-w)/2,y=map_floor()-h-14;
    if(ride_offer>=0){
        x=(int)fmax(6,fmin(window_width-w-6,offer_x-w/2));
        y=offer_y-h-16;
        if(y<20*ui_scale+4)y=offer_y+16;
    }
    return (SDL_Rect){x,y,w,h};
}
static int ride_control_visible(void){
    SatLayout sat;
    return (ride_offer>=0||ride_id>=0)&&!modal_pan&&mr_can_pan()&&!front_sat(&sat)&&!mr_has_floating_palette();
}
static void draw_ride(void){
    if(ride_offer>=0&&(!ride_available(ride_offer)||!ride_control_visible()))ride_offer=-1;
    if(!ride_control_visible())return;
    int id=ride_offer>=0?ride_offer:ride_id;
    SDL_Rect b=ride_box();
    static const char *train[]={"Train","Zug","Train","Tren"};
    char caption[80];
    snprintf(caption,sizeof caption,"%s %d   |   %s",ui_choice(train),id+1,ride_label(id==ride_id));
    well(b,ride_offer>=0?PRIMARY:TEAL);
    sat_caption(inset(b,b.h/7),caption,MR_TEXT_CENTER,ride_offer>=0?INK:CREAM);
}
static int ride_hit(int x,int y){
    SDL_Rect d=map_destination();
    return mr_train_at(view_area.x+(x-d.x+.5)*view_area.w/d.w,
                       view_area.y+(y-d.y+.5)*view_area.h/d.h);
}
static int ride_click(int x,int y){
    Rect popup;
    if(!game_presentation||!mr_houses_enabled||mr_menu_popup_bounds(&popup))return 0;
    SatLayout a;
    if(front_sat(&a)){
        if(!inside_rect(a.ride,x,y))return 0;
        unsigned selected=mr_train_registry().selected;
        if(ride_available(selected)){
            SDL_Rect close=panel_close_box(a.title);
            if(panel_close_click(close.x+close.w/2,close.y+close.h/2))select_ride(selected);
        }
        return 1;
    }
    if(ride_control_visible()&&inside_rect(ride_box(),x,y)){
        select_ride(ride_offer>=0?ride_offer:ride_id);return 1;
    }
    ride_offer=-1;
    if(modal_pan||!mr_can_pan()||mr_has_floating_palette()||mouse_over_ui(x,y))return 0;
    int id=ride_hit(x,y);
    if(id<0)return 0;
    ride_offer=id;offer_x=x;offer_y=y;
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[ride] offer train=%d\n",id+1);
    return 1;
}
static void ride_test(char command){
    SDL_Event e={0};
    if(command=='E'){
        e.type=SDL_KEYDOWN;e.key.keysym.sym=SDLK_ESCAPE;SDL_PushEvent(&e);return;
    }
    SatLayout a;
    SDL_Rect b=front_sat(&a)?a.ride:ride_box();
    int x=b.x+b.w/2,y=b.y+b.h/2;
    if(command=='T'){
        int hit=0;
        for(y=55;y<window_height&&!hit;y+=5)for(x=window_width/8;x<window_width;x+=5){
            if(ride_hit(x,y)>=0&&!mouse_over_ui(x,y)){
                hit=1;break;
            }
        }
        if(!hit){fprintf(stderr,"[ride-test] no train visible\n");return;}
        y-=5;
    }
    e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;
    e.button.x=x;e.button.y=y;SDL_PushEvent(&e);
    e.type=SDL_MOUSEBUTTONUP;SDL_PushEvent(&e);
}
