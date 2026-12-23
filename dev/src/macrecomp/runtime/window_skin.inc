/* Modern game windows. Coordinates in each layout refer to the original
 * window, never to the desktop. Every moved control registers its original
 * hit point. This keeps the simulation's modal tracking and state changes. */
enum { PAPER,PRIMARY,DISABLED,TEAL,HEADER };
/* First row below the 21-unit title bar, in unscaled window coordinates. */
enum { PANEL_TITLE_HEIGHT=21, PANEL_GAP=3, PANEL_CONTENT_TOP=PANEL_TITLE_HEIGHT+PANEL_GAP };
static SDL_Rect panel_title(SDL_Rect src,SDL_Rect dst){
    // Round the gap once. Deriving it from two independently rounded
    // heights made it change when the editor added an ownership row.
    int gap=(PANEL_GAP*dst.w+src.w/2)/src.w;
    dst.h=PANEL_CONTENT_TOP*dst.h/src.h-gap;
    return dst;
}
#define INK 0xff15383bU
#define CREAM 0xfffff1cbU
#define GOLD 0xffffca42U
#define RULE 0xffdfcfacU
typedef struct { SDL_Rect screen,guest; uint32_t owner; int action; } PanelHit;
static PanelHit panel_hits[512];
static unsigned hit_count;
static SDL_Rect inset(SDL_Rect a,int i){return (SDL_Rect){a.x+i,a.y+i,a.w-2*i,a.h-2*i};}
static SDL_Color panel_color(uint32_t c){return (SDL_Color){c>>16,c>>8,c,c>>24};}
static void bevel(SDL_Rect a,int r,uint32_t top,uint32_t bottom){
    if(a.w<1||a.h<1)return;
    r=(int)fmin(r,fmin(a.w,a.h)*.5);
    int x=a.x,y=a.y,w=a.w,h=a.h;
    int xy[8][2]={{r,0},{w-r,0},{w,r},{w,h-r},{w-r,h},{r,h},{0,h-r},{0,r}};
    static const int ix[]={0,1,2,0,2,3,0,3,4,0,4,5,0,5,6,0,6,7};
    SDL_Vertex v[8];SDL_Color c=panel_color(top),d=panel_color(bottom);
    for(int i=0;i<8;i++){
        float f=xy[i][1]/(float)h;
        v[i]=(SDL_Vertex){{x+xy[i][0],y+xy[i][1]},
            {c.r+(d.r-c.r)*f,c.g+(d.g-c.g)*f,c.b+(d.b-c.b)*f,c.a+(d.a-c.a)*f},{0,0}};
    }
    SDL_RenderGeometry(ren,NULL,v,8,ix,18);
}
static void well(SDL_Rect a,int style){
    static const unsigned tint[][3]={
        {0xfffffdf4,0xfffff9e6,0xffffedc4},{0xfffff5a1,0xffffdb36,0xffffac05},
        {0xff5d8885,0xff3d6364,0xff2e5054},{0xff5ccac1,0xff07565a,0xff003136},
        {0xfffff4c3,0xffffecab,0xffffd477}};
    int r=fmin(8,a.h*.19),s=(a.h>=36?2:1);
    bevel(a,r,0xff001e26,0xff00151d);
    bevel(inset(a,s),r-s,tint[style][0],style==PRIMARY?0xffaf6410:style==PAPER||style==HEADER?0xffc39955:0xff002933);
    bevel(inset(a,s+1),r-s-1,tint[style][1],tint[style][2]);
}
static SDL_Rect panel_close_box(SDL_Rect a){
    int side=a.h*3/5;
    return (SDL_Rect){a.x+a.w-side-a.h/4,a.y+(a.h-side)/2,side,side};
}
static void frame_panel(SDL_Rect outer,SDL_Rect title,const char *s,int icon,int close){
    int h=title.h,r=h*.25;
    SDL_Rect shadow=outer;shadow.y+=4;shadow.x+=2;
    bevel(shadow,r,0x39000c14,0x86000a14);
    bevel(outer,r,0xff031320,0xff00121c);
    bevel(inset(outer,2),r-1,0xff50e2dc,0xff00848b);
    bevel(inset(outer,4),r-2,0xff00242b,0xff001a27);
    bevel(inset(outer,5),r-3,0xff045354,0xff00323a);
    SDL_Rect rule={title.x+7,title.y+h-2,title.w-14,3};
    fill_menu_rect(rule,0xff553608);rule.h=2;fill_menu_rect(rule,GOLD);
    int mid=title.y+h/2;
    SDL_Rect bolt={title.x+h/3,mid-h/8,h/4,h/4};
    bevel(inset(bolt,-2),h,0xff052120,0xff00131b);
    bevel(bolt,h,0xfffffc76,0xffe68204);
    fill_menu_rect((SDL_Rect){bolt.x+bolt.w/4,bolt.y+1,bolt.w/2,bolt.h/4},0xffffffe3);
    int size=h*.57,tw=fmin(title.w-2*h-size,h*.32*strlen(s)+8),x=title.x+(title.w-tw-size)/2;
    if(tw>0){
        if(icon>=2000){
            SDL_Texture *tools=art_texture(2000);
            SDL_Rect from={49,1238+(icon-2000)*107,82,82},to={x,mid-size/2,size,size};
            if(tools)SDL_RenderCopy(ren,tools,&from,&to);
        }else if(icon>0){
            SDL_Texture *t=art_texture(icon);
            SDL_Rect to={x-size/8,mid-size/2,size*5/4,size};
            if(t)SDL_RenderCopy(ren,t,NULL,&to);
        }
        int gap=x-title.x-h-6;
        if(gap>8)for(int j=0;j<2;j++){
            SDL_Rect b={j?title.x+title.w-h-gap:title.x+h,mid,gap,1};
            fill_menu_rect(b,0xff00212b);b.y++;fill_menu_rect(b,0xff247171);
        }
        SDL_Rect label={x+(icon?size+3:size/2),mid-h/3+2,tw,2*h/3};
        sat_caption(label,s,MR_TEXT_CENTER,0xff00151a);label.y-=2;
        sat_caption(label,s,MR_TEXT_CENTER,CREAM);
    }
    if(close){
        SDL_Rect b=panel_close_box(title);well(b,TEAL);
        sat_caption(inset(b,2),"x",MR_TEXT_CENTER,CREAM);
    }
}
typedef struct {
    uint32_t owner;
    SDL_Rect src,dst;
    int count;
    MRInfoLabel *labels;
} Panel;
static SDL_Rect panel_box(const Panel *p,int x,int y,int w,int h){
    return project_art((SDL_Rect){0,0,p->src.w,p->src.h},p->dst,(Rect){y,x,y+h,x+w});
}
static void panel_hit(const Panel *p,SDL_Rect b,int x,int y,int w,int h){
    if(hit_count<sizeof panel_hits/sizeof *panel_hits)
        panel_hits[hit_count++]=(PanelHit){b,{p->src.x+x,p->src.y+y,w,h},p->owner,0};
}
static int panel_mouse(uint32_t owner,SDL_Rect dest,int *x,int *y){
    if(!inside_rect(dest,*x,*y))return 0;
    for(int i=(int)hit_count-1;i>=0;i--){
        PanelHit hit=panel_hits[i];
        if(!hit.action&&hit.owner==owner&&map_coordinates(hit.guest,hit.screen,x,y))return 1;
    }
    return 0;
}
static MRInfoLabel *at_label(const Panel *p,int x,int y,int end){
    for(int i=0;i<p->count;i++){
        MRInfoLabel *l=p->labels+i;Rect b=l->box;
        if(b.left>=x&&b.left<end&&abs(b.top-y)<=2)return l;
    }
    return NULL;
}
static void print_label(SDL_Rect box,MRInfoLabel *l,int align,uint32_t color){
    if(!l||box.w<2||box.h<2)return;
    if(l->paragraph){
        MRInfoLabel t=*l;t.argb=color;
        SDL_Texture *img=info_texture(&t,box.w*2,box.h*2);
        if(img)SDL_RenderCopy(ren,img,NULL,&box);
        return;
    }
    char str[256];int n=l->length;
    if(n<=0||n>255)return;
    memcpy(str,l->text,n);n=mr_localize_text(str,n);str[n]=0;
    for(int i=0;i<n;i++)if(str[i]==127)str[i]=' ';
    int number;char unit[16];
    if(current_language&&sscanf(str,"%d %15s",&number,unit)==2){
        const char *noun=!strcasecmp(unit,"cars")?"Cars":!strcasecmp(unit,"units")?"Units":NULL;
        if(noun)snprintf(str,sizeof str,"%d %s",number,sat_string(noun));
    }
    if(str[0]=='-'&&n>1&&color==INK)color=0xffad331e;
    sat_caption(box,str,align,color);
}
static void panel_button(const Panel *p,SDL_Rect box,MRInfoLabel *l,int primary){
    if(!l)return;
    int style=(l->argb!=0xff000000&&l->argb!=0xffffffff)?DISABLED:primary||l->background==0xffdd5511?PRIMARY:PAPER;
    well(box,style);
    SDL_Rect line=inset(box,box.h/9);line.x+=2;line.w-=4;
    uint32_t color=style==DISABLED?0xffd3e2d4:INK;
    if(p->src.w==140&&!strcmp(l->text,"New Dir."))
        sat_caption(line,current_language==1?"Richtung":current_language?sat_string("New Dir."):"Direction",MR_TEXT_CENTER,color);
    else print_label(line,l,MR_TEXT_CENTER,color);
    panel_hit(p,box,(l->box.left+l->box.right)/2,(l->box.top+l->box.bottom)/2,1,1);
}
static void panel_column(const Panel *p,int x,int y,int w,int h,int sx,int sy,int end,int align){
    print_label(panel_box(p,x,y,w,h),at_label(p,sx,sy,end),align,INK);
}
static void panel_rule(const Panel *p,int x,int y,int w){
    SDL_Rect line=panel_box(p,x,y,w,1);line.h=1;fill_menu_rect(line,RULE);
}
static void panel_table(const Panel *p,int x,int y,int w,int h){
    well(panel_box(p,x,y,w,h),PAPER);
}
static void panel_heading(const Panel *p,int x,int y,int w,int h){
    SDL_Rect a=inset(panel_box(p,x,y,w,h),2);bevel(a,4,0xffffecac,0xffffd375);
}
static int panel_pic(const Panel *p,int id,SDL_Rect dst){
    SDL_Texture *t=art_texture(id);if(!t)return 0;
    int count;const MRPicture *pics=mr_pictures(&count);
    for(int i=0;i<count;i++)if(pics[i].owner==p->owner&&pics[i].id==id){
        SDL_RenderCopy(ren,t,NULL,&dst);return 1;
    }
    return 0;
}
static void panel_registry(const Panel *p,int x,int y,int sx,int sy,int slots){
    panel_table(p,x,y,132,15+15*((slots+4)/5));panel_heading(p,x,y,132,14);
    sat_caption(panel_box(p,x+2,y,128,13),sat_string("Train Registry"),MR_TEXT_CENTER,INK);
    MRTrainRegistry registry={0};
    if(mr_editor_mode)registry=mr_train_registry();
    for(int k=0;k<slots;k++){
        int dx=k%5*26,dy=k/5*15;
        MRInfoLabel *number=at_label(p,sx+dx,sy+dy,sx+dx+26);
        SDL_Rect cell=panel_box(p,x+1+dx,y+14+dy,26,15);
        if(mr_editor_mode&&number){
            // The editor's market draws empty slots in the same ink as
            // occupied ones. Preserve the editor's availability colours.
            int style=registry.selected==(unsigned)k?PRIMARY:(registry.used&(1u<<k))?PAPER:DISABLED;
            well(cell,style);
            print_label(inset(cell,2),number,MR_TEXT_CENTER,style==DISABLED?0xffd3e2d4:INK);
            panel_hit(p,cell,sx+dx+13,sy+dy+4,1,1);
        }else panel_button(p,cell,number,0);
    }
}
static void panel_build(Panel *p,int pic){
    int w=p->src.w,h=p->src.h,btn=pic?w-120:6,bw=(w-btn-5)/2;
    // The editor adds an ownership row for buildings other than stations.
    // Station costs also move down in the editor's original control table.
    int controls=mr_editor_mode&&pic&&pic!=209?2:1;
    for(int row=0;row<controls;row++){
        int by=(pic?25:28)+20*row,top=PANEL_CONTENT_TOP+20*row;
        panel_button(p,panel_box(p,btn,top,bw,18),at_label(p,btn,by,btn+bw),0);
        panel_button(p,panel_box(p,btn+bw,top,bw,18),at_label(p,btn+bw,by,w),0);
    }
    int start=PANEL_CONTENT_TOP+20*controls,end=h-5;
    panel_table(p,btn,start,w-btn-5,end-start);
    int rows=w==130?2:1;
    for(int j=0;j<rows;j++){
        int y=start+(end-start)*(j+.5)/rows-7,sy=pic?(mr_editor_mode?68:51):rows==1?48:49+13*j;
        panel_column(p,btn+5,y,50,14,btn,sy,btn+22,0);
        panel_column(p,btn+55,y,w-btn-65,14,btn+22,sy,w,2);
    }
    if(!pic)return;
    int count;const MRPicture *list=mr_pictures(&count);
    SDL_Texture *texture=art_texture(pic);
    if(!texture)return;
    for(int i=0;i<count;i++){
        const MRPicture *q=list+i;if(q->owner!=p->owner||q->id!=pic)continue;
        Rect b,r=q->dest;if(!rect_sect(&q->visible,&r,&b))continue;
        int x=b.left-p->src.x,y=b.top-p->src.y,tw=b.right-b.left,th=b.bottom-b.top;
        int extra=pic==202?18:0;
        SDL_Rect cell=panel_box(p,x-2,y-1,tw+extra+4,th+3);
        well(cell,original_orange(b)?PRIMARY:PAPER);
        SDL_Rect src=project_art((SDL_Rect){r.left,r.top,r.right-r.left,r.bottom-r.top},
            (SDL_Rect){0,0,art[pic].w,art[pic].h},b);
        src=preview_source(pic,src);
        SDL_Rect artbox=panel_box(p,x,y+1,tw,th-1);
        SDL_RenderCopy(ren,texture,&src,&artbox);
        panel_hit(p,cell,x+tw/2,y+th/2,1,1);
        if(extra){
            panel_column(p,x+tw,y+6,17,12,x+tw,y+8,x+tw+17,1);
            panel_rule(p,x+tw,y+19,16);
            panel_column(p,x+tw,y+21,17,12,x+tw,y+23,x+tw+17,1);
        }
    }
}
static void panel_help(Panel *p){
    int count;const MRPicture *list=mr_pictures(&count);
    for(int i=0;i<count;i++){
        const MRPicture *q=list+i;if(q->owner!=p->owner)continue;
        Rect b=q->dest;int x=b.left-p->src.x,y=b.top-p->src.y;
        SDL_Texture *t=art_texture(q->id);if(!t)continue;
        if(q->id>=150&&q->id<=165){
            SDL_Rect cell=panel_box(p,x<30?6:48,24+((y-24)/21)*21,42,21);
            well(cell,original_orange(b)?PRIMARY:PAPER);
            SDL_Rect d=inset(cell,cell.h/9);d.x+=(d.w-d.h*4/3)/2;d.w=d.h*4/3;
            SDL_RenderCopy(ren,t,NULL,&d);
            panel_hit(p,cell,x+11,y+8,1,1);
        }else if(q->id>=1000&&q->id<1230){
            panel_table(p,95,24,80,70);
            SDL_Rect d=inset(panel_box(p,95,24,80,70),4);SDL_RenderCopy(ren,t,NULL,&d);
        }
    }
    for(int j=0;j<7;j++)panel_button(p,panel_box(p,6,193+14*j,84,14),at_label(p,0,203+13*j,70),0);
    sat_caption(panel_box(p,183,43,196,12),current_language==1?"DEIN BERATER":sat_string("Help"),0,GOLD);
    print_label(panel_box(p,183,57,197,18),at_label(p,110,56,380),0,CREAM);
    panel_table(p,95,99,295,169);
    for(int i=0;i<p->count;i++)if(p->labels[i].paragraph)
        print_label(panel_box(p,106,108,273,151),p->labels+i,0,INK);
    print_label(panel_box(p,98,275,191,14),at_label(p,100,253,390),0,CREAM);
    panel_button(p,panel_box(p,323,272,66,21),at_label(p,100,281,300),1);
}
static void panel_data(Panel *p,int x,int y,int w,int sx,int sy,int half,int rows){
    panel_table(p,x,y,w,rows*14+3);
    for(int i=0;i<rows;i++){
        if(i)panel_rule(p,x+2,y+1+i*14,w-4);
        panel_column(p,x+4,y+1+i*14,w/2+5,13,sx,sy+i*13,sx+20,0);
        panel_column(p,x+w/2+10,y+1+i*14,w/2-14,13,sx+20,sy+i*13,sx+half,2);
    }
}
static uint32_t panel_sample(Panel *,int,int);
static void schedule_cursor(Panel *p,SDL_Rect m){
    // The guest uses a white XOR crosshair for station/switch editing.
    // Sample several points on both axes to ignore the train square
    // and the cream tracks. The cursor is also visible while hovering.
    int u=-1,v=-1;
    for(int x=0;x<250;x++){
        int hits=0;
        for(int y=8;y<209;y+=19)hits+=panel_sample(p,153+x,44+y)==0xffffffff;
        if(hits>=6){u=x;break;}
    }
    for(int y=0;y<209;y++){
        int hits=0;
        for(int x=10;x<250;x+=21)hits+=panel_sample(p,153+x,44+y)==0xffffffff;
        if(hits>=6){v=y;break;}
    }
    if(u<0||v<0)return;
    int x=m.x+(u*2+1)*m.w/500,y=m.y+(v*2+1)*m.h/418;
    for(int k=1;k>=0;k--){
        uint32_t tint=k?0x9f002337:0xfffffbdb;
        fill_menu_rect((SDL_Rect){x-k,m.y,2*k+1,m.h},tint);
        fill_menu_rect((SDL_Rect){m.x,y-k,m.w,2*k+1},tint);
    }
}
// These three momentary controls are not latched like the stop times.
// Keep feedback visible across the guest's immediate enable/disable update.
static SDL_Rect schedule_actions[3];
static uint32_t schedule_owner,schedule_pressed_owner,schedule_until;
static int schedule_pressed=-1;
static void schedule_click(int x,int y){
    for(int i=0;i<3;i++)if(inside_rect(schedule_actions[i],x,y)){
        schedule_pressed=i;schedule_pressed_owner=schedule_owner;
        schedule_until=SDL_GetTicks()+165;presentation_pending=1;
        if(getenv("MR_PANEL_TRACE"))fprintf(stderr,"[schedule] press=%d\n",i);
        break;
    }
}
static void schedule_switch(Panel *p){
    // Use the live QuickDraw junction, including the break in the
    // unselected branch. The guest owns both the route and test run.
    SDL_Rect box=panel_box(p,25,156,94,69);
    well(box,TEAL);
    SDL_Rect src={35,170,75,54};
    panel_hit(p,box,src.x,src.y,src.w,src.h);
    int dots=0;
    for(int y=src.y;y<src.y+src.h;y++){
        for(int x=src.x;x<src.x+src.w;){
            if(panel_sample(p,x,y)!=0xffffffff){x++;continue;}
            int a=x++;
            while(x<src.x+src.w&&panel_sample(p,x,y)==0xffffffff)x++;
            dots+=x-a;
            SDL_Rect span=project_art((SDL_Rect){0,0,src.w,src.h},inset(box,4),
                (Rect){y-src.y,a-src.x,y-src.y+1,x-src.x});
            fill_menu_rect(span,GOLD);
        }
    }
    if(getenv("MR_PANEL_TRACE")){
        static int last=-1;
        if(last!=dots){
            last=dots;fprintf(stderr,"[schedule] route=%d origin=%d,%d\n",dots,p->src.x,p->src.y);
        }
    }
}
static void panel_schedule(Panel *p){
    panel_registry(p,6,25,7,40,25);
    int switches=at_label(p,0,159,140)==NULL&&at_label(p,0,234,140)!=NULL;
    schedule_owner=p->owner;
    if(switches)schedule_switch(p);
    for(int j=0;j<10;j++){
        int y=119+15*j+(j>=2?10:0);
        MRInfoLabel *l=at_label(p,0,y,140);
        SDL_Rect box=panel_box(p,6,y-3,132,15);
        if(switches&&j>=7&&l){
            if(l->argb==0xff000000||l->argb==0xffffffff)
                schedule_actions[j-7]=(SDL_Rect){p->src.x+l->box.left,p->src.y+l->box.top,
                    l->box.right-l->box.left,l->box.bottom-l->box.top};
            if(schedule_pressed_owner==p->owner&&schedule_pressed==j-7&&
               (int32_t)(schedule_until-SDL_GetTicks())>0){
                well(box,PRIMARY);print_label(inset(box,box.h/9),l,MR_TEXT_CENTER,INK);
                panel_hit(p,box,(l->box.left+l->box.right)/2,(l->box.top+l->box.bottom)/2,1,1);
                presentation_pending=1;
                continue;
            }
        }
        panel_button(p,box,l,0);
    }
    panel_table(p,143,25,272,16);
    sat_caption(panel_box(p,147,26,64,13),sat_string("Train"),0,INK);
    panel_column(p,211,26,33,13,210,29,258,2);
    panel_column(p,255,26,88,13,258,29,353,2);
    panel_column(p,346,26,64,13,353,30,422,2);
    // Original schedule uses a two-pixel grid. Its editable map starts
    // at (153,44) and is clipped by the inset frame. Keep its projection
    // independent of map rotation and the satellite's resize handle.
    SDL_Rect m=panel_box(p,144,43,270,211);
    well(inset(m,-3),TEAL);
    SDL_Rect guest={p->src.x+153,p->src.y+44,250,209};
    panel_hit(p,m,153,44,250,209);
    if(sat_terrain()){
        SDL_Rect cut={20,52,250*8,209*8};
        SDL_RenderCopy(ren,sat_land,&cut,&m);
        schedule_cursor(p,m);
        int active=-1;
        for(int i=0;i<p->count;i++){
            MRInfoLabel *l=p->labels+i;
            if(l->box.left<140&&l->box.top>=37&&l->box.top<110&&l->background==0xffdd5511)
                active=atoi(l->text)-1;
        }
        for(int i=0;i<(mr_editor_mode?27:25);i++){
            int u,v;if(!mr_satellite_train(i,&u,&v))continue;
            int x=m.x+((16*u+8-cut.x)*m.w)/cut.w;
            int y=m.y+((16*v+8-cut.y)*m.h)/cut.h;
            int r=fmax(2,m.w/100);
            if(!inside_rect(m,x,y))continue;
            SDL_Rect marker={x-r,y-r,2*r,2*r};
            if(i==active){
                SDL_Rect ring=inset(marker,-r);
                for(int k=0;k<4;k++){
                    SDL_SetRenderDrawColor(ren,k==0||k==3?0:255,k==0||k==3?35:249,k==0||k==3?48:191,255);
                    SDL_RenderDrawRect(ren,&ring);ring=inset(ring,1);
                }
            }
            fill_menu_rect(marker,0xff532720);fill_menu_rect(inset(marker,1),0xfff04b2b);
        }
    }else SDL_RenderCopy(ren,tex,&guest,&m);
    panel_data(p,143,256,135,140,261,135,2);
    panel_data(p,279,256,136,278,261,139,2);
    panel_button(p,panel_box(p,344,288,71,16),at_label(p,150,292,400),1);
}
static void panel_market(Panel *p){
    SDL_Texture *t=art_texture(149);
    for(int k=0;k<19;k++){
        int x=7+(k/7)*138,y=25+(k%7)*19;
        Rect b={p->src.y+y,p->src.x+x,p->src.y+y+18,p->src.x+x+137};
        SDL_Rect dst=panel_box(p,x,y,137,19);
        well(dst,original_orange(b)?PRIMARY:PAPER);
        panel_hit(p,dst,x+68,y+9,1,1);
        if(t){
            SDL_Rect crop=project_art((SDL_Rect){p->src.x+7,p->src.y+25,413,132},
                (SDL_Rect){0,0,art[149].w,art[149].h},b);
            SDL_Rect panel=inset(dst,3);SDL_RenderCopy(ren,t,&crop,&panel);
        }
    }
    panel_table(p,6,161,274,42);
    for(int i=220;i<=238;i++)if(panel_pic(p,i,inset(panel_box(p,6,161,274,42),4)))break;
    panel_data(p,6,206,137,6,212,137,4);
    panel_data(p,143,206,137,144,212,135,4);
    int extra=mr_editor_mode?15:0;
    for(int i=0;i<2;i++){
        int x=286+i*76;
        panel_button(p,panel_box(p,x,125,75,20),at_label(p,x,132,x+76),0);
        panel_button(p,panel_box(p,x,248+extra,75,18),at_label(p,x,254+extra,x+76),i);
    }
    panel_registry(p,295,152,299,169,mr_editor_mode?27:25);
}
static void panel_balance(Panel *p){
    panel_table(p,6,25,384,77);panel_heading(p,6,25,384,14);
    panel_column(p,12,25,90,13,10,28,125,0);
    sat_caption(panel_box(p,111,25,47,13),current_language==1?"Anzahl":"#",2,INK);
    panel_column(p,171,25,90,13,125,28,275,2);
    panel_column(p,270,25,114,13,275,28,396,2);
    for(int j=0;j<5;j++){
        int y=39+j*12,sy=39+j*12+(j==4?2:0);
        if(j==4)fill_menu_rect(inset(panel_box(p,7,y,382,14),2),0xffe6e9c8);
        else if(j)panel_rule(p,8,y,380);
        panel_column(p,12,y,102,12,6,sy,25,0);
        panel_column(p,116,y,42,12,25,sy,150,2);
        panel_column(p,162,y,99,12,150,sy,267,2);
        panel_column(p,270,y,114,12,267,sy,389,2);
    }
    for(int i=0;i<2;i++){
        int x=6+194*i,sx=10+198*i;
        panel_table(p,x,106,190,139);panel_heading(p,x,106,190,14);
        panel_column(p,x+5,106,180,13,sx,114,sx+40,0);
        for(int j=0;j<10;j++){
            int y=120+12*j,sy=126+12*j+(j>=7?2:0)+(j>=8?1:0);
            if(j==7)fill_menu_rect(inset(panel_box(p,x+1,y,188,12),1),0xffe5e9c6);
            else if(j)panel_rule(p,x+2,y,186);
            panel_column(p,x+5,y,113,12,sx,sy,sx+12,0);
            panel_column(p,x+120,y,65,12,sx+12,sy,sx+184,2);
        }
    }
    panel_button(p,panel_box(p,327,249,62,21),at_label(p,100,257,310),1);
}
static uint32_t panel_sample(Panel *p,int x,int y){
    if((unsigned)x>=p->src.w||(unsigned)y>=p->src.h)return 0;
    return composed[(p->src.y+y)*QD_W+p->src.x+x];
}
static void panel_chart(Panel *p,SDL_Rect chart,int sx,int sy,int columns,int height){
    // Read the live graph only, not the surrounding legacy axes or labels.
    for(int k=0;k<5;k++)fill_menu_rect((SDL_Rect){chart.x,chart.y+k*chart.h/4,chart.w,1},RULE);
    for(int i=0;i<columns;i++){
        int y=0;
        for(;y<height;y++){
            unsigned c=panel_sample(p,sx+4*i,sy+y);
            if(c==0xff000000||c==0xffdd5511||c==0xff5544ff)break;
        }
        int top=chart.y+y*chart.h/height;
        int left=chart.x+chart.w*i/columns,right=chart.x+chart.w*(i+1)/columns;
        if(y<height-1)bevel((SDL_Rect){left+1,top,right-left-2,chart.y+chart.h-top},1,
                            i==columns-1?0xffffca23:0xff008880,i==columns-1?0xffe78617:0xff004450);
    }
}
// Draw the same ranges in the free space below the modern list and
// above the original one. Keep hit areas in window coordinates.
static uint32_t market_owner;
static SDL_Rect market_ranges[3];
static void draw_stock_pages(uint32_t owner,SDL_Rect src,SDL_Rect dst,int modern){
    int selected=mr_stock_page(owner);
    if(selected<0)return;
    market_owner=owner;
    Panel p={.src=src,.dst=dst};
    if(!modern){
        int row=mr_selected_stock(owner);
        char name[256];
        if(row>=0&&mr_game_string(1+row,name))
            sat_caption(panel_box(&p,320,205,98,14),name,MR_TEXT_CENTER,0xff000000);
    }
    for(int i=0;i<3;i++){
        SDL_Rect b=modern?panel_box(&p,152+i*61,198,59,20):panel_box(&p,158+i*82,66,79,15);
        market_ranges[i]=b;
        if(modern)well(b,i==selected?PRIMARY:TEAL);
        else{
            fill_menu_rect(b,0xff333322);
            fill_menu_rect(inset(b,1),i==selected?0xffdd5511:0xffccccaa);
        }
        char caption[16];
        snprintf(caption,sizeof caption,"%d - %d",1+8*i,8+8*i);
        sat_caption(inset(b,b.h/8),caption,MR_TEXT_CENTER,modern?(i==selected?INK:CREAM):0xff000000);
    }
}
static int stock_page_click(int x,int y){
    Rect popup;
    if(!market_owner||mr_stock_page(market_owner)<0||mr_menu_popup_bounds(&popup))return 0;
    for(int i=0;i<3;i++)if(inside_rect(market_ranges[i],x,y)){
        mr_request_stock_page(market_owner,i);
        return 1;
    }
    return 0;
}
static int64_t order_amount(const MRInfoLabel *l){
    int64_t value=0;
    for(int i=0;l&&i<l->length;i++){
        unsigned ch=(unsigned char)l->text[i];
        if(ch>='0'&&ch<='9'&&value<=INT32_MAX)value=10*value+ch-'0';
    }
    return value;
}
static void panel_order(Panel *p){
    static const char *names[][4]={
        {"Shares","Order value","Fee","Total"},{"St\237ckzahl","Kurswert","Geb\237hr","Gesamt"},
        {"Quantit\216","Montant","Frais","Total"},{"Cantidad","Importe","Comisi\227n","Total"}};
    panel_table(p,6,24,183,68);panel_heading(p,6,24,183,16);
    panel_column(p,10,25,175,14,0,27,190,1);
    int64_t sum=0;
    for(int j=0;j<4;j++){
        int y=40+12*j;
        if(j==3)fill_menu_rect(inset(panel_box(p,7,y,181,15),2),0xffe6e9c8);
        else if(j)panel_rule(p,8,y,179);
        sat_caption(panel_box(p,12,y,84,12),current_language<MR_JA?names[current_language][j]:ui_word(names[0][j]),0,INK);
        SDL_Rect right=panel_box(p,96,y,86,12);
        if(j<3){
            MRInfoLabel *v=at_label(p,74,43+14*j,188);
            print_label(right,v,2,INK);
            if(j)sum+=order_amount(v);
        }else{
            char amount[32];format_funds(amount,sum);
            sat_caption(right,amount,2,sum>(int32_t)m68k_r32(0xfaa10)?0xffad331e:INK);
        }
    }
    panel_button(p,panel_box(p,6,95,31,19),at_label(p,100,110,150),0);
    for(int j=0;j<3;j++)
        panel_button(p,panel_box(p,40+39*j,95,37,19),at_label(p,30+45*j,94,75+45*j),0);
    panel_button(p,panel_box(p,158,95,31,19),at_label(p,50,110,100),0);
    panel_button(p,panel_box(p,6,118,89,20),at_label(p,0,128,100),0);
    panel_button(p,panel_box(p,100,118,89,20),at_label(p,100,128,190),1);
}
static void panel_portfolio(Panel *p){
    static const char *head[][4]={
        {"Stock","Shares","Cost","Value"},{"Aktie","St\237ck","Kaufpreis","Marktwert"},
        {"Action","Qt\216","Achat","Valeur"},{"Acci\227n","Cant.","Compra","Valor"}};
    const int x[]={11,110,147,211,269},sx[]={0,110,170,223,277};
    int selected=mr_selected_stock(p->owner);
    panel_table(p,6,25,268,139);panel_heading(p,6,25,268,17);
    for(int j=0;j<4;j++)
        sat_caption(panel_box(p,x[j],26,x[j+1]-x[j]-2,14),current_language<MR_JA?head[current_language][j]:ui_word(head[0][j]),j?2:0,INK);
    for(int i=0;i<9;i++){
        int y=42+i*13,sy=i==8?157:50+i*13;
        if(i==8)fill_menu_rect(inset(panel_box(p,7,y,266,17),2),0xffe6e9c8);
        else if(i==selected)fill_menu_rect(panel_box(p,8,y,264,13),GOLD);
        else if(i)panel_rule(p,8,y,264);
        for(int j=0;j<4;j++)panel_column(p,x[j],y,x[j+1]-x[j]-2,13,sx[j],sy,sx[j+1],j?2:0);
        if(i<8)panel_hit(p,panel_box(p,8,y,264,13),10,sy+4,1,1);
    }
    panel_button(p,panel_box(p,6,167,130,20),at_label(p,0,176,129),0);
    panel_button(p,panel_box(p,144,167,130,20),at_label(p,129,176,275),1);
}
static void panel_stocks(Panel *p){
    panel_table(p,6,25,142,193);panel_heading(p,6,25,142,17);
    int selected=mr_selected_stock(p->owner),page=mr_stock_page(p->owner);
    char stock[256];
    if(selected>=0&&mr_game_string(1+selected,stock)){
        static const char *weeks[]={"30 weeks","30 Wochen","30 semaines","30 semanas"};
        char caption[64];
        snprintf(caption,sizeof caption,current_language<MR_JA?"%.23s \341 %s":"%.23s - %s",stock,ui_choice(weeks));
        sat_caption(panel_box(p,10,26,134,14),caption,MR_TEXT_CENTER,INK);
    }else panel_column(p,10,26,134,14,30,26,155,1);
    // Keep the live share-price history, including its non-linear
    // tick marks, in sync with the guest's selected stock.
    SDL_Rect chart=panel_box(p,30,46,114,165);
    SDL_Rect graph={p->src.x+30,p->src.y+36,121,170};
    SDL_RenderCopy(ren,tex,&graph,&chart);
    for(int k=0;k<3;k++)panel_column(p,8,46+74*k,21,13,0,41+76*k,30,2);
    for(int k=0;k<2;k++){
        panel_button(p,panel_box(p,152,25+23*k,91,22),at_label(p,181,28+22*k,260),0);
        panel_table(p,247,25+23*k,170,22);
        panel_column(p,252,29+23*k,85,14,260,31+22*k,350,0);
        panel_column(p,338,29+23*k,74,14,350,29+22*k,415,2);
    }
    panel_table(p,152,74,265,121);panel_heading(p,152,74,265,16);
    for(int k=0;k<3;k++){
        int x=(int[]){157,293,360}[k],w=(int[]){133,64,52}[k];
        panel_column(p,x,75,w,14,(int[]){152,258,345}[k],84,(int[]){258,345,410}[k],k?2:0);
    }
    for(int k=0;k<8;k++){
        int y=90+13*k,sy=98+13*k;
        MRInfoLabel *company=at_label(p,153,sy,235);
        if(page>=0&&selected==8*page+k)
            fill_menu_rect(panel_box(p,154,y,261,13),GOLD);
        else if(k)panel_rule(p,154,y,261);
        print_label(panel_box(p,157,y,143,13),company,0,INK);
        panel_column(p,302,y,55,13,273,sy,342,2);
        panel_column(p,360,y,52,13,342,sy,406,2);
        panel_hit(p,panel_box(p,153,y,263,13),160,sy+3,1,1);
    }
    panel_button(p,panel_box(p,344,198,73,20),at_label(p,210,208,355),1);
}
static void panel_rail(Panel *p){
    static const char *periods[4][4]={
        {"Period","Today","This month","This year"},{"Zeitraum","Heute","Dieser Monat","Dieses Jahr"},
        {"P\216riode","Aujourd'hui","Ce mois","Cette ann\216e"},{"Periodo","Hoy","Este mes","Este a\226o"}};
    panel_table(p,6,26,118,123);panel_heading(p,6,26,118,18);
    sat_caption(panel_box(p,12,28,106,13),current_language==1?"Verlauf":ui_word("Trend"),0,INK);
    panel_chart(p,panel_box(p,22,54,94,83),20,22,16,121);
    for(int i=0;i<4;i++){
        char s[2]={'3'-i,0};sat_caption(panel_box(p,11,48+i*28,9,12),s,2,INK);
    }
    const int left[]={88,242,344,450};
    for(int i=0;i<3;i++){
        int x=129+i*106;
        well(panel_box(p,x,26,104,23),TEAL);
        print_label(panel_box(p,x+4,30,42,14),at_label(p,left[i],45,left[i]+25),0,CREAM);
        print_label(panel_box(p,x+47,30,52,14),at_label(p,left[i]+25,43,left[i+1]),2,GOLD);
    }
    panel_table(p,129,53,315,65);panel_heading(p,129,53,315,16);
    for(int j=0;j<4;j++){
        int y=54+j*16;
        sat_caption(panel_box(p,134,y,84,14),current_language<MR_JA?periods[current_language][j]:ui_word(periods[0][j]),0,INK);
        for(int i=0;i<3;i++){
            int x=220+74*i;
            if(j)panel_column(p,x,y,70,14,i?left[i]+25:166,60+(j-1)*13,left[i+1],2);
            else sat_caption(panel_box(p,x,y,70,14),sat_string((const char*[]){"Sales","Cost:","Profit/Loss:"}[i]),2,INK);
        }
        if(j>1)panel_rule(p,131,y-1,311);
    }
    panel_table(p,129,122,315,27);
    for(int j=0;j<4;j++){
        int sx=j<2?87:243,sy=j%2?119:106,x=134+j*77;
        panel_column(p,x,128,50,13,sx,sy,sx+10,0);
        panel_column(p,x+50,128,23,13,sx+10,sy,j<2?241:343,2);
    }
}
static void panel_growth(Panel *p){
    panel_table(p,6,25,180,136);panel_heading(p,6,25,180,18);
    sat_caption(panel_box(p,12,26,161,15),current_language==1?"Stadtstruktur":sat_string("Growth"),0,INK);
    panel_column(p,8,97,46,12,0,90,75,1);
    for(int k=0;k<3;k++){
        int sy=(int[]){29,84,141}[k],x=k==1?137:50,y=(int[]){45,90,141}[k];
        panel_column(p,x,y,k==1?46:90,10,k==1?150:70,sy,206,1);
        panel_column(p,x,y+10,k==1?46:90,10,k==1?150:70,sy+12,206,1);
    }
    SDL_Rect b=panel_box(p,55,66,81,73);
    int x=b.x+b.w/2,y=b.y+b.h/2;
    SDL_SetRenderDrawColor(ren,151,167,137,255);
    SDL_RenderDrawLine(ren,x,b.y,x,b.y+b.h);SDL_RenderDrawLine(ren,b.x,y,b.x+b.w,y);
    for(int k=1;k<=5;k++){
        int dx=b.w*k/10,dy=b.h*k/10;
        SDL_Point v[]={{x-dx,y},{x,y-dy},{x+dx,y},{x,y+dy},{x-dx,y}};
        SDL_RenderDrawLines(ren,v,5);
    }
    int ext[4]={1,1,1,1};
    for(int j=53;j<=133;j++)for(int i=68;i<149;i++)if(panel_sample(p,i,j)==0xffdd5511){
        if(108-i>ext[0])ext[0]=108-i;if(93-j>ext[1])ext[1]=93-j;
        if(i-108>ext[2])ext[2]=i-108;if(j-93>ext[3])ext[3]=j-93;
    }
    SDL_Point v[]={{x-ext[0]*b.w/80,y},{x,y-ext[1]*b.h/80},{x+ext[2]*b.w/80,y},{x,y+ext[3]*b.h/80},{x-ext[0]*b.w/80,y}};
    SDL_SetRenderDrawColor(ren,215,100,10,255);
    for(int j=0;j<3;j++){SDL_RenderDrawLines(ren,v,5);for(int i=0;i<5;i++)v[i].y++;}
    panel_table(p,190,25,135,136);panel_heading(p,190,25,135,18);
    sat_caption(panel_box(p,195,27,125,14),current_language==1?"Bev\232lkerungsverlauf":sat_string("Population"),0,INK);
    panel_chart(p,panel_box(p,214,55,104,82),235,56,18,89);
    for(int i=0;i<5;i++){
        char str[8];snprintf(str,sizeof str,"%d",20-5*i);
        sat_caption(panel_box(p,193,49+20*i,16,12),str,2,INK);
    }
    panel_column(p,212,142,102,13,220,151,312,2);
    panel_table(p,329,25,152,97);panel_heading(p,329,25,152,18);
    panel_column(p,334,27,142,14,310,42,487,0);
    for(int i=0;i<4;i++){
        int sy=(int[]){76,89,104,117}[i],y=46+i*18;
        if(i)panel_rule(p,331,y-2,148);
        panel_column(p,334,y,57,14,310,sy,345,0);
        panel_column(p,391,y,84,14,345,sy,487,2);
    }
    panel_button(p,panel_box(p,417,139,64,21),at_label(p,320,148,487),1);
}
static void panel_subs(Panel *p){
    well(panel_box(p,6,25,168,23),TEAL);
    print_label(panel_box(p,12,29,60,14),at_label(p,0,32,55),0,CREAM);
    print_label(panel_box(p,73,28,95,16),at_label(p,55,30,175),2,GOLD);
    panel_table(p,6,52,168,135);
    panel_hit(p,panel_box(p,6,53,168,126),6,59,168,126);
    panel_hit(p,panel_box(p,179,58,305,95),179,52,305,95);
    for(int j=0;j<9;j++){
        int y=54+14*j,sy=60+14*j;
        if(j)panel_rule(p,8,y-1,164);
        panel_column(p,12,y,92,13,6,sy,50,0);
        panel_column(p,106,y,18,13,60,sy,132,2);
        panel_column(p,125,y,20,13,132,sy,151,1);
        panel_column(p,146,y,20,13,151,sy,175,2);
    }
    panel_table(p,179,25,305,128);panel_heading(p,179,25,305,18);panel_heading(p,179,42,305,16);
    sat_caption(panel_box(p,185,26,272,14),sat_string("(This Term)"),0,INK);
    for(int i=0;i<4;i++)
        sat_caption(panel_box(p,184+i*74,43,70,13),sat_string((const char*[]){"Sales","Profit","Market Value","Commission"}[i]),i?2:0,INK);
    int data=0;
    for(int i=0;i<p->count;i++){
        MRInfoLabel *l=p->labels+i;Rect b=l->box;
        if(b.left<175||b.top<48||b.top>151)continue;
        print_label(panel_box(p,b.left,b.top+6,b.right-b.left+3,12),l,l->alignment,INK);data++;
    }
    if(!data){
        sat_caption(panel_box(p,184,98,295,15),current_language==1?"Keine Beteiligung ausgew\212hlt":sat_string("Subsidiaries"),1,INK);
    }
    for(int i=0;i<5;i++){
        int sx=(int[]){180,245,325,325,418}[i],sy=(int[]){167,167,160,174,167}[i];
        panel_button(p,panel_box(p,179+61*i,160,60,24),at_label(p,sx,sy,sx+55),i==4);
    }
}
static void panel_advisor(Panel *p,int portrait){
    int w=p->src.w,h=p->src.h;
    panel_table(p,6,24,76,h-30);panel_table(p,86,24,w-92,h-52);
    SDL_Rect d=inset(panel_box(p,6,24,76,h-30),4);
    int ht=fmin(d.w*7/8,d.h),wd=ht*8/7;
    fill_menu_rect(d,0xffeeeebb);
    panel_pic(p,portrait,(SDL_Rect){d.x+(d.w-wd)/2,d.y+d.h-ht,wd,ht});
    for(int i=0;i<p->count;i++){
        MRInfoLabel *l=p->labels+i;
        if(l->paragraph)print_label(panel_box(p,91,31,w-103,h-65),l,l->alignment,INK);
        else if(l->box.top>18){
            int end=!strncmp(l->text,"Exit",4);
            panel_button(p,panel_box(p,end?w-76:l->layout.left,h-25,end?70:l->layout.right-l->layout.left,19),l,end);
        }
    }
}
#include "preferences.inc"

// About and the balance sheet have identical bounds. Credits carry
// a version heading and two page controls, and keep their original names.
static int about_panel(Panel *p,const char *title){
    if(p->src.w!=396||p->src.h!=276||!title||strncmp(title,"A-Train ",8))return 0;
    int japan=0;
    for(int i=0;i<p->count;i++)
        if(p->labels[i].box.top==257&&!strcmp(p->labels[i].text,"USA"))japan=1;
    SDL_Rect bar=panel_title(p->src,p->dst);
    frame_panel(p->dst,bar,sat_string(title),0,1);
    panel_hit(p,p->dst,2,2,1,1);
    panel_hit(p,panel_close_box(bar),118,262,1,1);
    panel_table(p,6,24,384,222);
    // Headings and names have different original baselines. Align them
    // on a shared grid without moving the continuation lines into roles.
    for(int i=0;i<p->count;i++){
        MRInfoLabel *l=p->labels+i;
        int y=l->box.top;
        const char *text=sat_string(l->text);
        if(y<16)continue;
        if(y>=251){
            int next=l->layout.left>200;
            SDL_Rect b=panel_box(p,next?288:6,250,102,21);
            well(b,next?PRIMARY:PAPER);
            sat_caption(inset(b,b.h/7),next?text:sat_string("Close"),MR_TEXT_CENTER,INK);
            panel_hit(p,b,next?282:118,262,1,1);
        }else if(y>=230){
            panel_rule(p,12,229,372);
            sat_caption(panel_box(p,12,231,372,12),text,MR_TEXT_CENTER,INK);
        }else if(l->alignment==MR_TEXT_CENTER){
            int top=y==86?88:24;
            panel_heading(p,6,top,384,15);
            sat_caption(panel_box(p,11,top+1,374,13),text,MR_TEXT_CENTER,INK);
        }else{
            int role=l->alignment==MR_TEXT_RIGHT;
            int row=japan?47+18*((y-64)/14):y<86?40+12*((y-34)/12):104+11*((y-100)/12);
            int split=japan?151:131;
            SDL_Rect b=panel_box(p,role?12:split+6,row,role?split-14:378-split,japan?15:11);
            sat_caption(b,text,role?MR_TEXT_RIGHT:MR_TEXT_LEFT,role?0xff397067:INK);
        }
    }
    return 1;
}
static void panel_generic(Panel *p,int bank){
    int w=p->src.w,h=p->src.h;
    if(bank){
        panel_table(p,6,25,180,61);panel_table(p,192,25,124,49);
        panel_table(p,6,110,310,17);
        for(int i=0;i<3;i++)panel_rule(p,8,42+13*i,176);
        for(int i=0;i<2;i++)panel_rule(p,194,43+14*i,120);
    }else{
        // Nonstandard controls (e.g. the Mac speed slider) keep their
        // live thumb and track. Only the title and label regions change.
        panel_table(p,4,22,w-8,h-26);
        SDL_Rect src=p->src;src.x+=6;src.y+=24;src.w-=12;src.h-=30;
        if(src.w>0&&src.h>0){
            SDL_Rect b=panel_box(p,6,24,w-12,h-30);
            SDL_RenderCopy(ren,tex,&src,&b);
            draw_pictures(p->owner,src,b);
        }
    }
    for(int i=0;i<p->count;i++){
        MRInfoLabel *l=p->labels+i;Rect b=l->box,a=l->layout;
        if(b.top<17)continue;
        if(!l->paragraph&&l->alignment==MR_TEXT_CENTER&&l->background!=0xffffffff){
            int width=a.right-a.left;
            panel_button(p,panel_box(p,a.left-1,b.top-2,width+2,14),l,!strcmp(l->text,"Exit"));
        }else{
            int x=b.left,y=b.top,width=b.right-x,height=b.bottom-b.top;
            if(bank){
                // The original labels and amounts use different baselines.
                // Align both to the same row inside the new table borders.
                height=12;
                if(b.top>110)y=112;
                else if(x>=192)y=30+14*((b.top-25)/14);
                else y=29+13*((b.top-25)/13);
                if(b.top==74&&x==120){
                    print_label(panel_box(p,x,y,180-x,height),l,MR_TEXT_RIGHT,INK);
                    continue;
                }
                if(l->alignment==MR_TEXT_LEFT&&width>8)width=fmin(width+23,(b.top>110?311:x<160?180:280)-x);
            }
            SDL_Rect dst=panel_box(p,x,y,width,height);
            if(!bank)fill_menu_rect(dst,0xfffff5db);
            print_label(dst,l,l->alignment,INK);
        }
    }
}
#include "editor_skin.inc"
static int draw_custom_panel(MRWindowOverlay window,SDL_Rect source,SDL_Rect dest){
    if(preferences_shape(source,window.owner)){
        Panel pref={.owner=window.owner,.src=source,.dst=dest};
        return preferences_panel(&pref);
    }
    if(!mr_houses_enabled||!modern_toolbar()||source.h<45||source.w<75)return 0;
    static MRInfoLabel labels[1024];
    Panel panel={window.owner,source,dest,mr_info_labels(window.owner,labels,1024),labels};
    Panel *p=&panel;
    int w=source.w,h=source.h,icon=0,portrait=0,pic=0;
    int rail=w==450&&h==156;
    const char *title=rail?"Railroad Operation":NULL;
    for(int i=0;i<p->count;i++){
        MRInfoLabel *l=labels+i;
        l->box.left-=source.x;l->box.right-=source.x;l->box.top-=source.y;l->box.bottom-=source.y;
        l->layout.left-=source.x;l->layout.right-=source.x;l->layout.top-=source.y;l->layout.bottom-=source.y;
        l->text[l->length<255?l->length:255]=0;
        if(!title&&l->box.top<14&&!l->paragraph)title=l->text;
    }
    int count;const MRPicture *list=mr_pictures(&count);
    for(int j=0;j<count;j++)if(list[j].owner==window.owner){
        int id=list[j].id;
        if(id>=200&&id<=209)pic=id;
        if(id>=1000&&id<1230)portrait=id;
    }
    if(getenv("MR_PANEL_TRACE")){
        static uint32_t traced;static int last;
        if(window.owner!=traced||last!=p->count){
            traced=window.owner;last=p->count;
            fprintf(stderr,"[panel] %dx%d pictures=%d portrait=%d title=%s\n",w,h,pic,portrait,title?title:"");
            for(int j=0;j<p->count;j++){
                MRInfoLabel *l=labels+j;
                fprintf(stderr,"[entry] %d,%d %d-%d %d %x %x %s\n",l->box.left,l->box.top,l->layout.left,l->layout.right,l->alignment,l->argb,l->background,l->text);
            }
        }
    }
    if(save_panel(p)||about_panel(p,title))return 1;
    int adviser=portrait&&!(w==396&&h==300);
    if(!title&&!window.floating)return 0;
    if(!title)title="A-Train";
    int placement=w==140&&h==(mr_editor_mode?211:196);
    int market=w==446&&h==(mr_editor_mode?286:271);
    int schedule=w==422&&h==308,help=w==396&&h==300;
    if(mr_editor_mode){
        // Use the game's frame, control spacing and hit areas for the
        // shared tools. Only the seven map editor palettes have no peer.
        if(!p->count)return 0;
        if((window.floating&&w==160)||!strcmp(title,"Cash")){
            int x,y,can_close=window.floating||mr_dismiss_window_point(p->owner,&x,&y);
            editor_panel(p,title,can_close);
            return 1;
        }
        int build=window.floating&&(pic||w==126||w==130);
        if(!build&&!placement&&!market&&!schedule&&!help)return 0;
    }
    int order=w==195&&h==144&&!strcmp(title,"Stock Market");
    int portfolio=w==280&&h==192&&!strcmp(title,"Portfolio");
    if(adviser)icon=!strcmp(title,"Securities Broker")?2004:!strcmp(title,"Bank Clerk")?2005:157;
    else if(rail)icon=2000;
    else if(pic)icon=(int[]){150,151,153,154,155,156,158,161,162,163}[pic-200];
    else if(w==126)icon=164;
    else if(w==130)icon=159;
    else if(w==140)icon=165;
    else if(w==422)icon=160;
    else if(w==446)icon=152;
    else if(w==396&&h==300)icon=157;
    else if(w==396&&h==276)icon=2001;
    else if(w==490&&h==193)icon=2002;
    else if(w==487&&h==168)icon=2003;
    else if(portfolio||!strcmp(title,"Stock Market"))icon=2004;
    else if(!strcmp(title,"Bank"))icon=2005;
    SDL_Rect bar=panel_title(source,dest);
    int x,y,can_close=window.floating||mr_dismiss_window_point(p->owner,&x,&y);
    frame_panel(dest,bar,sat_string(title),icon,can_close);
    // Don't activate hidden controls at their old coordinates. The
    // exposed title and any unmodified native controls keep their input.
    if(order||portfolio||adviser||pic||w==126||w==130||w==140||w==396||w==490||w==487||w==422||w==446||(w==423&&h==224))
        panel_hit(p,panel_box(p,1,PANEL_TITLE_HEIGHT,w-2,h-PANEL_TITLE_HEIGHT-1),2,20,1,1);
    if(can_close)panel_hit(p,panel_close_box(bar),-1,-1,1,1);
    if(adviser)panel_advisor(p,portrait);
    else if(rail)panel_rail(p);
    else if(order)panel_order(p);
    else if(portfolio)panel_portfolio(p);
    else if(w==423&&h==224)panel_stocks(p);
    else if(w==396&&h==276)panel_balance(p);
    else if(help)panel_help(p);
    else if(w==490&&h==193)panel_subs(p);
    else if(w==487&&h==168)panel_growth(p);
    else if(schedule)panel_schedule(p);
    else if(market)panel_market(p);
    else if(placement){
        int extra=mr_editor_mode?15:0;
        panel_registry(p,4,41,4,60,mr_editor_mode?27:25);
        panel_data(p,4,134+extra,132,5,143+extra,130,4);
        for(int i=0;i<2;i++)panel_button(p,panel_box(p,5+i*65,23,65,17),at_label(p,4+i*65,26,69+i*65),0);
    }else if(pic||w==126||w==130)panel_build(p,pic);
    else panel_generic(p,w==413&&h==131);
    return 1;
}
static int close_toolbar_panel(uint32_t owner);
static int panel_close_click(int x,int y){
    Rect popup;
    if(!game_presentation||!mr_houses_enabled||mr_menu_popup_bounds(&popup))return 0;
    MRWindowOverlay windows[64];int n=mr_window_overlays(windows,64);
    for(int i=n-1;i>=0;i--){
        SDL_Rect src,dst;
        if(!overlay_rects(windows+i,&src,&dst)||!inside_rect(dst,x,y))continue;
        if(preferences_shape(src,windows[i].owner))return 0; // mapped to Cancel
        SatLayout a;SDL_Rect title=dst;
        if(sat_layout(windows+i,&a))title=a.title;else title=panel_title(src,dst);
        if(!inside_rect(panel_close_box(title),x,y))return 0;
        if(windows[i].floating)return close_toolbar_panel(windows[i].owner);
        int gx,gy;
        if(!mr_dismiss_window_point(windows[i].owner,&gx,&gy))return 0;
        plat_inject_click(gx,gy);return 1;
    }
    return 0;
}
