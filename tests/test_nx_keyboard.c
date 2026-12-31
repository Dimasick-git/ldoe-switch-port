#include <stdint.h>
#include <assert.h>
#include <stdbool.h>
enum {TAG_STRING=0x53545231,SwkbdType_NumPad=1};
#include "../switch/loader/source/nx_callback_string.h"
typedef struct {const char *cls,*name,*sig;} FakeID;
typedef int Mutex, Result;
typedef struct {int type,max;} SwkbdConfig;
#define R_SUCCEEDED(rc) ((rc)==0)
#define mutexLock(x) ((void)(x))
#define mutexUnlock(x) ((void)(x))
#define debugPrintf(...) ((void)0)
#define swkbdCreate(x,y) 0
#define swkbdConfigMakePresetDefault(c) ((void)0)
#define swkbdConfigSetType(c,t) ((c)->type=(t))
#define swkbdConfigSetStringLenMax(c,n) ((c)->max=(n))
#define swkbdConfigSetPasswordFlag(c,n) ((void)0)
#define swkbdConfigSetReturnButtonFlag(c,n) ((void)0)
#define swkbdConfigSetInitialText(c,n) ((void)0)
#define swkbdClose(c) ((void)0)
static int result,accepted,closed,canceled,visible,position;
static unsigned utf16_len(const char*s){return strlen(s);}
static void visibility(void*e,void*p,uint8_t show){visible=show;}
static void caret(void*e,void*p,int pos,int len){assert(visible && !len);position=pos;}
static int swkbdShow(SwkbdConfig *cfg,char *out,size_t size){
 assert(cfg->type==SwkbdType_NumPad && cfg->max==4);
 strcpy(out,"0123");return result;
}
static const char *obj_str(void *obj){return obj;}
static void set(void *e,void *p,void *text){
 assert(visible);assert(!strcmp(((FakeString*)text)->utf,"0123"));accepted++;
}
static void finish(void *e,void *p){closed++;}
static void cancel(void *e,void *p){canceled++;}
void *jni_native(const char *name){
 if(!strcmp(name,"nativeSetKeyboardIsVisible"))return visibility;
 if(!strcmp(name,"nativeSetInputSelection"))return caret;
 if(!strcmp(name,"nativeSetInputString"))return set;
 if(!strcmp(name,"nativeSoftInputClosed"))return finish;
 if(!strcmp(name,"nativeSoftInputCanceled"))return cancel;
 return NULL;
}
#include "../switch/loader/source/nx_keyboard.h"
int main(void){
 FakeID id={"com/unity3d/player/UnityPlayer","showSoftInput","(Ljava/lang/String;IZZZZLjava/lang/String;IZZ)V"};
 assert(kb_method(&id));
 kb_request(true,"",4,0,0,4);kb_tick(NULL,NULL);kb_tick(NULL,NULL);
 assert(visible && accepted==1 && !closed && position==4);
 for(int i=0;i<3;i++)kb_tick(NULL,NULL);
 assert(!visible && accepted==1 && closed==1 && !canceled);
 result=1;kb_request(true,"",4,0,0,4);kb_tick(NULL,NULL);
 assert(canceled==1 && closed==1 && accepted==1);
 kb_request(true,"",4,0,0,4);kb_request(false,NULL,0,0,0,0);kb_tick(NULL,NULL);
 assert(canceled==1 && closed==1 && accepted==1);
}
