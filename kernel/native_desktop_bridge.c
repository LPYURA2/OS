#include <styleos/native_desktop_bridge.h>
/* Existing licensed StyleOS Desktop Sans, no new font resource. */
#include "desktop_font.inc"

/* The maximum tile is 16x16. Window coordinates are trusted registry fields
 * but may legitimately be negative; arithmetic stays within signed int. */
static struct desk_box clipped(const struct ws_bounds *bounds,
                               const struct nwc_tile *tile,int width,int height)
{
    struct desk_box out={0};
    if(!bounds || !tile || width<=0 || height<=0 ||
       bounds->width<=0 || bounds->height<=0 ||
       !tile->width || !tile->height ||
       tile->width>NWC_TILE_WIDTH || tile->height>NWC_TILE_HEIGHT)return out;
    int left=bounds->x>0?bounds->x:0;
    int top=bounds->y>0?bounds->y:0;
    int right=bounds->x+(bounds->width<(int)tile->width?bounds->width:(int)tile->width);
    int bottom=bounds->y+(bounds->height<(int)tile->height?bounds->height:(int)tile->height);
    if(right>width)right=width;
    if(bottom>height)bottom=height;
    if(left>=right || top>=bottom)return out;
    out.x=left;out.y=top;out.w=right-left;out.h=bottom-top;
    return out;
}
static struct desk_box frame_clip(const struct ws_bounds *b,const struct nwc_rect *q,int width,int height)
{
    struct desk_box out={0};
    int x=b->x+(int)q->x,y=b->y+(int)q->y;
    int right=x+(int)q->w,bottom=y+(int)q->h;
    if(x<0)x=0;
    if(y<0)y=0;
    if(right>width)right=width;
    if(bottom>height)bottom=height;
    if(right>x&&bottom>y)out=(struct desk_box){x,y,right-x,bottom-y};
    return out;
}
static bool geometry(struct ndb_seen a,struct ndb_seen b)
{
    return desk_box_equal(a.rect,b.rect)&&a.bounds.x==b.bounds.x&&
        a.bounds.y==b.bounds.y&&a.bounds.width==b.bounds.width&&
        a.bounds.height==b.bounds.height;
}
static bool same(struct ndb_seen a,struct ndb_seen b)
{
    return a.window_id==b.window_id && a.generation==b.generation &&
           geometry(a,b);
}
static bool visible_record(const struct nwc_service *ipc,const struct ws_window *window,
                           int width,int height,struct ndb_seen *out)
{
    if(!ipc||!ipc->ready||!window||!window->id||window->role!=WS_APP_WINDOW||
       width<=0||height<=0)return false;
    const struct nwc_frame *frame=nwc_visible_frame(ipc,window->id);
    struct desk_box rect;
    uint32_t generation;
    if(frame){
        rect=frame_clip(&window->bounds,&frame->rect[0],width,height);
        generation=frame->generation;
    }else{
        struct nwc_tile tile;
        if(nwc_visible_tile(ipc,window->id,&tile)!=NWC_OK)return false;
        rect=clipped(&window->bounds,&tile,width,height);
        generation=tile.generation;
    }
    if(!rect.w)return false;
    *out=(struct ndb_seen){window->id,generation,rect,window->bounds};
    return true;
}
static unsigned snapshot(const struct nwc_service *ipc,int width,int height,
                         struct ndb_seen out[NWC_PORTS])
{
    if(!ipc||!ipc->ready||!ipc->windows)return 0;
    unsigned count=0;
    for(unsigned i=0;i<ws_capacity(ipc->windows)&&count<NWC_PORTS;++i)
        if(visible_record(ipc,&ws_records_const(ipc->windows)[i],width,height,&out[count]))++count;
    return count;
}
/* Stable default registry order, with one explicitly raised visible surface
 * at the end. No registry slots are moved and no user buffer is changed. */
static unsigned ordered(const struct nwc_service *ipc,int width,int height,uint32_t top,
                        struct ndb_seen out[NWC_PORTS])
{
    unsigned count=snapshot(ipc,width,height,out);
    for(unsigned i=0;i<count;++i)if(out[i].window_id==top){
        struct ndb_seen raised=out[i];
        for(unsigned j=i;j+1<count;++j)out[j]=out[j+1];
        out[count-1]=raised;break;
    }
    return count;
}
/* All cells retain their last change generation. For an unchanged base
 * frame and exact geometry, dirty cells newer than the observer cover
 * all final pixel differences, including repeated changes to one cell.
 * A replaced base, moved/resized window or stale observer falls back. */
static bool patch_steps(const struct nwc_service *ipc,struct ndb_seen old,
                       struct ndb_seen next,int width,int height,
                       struct desk_damage *damage,unsigned *changes)
{
    if(old.window_id!=next.window_id||old.generation>=next.generation||
       !geometry(old,next))return false;
    uint32_t base=nwc_visible_patch_base(ipc,next.window_id);
    if(!base||old.generation<base)return false;
    unsigned latest=0;
    const struct nwc_patch *patch=nwc_visible_patches(ipc,next.window_id,&latest);
    const struct ws_window *w=ws_find(ipc->windows,next.window_id);
    if(!patch||!latest||!w)return false;
    if(damage&&changes)for(unsigned i=0;i<NWC_PATCH_SLOTS;++i){
        const struct nwc_patch *q=&patch[i];
        if(!q->w||q->generation<=old.generation)continue;
        const struct nwc_rect r={q->x,q->y,q->w,q->h,0};
        struct desk_box box=frame_clip(&w->bounds,&r,width,height);
        if(box.w){desk_damage_add(damage,box);++*changes;}
    }
    return true;
}
unsigned ndb_track_top(const struct nwc_service *ipc,struct ndb_tracker *tracker,
                       int width,int height,uint32_t top,struct desk_damage *damage)
{
    if(!tracker || !damage || tracker->count>NWC_PORTS)return 0;
    struct ndb_seen next[NWC_PORTS]={0};
    unsigned count=ordered(ipc,width,height,top,next), changes=0;
    for(unsigned i=0;i<tracker->count;++i){
        struct ndb_seen previous=tracker->last[i];
        bool unchanged=false;
        for(unsigned j=0;j<count;++j)
            if(previous.window_id==next[j].window_id){
                if(same(previous,next[j])){unchanged=true;break;}
                if(patch_steps(ipc,previous,next[j],width,height,damage,&changes)){
                    unchanged=true;break;
                }
            }
        if(!unchanged){desk_damage_add(damage,previous.rect);++changes;}
    }
    for(unsigned i=0;i<count;++i){
        bool unchanged=false;
        for(unsigned j=0;j<tracker->count;++j)
            if(next[i].window_id==tracker->last[j].window_id){
                if(same(next[i],tracker->last[j])||
                   patch_steps(ipc,tracker->last[j],next[i],width,height,0,0)){
                    unchanged=true;break;
                }
            }
        if(!unchanged){desk_damage_add(damage,next[i].rect);++changes;}
    }
    /* A relative order reversal changes overlapping pixels even when both
     * content generations and rectangles are identical. Repaint both
     * bounded regions; additions/removals keep original damage semantics. */
    for(unsigned i=0;i<tracker->count;++i)for(unsigned j=i+1;j<tracker->count;++j){
        unsigned ni=count,nj=count;
        for(unsigned k=0;k<count;++k){
            if(next[k].window_id==tracker->last[i].window_id)ni=k;
            if(next[k].window_id==tracker->last[j].window_id)nj=k;
        }
        if(ni<count&&nj<count&&ni>nj){
            desk_damage_add(damage,next[ni].rect);desk_damage_add(damage,next[nj].rect);
            changes+=2;
        }
    }
    for(unsigned i=0;i<NWC_PORTS;++i)
        tracker->last[i]=i<count?next[i]:(struct ndb_seen){0};
    tracker->count=count;
    return changes;
}
unsigned ndb_track(const struct nwc_service *ipc,struct ndb_tracker *tracker,
                   int width,int height,struct desk_damage *damage)
{
    return ndb_track_top(ipc,tracker,width,height,0,damage);
}
static uint32_t text_blend(uint32_t bg,uint32_t fg,unsigned a)
{
    uint32_t result=0;
    for(unsigned shift=0;shift<24;shift+=8)
        result|=((((bg>>shift)&255u)*(3u-a)+((fg>>shift)&255u)*a)/3u)<<shift;
    return result;
}
static unsigned paint_text(const struct nwc_text_run *run,const struct ws_bounds *bounds,
                          int width,int height,ndb_pixel_plot plot,ndb_rect_plot fill,void *opaque)
{
    const struct nwc_rect rect={run->x,run->y,run->width,NWC_TEXT_HEIGHT,0};
    const struct desk_box box=frame_clip(bounds,&rect,width,height);
    if(!box.w)return 0;
    if(fill)fill(opaque,box.x,box.y,box.w,box.h,run->background);
    else for(int y=box.y;y<box.y+box.h;++y)for(int x=box.x;x<box.x+box.w;++x)
        plot(opaque,x,y,run->background);
    int64_t left=(int64_t)bounds->x+run->x,top=(int64_t)bounds->y+run->y,x=left;
    unsigned painted=(unsigned)box.w*(unsigned)box.h;
    for(unsigned i=0;i<run->count&&x<box.x+box.w;++i){
        uint32_t cp=run->cp[i];
        const struct desk_font_glyph *g=desk_font_lookup(cp);
        for(unsigned row=0;row<20;++row){
            int64_t y=top+row;
            if(y<box.y||y>=box.y+box.h)continue;
            uint32_t mask=g->rows[row];
            for(unsigned col=0;mask;mask>>=2,++col){
                int64_t px=x+col;unsigned a=mask&3u;
                if(a&&px>=box.x&&px<box.x+box.w){
                    plot(opaque,(int)px,(int)y,text_blend(run->background,run->foreground,a));
                    ++painted;
                }
            }
        }
        x+=g->step;
    }
    return painted;
}
unsigned ndb_paint_top(const struct nwc_service *ipc,int width,int height,uint32_t top,
                       ndb_pixel_plot plot,ndb_rect_plot fill,void *opaque)
{
    if(!ipc || !ipc->ready || !ipc->windows || !plot || width<=0 || height<=0)return 0;
    unsigned painted=0;
    unsigned raised=ws_capacity(ipc->windows);
    for(unsigned i=0;i<ws_capacity(ipc->windows);++i)
        if(top&&ws_records_const(ipc->windows)[i].id==top){raised=i;break;}
    for(unsigned i=0;i<=ws_capacity(ipc->windows);++i){
        if(i==raised&&i<ws_capacity(ipc->windows))continue;
        if(i==ws_capacity(ipc->windows)&&raised==ws_capacity(ipc->windows))break;
        const struct ws_window *window=&ws_records_const(ipc->windows)[i==ws_capacity(ipc->windows)?raised:i];
        if(!window->id || window->role!=WS_APP_WINDOW)continue;
        const struct nwc_frame *frame=nwc_visible_frame(ipc,window->id);
        if(frame){
            for(unsigned j=0;j<frame->count;++j){
                struct desk_box r=frame_clip(&window->bounds,&frame->rect[j],width,height);
                if(!r.w)continue;
                if(fill)fill(opaque,r.x,r.y,r.w,r.h,frame->rect[j].rgb);
                else for(int y=r.y;y<r.y+r.h;++y)
                    for(int x=r.x;x<r.x+r.w;++x)plot(opaque,x,y,frame->rect[j].rgb);
                unsigned n=(unsigned)r.w*(unsigned)r.h;
                painted=n>UINT32_MAX-painted?UINT32_MAX:painted+n;
            }
            unsigned text_count=0;
            const struct nwc_text_run *text=nwc_visible_text(ipc,window->id,&text_count);
            if(text)for(unsigned j=0;j<text_count;++j){
                unsigned n=paint_text(&text[j],&window->bounds,width,height,plot,fill,opaque);
                painted=n>UINT32_MAX-painted?UINT32_MAX:painted+n;
            }
            unsigned latest=0;
            const struct nwc_patch *patch=nwc_visible_patches(ipc,window->id,&latest);
            if(patch)for(unsigned j=0;j<NWC_PATCH_SLOTS;++j){
                const struct nwc_patch *q=&patch[j];
                if(!q->w)continue;
                struct nwc_rect rect={q->x,q->y,q->w,q->h,0};
                struct desk_box r=frame_clip(&window->bounds,&rect,width,height);
                for(int y=r.y;y<r.y+r.h;++y)for(int x=r.x;x<r.x+r.w;++x){
                    unsigned sx=(unsigned)(x-window->bounds.x)-q->x;
                    unsigned sy=(unsigned)(y-window->bounds.y)-q->y;
                    plot(opaque,x,y,q->pixel[sy*q->w+sx]);
                    if(painted<UINT32_MAX)++painted;
                }
            }
            continue;
        }
        struct nwc_tile tile;
        if(nwc_visible_tile(ipc,window->id,&tile)!=NWC_OK)continue;
        struct desk_box r=clipped(&window->bounds,&tile,width,height);
        for(int y=r.y;y<r.y+r.h;++y)
            for(int x=r.x;x<r.x+r.w;++x){
                unsigned src=(unsigned)(y-window->bounds.y)*tile.width+
                             (unsigned)(x-window->bounds.x);
                plot(opaque,x,y,tile.pixel[src]&UINT32_C(0x00ffffff));
                if(painted<UINT32_MAX)++painted;
            }
    }
    return painted;
}

unsigned ndb_paint_rects(const struct nwc_service *ipc,int width,int height,
                         ndb_pixel_plot plot,ndb_rect_plot fill,void *opaque)
{
    return ndb_paint_top(ipc,width,height,0,plot,fill,opaque);
}
unsigned ndb_paint(const struct nwc_service *ipc,int width,int height,
                   ndb_pixel_plot plot,void *opaque)
{
    return ndb_paint_rects(ipc,width,height,plot,0,opaque);
}
/* Hit testing follows paint order without a fixed-size intermediate list. */
static bool contains(struct ndb_seen v,int x,int y)
{
    return x>=v.rect.x&&y>=v.rect.y&&(int64_t)x-v.rect.x<v.rect.w&&(int64_t)y-v.rect.y<v.rect.h;
}
uint32_t ndb_hit_top(const struct nwc_service *ipc,int width,int height,uint32_t top,int x,int y)
{
    if(!ipc||!ipc->ready||!ipc->windows)return 0;
    struct ndb_seen v;
    if(top&&visible_record(ipc,ws_find(ipc->windows,top),width,height,&v)&&contains(v,x,y))return top;
    for(unsigned i=ws_capacity(ipc->windows);i>0;--i){
        const struct ws_window *w=&ws_records_const(ipc->windows)[i-1];
        if(w->id!=top&&visible_record(ipc,w,width,height,&v)&&contains(v,x,y))return v.window_id;
    }
    return 0;
}
uint32_t ndb_hit(const struct nwc_service *ipc,int width,int height,int x,int y)
{
    return ndb_hit_top(ipc,width,height,0,x,y);
}
static bool focus_visible(const struct nwc_service *ipc,int width,int height,uint32_t id)
{
    struct ndb_seen v;
    return ipc&&ipc->windows&&id&&visible_record(ipc,ws_find(ipc->windows,id),width,height,&v);
}
bool ndb_route_pointer(struct nwc_service *ipc,struct ndb_input *input,int width,int height,
                        int x,int y,uint32_t buttons,uint32_t modifiers,
                        bool pressed,bool released,bool blocked)
{
    if(!input)return false;
    input->pointer_delivered=false;
    if(pressed){
        input->focus=blocked?0:ndb_hit_top(ipc,width,height,input->raised,x,y);
        input->capture=input->focus;
        if(input->focus)input->raised=input->focus;
    }
    uint32_t id=input->capture;
    if(!id)return false;
    if(!blocked&&focus_visible(ipc,width,height,id)){
        const struct ws_window *w=ws_find(ipc->windows,id);
        if(w){
            int64_t rx=(int64_t)x-w->bounds.x,ry=(int64_t)y-w->bounds.y;
            if(rx>=INT32_MIN&&rx<=INT32_MAX&&ry>=INT32_MIN&&ry<=INT32_MAX)
                input->pointer_delivered=nwc_send_pointer(ipc,id,(int32_t)rx,(int32_t)ry,buttons|(pressed?NWC_POINTER_PRESS:0u)|(released?NWC_POINTER_RELEASE:0u),modifiers)==NWC_OK;
        }
    }else if(input->focus==id)input->focus=0;
    if(released)input->capture=0;
    return true;
}
bool ndb_route_secondary(struct nwc_service *ipc,struct ndb_input *input,int width,int height,int x,int y,uint32_t modifiers,bool blocked){
 if(!input||blocked||input->capture)return false;
 uint32_t id=ndb_hit_top(ipc,width,height,input->raised,x,y);
 if(!id)return false;
 const struct ws_window *w=ws_find(ipc->windows,id);
 if(w){
  int64_t rx=(int64_t)x-w->bounds.x,ry=(int64_t)y-w->bounds.y;
  if(rx>=INT32_MIN&&rx<=INT32_MAX&&ry>=INT32_MIN&&ry<=INT32_MAX){
   input->focus=input->raised=id;
   (void)nwc_send_pointer(ipc,id,(int32_t)rx,(int32_t)ry,2u,modifiers);
  }
 }
 return true;
}
bool ndb_route_keyboard(struct nwc_service *ipc,struct ndb_input *input,int width,int height,
                    uint32_t key,uint32_t modifiers,bool blocked,uint32_t cp)
{
    if(!input)return false;
    if(blocked){input->focus=0;return false;}
    uint32_t id=input->focus;
    if(!id)return false;
    if(!focus_visible(ipc,width,height,id))input->focus=0;
    else (void)nwc_post_keyboard(ipc,id,key,modifiers,cp);
    /* A full queue or revoked port must not reroute this key to a legacy app. */
    return true;
}

bool ndb_route_key(struct nwc_service *ipc,struct ndb_input *input,int width,int height,uint32_t key,uint32_t modifiers,bool blocked){
 return ndb_route_keyboard(ipc,input,width,height,key,modifiers,blocked,0);
}
enum nwc_status ndb_request_close(struct nwc_service *ipc,const struct ndb_input *input,
                                  int width,int height,uint32_t expected_window)
{
    if(!ipc||!input||!expected_window)return NWC_INVALID;
    if(input->focus!=expected_window||input->capture||
       !focus_visible(ipc,width,height,expected_window))return NWC_DENIED;
    return nwc_send_key(ipc,expected_window,0x3eu,DESK_ALT,true);
}

bool ndb_cycle_focus(const struct nwc_service *ipc,struct ndb_input *input,int width,int height)
{
    if(!input||input->capture)return false;
    if(!ipc||!ipc->ready||!ipc->windows){input->focus=0;input->raised=0;return false;}
    uint32_t last=0,previous=0,target=0;
    bool found=false;
    unsigned count=0;
    for(unsigned i=0;i<ws_capacity(ipc->windows);++i){
        struct ndb_seen v;
        if(!visible_record(ipc,&ws_records_const(ipc->windows)[i],width,height,&v))continue;
        if(v.window_id==input->focus){found=true;target=previous;}
        previous=last=v.window_id;
        ++count;
    }
    if(!count){input->focus=0;input->raised=0;return false;}
    if(found&&count==1)return false;
    input->focus=target?target:last;
    input->raised=input->focus;
    return true;
}

/* Panel coordinates intentionally preserve the previous five-slot layout. */
struct desk_box ndb_task_box(int width,int height,unsigned slots,unsigned index)
{
    if(width<800||height<600||slots<NDB_LEGACY_TASKS||
       slots>NDB_MAX_LEGACY_TASKS+NWC_PORTS||index>=slots)return (struct desk_box){0};
    int step=(width-252)/(int)slots;
    if(step>160)step=160;
    return (struct desk_box){164+(int)index*step,height-52,step-4,48};
}
bool ndb_task_equal(const struct nwc_task *a,const struct nwc_task *b)
{
    return a&&b&&a->window_id&&a->window_id==b->window_id&&a->pid==b->pid&&
           a->session_id==b->session_id&&a->generation==b->generation&&
           a->root==b->root&&a->minimized==b->minimized;
}
bool ndb_task_panel_update(const struct nwc_service *ipc,struct ndb_task_panel *panel,
                           int width,int height,unsigned legacy,uint32_t focus,
                           struct desk_damage *damage)
{
    if(!panel||!damage||legacy>NDB_MAX_LEGACY_TASKS||width<800||height<600||
       panel->count>NWC_PORTS)return false;
    struct ndb_task_panel next={0};
    next.legacy=legacy;
    size_t n=nwc_task_snapshot(ipc,next.tasks,NWC_PORTS);
    if(n>NWC_PORTS)return false;
    next.count=(unsigned)n;next.slots=legacy+next.count;
    if(next.slots<NDB_LEGACY_TASKS)next.slots=NDB_LEGACY_TASKS;
    for(unsigned i=0;i<next.count;++i)
        if(next.tasks[i].window_id==focus&&!next.tasks[i].minimized)next.focus=focus;
    bool changed=false;
    if((panel->count||next.count)&&(panel->legacy!=legacy||panel->slots!=next.slots)){
        desk_damage_add(damage,(struct desk_box){164,height-52,width-266,48});
        changed=true;
    }else{
        for(unsigned i=0;i<panel->count||i<next.count;++i){
            if(i<panel->count&&i<next.count&&ndb_task_equal(&panel->tasks[i],&next.tasks[i])&&
               (panel->focus==panel->tasks[i].window_id)==(next.focus==next.tasks[i].window_id))continue;
            desk_damage_add(damage,ndb_task_box(width,height,next.slots,legacy+i));
            changed=true;
        }
    }
    *panel=next;
    return changed;
}
const struct nwc_task *ndb_task_hit(const struct ndb_task_panel *panel,int width,int height,
                                    unsigned legacy,int x,int y)
{
    if(!panel||panel->legacy!=legacy||panel->count>NWC_PORTS)return 0;
    for(unsigned i=0;i<panel->count;++i){
        struct desk_box b=ndb_task_box(width,height,panel->slots,legacy+i);
        if(b.w>0&&x>=b.x&&y>=b.y&&(int64_t)x-b.x<b.w&&(int64_t)y-b.y<b.h)
            return &panel->tasks[i];
    }
    return 0;
}

bool ndb_task_get(const struct nwc_service *ipc,uint32_t window,struct nwc_task *out)
{
    return nwc_task_lookup(ipc,window,out);
}
bool ndb_task_current(const struct nwc_service *ipc,const struct nwc_task *token)
{
    struct nwc_task current;
    return token&&ndb_task_get(ipc,token->window_id,&current)&&ndb_task_equal(token,&current);
}
struct desk_box ndb_task_hover_box(const struct ndb_task_panel *panel,int width,int height,
                                    const struct nwc_task *token)
{
    if(!panel||panel->count>NWC_PORTS||!token||!token->window_id)return (struct desk_box){0};
    for(unsigned i=0;i<panel->count;++i)
        if(ndb_task_equal(&panel->tasks[i],token))
            return ndb_task_box(width,height,panel->slots,panel->legacy+i);
    return (struct desk_box){0};
}
