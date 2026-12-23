// A tracked dozer in the button's own coordinate system. Draw solid
// shapes so the cab and blade stay legible at every toolbar scale.
static void site_part(SDL_Rect b,int x,int y,int w,int h,int r,unsigned top,unsigned bottom){
    SDL_Rect part=project_art((SDL_Rect){0,0,250,124},b,(Rect){y,x,y+h,x+w});
    bevel(part,r*b.w/250,top,bottom);
}
// Both glyphs are centred in a 250 x 124 canvas with blank side margins.
static SDL_Rect site_glyph(SDL_Rect box){
    if(!toolbar_bottom)return box;
    double scale=fmin(box.w/214.,box.h/124.);
    int w=(int)lround(250*scale),h=(int)lround(124*scale);
    return (SDL_Rect){box.x+(box.w-w)/2,box.y+(box.h-h)/2,w,h};
}
static void draw_dozer(SDL_Rect b){
    well(b,dozer_active?PRIMARY:PAPER);
    b=site_glyph(b);
    unsigned ink=0xff112335,yellow=0xffffd539,orange=0xffed8106;
    site_part(b,58,10,64,57,6,ink,ink);
    site_part(b,65,19,50,37,4,0xff85eaff,0xff1a5489);
    site_part(b,89,18,6,38,0,ink,ink);
    site_part(b,51,9,76,11,4,ink,ink);
    site_part(b,56,11,66,5,1,yellow,orange);
    site_part(b,137,27,9,29,1,ink,ink);
    site_part(b,134,25,14,9,1,0xff59687a,ink);
    site_part(b,43,48,121,37,7,ink,ink);
    site_part(b,49,54,109,23,4,yellow,orange);
    for(int i=0;i<3;i++)site_part(b,126+i*9,58,5,13,1,ink,ink);
    site_part(b,40,71,122,39,17,ink,ink);
    site_part(b,48,77,105,26,12,0xff848d9a,0xff353846);
    for(int i=0;i<4;i++){
        site_part(b,54+i*25,80,20,20,9,ink,ink);
        site_part(b,59+i*25,85,10,10,4,yellow,orange);
    }
    site_part(b,146,78,43,12,2,ink,ink);
    site_part(b,170,46,22,60,4,ink,ink);
    site_part(b,175,50,12,52,3,yellow,orange);
    site_part(b,169,95,41,16,5,ink,ink);
    site_part(b,174,99,31,7,2,0xffe6f4ff,0xff738394);
}

// A small house with a green ownership seal, in the same 250 x 124
// coordinate system as the dozer. Keep the seal legible at 100%.
static void site_polygon(SDL_Rect b,uint32_t color,const int points[][2],int n){
    SDL_Vertex vertices[6];
    static const int triangles[]={0,1,2,0,2,3,0,3,4,0,4,5};
    for(int i=0;i<n;i++){
        float x=b.x+b.w*points[i][0]/250.f,y=b.y+b.h*points[i][1]/124.f;
        vertices[i]=(SDL_Vertex){{x,y},panel_color(color),{0,0}};
    }
    SDL_RenderGeometry(ren,NULL,vertices,n,triangles,3*(n-2));
}
static void draw_properties_button(SDL_Rect b){
    well(b,show_properties?PRIMARY:PAPER);
    b=site_glyph(b);
    const uint32_t ink=0xff112335;
    // Lawn, chimney, shaded facade, blue windows and tiled roof.
    site_part(b,46,89,145,17,8,ink,ink);
    site_part(b,51,93,135,8,4,0xffaff448,0xff379b28);
    site_part(b,132,16,22,32,1,ink,ink);
    site_part(b,137,21,12,22,1,0xffffbf63,0xffc15c29);
    site_polygon(b,ink,(const int[][2]){{61,50},{111,12},{161,50},{161,96},{61,96}},5);
    site_polygon(b,0xfffff2c4,(const int[][2]){{67,52},{111,22},{155,52},{155,90},{67,90}},5);
    site_part(b,97,57,28,37,2,ink,ink);
    site_part(b,102,62,18,28,1,0xffe4933e,0xff995127);
    for(int x=73;x<=130;x+=57){
        site_part(b,x,58,19,23,1,ink,ink);
        site_part(b,x+4,62,11,14,1,0xffabf6ff,0xff238bce);
    }
    site_polygon(b,ink,(const int[][2]){{111,28},{53,62},{43,48},{111,7},{179,48},{169,62}},6);
    site_polygon(b,0xffff6529,(const int[][2]){{111,22},{54,55},{50,50},{111,14},{172,50},{168,55}},6);
    site_part(b,145,52,61,61,17,ink,ink);
    site_part(b,151,58,49,49,14,0xff4ddb73,0xff047435);
    site_polygon(b,0xffffffff,(const int[][2]){{155,82},{162,75},{177,90},{170,97}},4);
    site_polygon(b,0xffffffff,(const int[][2]){{163,90},{189,65},{196,72},{170,97}},4);
}
