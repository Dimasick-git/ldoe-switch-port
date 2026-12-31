#pragma once
#include <stdint.h>
#include <string.h>

typedef struct { uint64_t start, reported; int active; } NxTransition;
enum { NX_BEGIN=1, NX_END=2, NX_ASSIST=4, NX_REPORT=8 };

/* A scene request can outlive activation. Never complete or replay it here. */
static inline int nx_transition_update(NxTransition *s,int pending,uint64_t ms){
 if(!pending){
   int result=s->active?NX_END:0;
   *s=(NxTransition){0};
   return result;
 }
 int result=0;
 if(!s->active){s->active=1;s->start=s->reported=ms;result=NX_BEGIN;}
 uint64_t elapsed=ms-s->start;
 if(elapsed>=1500 && elapsed<45000)result|=NX_ASSIST;
 if(ms-s->reported>=10000){result|=NX_REPORT;s->reported=ms;}
 return result;
}
static inline int nx_transition_worker(const char *name){
 return !strcmp(name,"BatchDeleteObjects") || !strcmp(name,"IL2CPP Threadpool worker")
     || !strcmp(name,"AssetGarbageCollectorHelper") || !strcmp(name,"GC Finalizer");
}
