#include <styleos/session_close_133.h>
#include <assert.h>
#include <stdio.h>
int main(void){
 struct lc133_owner owners[65];for(unsigned i=0;i<65;i++)owners[i]=(struct lc133_owner){i+1,100+i,4096u*(i+1),false};
 struct lc133_pending p={owners,65,65,8,66,1000,false,LC133_LOGOUT};
 assert(lc133_poll(&p,8,1000,66)==LC133_WAIT);
 assert(lc133_poll(&p,9,1000,66)==LC133_CANCEL);
 assert(lc133_poll(&p,8,1001,66)==LC133_CANCEL);
 assert(lc133_poll(&p,8,1000,67)==LC133_CANCEL);
 lc133_retired(&p,99,1,1,false);assert(p.remaining==65&&!p.failed);
 for(unsigned i=0;i<65;i++){lc133_retired(&p,i+1,100+i,4096u*(i+1),true);assert(lc133_poll(&p,8,1000,66)==(i==64?LC133_READY:LC133_WAIT));}
 for(unsigned action=LC133_LOGOUT;action<=LC133_POWEROFF;action++){p.action=(enum lc133_action)action;assert(lc133_resume_action(&p,lc133_poll(&p,8,1000,66))==action);assert(!lc133_resume_action(&p,lc133_poll(&p,9,1000,66)));assert(!lc133_resume_action(&p,LC133_WAIT));}
 p.action=(enum lc133_action)1;assert(lc133_poll(&p,8,1000,66)==LC133_CANCEL&&!lc133_resume_action(&p,LC133_READY));p.action=LC133_LOGOUT;
 lc133_retired(&p,1,100,4096,true);assert(lc133_poll(&p,8,1000,66)==LC133_CANCEL);
 owners[0].retired=false;p.remaining=1;p.failed=false;lc133_retired(&p,1,100,4096,false);assert(lc133_poll(&p,8,1000,66)==LC133_CANCEL);
 p.failed=false;lc133_retired(&p,1,101,4096,true);assert(lc133_poll(&p,8,1000,66)==LC133_CANCEL);
 p.failed=false;lc133_retired(&p,1,100,8192,true);assert(lc133_poll(&p,8,1000,66)==LC133_CANCEL);
 p=(struct lc133_pending){0};assert(lc133_poll(&p,8,1000,66)==LC133_NONE);
 puts("TEA133 pending terminal action: 65 exact normal retirements, four bound actions, duplicate/fault/foreign generation/root/new PID/session/epoch refusal PASS");
}
