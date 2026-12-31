#include <switch.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
static u64 now, sent, answer;
static int mode;
static u64 armGetSystemTick(void){return now;}
static u64 armTicksToNs(u64 ticks){return ticks;}
static void svcSleepThread(u64 ns){
    now+=ns;
    if(mode==1)answer=sent;
    if(mode==2)answer=sent-1;
    if(mode==3 && now>=6000000000ULL)answer=sent;
}
static FILE *open_mock(const char *name,const char *flags){
    (void)name;
    if(*flags=='w')return mode==4?NULL:(FILE*)&sent;
    return answer?(FILE*)&answer:NULL;
}
static int remove_mock(const char *name){
    if(strstr(name,"ack"))answer=0;
    else sent=0;
    return 0;
}
#define remove remove_mock
#define fopen open_mock
#define fread(dst,size,n,f) (memcpy(dst,f,size),1)
#define fwrite(src,size,n,f) (memcpy(f,src,size),1)
#define fclose(f) 0
#include "../switch/loader/source/nx_web_reserve.h"
int main(void){
    for(mode=0;mode<=4;mode++){
        now=12345;answer=now;
        assert(nx_web_reserve()==(mode==1));
        assert(!sent && !answer);
        assert(now<=6000012345ULL);
    }
    puts("5 reservation cases passed");
}
