#include <assert.h>
enum { TAG_STRING=0x53545231 };
#include "../switch/loader/source/nx_callback_string.h"
static FakeString *held;
static void receiver(void *env,void *player,void *ref){
  assert(ref==&launch_arg && launch_arg.utf);
  FakeString *tmp=launch_global();
  held=launch_global();
  assert(tmp && held && tmp!=held && held->utf!=launch_arg.utf);
  release_owned_string(tmp);
  release_owned_string(ref);
  assert(!strcmp(launch_arg.utf,"test-only"));
}
int main(void){
  for(int i=0;i<10000;++i){
    char buf[]="test-only";
    deliver_launch(receiver,NULL,NULL,buf);
    clear_bytes(buf,sizeof buf);
    assert(!launch_arg.utf && !launch_global());
    assert(!strcmp(held->utf,"test-only"));
    release_owned_string(held);
  }
}
