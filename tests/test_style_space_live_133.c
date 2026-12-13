#include <styleos/style_space_membership_133.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct pr_table processes;
static struct ws_service windows;
static struct usr_runtime users;
static struct nwc_service ipc;
static unsigned calls;
static uint32_t refuse;
static uint32_t add(uint32_t session,uint64_t handle,struct ws_bounds b){
 uint32_t pid,w;struct pr_admission a={PR_NATIVE_USER,0,handle,handle*4096,4096,"Explorer.tea"};
 assert(pr_admit(&processes,&a,&pid)==PR_OK&&usr_bind(&users,session,pid,handle)==USR_OK);
 assert(ws_open_app(&windows,&processes,pid,"Explorer",b,&w)==WS_OK&&nwc_claim(&ipc,pid,handle,handle*4096,w)==NWC_OK);return w;
}
static enum po64_status provider(void *ctx,const struct nwc_task *t,struct sp133_live_state *v){
 (void)ctx;calls++;if(t->window_id==refuse)return PO64_BUSY;
 static const uint8_t a[]={1,2,3},b[]={4,5};
 *v=(struct sp133_live_state){.identity=(const uint8_t *)"org.styleos.explorer",.identity_bytes=20,.schema=1,.state=t->generation==10?a:b,.state_bytes=t->generation==10?sizeof a:sizeof b};return PO64_OK;
}
int main(void){
 pr_init(&processes);ws_init(&windows);assert(usr_init(&users,&processes,&windows)==USR_OK&&nwc_start(&ipc,&processes,&users,&windows)==NWC_OK);
 uint32_t a,b;assert(usr_create(&users,100,&a)==USR_OK&&usr_create(&users,200,&b)==USR_OK&&usr_select(&users,a)==USR_OK);
 uint32_t w1=add(a,10,(struct ws_bounds){10,20,400,300}),w2=add(a,11,(struct ws_bounds){500,40,450,350}),w3=add(a,12,(struct ws_bounds){50,60,500,400});
 struct nwc_task t1,t2,t3,foreign,items[2];assert(nwc_task_lookup(&ipc,w1,&t1)&&nwc_task_lookup(&ipc,w2,&t2)&&nwc_task_lookup(&ipc,w3,&t3));
 assert(usr_select(&users,b)==USR_OK);uint32_t w4=add(b,13,(struct ws_bounds){1,2,300,200});assert(nwc_task_lookup(&ipc,w4,&foreign)&&usr_select(&users,a)==USR_OK);
 struct sp133_selection s={0};assert(sp133_selection_begin(&ipc,&s,items,2)==PO64_OK);
 assert(sp133_selection_toggle(&ipc,&s,&foreign)==PO64_DENIED&&!s.count);
 assert(sp133_selection_toggle(&ipc,&s,&t2)==PO64_OK&&sp133_selection_toggle(&ipc,&s,&t1)==PO64_OK&&s.count==2);
 assert(sp133_selection_toggle(&ipc,&s,&t3)==PO64_FULL&&s.count==2);
 assert(sp133_selection_toggle(&ipc,&s,&t1)==PO64_OK&&s.count==1&&sp133_selection_toggle(&ipc,&s,&t1)==PO64_OK&&s.count==2);
 assert(ws_set_minimized(&windows,t2.pid,w2,true)==WS_OK);
 struct sp133_capture_window out[2];uint32_t order[2]={w1,w2},dup[2]={w1,w1},wrong[2]={w1,w3};
 assert(sp133_live_collect(&ipc,&s,dup,2,w1,provider,0,out,2)==PO64_INVALID&&!calls);
 assert(sp133_live_collect(&ipc,&s,wrong,2,w1,provider,0,out,2)==PO64_INVALID&&!calls);
 assert(sp133_live_collect(&ipc,&s,order,2,w2,provider,0,out,2)==PO64_INVALID&&!calls);
 assert(sp133_live_collect(&ipc,&s,order,2,w1,provider,0,out,2)==PO64_OK&&calls==2);
 assert(out[0].x==10&&out[0].y==20&&out[0].width==400&&out[0].height==300&&out[0].flags==SP133_FOCUSED&&out[0].state_bytes==3);
 assert(out[1].x==500&&out[1].width==450&&out[1].flags==SP133_MINIMIZED&&out[1].state_bytes==2);
 assert(ws_find(&windows,w3)&&!ws_find(&windows,w3)->minimized&&pr_is_live(&processes,t3.pid)&&pr_is_live(&processes,foreign.pid));
 refuse=w2;assert(sp133_live_collect(&ipc,&s,order,2,w1,provider,0,out,2)==PO64_BUSY);refuse=0;
 struct nwc_task members[]={t1,t2};struct sp133_member_group group={.object=77,.account=100,.profile=200,.session=a,.items=members,.count=2,.capacity=2};
 struct sp133_catalog_binding bind={100,200,users.selection_epoch,a};uint32_t focus=0;
 assert(sp133_member_contains(&group,&t1)&&sp133_member_contains(&group,&t2)&&!sp133_member_contains(&group,&t3));
 assert(sp133_member_activate(&ipc,&group,&bind,78,&focus)==PO64_DENIED&&!focus);
 assert(sp133_member_activate(&ipc,&group,&bind,77,&focus)==PO64_OK&&focus==w1&&group.count==2);
 assert(ws_set_minimized(&windows,t1.pid,w1,true)==WS_OK);
 assert(sp133_member_activate(&ipc,&group,&bind,77,&focus)==PO64_OK&&focus==w2&&!ws_find(&windows,w2)->minimized);
 assert(ws_set_minimized(&windows,t1.pid,w1,false)==WS_OK&&ws_set_minimized(&windows,t2.pid,w2,true)==WS_OK);
 assert(usr_lock(&users)==USR_OK);sp133_member_refresh(&ipc,&group);assert(group.count==2);
 assert(usr_select(&users,b)==USR_OK);sp133_member_refresh(&ipc,&group);assert(group.count==2);
 assert(sp133_member_activate(&ipc,&group,&bind,77,&focus)==PO64_STALE);
 assert(usr_select(&users,a)==USR_OK);bind.epoch=users.selection_epoch;
 assert(sp133_member_activate(&ipc,&group,&bind,77,&focus)==PO64_OK&&focus==w1);
 assert(!ws_find(&windows,w3)->minimized&&pr_is_live(&processes,t3.pid)&&pr_is_live(&processes,foreign.pid));
 assert(sp133_selection_toggle(&ipc,&s,&t3)==PO64_STALE&&sp133_live_collect(&ipc,&s,order,2,w1,provider,0,out,2)==PO64_STALE);
 assert(sp133_selection_begin(&ipc,&s,items,2)==PO64_OK&&sp133_selection_toggle(&ipc,&s,&t1)==PO64_OK&&sp133_selection_toggle(&ipc,&s,&t2)==PO64_OK);
 /* Background primitive: snapshot exact member lifetimes and their previous
  * minimized state, never enqueue input or terminate a process. */
 struct nwc_task previous[2];struct sp133_visibility visibility={.saved=previous,.capacity=2};
 assert(sp133_member_visibility(&ipc,&group,&bind,78,&visibility,true)==PO64_DENIED&&!visibility.count);
 group.items[1].generation++;assert(sp133_member_visibility(&ipc,&group,&bind,77,&visibility,true)==PO64_STALE&&!visibility.count&&!ws_find(&windows,w1)->minimized);group.items[1].generation--;
 assert(sp133_member_visibility(&ipc,&group,&bind,77,&visibility,true)==PO64_OK&&visibility.count==2);
 assert(ws_find(&windows,w1)->minimized&&ws_find(&windows,w2)->minimized&&!ws_find(&windows,w3)->minimized);
 assert(pr_is_live(&processes,t1.pid)&&pr_is_live(&processes,t2.pid)&&pr_is_live(&processes,t3.pid)&&pr_is_live(&processes,foreign.pid));
 assert(sp133_member_visibility(&ipc,&group,&bind,77,&visibility,true)==PO64_BUSY);
 assert(usr_lock(&users)==USR_OK);assert(sp133_member_visibility(&ipc,&group,&bind,77,&visibility,false)!=PO64_OK&&visibility.count==2);
 assert(usr_select(&users,b)==USR_OK);assert(sp133_member_visibility(&ipc,&group,&bind,77,&visibility,false)==PO64_STALE&&visibility.count==2);
 assert(usr_select(&users,a)==USR_OK);bind.epoch=users.selection_epoch;
 assert(ws_set_minimized(&windows,t2.pid,w2,false)==WS_OK);
 assert(sp133_member_visibility(&ipc,&group,&bind,77,&visibility,false)==PO64_STALE&&visibility.count==2&&ws_find(&windows,w1)->minimized);
 assert(ws_set_minimized(&windows,t2.pid,w2,true)==WS_OK);
 assert(sp133_member_visibility(&ipc,&group,&bind,77,&visibility,false)==PO64_OK&&!visibility.count);
 assert(!ws_find(&windows,w1)->minimized&&ws_find(&windows,w2)->minimized&&!ws_find(&windows,w3)->minimized);
 assert(sp133_member_visibility(&ipc,&group,&bind,77,&visibility,false)==PO64_STALE);
 struct nwc_event background_event;
 assert(nwc_receive(&ipc,t1.pid,t1.generation,t1.root,w1,&background_event)==NWC_EMPTY);
 assert(ws_set_minimized(&windows,t2.pid,w2,false)==WS_OK);
 assert(nwc_receive(&ipc,t2.pid,t2.generation,t2.root,w2,&background_event)==NWC_EMPTY);
 assert(ws_set_minimized(&windows,t2.pid,w2,true)==WS_OK);
 puts("SPACE133 background visibility: exact members, original minimized state, stale/foreign/manual reveal refusal, no process stop or input PASS");
 group.visibility=(struct sp133_visibility){.saved=previous,.capacity=2};
 assert(sp133_member_visibility(&ipc,&group,&bind,77,&group.visibility,true)==PO64_OK);
 struct sp133_selection hidden_selection={.session=bind.session,.epoch=bind.epoch,.items=group.items,.count=group.count,.capacity=group.capacity};
 assert(sp133_live_collect(&ipc,&hidden_selection,order,2,0,provider,0,out,2)==PO64_OK);
 assert(sp133_background_capture_flags(&group,order,out,2)&&out[0].flags==0&&out[1].flags==SP133_MINIMIZED);
 assert(sp133_background_resume(&ipc,&group,&bind,false,&focus)==PO64_OK&&group.visibility.count==2&&!focus);
 assert(ws_set_minimized(&windows,t2.pid,w2,false)==WS_OK);
 assert(sp133_background_resume(&ipc,&group,&bind,false,&focus)==PO64_OK&&!group.visibility.count&&focus==w2);
 assert(!ws_find(&windows,w1)->minimized&&!ws_find(&windows,w2)->minimized&&!ws_find(&windows,w3)->minimized);
 assert(ws_set_minimized(&windows,t2.pid,w2,true)==WS_OK);
 assert(sp133_member_visibility(&ipc,&group,&bind,77,&group.visibility,true)==PO64_OK);
 assert(sp133_background_resume(&ipc,&group,&bind,true,&focus)==PO64_OK&&focus==w1&&!group.visibility.count);
 assert(!ws_find(&windows,w1)->minimized&&ws_find(&windows,w2)->minimized);
 assert(ws_set_minimized(&windows,t1.pid,w1,true)==WS_OK);
 assert(sp133_member_visibility(&ipc,&group,&bind,77,&group.visibility,true)==PO64_OK);
 struct sp133_catalog_binding stale_bind=bind;stale_bind.epoch++;
 assert(sp133_background_resume(&ipc,&group,&stale_bind,true,&focus)==PO64_STALE&&group.visibility.count==2);
 assert(sp133_background_resume(&ipc,&group,&bind,true,&focus)==PO64_OK&&!focus&&!group.visibility.count);
 assert(ws_find(&windows,w1)->minimized&&ws_find(&windows,w2)->minimized);
 assert(ws_set_minimized(&windows,t1.pid,w1,false)==WS_OK);
 struct sp133_member_group close_group=group;struct nwc_task close_items[]={t1,t2};close_group.items=close_items;
 struct nwc_event event;
 assert(sp133_member_request_close(&ipc,&close_group,&bind,78)==PO64_DENIED&&!close_group.closing);
 close_items[1].generation++;assert(sp133_member_request_close(&ipc,&close_group,&bind,77)==PO64_STALE&&!close_group.closing);close_items[1]=t2;
 assert(nwc_receive(&ipc,t1.pid,t1.generation,t1.root,w1,&event)==NWC_EMPTY);
 assert(sp133_member_request_close(&ipc,&close_group,&bind,77)==PO64_OK&&close_group.closing);
 assert(sp133_member_request_close(&ipc,&close_group,&bind,77)==PO64_BUSY&&sp133_member_activate(&ipc,&close_group,&bind,77,&focus)==PO64_BUSY);
 assert(nwc_receive(&ipc,t1.pid,t1.generation,t1.root,w1,&event)==NWC_OK&&event.code==0x3e&&event.modifiers==4&&event.down);
 assert(nwc_receive(&ipc,t2.pid,t2.generation,t2.root,w2,&event)==NWC_OK&&event.code==0x3e&&event.modifiers==4&&event.down);
 assert(nwc_receive(&ipc,t3.pid,t3.generation,t3.root,w3,&event)==NWC_EMPTY);
 assert(pr_is_live(&processes,t1.pid)&&pr_is_live(&processes,t2.pid)&&pr_is_live(&processes,t3.pid)&&pr_is_live(&processes,foreign.pid));
 puts("SPACE133 exact member cooperative close: stale refusal, no duplicate, only members receive Alt-F4, unrelated processes untouched PASS");
 assert(sp133_member_visibility(&ipc,&group,&bind,77,&group.visibility,true)==PO64_OK);
 assert(ws_close_app(&windows,t2.pid,w2)==WS_OK);unsigned before=calls;
 sp133_member_refresh(&ipc,&group);assert(group.count==1&&sp133_member_contains(&group,&t1)&&!sp133_member_contains(&group,&t2));
 assert(sp133_background_resume(&ipc,&group,&bind,true,&focus)==PO64_OK&&!group.visibility.count&&focus==w1&&!ws_find(&windows,w1)->minimized);
 struct nwc_task replaced=t1;replaced.generation++;assert(!sp133_member_contains(&group,&replaced));
 assert(sp133_member_activate(&ipc,&group,&bind,77,&focus)==PO64_OK&&focus==w1);
 assert(sp133_live_collect(&ipc,&s,order,2,w1,provider,0,out,2)==PO64_STALE&&calls==before);
 assert(ws_find(&windows,w1)&&ws_find(&windows,w3)&&ws_find(&windows,w4));
 assert(ws_close_app(&windows,t1.pid,w1)==WS_OK);sp133_member_refresh(&ipc,&group);assert(!group.count);
 assert(sp133_member_activate(&ipc,&group,&bind,77,&focus)==PO64_END);
 puts("SPACE133 live selection: real native window registry, multiple instances, toggle, minimized, geometry, explicit z-order, provider refusal, unrelated windows, foreign user, lock epoch, stale close, exact live membership, repeat activate, partial close, all-minimized and session isolation PASS");
}
