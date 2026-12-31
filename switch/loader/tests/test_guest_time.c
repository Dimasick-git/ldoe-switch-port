#include <assert.h>
#include "../source/nx_guest_time.h"
int main(void){
    struct timespec now={100,999999990};
    assert(nx_wait_slice((struct timespec){101,10},now)==20);
    assert(nx_wait_slice((struct timespec){100,0},now)==0);
    assert(nx_wait_slice(now,now)==0);
    assert(nx_wait_slice((struct timespec){102,0},now)==1000000);
    assert(nx_wait_slice((struct timespec){100,-1},now)==-1);
    assert(nx_wait_status(ETIMEDOUT)==110);
    assert(nx_wait_status(0)==0 && nx_wait_status(EINVAL)==EINVAL);
    int attr=77;
    assert(nx_attr_init(&attr)==0 && attr==0);
    assert(!nx_attr_setclock(&attr,1) && attr==1);
    assert(nx_attr_setclock(&attr,7)==EINVAL && attr==1);
}
