#include <styleos/desktop_v0.h>
#include "desktop_font.inc"
#include "desktop_app_icons.inc"

static const struct desktop_surface *fb;
static int width, height;
/* One offscreen strip instead of allocating a second full-size framebuffer.
 * Even a small cursor box is painted completely before GOP writes begin. */
enum { DESK_MAX_WIDTH = 4096, STRIP_HEIGHT = 32 };
static uint32_t strip[DESK_MAX_WIDTH * STRIP_HEIGHT];
static struct desk_box clip;

static int lo(int a, int b) { return a < b ? a : b; }
static int hi(int a, int b) { return a > b ? a : b; }
static bool intersects(struct desk_box a, struct desk_box b)
{
    return a.w > 0 && a.h > 0 && b.w > 0 && b.h > 0 &&
           a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
bool desk_box_equal(struct desk_box a, struct desk_box b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}
bool desk_clip_visible(struct desk_box b) { return intersects(clip, b); }

void desk_damage_add(struct desk_damage *d, struct desk_box b)
{
    if (d->all || b.w <= 0 || b.h <= 0) return;
    for (unsigned i = 0; i < d->count;) {
        struct desk_box a = d->boxes[i];
        if (!intersects(a, b)) { ++i; continue; }
        int x = lo(a.x, b.x), y = lo(a.y, b.y);
        struct desk_box u = {x, y, hi(a.x + a.w, b.x + b.w) - x, hi(a.y + a.h, b.y + b.h) - y};
        /* Do not turn a diagonal or distant pointer move into a large update. */
        if (u.w * u.h > a.w * a.h + b.w * b.h) { ++i; continue; }
        b = u;
        d->boxes[i] = d->boxes[--d->count];
        i = 0;
    }
    if (d->count == DESK_DAMAGE_CAPACITY) d->all = true;
    else d->boxes[d->count++] = b;
}

void desk_draw_init(const struct desktop_surface *surface)
{
    fb = surface;
    width = (int)surface->width;
    height = (int)surface->height;
}

size_t desk_present(const struct desk_damage *damage, void (*draw_scene)(void))
{
    size_t writes = 0;
    if (width > DESK_MAX_WIDTH) return 0;
    for (unsigned at = 0; at < (damage->all ? 1u : damage->count); ++at) {
        struct desk_box b = damage->all ? (struct desk_box){0, 0, width, height} : damage->boxes[at];
        int x = hi(0, b.x), end = lo(width, b.x + b.w);
        if (x >= end) continue;
        int bottom = lo(height, b.y + b.h);
        for (int y = hi(0, b.y); y < bottom; y += STRIP_HEIGHT) {
            clip = (struct desk_box){x, y, end - x, lo(STRIP_HEIGHT, bottom - y)};
            draw_scene();
            for (int row = 0; row < clip.h; ++row) {
                volatile uint32_t *to = (volatile uint32_t *)fb->base + (size_t)(y + row) * fb->stride + x;
                const uint32_t *from = strip + (size_t)row * clip.w;
                for (int col = 0; col < clip.w; ++col) to[col] = from[col];
            }
            writes += (size_t)clip.w * clip.h;
        }
    }
    clip = (struct desk_box){0};
    return writes;
}

static uint32_t native(uint32_t c)
{
    if (fb->format == DESKTOP_BGR_BYTES) return c;
    return (c & 0xff00u) | ((c & 0xffu) << 16) | ((c >> 16) & 0xffu);
}

void desk_fill(int x, int y, int w, int h, uint32_t rgb)
{
    int x1 = x + w, y1 = y + h;
    x = hi(x, clip.x);
    y = hi(y, clip.y);
    x1 = lo(x1, clip.x + clip.w);
    y1 = lo(y1, clip.y + clip.h);
    if (x >= x1 || y >= y1) return;
    uint32_t color = native(rgb);
    uint32_t *line = strip + (size_t)(y - clip.y) * clip.w + (x - clip.x);
    for (int row = y; row < y1; ++row, line += clip.w)
        for (int col = 0; col < x1 - x; ++col) line[col] = color;
}

static uint32_t mix(uint32_t a, uint32_t b, unsigned t, unsigned max)
{
    unsigned r = (((a >> 16) & 255) * (max - t) + ((b >> 16) & 255) * t) / max;
    unsigned g = (((a >> 8) & 255) * (max - t) + ((b >> 8) & 255) * t) / max;
    unsigned v = ((a & 255) * (max - t) + (b & 255) * t) / max;
    return r << 16 | g << 8 | v;
}

void desk_wallpaper(void)
{
    /* Navy background and two low angular folds from the reference. */
    for (int row = clip.y; row < clip.y + clip.h; ++row) {
        int t = row * 864 / height;
        uint32_t ground = t < 480 ? mix(0x192332, 0x1d2a3e, (unsigned)t, 480) :
                         mix(0x1d2a3e, 0x162031, (unsigned)(t - 480), 384);
        desk_fill(0, row, width, 1, ground);
        int rising = 1536 - (t - 614) * 5;
        if (rising < 1536) {
            int x = rising > 0 ? rising * width / 1536 : 0;
            desk_fill(x, row, width - x, 1, 0x29364a);
        }
        int left = 933 - (t - 714) * 7;
        int right = 933 + (t - 714) * 13;
        if (t >= 714) desk_fill(left * width / 1536, row,
                               (right - left) * width / 1536, 1, 0x223047);
    }
}

void desk_round(struct desk_box b, uint32_t rgb)
{
    if (b.w < 10 || b.h < 10) { desk_fill(b.x, b.y, b.w, b.h, rgb); return; }
    desk_fill(b.x + 4, b.y, b.w - 8, 1, rgb);
    desk_fill(b.x + 2, b.y + 1, b.w - 4, 2, rgb);
    desk_fill(b.x, b.y + 3, b.w, b.h - 6, rgb);
    desk_fill(b.x + 2, b.y + b.h - 3, b.w - 4, 2, rgb);
    desk_fill(b.x + 4, b.y + b.h - 1, b.w - 8, 1, rgb);
}

void desk_outline(struct desk_box b, uint32_t rgb)
{
    desk_fill(b.x + 4, b.y, b.w - 8, 1, rgb);
    desk_fill(b.x + 4, b.y + b.h - 1, b.w - 8, 1, rgb);
    desk_fill(b.x, b.y + 3, 1, b.h - 6, rgb);
    desk_fill(b.x + b.w - 1, b.y + 3, 1, b.h - 6, rgb);
    desk_fill(b.x + 1, b.y + 1, 3, 1, rgb);
    desk_fill(b.x + b.w - 4, b.y + 1, 3, 1, rgb);
    desk_fill(b.x + 1, b.y + b.h - 2, 3, 1, rgb);
    desk_fill(b.x + b.w - 4, b.y + b.h - 2, 3, 1, rgb);
}

static int positive(int n) { return n < 0 ? -n : n; }
void desk_line(int x, int y, int ex, int ey, uint32_t rgb)
{
    int dx = positive(ex - x), dy = -positive(ey - y);
    int sx = x < ex ? 1 : -1, sy = y < ey ? 1 : -1, e = dx + dy;
    for (;;) {
        desk_fill(x, y, 1, 1, rgb);
        if (x == ex && y == ey) break;
        int p = e * 2;
        if (p >= dy) { e += dy; x += sx; }
        if (p <= dx) { e += dx; y += sy; }
    }
}

uint32_t desk_utf8(const char *s, size_t n, size_t *used)
{
    *used = 0;
    if (!n) return 0;
    uint8_t a = (uint8_t)s[0];
    *used = 1;
    if (a < 0x80) return a;
    unsigned bytes = a < 0xc2 ? 0 : a < 0xe0 ? 2 : a < 0xf0 ? 3 : a < 0xf5 ? 4 : 0;
    if (!bytes || n < bytes) return 0xfffd;
    uint32_t cp = a & ((1u << (7 - bytes)) - 1);
    for (unsigned i = 1; i < bytes; ++i) {
        uint8_t b = (uint8_t)s[i];
        if ((b & 0xc0) != 0x80) return 0xfffd;
        cp = cp << 6 | (b & 0x3f);
    }
    if ((bytes == 3 && cp < 0x800) || (bytes == 4 && cp < 0x10000) ||
        (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) return 0xfffd;
    *used = bytes;
    return cp;
}

int desk_glyph(int x, int y, int right, uint32_t cp, uint32_t rgb)
{
    const struct desk_font_glyph *f = desk_font_lookup(cp);
    if (!desk_clip_visible((struct desk_box){x, y, 16, 20})) return f->step;
    uint32_t color = native(rgb);
    for (int row = 0; row < 20; ++row) {
        int yy = y + row;
        if (yy < clip.y || yy >= clip.y + clip.h) continue;
        uint32_t mask = f->rows[row];
        uint32_t *line = strip + (size_t)(yy - clip.y) * clip.w;
        for (int col = 0; mask && x + col < right; ++col, mask >>= 2) {
            int xx = x + col;
            unsigned alpha = mask & 3;
            if (alpha && xx >= clip.x && xx < clip.x + clip.w) {
                int i = xx - clip.x;
                line[i] = alpha == 3 ? color : mix(line[i], color, alpha, 3);
            }
        }
    }
    return f->step;
}

int desk_text(int x, int y, int right, const char *label, uint32_t rgb)
{
    size_t len = 0;
    while (label[len]) ++len;
    for (size_t off = 0; off < len && x < right;) {
        size_t n;
        uint32_t cp = desk_utf8(label + off, len - off, &n);
        x += desk_glyph(x, y, right, cp, rgb);
        off += n;
    }
    return x;
}

#ifdef STYLEOS_INSTALLED_STYLEFS
static int scaled_step(uint32_t cp,unsigned size){
    return hi(1,(desk_font_lookup(cp)->step*(int)size+10)/20);
}
void desk_text_scaled(int x,int y,int w,const char *s,uint32_t rgb,unsigned size,bool bold,bool right){
    if(!s||w<=0||size<10||size>28||!desk_clip_visible((struct desk_box){x,y,w,(int)size}))return;
    size_t len=0;while(s[len])++len;
    int edge=x+w;
    /* Fit within the already allocated text rectangle; avoid clipping
     * longer translated labels when the modal requests larger type. */
    while(size>10){
        int total=0;
        for(size_t off=0;off<len&&total<=w;){
            size_t n;uint32_t cp=desk_utf8(s+off,len-off,&n);
            total+=scaled_step(cp,size);off+=n;
        }
        if(total<=w)break;
        --size;
    }
    if(right){
        int total=0;
        for(size_t off=0;off<len&&total<w;){
            size_t n;uint32_t cp=desk_utf8(s+off,len-off,&n);
            total+=scaled_step(cp,size);off+=n;
        }
        if(total<w)x+=w-total;
    }
    uint32_t color=native(rgb);
    for(size_t off=0;off<len&&x<edge;){
        size_t n;uint32_t cp=desk_utf8(s+off,len-off,&n);off+=n;
        const struct desk_font_glyph *f=desk_font_lookup(cp);
        int step=scaled_step(cp,size);
        int cols=hi(1,(16*(int)size+19)/20);
        for(unsigned row=0;row<size;row++){
            int yy=y+(int)row;if(yy<clip.y||yy>=clip.y+clip.h)continue;
            uint32_t mask=f->rows[row*20/size];
            uint32_t *line=strip+(size_t)(yy-clip.y)*clip.w;
            for(int col=0;col<cols&&x+col<edge;col++){
                int xx=x+col;if(xx<clip.x||xx>=clip.x+clip.w)continue;
                unsigned src=(unsigned)col*20/size;
                if(src>=16)continue;
                unsigned alpha=(mask>>(src*2))&3u;
                if(bold&&src&&col<step)alpha=(unsigned)hi((int)alpha,(int)((mask>>((src-1)*2))&3u));
                if(alpha){int i=xx-clip.x;line[i]=alpha==3?color:mix(line[i],color,alpha,3);}
            }
        }
        x+=step;
    }
}
#endif

#ifdef STYLEOS_CLEAN_INSTALLED_130
static enum desk_boot_stage boot_stage;
static void boot_centered(int y,const char *label,unsigned size,uint32_t color){
    size_t len=0;while(label[len])++len;
    int w=0;
    for(size_t at=0;at<len;){size_t n;uint32_t cp=desk_utf8(label+at,len-at,&n);w+=scaled_step(cp,size);at+=n;}
    desk_text_scaled((width-w)/2,y,w+2,label,color,size,false,false);
}
static void boot_scene(void){
    /* Minimal startup surface: no wallpaper, logo, or estimated percent.
     * The moving segment represents the stage entered, not elapsed time. */
    desk_fill(0,0,width,height,0x1f2023);
    int center=width/2,y=height/2;
    boot_centered(y-28,"Запуск",28,0xf1efe9);
    const int full=width/4,seg=full/4,bar_y=y+24;
    desk_fill(center-full/2,bar_y,full,4,0x3a3c40);
    desk_fill(center-full/2+(int)((unsigned)boot_stage-1)*seg,bar_y,seg,4,0xe9ab58);
}
size_t desk_boot_screen_132(const struct desktop_surface *surface,enum desk_boot_stage stage){
    if(stage<DESK_BOOT_KERNEL||stage>DESK_BOOT_INTERFACE||!desktop_surface_valid(surface))return 0;
    boot_stage=stage;desk_draw_init(surface);
    return desk_present(&(struct desk_damage){.all=true},boot_scene);
}
static struct desk_welcome_132 welcome132;
static struct desk_box welcome_box(int w,int h,int x,int y,int bw,int bh){
    return (struct desk_box){x*w/1024,y*h/768,bw*w/1024,bh*h/768};
}
static void welcome_text(int x,int y,int w,const char *label,uint32_t color,unsigned size,bool right){
    struct desk_box b=welcome_box(width,height,x,y,w,32);
    desk_text_scaled(b.x,b.y,b.w,label,color,size,false,right);
}
void desk_avatar_132(struct desk_box b){
    desk_round(b,0x243040);desk_outline(b,0x586272);
    desk_round((struct desk_box){b.x+b.w*3/8,b.y+b.h/5,b.w/4,b.h/4},0xa7b0be);
    desk_round((struct desk_box){b.x+b.w/4,b.y+b.h*5/9,b.w/2,b.h/4},0xa7b0be);
}
static void welcome_control132(int x,unsigned icon,bool enabled){
    struct desk_box b=welcome_box(width,height,x,688,27,36);
    desk_round(b,0x172334);desk_outline(b,0x586272);
    int size=b.w-8;if(size>b.h-8)size=b.h-8;
    if(icon==DESK_INFO)desk_avatar_132((struct desk_box){b.x+(b.w-size)/2,b.y+(b.h-size)/2,size,size});
    else desk_icon(b.x+(b.w-size)/2,b.y+(b.h-size)/2,size,icon,enabled?0xe7ebf1:0x626e80);
    if(!enabled&&icon==DESK_INFO)desk_line(b.x+3,b.y+b.h-4,b.x+b.w-4,b.y+3,0x626e80);
}
static void welcome_cursor132(int x,int y){
    if(x<0||y<0)return;
    desk_line(x,y,x+8,y+12,0xe7ebf1);
    desk_line(x,y,x,y+12,0xe7ebf1);
    desk_line(x,y+12,x+8,y+12,0xe7ebf1);
}
static void welcome_scene132(void){
    const uint32_t fg=0xe7ebf1,muted=0xa7b0be,amber=0xe9ab58;
    desk_wallpaper();
    struct desk_box logo=welcome_box(width,height,29,39,20,20);
    desk_fill(logo.x,logo.y+logo.h/2,logo.w/2,logo.h/2,fg);
    desk_fill(logo.x+logo.w/2,logo.y,logo.w/2,logo.h/2,fg);
    welcome_text(60,40,120,"StyleOS",fg,20,false);
    if(welcome132.clock){
        char t[]={ '0'+welcome132.hour/10,'0'+welcome132.hour%10,':','0'+welcome132.minute/10,'0'+welcome132.minute%10,0};
        welcome_text(850,40,145,t,fg,28,true);
    }
    boot_centered(height*202/768,"Добро пожаловать",28,fg);
    welcome_text(373,265,279,"Выберите пользователя",muted,15,false);
    struct desk_box row=welcome_box(width,height,373,289,279,51);
    desk_round(row,0x243040);desk_outline(row,amber);
    desk_avatar_132(welcome_box(width,height,382,299,23,30));
    welcome_text(413,305,207,welcome132.name,fg,20,false);
    if(welcome132.previous)welcome_text(339,305,25,"<",amber,22,false);
    if(welcome132.next)welcome_text(665,305,25,">",amber,22,false);
    welcome_text(382,365,279,"+ Создать пользователя",muted,16,false);
    struct desk_box button=welcome_box(width,height,373,421,279,45);
    desk_round(button,amber);
    boot_centered(button.y+(button.h-18)/2,"Войти",18,0x20232b);
    welcome_control132(937,DESK_RESTART,true);
    welcome_control132(967,DESK_POWER,welcome132.can_poweroff);
    welcome_cursor132(welcome132.pointer_x,welcome132.pointer_y);
}
static bool welcome_valid(const struct desktop_surface *s,const struct desk_welcome_132 *view){
    return view&&view->name&&desktop_surface_valid(s)&&s->width>=800&&s->height>=600&&
       (!view->clock||(view->hour<=23&&view->minute<=59))&&view->pointer_x>=0&&view->pointer_y>=0&&
       (unsigned)view->pointer_x<s->width&&(unsigned)view->pointer_y<s->height;
}
size_t desk_welcome_screen_132(const struct desktop_surface *s,const struct desk_welcome_132 *view){
    if(!welcome_valid(s,view))return 0;
    welcome132=*view;desk_draw_init(s);
    size_t count=desk_present(&(struct desk_damage){.all=true},welcome_scene132);
    welcome132=(struct desk_welcome_132){0};return count;
}
size_t desk_welcome_move_132(const struct desktop_surface *s,const struct desk_welcome_132 *view,int old_x,int old_y){
    if(!welcome_valid(s,view)||old_x<0||old_y<0||(unsigned)old_x>=s->width||(unsigned)old_y>=s->height||
       (old_x==view->pointer_x&&old_y==view->pointer_y))return 0;
    struct desk_damage damage={0};
    desk_damage_add(&damage,(struct desk_box){old_x,old_y,9,13});
    desk_damage_add(&damage,(struct desk_box){view->pointer_x,view->pointer_y,9,13});
    welcome132=*view;desk_draw_init(s);
    size_t count=desk_present(&damage,welcome_scene132);
    welcome132=(struct desk_welcome_132){0};return count;
}
static bool welcome_inside(struct desk_box b,int x,int y){return x>=b.x&&x-b.x<b.w&&y>=b.y&&y-b.y<b.h;}
enum desk_welcome_action desk_welcome_hit_132(const struct desktop_surface *s,int x,int y,bool can_poweroff){
    if(!desktop_surface_valid(s)||s->width<800||s->height<600||x<0||y<0||(unsigned)x>=s->width||(unsigned)y>=s->height)return DESK_WELCOME_NONE;
    int w=(int)s->width,h=(int)s->height;
    if(welcome_inside(welcome_box(w,h,329,289,40,51),x,y))return DESK_WELCOME_PREVIOUS;
    if(welcome_inside(welcome_box(w,h,657,289,40,51),x,y))return DESK_WELCOME_NEXT;
    if(welcome_inside(welcome_box(w,h,373,350,279,45),x,y))return DESK_WELCOME_CREATE;
    if(welcome_inside(welcome_box(w,h,373,421,279,45),x,y))return DESK_WELCOME_ENTER;
    if(welcome_inside(welcome_box(w,h,937,688,27,36),x,y))return DESK_WELCOME_RESTART;
    if(can_poweroff&&welcome_inside(welcome_box(w,h,967,688,27,36),x,y))return DESK_WELCOME_POWEROFF;
    return DESK_WELCOME_NONE;
}

static struct desk_lock_132 lock132;
static void lock_scene132(void){
    const uint32_t fg=0xe7ebf1,muted=0xa7b0be;
    desk_wallpaper();
    struct desk_box logo=welcome_box(width,height,29,39,20,20);
    desk_fill(logo.x,logo.y+logo.h/2,logo.w/2,logo.h/2,fg);
    desk_fill(logo.x+logo.w/2,logo.y,logo.w/2,logo.h/2,fg);
    welcome_text(60,40,120,"StyleOS",fg,20,false);
    boot_centered(height*202/768,"Экран заблокирован",28,fg);
    if(lock132.clock){
        char t[]={ '0'+lock132.hour/10,'0'+lock132.hour%10,':','0'+lock132.minute/10,'0'+lock132.minute%10,0};
        welcome_text(850,40,145,t,fg,28,true);
    }
    desk_avatar_132(welcome_box(width,height,487,260,50,66));
    boot_centered(height*338/768,lock132.name,20,fg);
    if(lock132.password){
      struct desk_box field=welcome_box(width,height,373,368,279,39);
      desk_round(field,0x151f2d);desk_outline(field,0x586272);
      welcome_text(383,380,259,*lock132.mask?lock132.mask:"Пароль",muted,16,false);
    }
    struct desk_box button=welcome_box(width,height,373,421,279,45);
    desk_round(button,0xe9ab58);
    boot_centered(button.y+(button.h-18)/2,"Разблокировать",18,0x20232b);
    welcome_control132(907,DESK_INFO,lock132.can_switch);
    welcome_control132(937,DESK_RESTART,true);
    welcome_control132(967,DESK_POWER,lock132.can_poweroff);
    welcome_cursor132(lock132.pointer_x,lock132.pointer_y);
}
static bool lock_valid132(const struct desktop_surface *s,const struct desk_lock_132 *v){
    return v&&v->name&&v->mask&&desktop_surface_valid(s)&&s->width>=800&&s->height>=600&&
        (!v->clock||(v->hour<=23&&v->minute<=59))&&
        ((v->pointer_x==-1&&v->pointer_y==-1)||(v->pointer_x>=0&&v->pointer_y>=0&&
        (unsigned)v->pointer_x<s->width&&(unsigned)v->pointer_y<s->height));
}
size_t desk_lock_view_132(const struct desktop_surface *s,const struct desk_lock_132 *v){
    if(!lock_valid132(s,v))return 0;
    lock132=*v;desk_draw_init(s);
    size_t n=desk_present(&(struct desk_damage){.all=true},lock_scene132);
    lock132=(struct desk_lock_132){0};return n;
}
size_t desk_lock_move_132(const struct desktop_surface *s,const struct desk_lock_132 *v,int x,int y){
    if(!lock_valid132(s,v)||x<0||y<0||v->pointer_x<0||(unsigned)x>=s->width||(unsigned)y>=s->height||
       (x==v->pointer_x&&y==v->pointer_y))return 0;
    struct desk_damage d={0};desk_damage_add(&d,(struct desk_box){x,y,9,13});
    desk_damage_add(&d,(struct desk_box){v->pointer_x,v->pointer_y,9,13});
    lock132=*v;desk_draw_init(s);size_t n=desk_present(&d,lock_scene132);
    lock132=(struct desk_lock_132){0};return n;
}
size_t desk_lock_screen_132(const struct desktop_surface *s,const char *name,const char *mask,bool password){
    return desk_lock_view_132(s,&(struct desk_lock_132){.name=name,.mask=mask,.password=password,.pointer_x=-1,.pointer_y=-1});
}
enum desk_welcome_action desk_lock_hit_132(const struct desktop_surface *s,int x,int y,bool can_switch,bool can_poweroff){
    if(!desktop_surface_valid(s)||s->width<800||s->height<600||x<0||y<0||(unsigned)x>=s->width||(unsigned)y>=s->height)return DESK_WELCOME_NONE;
    int w=(int)s->width,h=(int)s->height;
    if(welcome_inside(welcome_box(w,h,373,421,279,45),x,y))return DESK_WELCOME_ENTER;
    if(can_switch&&welcome_inside(welcome_box(w,h,907,688,27,36),x,y))return DESK_WELCOME_SWITCH;
    if(welcome_inside(welcome_box(w,h,937,688,27,36),x,y))return DESK_WELCOME_RESTART;
    if(can_poweroff&&welcome_inside(welcome_box(w,h,967,688,27,36),x,y))return DESK_WELCOME_POWEROFF;
    return DESK_WELCOME_NONE;
}
static const char *setup_title132,*setup_value132,*setup_hint132;
static bool terminal132;
static void setup_scene132(void){
    desk_wallpaper();
    boot_centered(height*202/768,terminal132?setup_title132:"Первоначальная настройка",28,0xe7ebf1);
    if(!terminal132)welcome_text(373,265,279,setup_title132,0xe7ebf1,18,false);
    struct desk_box row=welcome_box(width,height,373,289,279,51);
    desk_round(row,0x243040);desk_outline(row,0xe9ab58);
    if(terminal132)boot_centered(row.y+(row.h-18)/2,setup_value132,16,0xe7ebf1);
    else welcome_text(391,305,250,setup_value132,0xe7ebf1,20,false);
    boot_centered(height*375/768,setup_hint132,16,0xa7b0be);
}
size_t desk_setup_screen_132(const struct desktop_surface *s,const char *title,const char *value,const char *hint){
    if(!desktop_surface_valid(s)||s->width<800||s->height<600||!title||!value||!hint)return 0;
    setup_title132=title;setup_value132=value;setup_hint132=hint;desk_draw_init(s);
    size_t n=desk_present(&(struct desk_damage){.all=true},setup_scene132);
    setup_title132=setup_value132=setup_hint132=0;return n;
}
size_t desk_terminal_screen_132(const struct desktop_surface *s,const char *title,const char *value,const char *hint){
    terminal132=true;size_t n=desk_setup_screen_132(s,title,value,hint);terminal132=false;return n;
}

#endif

static void app_icon(int x, int y, int size, unsigned app)
{
    if (size <= 0 || !desk_clip_visible((struct desk_box){x, y, size, size})) return;
    const uint16_t *bitmap = app_icon_pixels[app];
    int left = hi(x, clip.x), right = lo(x + size, clip.x + clip.w);
    for (int row = hi(y, clip.y); row < lo(y + size, clip.y + clip.h); ++row) {
        const uint16_t *src = bitmap + (row - y) * DESK_ICON_PIXELS / size * DESK_ICON_PIXELS;
        uint32_t *dst = strip + (size_t)(row - clip.y) * clip.w + (left - clip.x);
        for (int col = left; col < right; ++col, ++dst) {
            uint16_t p = src[(col - x) * DESK_ICON_PIXELS / size];
            unsigned a = p & 15;
            if (!a) continue;
            uint32_t color = native(((p >> 12) & 15) * 17u << 16 |
                                    ((p >> 8) & 15) * 17u << 8 | ((p >> 4) & 15) * 17u);
            *dst = a == 15 ? color : mix(*dst, color, a, 15);
        }
    }
}

void desk_icon(int x, int y, int size, unsigned icon, uint32_t rgb)
{
    if (icon >= DESK_APP_SETTINGS && icon <= DESK_APP_DOCUMENTS) {
        app_icon(x, y, size, icon - DESK_APP_SETTINGS);
        return;
    }
    int b = size, r = b - 2;
    switch (icon) {
    case DESK_DRIVE: {
        int top = y + b / 4, thick = hi(1, b / 18);
        desk_round((struct desk_box){x, top, b, b * 3 / 5}, rgb);
        desk_round((struct desk_box){x + thick, top + thick, b - 2 * thick, b * 3 / 5 - 2 * thick}, 0x263345);
        desk_fill(x + b / 5, top + b / 3, thick + 1, thick + 1, rgb);
        desk_fill(x + b * 2 / 5, top + b / 3, thick + 1, thick + 1, rgb);
        break;
    }
    case DESK_FILE_MANAGER: {
        /* App shortcut: a split-pane window, never a standalone folder.
         * Keep the silhouette legible at 23 px on the taskbar as well. */
        int top = y + b / 8, h = b * 3 / 4, t = hi(1, b / 18);
        desk_round((struct desk_box){x, top, b, h}, 0xa2bbd4);
        desk_round((struct desk_box){x + t, top + t, b - 2*t, h - 2*t}, 0x1c2b3e);
        desk_fill(x + 2*t, top + 2*t, b - 4*t, b / 6, 0x496680);
        int row = top + b / 3;
        desk_fill(x + b / 7, row, b / 4, h - b / 3 - 2*t, 0x6d88a7);
        for (int line = 0; line < 2; ++line) {
            int yy = row + line * b / 6;
            desk_fill(x + b / 2, yy, b / 9, b / 9, 0xe7be80);
            desk_fill(x + 2*b / 3, yy + t, b / 5, t, rgb);
        }
        break;
    }
    case DESK_FOLDER:
        desk_round((struct desk_box){x, y + b / 7, b * 5 / 8, b / 2}, rgb);
        desk_round((struct desk_box){x, y + b / 4, b, b * 2 / 3}, rgb);
        desk_fill(x + 2, y + b / 4 + 1, b - 4, 1, mix(rgb, 0xffffff, 1, 4));
        break;
    case DESK_PAPER:
        x += b / 8; y += b / 12; b -= b / 4;
        desk_round((struct desk_box){x, y, b, b + b / 8}, rgb);
        for (int i = 0; i < 3; ++i)
            desk_fill(x + b / 5, y + b / 4 + i * b / 5,
                      b * (i == 2 ? 2 : 3) / 5, 2, 0x283347);
        break;
    case DESK_LOGO:
        desk_fill(x, y + b / 2, b * 3 / 4, b / 3, rgb);
        desk_fill(x + b / 3, y + b / 6, b * 2 / 3, b / 3, rgb);
        break;
    case DESK_TASK:
        desk_fill(x + 2, y + b / 2, b / 6, b / 2, rgb);
        desk_fill(x + b / 3, y + b / 3, b / 6, b * 2 / 3, rgb);
        desk_fill(x + b * 2 / 3, y + 2, b / 6, b - 2, rgb);
        break;
    default:
        for (int row = 0; row < b; ++row) for (int col = 0; col < b; ++col) {
            int dx = col * 2 + 1 - b, dy = row * 2 + 1 - b;
            int d = dx * dx + dy * dy;
            if (d <= b * b && d >= r * r &&
                !((icon == DESK_POWER && row < b / 5) ||
                  (icon == DESK_RESTART && col >= b * 3 / 4 && row < b / 4)))
                desk_fill(x + col, y + row, 1, 1, rgb);
        }
        if (icon == DESK_INFO) {
            desk_fill(x + b / 2 - 1, y + b / 4, 2, 2, rgb);
            desk_fill(x + b / 2 - 1, y + b / 2, 2, b / 4, rgb);
        } else if (icon == DESK_POWER) desk_fill(x + b / 2 - 1, y, 2, b / 2, rgb);
        else {
            desk_line(x + b - 2, y + 1, x + b - 2, y + b / 3, rgb);
            desk_line(x + b - 2, y + b / 3, x + b * 2 / 3, y + b / 3, rgb);
        }
        break;
    }
}
