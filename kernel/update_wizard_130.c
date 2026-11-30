#include <styleos/update_wizard_130.h>

static bool scratch_disjoint(const void *a,size_t n,const void *b,size_t m){
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return x&&y&&n&&m&&n<=UINTPTR_MAX-x&&m<=UINTPTR_MAX-y&&(x+n<=y||y+m<=x);
}
static bool scratch_shape(const struct uw_scratch *s){
    return s&&s->base&&s->capacity&&s->capacity<=UW_SCRATCH_LIMIT&&
        s->used<=s->capacity&&scratch_disjoint(s,sizeof *s,s->base,s->capacity);
}
static void scratch_zero(uint8_t *b,size_t n){
    volatile uint8_t *p=b;for(size_t i=0;i<n;i++)p[i]=0;
}
bool uw_scratch_init(struct uw_scratch *s,uint8_t *b,size_t n){
    if(!s||s->base||s->capacity||s->used||s->serial||n>UW_SCRATCH_LIMIT||
       !scratch_disjoint(s,sizeof *s,b,n))return false;
    scratch_zero(b,n);
    s->base=b;s->capacity=n;return true;
}
bool uw_scratch_take(struct uw_scratch *s,size_t n,uint64_t *serial){
    if(!scratch_shape(s)||s->used||!n||n>s->capacity||s->serial==UINT64_MAX||
       !scratch_disjoint(s,sizeof *s,serial,sizeof *serial)||
       !scratch_disjoint(s->base,s->capacity,serial,sizeof *serial))return false;
    scratch_zero(s->base,n);s->used=n;*serial=++s->serial;return true;
}
bool uw_scratch_drop(struct uw_scratch *s,uint64_t serial){
    if(!scratch_shape(s)||!s->used||!serial||serial!=s->serial)return false;
    scratch_zero(s->base,s->used);s->used=0;return true;
}
void uw_reset(struct uw_state *s){if(s)*s=(struct uw_state){.screen=UW_SOURCE};}
static bool failed(struct uw_state *s,enum uw_failure reason){
    s->failure=reason;s->screen=UW_FAILED;return false;
}
bool uw_verify(struct uw_state *s,struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
               const struct sd64_key *name,const uint8_t key[32],uint8_t *scratch,size_t capacity){
    if(!s||s->screen!=UW_SOURCE)return false;
    struct installed_disk d;struct iu_journal j;struct iu_import_request r;
    if(!io||!io->read||!installed_disk_open(io->read,io->context,sectors,&d)||
       !iu_open(&j,&d,io)||!j.writable||j.state.phase!=IU_IDLE)
        return failed(s,UW_VERIFY_FAILED);
    struct iu_import_request pending;
    if(iu_request_peek(&j,&pending)!=IU_REQ_NONE)return failed(s,UW_VERIFY_FAILED);
    s->active_build=j.state.active_build;
    if(!ig_preview(w,io,sectors,name,key,scratch,capacity,&r))
        return failed(s,UW_VERIFY_FAILED);
    s->selected=r;s->screen=UW_VERIFY;return true;
}
bool uw_verify_stream(struct uw_state *s,struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
                      const struct sd64_key *name,const uint8_t key[32],size_t budget){
    if(!s||s->screen!=UW_SOURCE)return false;
    struct installed_disk d;struct iu_journal j;struct iu_import_request r,pending;
    if(!io||!io->read||!installed_disk_open(io->read,io->context,sectors,&d)||
       !iu_open(&j,&d,io)||!j.writable||j.state.phase!=IU_IDLE||
       iu_request_peek(&j,&pending)!=IU_REQ_NONE)return failed(s,UW_VERIFY_FAILED);
    s->active_build=j.state.active_build;
    if(!ig_preview_stream(w,io,sectors,name,key,budget,&r))return failed(s,UW_VERIFY_FAILED);
    s->selected=r;s->screen=UW_VERIFY;return true;
}
bool uw_next(struct uw_state *s){
    if(!s||s->screen!=UW_VERIFY)return false;
    s->screen=UW_CHANGES;return true;
}
bool uw_back(struct uw_state *s){
    if(!s||s->recovery_required)return false;
    if(s->screen==UW_CHANGES){s->screen=UW_VERIFY;return true;}
    if(s->screen==UW_VERIFY||s->screen==UW_FAILED){bool pool=s->single_pool;uw_reset(s);s->single_pool=pool;return true;}
    return false;
}
struct progress {struct uw_state *state;ig_observe observe;void *context;};
static void completed(void *ctx,enum ig_progress phase){
    struct progress *p=ctx;
    p->state->completed=phase;
    if(p->observe)p->observe(p->context,phase);
}
bool uw_prepare(struct uw_state *s,struct ig_workspace *w,const struct iu_io *io,uint64_t sectors,
                const uint8_t key[32],uint8_t *scratch,size_t capacity,ig_observe observe,void *context){
    if(!s||s->screen!=UW_CHANGES)return false;
    struct installed_disk d;struct iu_journal j;
    if(!io||!io->read||!installed_disk_open(io->read,io->context,sectors,&d)||
       !iu_open(&j,&d,io)||!j.writable||j.state.phase!=IU_IDLE||
       j.state.active_build!=s->active_build)
        return failed(s,UW_PREPARE_FAILED);
    struct iu_import_request pending;
    if(iu_request_peek(&j,&pending)!=IU_REQ_NONE)return failed(s,UW_PREPARE_FAILED);
    s->screen=UW_PROGRESS;
    struct progress p={s,observe,context};
    if(!ig_import_progress(w,io,sectors,&s->selected,key,scratch,capacity,completed,&p)||
       s->completed!=IG_PUBLISHED||!iu_open(&j,&d,io)||!j.writable||
       j.state.phase!=IU_STAGED||j.state.active_build!=s->active_build||
       j.state.candidate_build!=s->selected.build)
        return failed(s,UW_PREPARE_FAILED);
    s->screen=UW_READY;return true;
}

bool uw_prepare_stream(struct uw_state *s,struct ig_workspace *w,struct ig_transfer *t,
                       const struct iu_io *io,uint64_t sectors,const uint8_t key[32],
                       ig_observe observe,void *context){
    if(!s||s->screen!=UW_CHANGES)return false;
    struct installed_disk d;struct iu_journal j;struct iu_import_request pending;
    if(!io||!io->read||!installed_disk_open(io->read,io->context,sectors,&d)||
       !iu_open(&j,&d,io)||!j.writable||j.state.phase!=IU_IDLE||
       j.state.active_build!=s->active_build||
       iu_request_peek(&j,&pending)!=IU_REQ_NONE)return failed(s,UW_PREPARE_FAILED);
    s->screen=UW_PROGRESS;
    struct progress p={s,observe,context};
    if(!ig_stage_stream(w,t,io,sectors,&s->selected,key,completed,&p)||
       s->completed!=IG_PUBLISHED||!iu_open(&j,&d,io)||!j.writable||
       j.state.phase!=IU_STAGED||j.state.active_build!=s->active_build||
       j.state.candidate_build!=s->selected.build)
        return failed(s,UW_PREPARE_FAILED);
    s->screen=UW_READY;return true;
}

/* Geometry sampled from the six owner PNGs; all coordinates are relative
 * to the window at (64,57) in the 1000x630 reference. */
enum { UW_BG=0x292828, UW_PANEL=0x222121, UW_FOOT=0x242323,
       UW_EDGE=0x66615a, UW_LINE=0x403c38, UW_GOLD=0xd2a162,
       UW_TEXT=0xe5e1dc, UW_MUTED=0xc4beb7, UW_DIM=0xa39c94,
       UW_SECONDARY=0x383634, UW_NOTICE=0x342f2a };
struct uw_button { int x,w;enum uw_action action;const char *label; };
static bool source_valid(const struct sd64_key *k){
    return k&&k->parent==1&&sd64_key_valid(k);
}
static bool paintable(const struct uw_state *s){
    if(!s||s->screen<UW_SOURCE||s->screen>UW_FAILED)return false;
    if(s->recovery_required&&(!s->single_pool||s->screen!=UW_FAILED))return false;
    if(s->screen==UW_FAILED)return s->failure==UW_VERIFY_FAILED||s->failure==UW_PREPARE_FAILED;
    if(s->failure!=UW_NO_FAILURE)return false;
    if(s->screen==UW_SOURCE)return s->completed==0;
    if(!s->active_build||!s->selected.build||s->selected.build<=s->active_build||
       !source_valid(&s->selected.name)||!s->selected.bytes)return false;
    if(s->screen==UW_PROGRESS)return s->completed>=0&&s->completed<=IG_PUBLISHED;
    return s->completed==(s->screen==UW_READY?IG_PUBLISHED:0);
}
static unsigned buttons(const struct uw_state *s,const struct sd64_key *source,struct uw_button b[2]){
    if(!paintable(s))return 0;
    switch(s->screen){
    case UW_SOURCE:
        b[0]=(struct uw_button){633,95,UW_ACT_CANCEL,"Отмена"};
        b[1]=(struct uw_button){737,114,source_valid(source)?UW_ACT_CHECK:UW_ACT_NONE,"Проверить"};return 2;
    case UW_VERIFY:
        b[0]=(struct uw_button){652,95,UW_ACT_BACK,"Назад"};
        b[1]=(struct uw_button){756,95,UW_ACT_NEXT,"Далее"};return 2;
    case UW_CHANGES:
        b[0]=(struct uw_button){620,95,UW_ACT_BACK,"Назад"};
        b[1]=(struct uw_button){724,127,UW_ACT_PREPARE,s->single_pool?"Установить":"Подготовить"};return 2;
    case UW_READY:
        b[0]=(struct uw_button){607,95,UW_ACT_LATER,"Позже"};
        b[1]=(struct uw_button){711,140,UW_ACT_REBOOT,"Перезагрузить"};return 2;
    case UW_FAILED:
        b[0]=(struct uw_button){618,95,UW_ACT_CLOSE,"Закрыть"};
        b[1]=(struct uw_button){722,129,s->recovery_required?UW_ACT_REBOOT:UW_ACT_OTHER,
            s->recovery_required?"Перезагрузить":"Другой пакет"};return 2;
    default:return 0;
    }
}
enum uw_action uw_hit(const struct uw_state *s,const struct sd64_key *source,int x,int y){
    struct uw_button b[2];unsigned n=buttons(s,source,b);
    if(y<464||y>=500)return UW_ACT_NONE;
    for(unsigned i=0;i<n;i++)if(x>=b[i].x&&x<b[i].x+b[i].w)return b[i].action;
    return UW_ACT_NONE;
}
static void fill(const struct uw_painter *p,int x,int y,int w,int h,uint32_t color){
    p->fill(p->context,x,y,w,h,color);
}
static void text(const struct uw_painter *p,int x,int y,int w,const char *s,uint32_t color,
                 unsigned pixels,bool bold,bool right){
    p->text(p->context,x,y,w,s,color,pixels,bold,right);
}
static void frame(const struct uw_painter *p,int x,int y,int w,int h,uint32_t bg,uint32_t border){
    fill(p,x,y,w,h,border);fill(p,x+1,y+1,w-2,h-2,bg);
}
static void number(uint64_t v,char out[21]){
    char rev[20];unsigned n=0;
    do{rev[n++]=(char)('0'+v%10);v/=10;}while(v);
    for(unsigned i=0;i<n;i++)out[i]=rev[n-i-1];
    out[n]=0;
}
static void row(const struct uw_painter *p,int y,const char *left,const char *right,uint32_t color,bool line){
    text(p,27,y,380,left,UW_TEXT,14,false,false);
    text(p,410,y,435,right,color,14,true,true);
    if(line)fill(p,27,y+24,818,1,UW_LINE);
}
static void filename(const struct sd64_key *k,char out[SD64_NAME+1]){
    unsigned n=source_valid(k)?k->length:0;
    for(unsigned i=0;i<n;i++)out[i]=(char)k->name[i];
    out[n]=0;
}
bool uw_paint(const struct uw_state *s,uint64_t current_build,
              const struct sd64_key *source,const struct uw_painter *p){
    if(!paintable(s)||!p||!p->fill||!p->text)return false;
    const char *head[]={"Выбор обновления","Проверка пакета","Сведения об обновлении",
        "Подготовка обновления","Обновление готово","Пакет не прошёл проверку"};
    char active[21],candidate[21],name[SD64_NAME+1];
    number(s->active_build?s->active_build:current_build,active);
    number(s->selected.build,candidate);
    filename(s->screen==UW_SOURCE||s->screen==UW_FAILED?source:&s->selected.name,name);
    frame(p,0,0,UW_WIDTH,UW_HEIGHT,UW_BG,UW_EDGE);
    fill(p,1,1,870,35,UW_PANEL);fill(p,1,36,870,1,0x494541);
    fill(p,15,15,10,10,UW_GOLD);
    text(p,34,10,650,"Обновление StyleOS",UW_TEXT,13,true,false);
    text(p,756,10,20,"−",UW_DIM,13,false,false);
    text(p,794,10,20,"□",UW_DIM,13,false,false);
    text(p,836,10,20,"×",UW_DIM,13,false,false);
    unsigned tab=s->screen==UW_CHANGES?1:s->screen==UW_PROGRESS||s->screen==UW_READY||
        (s->screen==UW_FAILED&&s->failure==UW_PREPARE_FAILED)?2:0;
    text(p,27,58,72,"Проверка",tab==0?UW_GOLD:UW_DIM,12,false,false);
    text(p,91,58,12,"·",UW_DIM,12,false,false);
    text(p,103,58,72,"Изменения",tab==1?UW_GOLD:UW_DIM,12,false,false);
    text(p,175,58,12,"·",UW_DIM,12,false,false);
    text(p,187,58,110,"Установка",tab==2?UW_GOLD:UW_DIM,12,false,false);
    text(p,27,87,818,s->screen==UW_FAILED&&s->failure==UW_PREPARE_FAILED?
        "Не удалось подготовить обновление":head[s->screen],UW_TEXT,24,true,false);
    switch(s->screen){
    case UW_SOURCE:
        text(p,27,129,818,"Установите подписанный пакет обновления StyleOS. Сначала выполняются проверки совместимости и",UW_MUTED,14,false,false);
        text(p,27,150,818,"целостности.",UW_MUTED,14,false,false);
        text(p,27,184,160,"Текущая сборка",UW_MUTED,14,false,false);
        text(p,192,184,400,s->active_build||current_build?active:"Недоступна",UW_TEXT,14,true,false);
        text(p,27,224,160,"Файл обновления",UW_MUTED,14,false,false);
        frame(p,192,215,400,35,UW_PANEL,0x5b554f);
        text(p,205,224,374,name[0]?name:"Выберите пакет",UW_TEXT,13,false,false);
        text(p,27,274,180,"Источники",UW_TEXT,14,false,false);
        text(p,250,274,595,"Локальный файл / каталог обновлений",UW_DIM,14,false,true);
        fill(p,27,299,818,1,UW_LINE);
        frame(p,27,314,818,40,0x2f2b27,0x534a3e);
        text(p,42,326,788,"До проверки и подготовки обновления установленная система остаётся без изменений.",UW_MUTED,12,false,false);
        break;
    case UW_VERIFY:
        text(p,27,129,818,"Пакет обновления проверен. Никаких изменений в системе ещё не выполнено.",UW_MUTED,14,false,false);
        row(p,171,"Исходная сборка",active,UW_TEXT,true);
        row(p,206,"Новая сборка",candidate,UW_TEXT,true);
        row(p,241,"Подпись","Проверена",0xd5c3aa,true);
        row(p,276,"Совместимость","Подтверждена",0xd5c3aa,true);
        row(p,311,"Предыдущая версия",s->single_pool?"Без хранения для отката":"Сохраняется для отката",UW_TEXT,false);break;
    case UW_CHANGES:
        text(p,27,129,190,"StyleOS · исходная сборка",UW_MUTED,14,false,false);
        text(p,220,129,170,active,UW_TEXT,14,true,false);
        text(p,390,129,110,"Новая сборка",UW_MUTED,14,false,false);
        text(p,510,129,300,candidate,UW_TEXT,14,true,false);
        frame(p,27,162,818,188,UW_PANEL,0x514b45);
        text(p,44,177,784,"Изменения в обновлении",UW_MUTED,14,true,false);
        fill(p,44,214,784,1,UW_LINE);
        text(p,44,234,784,"Проверенное описание изменений отсутствует.",UW_MUTED,14,false,false);
        fill(p,27,365,818,39,UW_NOTICE);fill(p,27,365,3,39,UW_GOLD);
        text(p,44,378,784,"Для применения обновления потребуется перезагрузка. Перед началом сохраните открытые документы.",UW_MUTED,13,false,false);break;
    case UW_PROGRESS:{
        text(p,27,129,818,s->single_pool?"Установка с временным резервом. Данные пользователя не изменяются.":"Новая сборка подготавливается отдельно от текущей версии. Данные пользователя не изменяются.",UW_MUTED,14,false,false);
        char done[21];number((uint64_t)s->completed,done);
        if(s->single_pool){
            number((uint64_t)s->completed*20,done);
            size_t n=0;while(done[n])++n;done[n]='%';done[n+1]=0;
        }
        text(p,27,171,550,s->single_pool?"Выполнено этапов":"Выполнено этапов (из 5)",UW_TEXT,14,false,false);
        text(p,650,171,195,done,UW_TEXT,14,true,true);
        fill(p,27,196,818,1,UW_LINE);
        frame(p,27,210,818,9,0x1f1e1e,0x59534d);
        if(s->completed)fill(p,28,211,816*(int)s->completed/5,7,UW_GOLD);
        frame(p,27,228,818,125,0x232222,0x4b4742);
        const char *steps[]={"Проверка подписи","Резервирование","Запись новой сборки","Контрольное чтение",s->single_pool?"Завершение и освобождение резерва":"Публикация поколения"};
        for(unsigned i=0;i<5;i++){
            text(p,41,239+(int)i*21,520,steps[i],UW_MUTED,12,false,false);
            text(p,570,239+(int)i*21,258,(unsigned)s->completed>i?"Завершено":"Ожидает",
                (unsigned)s->completed>i?UW_GOLD:UW_MUTED,12,false,true);
        }break;}
    case UW_READY:
        text(p,27,143,818,s->single_pool?"Новая сборка установлена":"Новая сборка подготовлена",UW_TEXT,19,true,false);
        text(p,27,176,818,s->single_pool?"Новая версия запустится при следующей перезагрузке.":"Обновление будет применено при следующей перезагрузке.",UW_MUTED,14,false,false);
        row(p,218,"Текущая система",active,UW_TEXT,true);
        row(p,253,"Новая система",candidate,UW_TEXT,true);
        row(p,288,s->single_pool?"Временный резерв":"Возврат к прошлой версии",s->single_pool?"Освобождён":"Предусмотрен",UW_TEXT,false);break;
    case UW_FAILED:
        text(p,27,129,818,s->recovery_required?
            "Требуется восстановление при загрузке. Доступ к файловой системе приостановлен.":
            "Обновление не принято. StyleOS продолжает работать на текущей сборке.",UW_MUTED,14,false,false);
        fill(p,27,162,818,39,UW_NOTICE);fill(p,27,162,3,39,UW_GOLD);
        text(p,44,175,784,s->recovery_required?
            "Перезагрузите систему. Если перезапуск недоступен, требуется холодный запуск.":
            s->failure==UW_PREPARE_FAILED?"Установка отклонена. Проверьте пакет и свободное место.":
            "Проверка пакета не завершилась успешно. Выберите другой подписанный пакет.",UW_MUTED,13,false,false);
        row(p,210,"Текущая сборка",s->active_build||current_build?active:"Недоступна",UW_TEXT,true);
        row(p,245,"Пакет",name[0]?name:"Не выбран",UW_TEXT,false);break;
    }
    fill(p,1,453,870,56,UW_FOOT);fill(p,1,453,870,1,0x494640);
    text(p,21,475,450,"StyleOS · Обновления",UW_DIM,12,false,false);
    struct uw_button b[2];unsigned n=buttons(s,source,b);
    for(unsigned i=0;i<n;i++){
        bool primary=i==1&&b[i].action!=UW_ACT_NONE;
        frame(p,b[i].x,464,b[i].w,36,primary?UW_GOLD:UW_SECONDARY,primary?0xefb877:UW_EDGE);
        text(p,b[i].x+8,474,b[i].w-16,b[i].label,primary?0x1f1810:UW_TEXT,14,primary,false);
    }
    return true;
}
