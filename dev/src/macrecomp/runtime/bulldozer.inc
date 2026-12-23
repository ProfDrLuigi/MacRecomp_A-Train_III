/* Demolition for the modern A-Train toolbar. Limit the guest bindings to
 * the game's CODE 1. Never edit map cells directly or enter the translated
 * program from inside SDL's render/event callbacks. */
typedef struct {
    uint32_t map;
    int cell,train,kind;
    unsigned tile;
} Demolition;
static Demolition demolition;
static int demolishing;
static int property_map_ready(void){
    return !mr_editor_mode&&mr_houses_enabled&&close_tool_entry==0x246506&&
           close_tool_window_slot==0xf8582&&M.memsize>0xffa00&&mr_track_map();
}
static int demolition_ready(void){
    return property_map_ready()&&mr_can_pan()&&!mr_toolbar_panel_owner()&&
           !m68k_r32(close_tool_window_slot);
}
static uint32_t dozer_call(uint32_t address,uint32_t arg){
    SP-=4;m68k_w32(SP,arg);m68k_call(address);SP+=4;
    return M.d[0];
}
// Match against the company's subsidiary register, not the appearance
// of the building. A factory in a town can use the very same artwork.
static void business_lots(const uint8_t *map,uint8_t lots[64*112]){
    static const struct {int kind,rows,cols;uint32_t pattern;} shapes[]={
        {1,2,2,0xfed62},{2,2,4,0xfedca},{2,4,2,0xfedaa},
        {5,2,3,0xfee0e},{5,3,3,0xfedea},{8,2,2,0xfed2e},
        {9,2,2,0xfed9a},{9,2,2,0xfed8a}
    };
    for(int i=0;i<60;i++){
        uint32_t record=0xf9994+8*i;
        int kind=m68k_r16(record),ax=m68k_r16(record+2),ay=m68k_r16(record+4);
        if(kind<1||kind>9||ax>=64||ay>=112||!m68k_r16(0xf9b9c+2*kind))continue;
        int anchor=ay*64+ax;
        lots[anchor]=kind;
        // The two axes used by the footprint checker at 0x26191c are
        // south-west and south-east, in unrotated map coordinates.
        for(unsigned j=0;j<sizeof shapes/sizeof *shapes;j++){
            if(shapes[j].kind!=kind)continue;
            // Some variants share their first tile. Only accept the
            // complete pattern so nearby unrelated buildings stay out.
            int footprint[9],count=0,row=anchor;
            for(int r=0;r<shapes[j].rows&&row>=0;r++,row=mr_next_cell(row,5)){
                int cell=row;
                for(int c=0;c<shapes[j].cols&&cell>=0;c++,cell=mr_next_cell(cell,3)){
                    unsigned tile=m68k_r32(shapes[j].pattern+4*(r*shapes[j].cols+c));
                    if(mr_track_raw(map,cell)==tile)footprint[count++]=cell;
                }
            }
            if(count!=shapes[j].rows*shapes[j].cols)continue;
            for(int k=0;k<count;k++)lots[footprint[k]]=kind;
            break;
        }
    }
}
static int owned_business(int cell){
    uint8_t lots[64*112]={0};
    business_lots(mr_track_map(),lots);
    return lots[cell];
}
// Rebuild from live records, including while a construction palette is
// open. No simulated clicks, transactions or edits to the guest map.
int mr_company_lots(uint8_t lots[64*112]){
    if(!property_map_ready())return 0;
    const uint8_t *map=mr_track_map();
    memset(lots,0,64*112);
    business_lots(map,lots);
    for(int cell=0;cell<64*112;cell++){
        unsigned tile=mr_track_raw(map,cell);
        // Real estate in the original balance sheet, including stacked
        // materials on company land. Track sections are a separate asset.
        if(tile==2||(tile>=280&&tile<284))lots[cell]=10;
        else if(tile>=256&&mr_station_tile(tile-4))lots[cell]=11;
        // Factory storage is part of the building's three-by-two site.
        // Its first row changes tile type as stock arrives and departs.
        if(lots[cell]==1&&tile==224){
            int yard=mr_next_cell(cell,1);
            for(int i=0;i<2&&yard>=0;i++,yard=mr_next_cell(yard,3)){
                unsigned stock=mr_track_raw(map,yard);
                if(stock==255||(stock>=284&&stock<=287))lots[yard]=1;
            }
        }
    }
    return 1;
}
static int demolition_command(int kind){
    if(kind==11)return 2;
    if(kind==10)return 16;
    static const int palette[]={5,8,4,9,7,3,6,2,1};
    for(int i=0;i<9;i++)if(m68k_r32(0xfec9e + 4*palette[i])==(unsigned)kind)return i+7;
    return 0;
}
static int demolition_target(int x,int y,int train,Demolition *job){
    if(demolishing||!demolition_ready()||!mr_map_frame_ready())return MR_DOZE_NONE;
    int cell=mr_visible_lot(x,y);
    uint32_t map=m68k_r32(0xfac74);
    *job=(Demolition){.map=map,.cell=cell,.train=train};
    if(train>=0){
        uint32_t table=m68k_r32(0xfac54);
        if(train<25&&table&&table<=M.memsize-25*24&&m68k_r8(table+24*train)==2)return MR_DOZE_TRAIN;
        return MR_DOZE_NONE;
    }
    if(cell<0||cell>=64*112)return MR_DOZE_NONE;
    unsigned tile=job->tile=m68k_r16(map+2*cell);
    if(tile>=64&&tile<96)return MR_DOZE_RAIL;
    if(tile>=256&&tile<276){job->kind=11;return MR_DOZE_STATION;}
    if(tile==2){job->kind=10;return MR_DOZE_LAND;}
    job->kind=owned_business(cell);
    return job->kind?MR_DOZE_BUSINESS:MR_DOZE_NONE;
}
int mr_demolition_target(int x,int y,int train){
    Demolition job;
    return demolition_target(x,y,train,&job);
}
void mr_queue_demolition(int x,int y,int train){
    if(demolition.map)return;
    Demolition job={0};
    int target=demolition_target(x,y,train,&job);
    if(getenv("MR_TEST_DOZE"))fprintf(stderr,"[doze] at %d,%d cell=%d tile=%u train=%d kind=%d target=%d\n",x,y,job.cell,job.tile,train,job.kind,target);
    if(target!=MR_DOZE_NONE)demolition=job;
}
static void apply_demolition(void){
    Demolition job=demolition;demolition.map=0;
    if(demolishing||!demolition_ready()||job.map!=m68k_r32(0xfac74))return;
    int x=job.cell%64,y=job.cell/64,kind=job.kind;
    int rail=job.tile>=64&&job.tile<96,command=0;
    if(job.train<0){
        if(job.tile!=m68k_r16(job.map+2*job.cell))return;
        if(kind>0&&kind<10&&owned_business(job.cell)!=kind)return;
        command=rail?1:demolition_command(kind);
        if(!command)return;
    }
    demolishing=1;
    M68K saved=M;
    uint32_t cash=m68k_r32(0xfaa10);
    int result=-1;
    if(job.train>=0){
        uint32_t table=m68k_r32(0xfac54);
        if(job.train<25&&table&&table<=M.memsize-25*24&&m68k_r8(table+24*job.train)==2){
            // Take the consist off the tracks, leaving it available in the depot.
            dozer_call(0x26a020,job.train);
            m68k_call(0x251724);m68k_call(0x24e2fa);
            m68k_w32(0xf9bc2,m68k_r32(0xf9bc2)+100);
            result=m68k_r8(table+24*job.train);
            mr_train_motion_reset();
        }
    }else{
        // The original cost and removal routines expect a live tool window.
        // Hide it throughout the transaction. Preserve the user's last mode.
        uint32_t flag=rail?0xfab12:0xfac38+2*kind;
        uint16_t old_mode=m68k_r16(flag);
        mr_suppress_floating_palette(1);
        dozer_call(0x245dbe,command);
        if(m68k_r32(close_tool_window_slot)){
            m68k_w32(0xfc7f4,1);m68k_w16(flag,1);
            if(rail){
                m68k_w32(0xff352,x);m68k_w32(0xff34e,y);
                m68k_w32(0xff342,x);m68k_w32(0xff33e,y);
                m68k_w32(0xff34a,UINT32_MAX);
                m68k_call(0x26b222);
            }else{
                m68k_w32(0xfef8e,x);m68k_w32(0xfef8a,y);
                uint32_t cost=dozer_call(0x2615c8,kind);
                if(getenv("MR_TEST_DOZE"))fprintf(stderr,"[doze] estimate=%u\n",cost);
                if(cost){
                    m68k_w32(0xfef46,cost);m68k_w32(0xfef7a,1);
                    dozer_call(0x25fcf2,kind);
                }
            }
            if(m68k_r32(close_tool_window_slot))m68k_call(close_tool_entry);
        }
        result=m68k_r16(job.map+2*job.cell);
        m68k_w16(flag,old_mode);
        mr_suppress_floating_palette(0);
    }
    M=saved;
    mr_refresh_map();
    if(getenv("MR_TEST_DOZE"))fprintf(stderr,"[doze] after=%d debit=%d\n",result,(int)(cash-m68k_r32(0xfaa10)));
    demolishing=0;
}
