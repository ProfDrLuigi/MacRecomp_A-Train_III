// Composite custom pointers in window coordinates, above the map and every
// panel. A Metal frame keeps its pointer even if AppKit hides the native one.
static SDL_Texture *cursor_texture;
static int cursor_height,cursor_rail,cursor_density,cursor_dirty;
static float cursor_width,cursor_canvas,cursor_hot_x,cursor_hot_y;

static void native_cursor(void){
    if(SDL_ShowCursor(SDL_QUERY)!=SDL_ENABLE)SDL_ShowCursor(SDL_ENABLE);
}
static void reset_cursor(void){
    native_cursor();
    if(!cursor_texture)return;
    SDL_DestroyTexture(cursor_texture);
    cursor_texture=NULL;
    cursor_dirty=1;
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[cursor] system\n");
}

// Distances in a 26 by 38 design grid. Keep the outline continuous
// and the sleepers perpendicular to the shaft at fractional UI scales.
static uint32_t cursor_pixel(double x,double y){
    const uint32_t ink=0xff00232b,cream=0xfffff5cc,gold=0xffffca0a;
    double along=(x-12)*.48+(y-21)*.877,across=fabs((x-12)*.877-(y-21)*.48);
    double slope=(y-.91*x+1.6)*.74,base=fmax(22-y,29-y-.65*x);
    double head=fmin(fmin(x,slope),fmin(base,25-x));
    double shaft=fmin(6.1-across,fmin(along+5,15-along));
    double edge=fmax(head,shaft);
    if(edge<0)return 0;
    if(edge<.85)return cream;
    if(fmin(x,slope)<3)return ink;
    if(across<4.2&&along>.5&&along<13.5){
        if(fabs(remainder(along-3.5,4))<.83)return gold;
        if(fabs(across-2.65)<.78)return cream;
        return ink;
    }
    if(head<3&&!(along<=.5&&across<3.45))return ink;
    if((x<4.6&&y<14)||slope<4.6)return cream;
    if(base<4.6&&x<10)return 0xffe68200;
    return gold;
}
static SDL_Surface *railway_surface(int h){
    int w=(int)ceil(h*26./38.);
    SDL_Surface *surface=SDL_CreateRGBSurfaceWithFormat(0,w,h,32,SDL_PIXELFORMAT_ARGB8888);
    if(!surface)return NULL;
    for(int y=0;y<h;y++){
        uint32_t *line=(uint32_t *)((uint8_t *)surface->pixels+y*surface->pitch);
        for(int x=0;x<w;x++){
            line[x]=cursor_pixel((x+.5)*38./h,(y+.5)*38./h);
        }
    }
    return surface;
}
static void update_cursor(void){
    if(!win||!ren)return;
    int pixels=0;
    SDL_GetWindowSizeInPixels(win,&pixels,NULL);
    int density=pixels>window_width?2:1;
    // A Retina display in an exclusive mode may report a 1:1 framebuffer.
    // The title and scenario chooser always use the larger arrow.
    if(game_presentation&&!rail_cursor&&density==1&&!fullscreen_selected&&window_height<=1200){
        reset_cursor();return;
    }
    int h=rail_cursor?SDL_clamp((int)lround(16*ui_scale*panel_percent/100.),28,96):
                      SDL_clamp((int)lround(22*ui_scale*panel_percent/100.),38,132);
    if(cursor_texture&&cursor_height==h&&cursor_rail==rail_cursor&&cursor_density==density)return;
    int hot_x=0,hot_y=0,visible=h*density;
    SDL_Surface *surface=NULL;
    if(rail_cursor)surface=railway_surface(visible);
#ifdef __APPLE__
    else{
        extern SDL_Surface *plat_arrow_surface(int,int *,int *,int *);
        surface=plat_arrow_surface(h*density,&hot_x,&hot_y,&visible);
    }
#endif
    if(!surface){reset_cursor();return;}
    SDL_Texture *next=SDL_CreateTextureFromSurface(ren,surface);
    // AppKit includes transparent padding and the shadow in the image size.
    // Fit only the solid arrow to the target, transforming its hotspot too.
    float scale=(float)h/visible;
    cursor_width=surface->w*scale;cursor_canvas=surface->h*scale;
    cursor_hot_x=hot_x*scale;cursor_hot_y=hot_y*scale;
    SDL_FreeSurface(surface);
    if(!next){reset_cursor();return;}
    SDL_SetTextureBlendMode(next,SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(next,SDL_ScaleModeLinear);
    if(cursor_texture)SDL_DestroyTexture(cursor_texture);
    cursor_texture=next;cursor_height=h;cursor_rail=rail_cursor;cursor_density=density;
    cursor_dirty=1;
    if(getenv("MR_VIEW_TRACE"))fprintf(stderr,"[cursor] %s %dx%d hotspot=%d,%d size=%d density=%d\n",
        rail_cursor?"railway":"system-scaled",(int)ceilf(cursor_width),(int)lroundf(cursor_canvas),
        (int)lroundf(cursor_hot_x),(int)lroundf(cursor_hot_y),h,density);
}

static void cursor_event(const SDL_Event *e){
    if(e->type==SDL_MOUSEMOTION&&cursor_texture)cursor_dirty=1;
    if(e->type!=SDL_WINDOWEVENT)return;
    switch(e->window.event){
    case SDL_WINDOWEVENT_LEAVE:case SDL_WINDOWEVENT_FOCUS_LOST:
    case SDL_WINDOWEVENT_MINIMIZED:case SDL_WINDOWEVENT_HIDDEN:
        native_cursor();
        cursor_dirty=1;
        break;
    case SDL_WINDOWEVENT_SHOWN:case SDL_WINDOWEVENT_ENTER:
    case SDL_WINDOWEVENT_FOCUS_GAINED:case SDL_WINDOWEVENT_RESTORED:
        update_cursor();
        cursor_dirty=1;
        break;
    }
}
// Sample the current location just before presentation. During a costly
// frame the last queued motion event can already be a frame behind.
static void window_pointer(int *x,int *y){
    int wx,wy;
    SDL_GetWindowPosition(win,&wx,&wy);
    SDL_GetGlobalMouseState(x,y);
    *x-=wx;*y-=wy;
}
static void draw_cursor(void){
    cursor_dirty=0;
    if(cursor_texture&&SDL_GetMouseFocus()==win&&SDL_GetKeyboardFocus()==win){
        int x,y;
        window_pointer(&x,&y);
        if(x>=0&&y>=0&&x<window_width&&y<window_height){
            SDL_FRect dst={x-cursor_hot_x,y-cursor_hot_y,cursor_width,cursor_canvas};
            if(SDL_RenderCopyF(ren,cursor_texture,NULL,&dst)==0){
                // Only hide the OS arrow once there is a visible replacement.
                if(SDL_ShowCursor(SDL_QUERY)==SDL_ENABLE)SDL_ShowCursor(SDL_DISABLE);
                return;
            }
        }
    }
    native_cursor();
}
