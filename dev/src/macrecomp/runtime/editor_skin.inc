/* Editor-only tools use the game window margins. Map each drawn control
 * to its original target, independently of the window scale. */
static const char *const editor_tools[]={"Paint","Mountain","Tile","River","Ports","Cash","Clear"};
static void editor_toolbar(SDL_Rect body){
    for(int row=0;row<7;row++){
        Rect guest;
        if(!mr_toolbar_cell(row+8,0,&guest))continue;
        SDL_Rect box=report_region(body,row);
        int selected=original_orange(guest);
        well(box,selected?PRIMARY:TEAL);
        sat_caption(inset(box,box.h/7),sat_string(editor_tools[row]),MR_TEXT_CENTER,selected?INK:CREAM);
    }
}
static void editor_cash(Panel *p){
    // Use fixed columns for all city types, translations and balances.
    // The original labels have different indents and baselines.
    int w=p->src.w;
    panel_table(p,6,PANEL_CONTENT_TOP,w-12,54);
    panel_rule(p,8,PANEL_CONTENT_TOP+27,w-16);
    for(int i=0;i<p->count;i++){
        MRInfoLabel *l=p->labels+i;
        int y=l->box.top;
        if(y<21)continue;
        if(y<80){
            int right=l->alignment==MR_TEXT_RIGHT;
            SDL_Rect column=panel_box(p,right?w/2:14,PANEL_CONTENT_TOP+6+(y>=53?27:0),w/2-14,15);
            print_label(column,l,right?MR_TEXT_RIGHT:MR_TEXT_LEFT,INK);
        }else if(y<100){
            panel_button(p,panel_box(p,l->box.left<w/2?35:117,81,78,18),l,0);
        }else if(y<120){
            panel_button(p,panel_box(p,l->box.left<w/2?75:117,101,38,18),l,0);
        }else panel_button(p,panel_box(p,76,121,78,18),l,1);
    }
}
static void editor_panel(Panel *p,const char *title,int can_close){
    SDL_Rect bar=panel_title(p->src,p->dst);
    frame_panel(p->dst,bar,sat_string(title),0,can_close);
    if(can_close)panel_hit(p,panel_close_box(bar),-1,-1,1,1);
    // Moved controls register their original centre via panel_button or
    // panel_hit. Leave no invisible buttons at the old coordinates.
    panel_hit(p,panel_box(p,1,PANEL_TITLE_HEIGHT,p->src.w-2,p->src.h-PANEL_TITLE_HEIGHT-1),2,20,1,1);
    if(!strcmp(title,"Cash")){editor_cash(p);return;}
    panel_table(p,6,PANEL_CONTENT_TOP,p->src.w-12,p->src.h-PANEL_CONTENT_TOP-5);
    // Zero-based brush within the current palette. A red pixel sample
    // can disappear under the picture, especially in the island button.
    unsigned brush=m68k_r32(0xfbb50);
    int count;const MRPicture *pictures=mr_pictures(&count);
    for(int i=0;i<count;i++){
        const MRPicture *picture=pictures+i;
        if(picture->owner!=p->owner||picture->id<700||picture->id>743)continue;
        Rect b;
        if(!rect_sect(&picture->dest,&picture->visible,&b))continue;
        int x=b.left-p->src.x,y=b.top-p->src.y;
        int w=b.right-b.left,h=b.bottom-b.top;
        SDL_Rect cell=panel_box(p,x-2,y-2,w+4,h+4),target=panel_box(p,x,y,w,h);
        well(cell,brush==(unsigned)picture->id%10?PRIMARY:PAPER);
        mr_preview_scene(ren,picture->id,&target);
        SDL_Rect hit=picture->id>=710?panel_box(p,x-2,y-13,w+4,h+15):cell;
        panel_hit(p,hit,x+w/2,y+h/2,1,1);
    }
    if(!strcmp(title,"Tile")){
        int page=m68k_r16(0xfa210);
        if(page>=0&&page<4){
            for(int i=0;i<16;i++){
                // The editor's original page table contains sprite IDs,
                // and the map's own remapping table resolves their artwork.
                unsigned sprite=m68k_r32(0xfcd60+4*(page*16+i));
                if(sprite>=432)continue;
                unsigned slot=m68k_r16(0xf7fe2+2*sprite);
                int x=(int)m68k_r32(0xfca20+0x4c+24*i),y=(int)m68k_r32(0xfca20+0x50+24*i);
                if(slot>=MR_BASE_TILES||x<0||y<21||x+32>p->src.w||y+32>p->src.h)continue;
                Rect original={p->src.y+y,p->src.x+x,p->src.y+y+32,p->src.x+x+32};
                SDL_Rect cell=panel_box(p,x,y,32,32);
                well(cell,original_orange(original)?PRIMARY:PAPER);
                mr_preview_sprite(ren,slot,&(SDL_Rect){cell.x+2,cell.y+2,cell.w-4,cell.h-4});
                panel_hit(p,cell,x+16,y+16,1,1);
            }
        }
    }
    for(int i=0;i<p->count;i++){
        MRInfoLabel *l=p->labels+i;
        if(l->box.top<21)continue;
        int x=l->layout.left,w=l->layout.right-x;
        if(!strcmp(l->text,"Build")||!strcmp(l->text,"Remove")||
           !strcmp(l->text,"Page Down")||!strcmp(l->text,"Page Up")){
            panel_button(p,panel_box(p,x,PANEL_CONTENT_TOP+5,w,16),l,0);
        }else if(!strcmp(l->text,"Confirm")){
            panel_button(p,panel_box(p,x,l->box.top-2,w,15),l,0);
        }else{
            print_label(panel_box(p,x,l->layout.top,w,l->layout.bottom-l->layout.top),l,l->alignment,INK);
        }
    }
}

// Both save questions use the same DITL. Keep the dialog's real default,
// cancel action and save flow, including a cancelled file picker.
static int save_panel(Panel *p){
    if(p->src.w!=305||p->src.h!=123)return 0;
    MRInfoLabel *message=at_label(p,64,11,65);
    if(!message||strncmp(message->text,"Save current scenario before ",29))return 0;
    static const char *names[][4]={
        {"Save Map","Save","Don't Save","Cancel"},
        {"Karte speichern","Speichern","Nicht speichern","Abbrechen"},
        {"Enregistrer","Enregistrer","Ignorer","Annuler"},
        {"Guardar mapa","Guardar","No guardar","Cancelar"}};
    Rect original[3];
    for(int i=0;i<3;i++){
        int type;uint32_t handle;
        if(!dlg_get_item(p->owner,i+1,&type,&handle,&original[i])||type!=4)return 0;
    }
    const char *labels[4];
    for(int j=0;j<4;j++)labels[j]=current_language<MR_JA?names[current_language][j]:ui_word(names[0][j]);
    SDL_Rect title=panel_title(p->src,p->dst);
    static const char *game_title[]={"Save Game","Spiel speichern","Enregistrer","Guardar partida"};
    frame_panel(p->dst,title,mr_editor_mode?labels[0]:ui_choice(game_title),0,0);
    well(panel_box(p,6,25,293,62),PAPER);
    print_label(panel_box(p,20,45,265,18),message,MR_TEXT_CENTER,INK);
    // Consume the old button locations even where the new layout is blank.
    panel_hit(p,p->dst,2,2,1,1);
    static const int x[]={6,99,212},w[]={89,109,87};
    for(int i=0;i<3;i++){
        SDL_Rect box=panel_box(p,x[i],91,w[i],25);
        well(box,i?PAPER:PRIMARY);
        sat_caption(inset(box,box.h/7),labels[i+1],MR_TEXT_CENTER,INK);
        Rect b=original[i];
        panel_hit(p,box,(b.left+b.right)/2,(b.top+b.bottom)/2,1,1);
    }
    return 1;
}
