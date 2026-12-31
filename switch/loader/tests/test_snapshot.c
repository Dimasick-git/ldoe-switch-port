#include <stdio.h>
#include <errno.h>
#include <sys/stat.h>
#include <assert.h>
static int calls,fail;
static int test_rename(const char *a,const char *b){calls++;if(calls==fail){errno=EIO;return -1;}return 0;}
static int test_stat(const char *p,struct stat *s){s->st_size=100;s->st_mode=S_IFREG;return 0;}
static int test_remove(const char *p){errno=ENOENT;return -1;}
#define remove test_remove
#define rename test_rename
#define stat(p,s) test_stat(p,s)
#include "../source/nx_save_replace.h"
int main(void){
 const char *dest="sdmc:/switch/ldoe/local-v1/aforr123.sdat";
 const char *temp="/switch/ldoe/local-v1/aforr123.sdat.tmp";
 assert(!snapshot_pair("/switch/ldoe/local-v1/aforr122.sdat.tmp",dest));
 assert(!snapshot_path("/switch/ldoe/local-v1/../aforr123.sdat"));
 assert(!snapshot_path("/switch/ldoe/local-v1/aforrx.sdat"));
 assert(snapshot_replace(temp,dest)==0&&calls==2);
 calls=0;fail=2;assert(snapshot_replace(temp,dest)<0&&calls==3&&errno==EIO);
 calls=0;fail=1;assert(snapshot_replace(temp,dest)<0&&calls==1);
 for(size_t i=0;i<sizeof(state_pairs)/sizeof(*state_pairs);i++){
   const char *src=state_pairs[i][0], *dst=state_pairs[i][1];
   assert(snapshot_pair(src,dst) && !snapshot_pair(dst,src));
   assert(!snapshot_pair(temp,dst) && !snapshot_pair(src,dest));
   calls=0;fail=0;assert(!snapshot_replace(src,dst)&&calls==2);
   calls=0;fail=2;assert(snapshot_replace(src,dst)<0&&calls==3);
 }
 return 0;
}
