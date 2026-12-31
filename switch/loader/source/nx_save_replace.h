#pragma once
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <sys/stat.h>
/* Scope replacement to the game's generated numbered snapshots and exact state files.
 * No adoption of .tmp files unless the app explicitly requests rename. */
static const char *const state_pairs[][2]={
 {"/switch/ldoe/local-v1/FileTokenStorage/tempauth_auth_token","/switch/ldoe/local-v1/FileTokenStorage/auth_auth_token"},
 {"/switch/ldoe/local-v1/FileTokenStorage/tempauth_device_id","/switch/ldoe/local-v1/FileTokenStorage/auth_device_id"},
 {"/switch/ldoe/local-v1/tmp_asn.fdat","/switch/ldoe/local-v1/asn.fdat"},
 {"/switch/ldoe/local-v1/tmp_info.dat","/switch/ldoe/local-v1/info.dat"}
};
static const char *snapshot_path(const char *s){
  if(!strncmp(s,"sdmc:",5))s+=5;
  for(size_t i=0;i<sizeof(state_pairs)/sizeof(*state_pairs);i++)
    if(!strcmp(s,state_pairs[i][1]))return s;
  const char *prefix="/switch/ldoe/local-v1/aforr";
  if(strncmp(s,prefix,strlen(prefix)))return NULL;
  const char *q=s+strlen(prefix);
  int n=0;
  while(*q>='0'&&*q<='9'){q++;n++;}
  return n>0 && n<=16 && !strcmp(q,".sdat")?s:NULL;
}
static int snapshot_pair(const char *from,const char *to){
  const char *p=snapshot_path(to);
  if(!p)return 0;
  if(!strncmp(from,"sdmc:",5))from+=5;
  for(size_t i=0;i<sizeof(state_pairs)/sizeof(*state_pairs);i++)
    if(!strcmp(p,state_pairs[i][1]))return !strcmp(from,state_pairs[i][0]);
  return !strncmp(from,p,strlen(p))&&!strcmp(from+strlen(p),".tmp");
}
static int snapshot_replace(const char *from,const char *to){
  char previous[160];
  if(!snapshot_pair(from,to)){errno=EINVAL;return -1;}
  snprintf(previous,sizeof previous,"%s.nxprev",to);
  struct stat src,dst;
  if(stat(from,&src)||!S_ISREG(src.st_mode)||!src.st_size){errno=EINVAL;return -1;}
  if(stat(to,&dst)||!S_ISREG(dst.st_mode)){errno=EINVAL;return -1;}
  if(remove(previous)&&errno!=ENOENT)return -1;
  if(rename(to,previous))return -1;
  if(!rename(from,to))return 0;
  int err=errno;
  if(rename(previous,to))err=EIO;
  errno=err;return -1;
}
