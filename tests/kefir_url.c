#include "../switch/loader/source/nx_kefir_url.h"
#include <assert.h>
int main(void){
 assert(kefir_start_url("https://id.kefir.games/authorize?state=test"));
 assert(!kefir_start_url("https://id.kefir.games.example.org/"));
 assert(!kefir_start_url("https://fakekefir.games/"));
 assert(!kefir_start_url("https://user@kefir.games/"));
 assert(!kefir_start_url("http://id.kefir.games/login"));
 assert(kefir_return_url("ldoe://kefir_social_login?code=test&state=test"));
 assert(!kefir_return_url("ldoe://kefir_social_login.example.org?x"));
 assert(!kefir_return_url("ldoe://kefir_social_login@other.com/?x"));
 assert(!kefir_return_url("ldoe://kefir_social_login"));
 assert(!kefir_return_url("ldoe://kefir_social_login?x\n"));
 return 0;
}
