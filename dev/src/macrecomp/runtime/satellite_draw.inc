// Static map drawn in CoreGraphics. Train markers and the camera
// rectangle follow the running game, even during a corner drag.
extern int mr_satellite_pixels(const uint8_t *,uint8_t *,int);
static int sat_terrain(void){
    enum { S=16,WIDTH=128*S,HEIGHT=112*S };
    static uint8_t previous[64*112*2];
    static int valid;
    const uint8_t *map=mr_track_map();
    if(!map)return 0;
    if(!sat_land){
        sat_land=SDL_CreateTexture(ren,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STATIC,WIDTH,HEIGHT);
        if(!sat_land)return 0;
        SDL_SetTextureScaleMode(sat_land,SDL_ScaleModeLinear);
        valid=0;
    }
    // The topography changes much less often than the train markers.
    static uint32_t checked;
    uint32_t now=SDL_GetTicks();
    if(valid&&now-checked<200)return 1;
    checked=now;
    if(!valid||memcmp(previous,map,sizeof previous)){
        uint8_t *pixels=malloc(WIDTH*HEIGHT*4);
        int ok=pixels&&mr_satellite_pixels(map,pixels,S)&&!SDL_UpdateTexture(sat_land,NULL,pixels,WIDTH*4);
        free(pixels);
        if(!ok)return 0;
        memcpy(previous,map,sizeof previous);valid=1;
    }
    return 1;
}
static void sat_view(int *x,int *y,int *w,int *h){
    int cx=content_bounds.left+(32-(int16_t)m68k_r16((mr_editor_mode?0xfa09e:0xfab2c)))*32;
    int cy=content_bounds.top+(56-(int16_t)m68k_r16((mr_editor_mode?0xfa09c:0xfab2a)))*8;
    *x=view_area.x+view_area.w/2-cx;*y=2*(view_area.y+view_area.h/2-cy);
    *w=view_area.w;*h=view_area.h*2;
    for(int t=0;t<mr_map_turn;t++){
        int a=*x;*x=*y;*y=-a;
        int b=*w;*w=*h;*h=b;
    }
}
static void sat_pan(SDL_Rect map,int x,int y){
    int cx,cy,w,h;sat_view(&cx,&cy,&w,&h);
    int dx=(int)lround(((x-map.x)*128./map.w-64.5)*16)-cx;
    int dy=(int)lround(((y-map.y)*112./map.h-56.5)*16)-cy;
    for(int t=0;t<mr_map_turn;t++){int v=dx;dx=-dy;dy=v;}
    end_ride();pan_map(dx,dy/2);
}
static void well(SDL_Rect,int);
static void frame_panel(SDL_Rect,SDL_Rect,const char *,int,int);
static void sat_key(const SatLayout *a){
    static const char *names[][4]={
        {"Train","Zug","Train","Tren"},
        {"Station","Bahnhof","Gare","Estación"},
        {"Track","Gleis","Voie","Vía"},
        {"Residential","Wohngebiet","Habitat","Viviendas"},
        {"Industry","Industrie","Industrie","Industria"},
        {"View","Kartenausschnitt","Vue","Vista"}
    };
    static const unsigned tint[]={0xfff64326,0xffffdb6e,0xff223845,0xffec995d,0xff99a3ae,0xffffffe7};
    int left=a->list.x,top=a->ride.y+a->ride.h+12;
    int height=a->grip.y-top-5,row=(int)fmin(a->list.w*.154,height/6);
    if(row<14)return;
    well((SDL_Rect){left,top-5,a->list.w,row*6+10},0);
    left+=6;
    for(int i=0;i<6;i++){
        int y=top+i*row,w=(int)(row*.43),h=i==2?4:w;
        SDL_Rect box={left+4,y+(row-h)/2,w,h};
        fill_menu_rect(box,tint[i]);
        SDL_SetRenderDrawColor(ren,41,64,66,255);
        SDL_RenderDrawRect(ren,&box);
        if(i==2)fill_menu_rect((SDL_Rect){box.x,box.y+2,w,1},0xfff7edd0);
        SDL_Rect label={left+w+13,y+row/8,a->list.w-w-18,row*3/4};
        MRInfoLabel text={.layout={0,0,14,100},.argb=0xff263c3a,.alignment=MR_TEXT_LEFT};
        text.length=snprintf(text.text,sizeof text.text,"%s",ui_choice(names[i]));
        SDL_Texture *caption=info_texture(&text,label.w*2,label.h*2);
        if(caption)SDL_RenderCopy(ren,caption,NULL,&label);
    }
}
static void sat_caption(SDL_Rect b,const char *s,MRTextAlignment align,uint32_t color){
    if(b.w<2||b.h<2||!*s)return;
    MRInfoLabel text={.layout={0,0,14,100},.argb=color,.alignment=align};
    text.length=snprintf(text.text,sizeof text.text,"%s",s);
    if(text.length<1||text.length>=(int)sizeof text.text)return;
    SDL_Texture *caption=info_texture(&text,b.w*2,b.h*2);
    if(caption)SDL_RenderCopy(ren,caption,NULL,&b);
}
static const char *sat_string(const char *s){return mr_localized_message(s,(int)strlen(s));}
// Use the original local hit coordinates, never the flattened QuickDraw
// screen underneath the panel. Its pixels can be overwritten by map updates.
static SDL_Rect sat_box(SDL_Rect list,int x,int y,int w,int h){
    int height=mr_editor_mode?179:164;
    int l=x*list.w/142,t=y*list.h/height;
    return (SDL_Rect){list.x+l,list.y+t,(x+w)*list.w/142-l,(y+h)*list.h/height-t};
}
static const char *ride_label(int active){
    static const char *labels[2][4]={{"Ride along","Mitfahren","Suivre","Seguir"},
                                    {"Stop following","Aussteigen","Quitter","Dejar de seguir"}};
    return ui_choice(labels[!!active]);
}
static int ride_available(unsigned id){
    int u,v;
    return id<(mr_editor_mode?27:25)&&mr_satellite_train(id,&u,&v);
}
static void sat_registry(SDL_Rect list,SDL_Rect ride){
    MRTrainRegistry reg=mr_train_registry();
    uint32_t ink=0xff173a3e;
    int extra=mr_editor_mode?15:0;
    well(sat_box(list,0,0,142,97+extra),0);
    well(sat_box(list,1,1,140,17),4);
    sat_caption(sat_box(list,1,1,140,17),sat_string("Train Registry"),MR_TEXT_CENTER,ink);
    for(unsigned i=0;i<(mr_editor_mode?27:25);i++){
        int x=6+26*(i%5),y=19+15*(i/5);
        int selected=i==reg.selected,enabled=(reg.used>>i)&1;
        SDL_Rect b=sat_box(list,x,y,26,15);
        well(b,selected?1:enabled?0:2);
        char number[8];snprintf(number,sizeof number,"%u",i+1);
        sat_caption(sat_box(list,x+1,y,24,14),number,MR_TEXT_CENTER,enabled?ink:0xffd9e8d9);
    }
    static const char *fields[]={"Model:","Formation:","On Board:","Status:"};
    char values[4][256]={"-","-","-","-"};
    if(reg.selected<(mr_editor_mode?27:25)){
        if(reg.model>=19||!mr_game_string(28+reg.model,values[0]))strcpy(values[0],"-");
        snprintf(values[1],256,"%u %s",reg.cars,sat_string("Cars"));
        if(reg.model>=15)snprintf(values[2],256,"%u %s",reg.load,sat_string("Units"));
        else snprintf(values[2],256,"%u",reg.load);
        if(reg.status<=4&&mr_game_string(69+reg.status,values[3]))
            mr_localize_text(values[3],(int)strlen(values[3]));
    }
    well(sat_box(list,0,99+extra,142,63),0);
    for(int i=0;i<4;i++){
        sat_caption(sat_box(list,8,100+extra+14*i,58,14),sat_string(fields[i]),MR_TEXT_LEFT,ink);
        sat_caption(sat_box(list,67,100+extra+14*i,67,14),values[i],MR_TEXT_RIGHT,ink);
    }
    int available=ride_available(reg.selected);
    well(ride,available?1:2);
    sat_caption((SDL_Rect){ride.x+4,ride.y+ride.h/8,ride.w-8,ride.h*3/4},
                ride_label((int)reg.selected==ride_id),MR_TEXT_CENTER,available?ink:0xffe6e5cf);
    static unsigned last=~0u;
    if(getenv("MR_VIEW_TRACE")&&last!=reg.selected){
        last=reg.selected;
        fprintf(stderr,"[sat-registry] slot=%u used=%x model=%s cars=%s load=%s state=%s\n",
                reg.selected+1,reg.used,values[0],values[1],values[2],values[3]);
    }
}
static void sat_draw(SDL_Rect source,SatLayout *a){
    SDL_Rect map=a->map;
    frame_panel(a->outer,a->title,sat_string("Satellite"),2006,1);
    sat_registry(a->list,a->ride);
    sat_key(a);
    SDL_Rect frame={map.x-2,map.y-2,map.w+4,map.h+4};
    fill_menu_rect(frame,0xff294042);
    if(sat_terrain())SDL_RenderCopy(ren,sat_land,NULL,&map);
    else{
        SDL_Rect old={source.x+7,source.y+22,128,110};
        SDL_RenderCopy(ren,tex,&old,&map);
    }
    SDL_Rect old;int clipped=SDL_RenderIsClipEnabled(ren);
    SDL_RenderGetClipRect(ren,&old);SDL_RenderSetClipRect(ren,&map);
    double sx=map.w/128.,sy=map.h/112.;
    int r=(int)fmax(2,round(sx*.64));
    for(unsigned i=0;i<(mr_editor_mode?27:25);i++){
        int u,v;
        if(!mr_satellite_train(i,&u,&v))continue;
        int x=map.x+(int)((u+.5)*sx),y=map.y+(int)((v+.5)*sy);
        fill_menu_rect((SDL_Rect){x-r-1,y-r-1,2*r+3,2*r+3},0xff402429);
        fill_menu_rect((SDL_Rect){x-r,y-r,2*r+1,2*r+1},0xfff64326);
    }
    int x,y,w,h;sat_view(&x,&y,&w,&h);
    SDL_Rect box={map.x+lround((64.5+(x-w*.5)/16)*sx),map.y+lround((56.5+(y-h*.5)/16)*sy),
                  lround(w*sx/16),lround(h*sy/16)};
    for(int i=0;i<3;i++){
        if(i==1)SDL_SetRenderDrawColor(ren,255,255,231,255);
        else SDL_SetRenderDrawColor(ren,18,57,63,255);
        SDL_RenderDrawRect(ren,&box);box.x--;box.y--;box.w+=2;box.h+=2;
    }
    SDL_RenderSetClipRect(ren,clipped?&old:NULL);
    SDL_SetRenderDrawColor(ren,255,217,96,255);
    int right=a->grip.x+a->grip.w-3,bottom=a->grip.y+a->grip.h-3;
    for(int i=4;i<=a->grip.w-2;i+=4)SDL_RenderDrawLine(ren,right-i,bottom,right,bottom-i);
    static int last;
    if(getenv("MR_VIEW_TRACE")&&last!=map.w){
        fprintf(stderr,"[satellite] live=%d map=%dx%d list=%dx%d\n",sat_land!=NULL,map.w,map.h,a->list.w,a->list.h);
        last=map.w;
    }
}
static void sat_event_test(void){
    if(!getenv("MR_TEST_HIDDEN_WINDOW")||!getenv("MR_TEST_SATELLITE"))return;
    static uint32_t when;static int stage;
    int select=getenv("MR_TEST_SAT_SELECT")!=NULL;
    SatLayout a;if(stage>=4+select||!front_sat(&a))return;
    if(!when)when=SDL_GetTicks()+300;
    if((int32_t)(SDL_GetTicks()-when)<0)return;
    SDL_Event e={0};
    int x=a.grip.x+6,y=a.grip.y+6;
    if(stage==4){
        SDL_Rect second=sat_box(a.list,32,19,26,15);
        e.type=SDL_MOUSEBUTTONDOWN;e.button.button=SDL_BUTTON_LEFT;
        e.button.x=second.x+second.w/2;e.button.y=second.y+second.h/2;
    }else if(stage==1){
        e.type=SDL_MOUSEMOTION;e.motion.x=x+204;e.motion.y=y+178;e.motion.state=SDL_BUTTON_LMASK;
    }else{
        e.type=stage==2?SDL_MOUSEBUTTONUP:SDL_MOUSEBUTTONDOWN;
        e.button.button=SDL_BUTTON_LEFT;
        e.button.x=stage==3?a.map.x+a.map.w/2:x;
        e.button.y=stage==3?a.map.y+a.map.h/2:y;
    }
    SDL_PushEvent(&e);
    if(stage>=3){e.type=SDL_MOUSEBUTTONUP;SDL_PushEvent(&e);}
    stage++;when=SDL_GetTicks()+180;
}
