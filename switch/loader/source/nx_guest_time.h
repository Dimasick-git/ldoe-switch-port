#pragma once
#include <errno.h>
#include <time.h>
#define NX_GUEST_TIMEOUT 110
static inline int nx_wait_status(int status){
    return status==ETIMEDOUT ? NX_GUEST_TIMEOUT : status;
}
/* No large absolute timestamps are converted to nanoseconds. */
static inline long nx_wait_slice(struct timespec end,struct timespec now){
    if(end.tv_nsec<0 || end.tv_nsec>=1000000000L)return -1;
    if(end.tv_sec<now.tv_sec)return 0;
    long part=end.tv_nsec-now.tv_nsec;
    if(end.tv_sec>now.tv_sec){
        if(end.tv_sec-1>now.tv_sec)return 1000000;
        part+=1000000000L;
    }
    return part<=0?0:(part>1000000?1000000:part);
}
static inline int nx_attr_init(int *attr){
    if(!attr)return EINVAL;
    *attr=0;
    return 0;
}
static inline int nx_attr_setclock(int *attr,int clock){
    if(!attr || (clock!=0 && clock!=1))return EINVAL;
    *attr=clock;
    return 0;
}
