#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef struct { uint32_t tag; char *utf; } FakeString;
static void clear_bytes(void *buf,size_t n){
  volatile unsigned char *p=buf;
  while(n--)*p++=0;
}

// The launch URL is borrowed only for nativeSetLaunchURL. Keep it out of
// the permanent intern pool. Each JNI global gets an independent copy.
static FakeString launch_arg = { .tag=TAG_STRING };
static FakeString *launch_global(void){
  if(!launch_arg.utf)return NULL;
  FakeString *copy=calloc(1,sizeof *copy);
  if(!copy)return NULL;
  copy->tag=TAG_STRING;
  copy->utf=strdup(launch_arg.utf);
  if(!copy->utf){free(copy);return NULL;}
  return copy;
}
static void release_owned_string(FakeString *s){
  if(!s || s==&launch_arg)return;
  if(s->utf)clear_bytes(s->utf,strlen(s->utf));
  free(s->utf);
  free(s);
}
static void deliver_launch(void (*notify)(void*,void*,void*),void *env,void *player,char *url){
  launch_arg.utf=url;
  notify(env,player,&launch_arg);
  launch_arg.utf=NULL;
}
