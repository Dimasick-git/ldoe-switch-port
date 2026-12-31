#pragma once
#include <switch.h>
#include <string.h>
/* Use the native TLV sizes only. The system applet adds the validated
 * initial domain. A separate 4096-byte whitelist will not fit with callback. */
static inline Result nx_web_config(WebCommonConfig *cfg,const char *url,const char *callback){
  if(!url||!callback||strlen(url)>=0xc00||strlen(callback)>=0x400)
    return MAKERESULT(Module_Libnx,LibnxError_BadInput);
  Result rc=webPageCreate(cfg,url);
  if(R_SUCCEEDED(rc))rc=webConfigSetCallbackUrl(cfg,callback);
  if(R_SUCCEEDED(rc))rc=webConfigSetFooter(cfg,true);
  return rc;
}
