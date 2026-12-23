typedef struct { SDL_Rect outer,title,map,list,grip,list_src,ride; } SatLayout;
static int sat_width,sat_drag,sat_dx,sat_dy,sat_anchor;
static SDL_Texture *sat_land;
static int sat_layout(const MRWindowOverlay *o,SatLayout *a){
    if(!o->satellite||!mr_houses_enabled||!game_presentation)return 0;
    int top=(int)(20*ui_scale)+12,pad=12,header=(int)(22*ui_scale+.5);
    int left=window_width/8;
    SDL_Rect src,body;
    if(!toolbar_bottom&&toolbar_rect(&src,&body)&&body.x<window_width/4)left=body.x+body.w+14;
    int h=map_floor()-top-header-3*pad;
    int list_height=mr_editor_mode?179:164;
    int list=(int)fmin(142*ui_scale,fmin(h*142./(list_height+24),window_width*.29));
    if(window_width-left-list-4*pad<200)left=pad;
    int limit=(int)fmin(window_width-left-list-4*pad,h*128./112);
    if(limit<80||list<50)return 0;
    int width=sat_width?sat_width:(int)(window_height*.60);
    width=(int)fmin(limit,fmax(fmin(200*ui_scale,limit),width));
    int mh=(width*112+64)/128,lh=list*list_height/142;
    int rh=list*24/142;
    int height=mh>lh+rh?mh:lh+rh;
    a->outer=(SDL_Rect){left,top,width+list+3*pad,height+header+3*pad};
    a->title=(SDL_Rect){left,top,a->outer.w,header};
    a->map=(SDL_Rect){left+pad,top+header+pad,width,mh};
    a->list=(SDL_Rect){left+width+2*pad,top+header+pad,list,lh};
    a->ride=(SDL_Rect){a->list.x,a->list.y+lh+2,list,rh-2};
    a->list_src=(SDL_Rect){o->box.left,o->box.top+138,142,list_height};
    int edge=(int)(12*ui_scale);
    a->grip=(SDL_Rect){left+a->outer.w-edge,top+a->outer.h-edge,edge,edge};
    return 1;
}
static int front_sat(SatLayout *a){
    MRWindowOverlay overlays[32];
    int n=mr_window_overlays(overlays,32);
    return n&&sat_layout(&overlays[n-1],a);
}
static int sat_mouse(SDL_Rect source,SatLayout *a,int *x,int *y){
    if(!inside_rect(a->outer,*x,*y))return 0;
    if(map_coordinates(a->list_src,a->list,x,y))return 1;
    if(map_coordinates((SDL_Rect){source.x+7,source.y+22,128,110},a->map,x,y))return 1;
    *x=*y=-1;return 1;
}
