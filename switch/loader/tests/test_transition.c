#include <assert.h>
#include "../source/nx_transition.h"
int main(void){
 NxTransition s={0};
 assert(!nx_transition_update(&s,0,10));
 assert(nx_transition_update(&s,1,100)==NX_BEGIN);
 assert(!nx_transition_update(&s,1,1599));
 assert(nx_transition_update(&s,1,1600)==NX_ASSIST);
 assert(nx_transition_update(&s,1,10100)==(NX_ASSIST|NX_REPORT));
 assert(nx_transition_update(&s,1,45100)==NX_REPORT);
 assert(!nx_transition_update(&s,1,46000));
 assert(nx_transition_update(&s,0,47000)==NX_END);
 assert(nx_transition_update(&s,1,48000)==NX_BEGIN);
 assert(nx_transition_update(&s,0,48001)==NX_END);
 assert(!nx_transition_worker("UnityMain"));
 assert(!nx_transition_worker("UnityGfxDeviceWorker"));
 assert(nx_transition_worker("IL2CPP Threadpool worker"));
 assert(nx_transition_worker("BatchDeleteObjects"));
}
