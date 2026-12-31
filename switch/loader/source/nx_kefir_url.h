#pragma once
#include <string.h>
#include <stdbool.h>
#define LDOE_RETURN "ldoe://kefir_social_login"
static inline bool kefir_start_url(const char *u){
 if(!u || strncmp(u,"https://",8) || strlen(u)>=2048)return false;
 const char *h=u+8,*end=strchr(h,'/');
 if(!end||end==h||end-h>253)return false;
 for(const char *p=h;p<end;p++){
   if((*p<'a'||*p>'z')&&(*p<'0'||*p>'9')&&*p!='-'&&*p!='.')return false;
   if(*p=='.'&&(p==h||p[-1]=='.'))return false;
 }
 for(const unsigned char *p=(const unsigned char*)end;*p;p++)if(*p<=32||*p==127||*p==92)return false;
 const char google[]="accounts.google.com";
 if(end-h==sizeof(google)-1 && !memcmp(h,google,sizeof(google)-1))
   return !strncmp(end,"/o/oauth2/v2/auth?",18)||!strncmp(end,"/o/oauth2/auth?",15);
 const char *domains[]={"kefir.games","kefirgames.com","kefirgames.ru"};
 for(int i=0;i<3;i++){
  size_t n=strlen(domains[i]);
  if((size_t)(end-h)>=n && (end-h==(long)n||end[-(long)n-1]=='.')&&!memcmp(end-n,domains[i],n))return true;
 }
 return false;
}
static inline bool kefir_return_url(const char *u){
 if(!u||strncmp(u,LDOE_RETURN,sizeof(LDOE_RETURN)-1))return false;
 const char *rest=u+sizeof(LDOE_RETURN)-1;
 return (*rest=='?'||*rest=='#'||(*rest=='/'&&(rest[1]=='?'||rest[1]=='#'))) &&
  !strpbrk(u,"\r\n\t ");
}
