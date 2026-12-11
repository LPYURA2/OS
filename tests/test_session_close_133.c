#include <styleos/session_close_133.h>
#include <assert.h>
#include <stdio.h>
#include "../sdk/native/include/styleos/native_v1.h"
static unsigned calls;
struct sty_reply sty_call(uint64_t op,uint64_t request,uint64_t decision,uint64_t length){
 assert(op==0x175&&!length);++calls;
 if(!request){assert(!decision);return (struct sty_reply){STY_CLOSE_OK,42};}
 assert(request==42&&(decision==STY_CLOSE_SAVED||decision==STY_CLOSE_DECLINE));return (struct sty_reply){STY_CLOSE_OK,0};
}
int main(void){
 struct sty_reply reply=sty_close_query();assert(reply.status==STY_CLOSE_OK&&reply.value==42);
 assert(sty_close_reply(reply.value,STY_CLOSE_SAVED).status==STY_CLOSE_OK);
 assert(sty_close_reply(reply.value,STY_CLOSE_DECLINE).status==STY_CLOSE_OK);
 assert(sty_close_reply(0,STY_CLOSE_SAVED).status==STY_CLOSE_INVALID);
 assert(sty_close_reply(42,(enum sty_close_decision)0).status==STY_CLOSE_INVALID&&calls==3);
 struct lc133_owner owners[65];for(unsigned i=0;i<65;i++)owners[i]=(struct lc133_owner){.pid=i+1,.generation=100+i,.root=4096u*(i+1)};
 struct lc133_pending p={owners,65,65,8,66,1000,false,LC133_LOGOUT,42};
 assert(lc133_poll(&p,8,1000,66)==LC133_WAIT);
 assert(lc133_poll(&p,9,1000,66)==LC133_CANCEL);
 assert(lc133_poll(&p,8,1001,66)==LC133_CANCEL);
 assert(lc133_poll(&p,8,1000,67)==LC133_CANCEL);
 uint64_t token=99;
 assert(lc133_reply_close(&p,1,100,4096,42,LC133_SAVED,&token)==LC133_STALE&&!token);
 assert(lc133_reply_close(&p,1,101,4096,0,0,&token)==LC133_STALE&&!token);
 assert(lc133_reply_close(&p,1,100,4096,0,0,&token)==LC133_OK&&token==42);
 assert(lc133_reply_close(&p,1,100,4096,41,LC133_SAVED,&token)==LC133_STALE&&!token);
 assert(lc133_reply_close(&p,2,101,8192,42,LC133_SAVED,&token)==LC133_STALE);
 assert(lc133_reply_close(&p,1,100,4096,42,LC133_SAVED,&token)==LC133_OK);
 assert(lc133_reply_close(&p,1,100,4096,42,LC133_SAVED,&token)==LC133_STALE);
 lc133_retired(&p,99,1,1,false);assert(p.remaining==65&&!p.failed);
 for(unsigned i=0;i<65;i++){lc133_retired(&p,i+1,100+i,4096u*(i+1),true);assert(lc133_poll(&p,8,1000,66)==(i==64?LC133_READY:LC133_WAIT));}
 for(unsigned action=LC133_LOGOUT;action<=LC133_POWEROFF;action++){p.action=(enum lc133_action)action;assert(lc133_resume_action(&p,lc133_poll(&p,8,1000,66))==action);assert(!lc133_resume_action(&p,lc133_poll(&p,9,1000,66)));assert(!lc133_resume_action(&p,LC133_WAIT));}
 p.action=(enum lc133_action)1;assert(lc133_poll(&p,8,1000,66)==LC133_CANCEL&&!lc133_resume_action(&p,LC133_READY));p.action=LC133_LOGOUT;
 lc133_retired(&p,1,100,4096,true);assert(lc133_poll(&p,8,1000,66)==LC133_CANCEL);
 owners[0].retired=false;p.remaining=1;p.failed=false;lc133_retired(&p,1,100,4096,false);assert(lc133_poll(&p,8,1000,66)==LC133_CANCEL);
 p.failed=false;lc133_retired(&p,1,101,4096,true);assert(lc133_poll(&p,8,1000,66)==LC133_CANCEL);
 p.failed=false;lc133_retired(&p,1,100,8192,true);assert(lc133_poll(&p,8,1000,66)==LC133_CANCEL);
 owners[0]=(struct lc133_owner){.pid=1,.generation=100,.root=4096};p=(struct lc133_pending){owners,1,1,8,66,1000,false,LC133_LOGOUT,43};
 assert(lc133_reply_close(&p,1,100,4096,0,0,&token)==LC133_OK&&token==43);
 assert(lc133_reply_close(&p,1,100,4096,42,LC133_SAVED,&token)==LC133_STALE);
 lc133_retired(&p,1,100,4096,true);assert(lc133_poll(&p,8,1000,66)==LC133_CANCEL);
 owners[0].retired=false;p.failed=false;p.remaining=1;
 assert(lc133_reply_close(&p,1,100,4096,43,LC133_DECLINE,&token)==LC133_OK);
 assert(lc133_poll(&p,8,1000,66)==LC133_CANCEL);
 p=(struct lc133_pending){0};assert(lc133_poll(&p,8,1000,66)==LC133_NONE);
 puts("TEA133 pending terminal action: 65 exact normal retirements, four bound actions, SDK query/save/decline/stale/missing ack, duplicate/fault/foreign generation/root/new PID/session/epoch refusal PASS");
}
