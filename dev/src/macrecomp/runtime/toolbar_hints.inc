// Use the painted hit regions for small buttons as well as for the tool grid.
// Hovering never sends an event to the simulated Macintosh.
enum { TIP_DOZE=23,TIP_OWNER,TIP_OUT,TIP_IN,TIP_TURN,TIP_SLOW,TIP_FAST,TIP_GRIP,TIP_GEAR };
static int hint_item=-1;
static int hint_at(SDL_Rect body,int x,int y,SDL_Rect *target){
    if(inside_rect((*target=toolbar_grip(body)),x,y))return TIP_GRIP;
    if(!inside_rect(body,x,y))return -1;
    for(int i=0;i<23;i++){
        *target=toolbar_item(body,i);
        if(inside_rect(*target,x,y))return i;
    }
    if(!mr_editor_mode){
        *target=gear_region(body);
        if(inside_rect(*target,x,y))return TIP_GEAR;
        for(int i=0;i<2;i++){
            *target=site_button(body,i);
            if(inside_rect(*target,x,y))return TIP_DOZE+i;
            *target=speed_button(speed_region(body),i);
            if(inside_rect(*target,x,y))return TIP_SLOW+i;
        }
    }
    *target=turn_region(body);
    if(inside_rect(*target,x,y))return TIP_TURN;
    *target=zoom_region(body);
    if(inside_rect(*target,x,y)){
        int step=zoom_delta(*target,x);
        if(step)return step>0?TIP_IN:TIP_OUT;
    }
    return -1;
}
static const char *hint_text(int i){
    static const char *const tools[]={
        "Tracks","Train Station","Place Trains","Schedule Trains","Rolling Stock Market","Help",
        "Factory","Ski Resort","Commercial","Stadium","Hotel","Lease Building","Golf Course",
        "Apartments","Amusement Park","Real Estate","Railroad Operation","Balance Sheet",
        "Subsidiaries","Urban Growth","Stock Market","Bank","Satellite"};
    static const char *const commands[][4]={
        {"Bulldozer: remove owned objects","Bulldozer: Eigentum entfernen","Bulldozer : retirer vos biens","Buld\227cer: retirar bienes propios"},
        {"Show my properties","Eigenen Besitz anzeigen","Afficher mes propri\216t\216s","Mostrar mis propiedades"},
        {"Zoom out","Herauszoomen","Zoom arri\217re","Alejar"},
        {"Zoom in","Heranzoomen","Zoom avant","Acercar"},
        {"Rotate map","Karte drehen","Tourner la carte","Girar mapa"},
        {"Slow down","Spiel verlangsamen","Ralentir le jeu","Ralentizar el juego"},
        {"Speed up","Spiel beschleunigen","Acc\216l\216rer le jeu","Acelerar el juego"},
        {"Move toolbar","Werkzeugleiste verschieben","D\216placer la barre d\325outils","Mover barra de herramientas"},
        {"Preferences","Einstellungen","Pr\216f\216rences","Preferencias"}
    };
    static const char *const hide[]={"Hide my properties","Eigenen Besitz ausblenden","Masquer mes propri\216t\216s","Ocultar mis propiedades"};
    static const char *const market[]={"Buy or sell trains","Z\237ge kaufen oder verkaufen","Acheter ou vendre des trains","Comprar o vender trenes"};
    if(i==TIP_OWNER&&show_properties)return ui_choice(hide);
    if(i>=TIP_DOZE)return ui_choice(commands[i-TIP_DOZE]);
    if(i==4)return ui_choice(market);
    if(mr_editor_mode&&i>=16)return sat_string(editor_tools[i-16]);
    return sat_string(tools[i]);
}
static void draw_toolbar_hint(uint32_t now,const MRWindowOverlay *windows,int n){
    static uint32_t entered;
    SDL_Rect src,body,target;
    int x,y;
    const char *test=getenv("MR_TEST_HIDDEN_WINDOW")?getenv("MR_TEST_TOOLTIP"):NULL;
    if(paused||!modern_toolbar()||modal_pan||!mr_can_pan()||toolbar_drag||right_pressed||
       sat_drag||!toolbar_rect(&src,&body))goto clear;
    if(test){
        if(sscanf(test,"%d,%d",&x,&y)!=2)goto clear;
    }else if(SDL_GetMouseFocus()!=win||SDL_GetKeyboardFocus()!=win||SDL_GetMouseState(&x,&y))goto clear;
    int item=hint_at(body,x,y,&target);
    if(item<0)goto clear;
    for(int i=0;i<n;i++){
        SDL_Rect area;
        if(overlay_rects(windows+i,&src,&area)&&inside_rect(area,x,y))goto clear;
    }
    if(item!=hint_item){hint_item=item;entered=now;}
    if(now-entered<450)return;
    const char *text=hint_text(item);
    int h=(int)fmax(24,toolbar_bottom?body.h*.26:body.w*.25),gap=h/5;
    int left=body.x,right=window_width-body.x-body.w;
    int w=(int)fmin((toolbar_bottom?window_width:fmax(left,right))-2*gap,h*(1.15+.27*mr_text_columns(text)));
    if(w<2*h)return;
    int top=(int)(20*ui_scale)+gap;
    int y0=(int)fmax(top,fmin(target.y+(target.h-h)/2,window_height-h-gap));
    int x0=right>=w+2*gap?body.x+body.w+gap:body.x-gap-w;
    if(toolbar_bottom){
        x0=SDL_clamp(target.x+(target.w-w)/2,gap,window_width-gap-w);
        y0=body.y-gap-h;
    }
    SDL_Rect box={x0,y0,w,h};
    well(box,TEAL);
    sat_caption(inset(box,h/5),text,MR_TEXT_CENTER,CREAM);
    return;
clear:
    hint_item=-1;
}
