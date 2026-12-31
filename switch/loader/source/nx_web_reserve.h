#pragma once
#include <switch.h>
#include <stdio.h>
// No URL, callback, or account data is exchanged with HOME.
static inline bool nx_web_reserve(void){
 const char *req="sdmc:/switch/ldoe/web44.req", *ack="sdmc:/switch/ldoe/web44.ack";
 remove(ack);
 u64 token=armGetSystemTick();
 FILE *f=fopen(req,"wb");
 if(!f)return false;
 bool ok=fwrite(&token,sizeof(token),1,f)==1;
 ok=fclose(f)==0 && ok;
 bool ready=false;
 while(ok && armTicksToNs(armGetSystemTick()-token)<6000000000ULL){
  svcSleepThread(100000000);
  f=fopen(ack,"rb");
  if(!f)continue;
  u64 value=0;
  ready=fread(&value,sizeof(value),1,f)==1 && value==token;
  fclose(f);
  if(ready)break;
 }
 remove(req);remove(ack);
 return ready && armTicksToNs(armGetSystemTick()-token)<6000000000ULL;
}
