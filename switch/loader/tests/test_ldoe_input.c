/* Standalone host check for concurrent movement, attack and Android Back. */
#include <assert.h>
#include <time.h>
static long test_tick;
#define clock_gettime(kind, out) do { (out)->tv_sec=1; (out)->tv_nsec=(++test_tick)*1000000; } while(0)
#include "../source/unity_input.c"
#include "../source/nx_kefir_url.h"
static uint64_t read_int(void *ev,const char *name,...){
  struct FakeID id={0};strcpy(id.name,name);
  va_list args;va_start(args,name);
  uint64_t value=input_dispatch_int(ev,&id,args);va_end(args);return value;
}
#include "../source/nx_pointer.h"
int main(void){
  assert(pointer_press(0,1,0,1));
  assert(pointer_press(1,1,1,0));
  assert(!pointer_press(1,0,1,1));
  assert(!pointer_press(0,1,0,0));
  assert(!pointer_press(0,1,1,1));
  int ids[]={16,18};
  float x[]={143,1196},y[]={564,555};
  void *down=unity_motionevent(0,1,ids,x,y);
  void *attack=unity_motionevent(5|(1<<8),2,ids,x,y);
  void *copy=unity_motionevent_obtain(attack);
  void *key=unity_keyevent(0,4);
  assert(!input_recv_is_motion(key)&&read_int(key,"getKeyCode")==4);
  assert(read_int(down,"getPointerCount")==1);
  assert(read_int(copy,"getActionIndex")==1);
  assert(read_int(copy,"getActionMasked")==5);
  assert(read_int(copy,"getPointerId",0)==16&&read_int(copy,"getPointerId",1)==18);
  assert(read_int(copy,"getDownTime")==read_int(down,"getDownTime"));
  assert(kefir_start_url("https://id.kefir.games/login"));
  assert(!kefir_start_url("https://kefir.games.example.org/login"));
  assert(!kefir_start_url("https://kefir.games@example.org/login"));
  assert(kefir_start_url("https://accounts.google.com/o/oauth2/v2/auth?test"));
  assert(!kefir_start_url("https://accounts.google.com/untrusted"));
  assert(kefir_return_url("ldoe://kefir_social_login?test"));
  assert(!kefir_return_url("ldoe://kefir_social_login_extra?test"));
  return 0;
}
