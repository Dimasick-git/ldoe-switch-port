#pragma once
extern void *jni_native(const char*);
typedef struct { char initial[2048]; int type,limit; bool secure,multi,pending; } NxKb;
static NxKb kb;
static Mutex kb_lock;
static bool kb_method(const FakeID *id){
 return id && !strcmp(id->cls,"com/unity3d/player/UnityPlayer") &&
 ((!strcmp(id->name,"showSoftInput")&&!strcmp(id->sig,"(Ljava/lang/String;IZZZZLjava/lang/String;IZZ)V"))||
 (!strcmp(id->name,"hideSoftInput")&&!strcmp(id->sig,"()V")));
}
static void kb_request(bool show,void *initial,int type,int multi,int secure,int limit){
 mutexLock(&kb_lock);
 clear_bytes(&kb,sizeof kb);
 if(show){
  kb.type=type;kb.multi=multi!=0;kb.secure=secure!=0;
  kb.limit=limit>0 && limit<=500?limit:500;
  const char *s=obj_str(initial);
  if(!secure && s && strlen(s)<sizeof kb.initial)strcpy(kb.initial,s);
  kb.pending=true;
 }
 mutexUnlock(&kb_lock);
}
static void kb_tick(void *env,void *player){
 // Give Unity separate render updates for the edited text and completion.
 static unsigned finish_frames;
 if(finish_frames){
  if(--finish_frames)return;
  void (*hide)(void*,void*,uint8_t)=jni_native("nativeSetKeyboardIsVisible");
  void (*finish)(void*,void*)=jni_native("nativeSoftInputClosed");
  if(hide)hide(env,player,0);
  if(finish)finish(env,player);
  return;
 }
 mutexLock(&kb_lock);
 if(!kb.pending){mutexUnlock(&kb_lock);return;}
 NxKb k=kb;
 clear_bytes(&kb,sizeof kb);
 mutexUnlock(&kb_lock);
 void (*set)(void*,void*,void*)=jni_native("nativeSetInputString");
 void (*cancel)(void*,void*)=jni_native("nativeSoftInputCanceled");
 void (*closed)(void*,void*)=jni_native("nativeSoftInputClosed");
 void (*visible)(void*,void*,uint8_t)=jni_native("nativeSetKeyboardIsVisible");
 if(!set||!closed||!cancel){
  debugPrintf("[keyboard] missing Unity receiver\n");
  clear_bytes(&k,sizeof k);if(cancel)cancel(env,player);return;
 }
 SwkbdConfig cfg={0};char text[2048]={0};
 Result rc=swkbdCreate(&cfg,0);
 if(R_SUCCEEDED(rc)){
  swkbdConfigMakePresetDefault(&cfg);
  if(k.type==4||k.type==11)swkbdConfigSetType(&cfg,SwkbdType_NumPad);
  swkbdConfigSetStringLenMax(&cfg,k.limit);
  if(k.secure)swkbdConfigSetPasswordFlag(&cfg,1);
  if(k.multi)swkbdConfigSetReturnButtonFlag(&cfg,1);
  if(k.initial[0])swkbdConfigSetInitialText(&cfg,k.initial);
  if(visible)visible(env,player,1);
  debugPrintf("[keyboard] opening\n");
  rc=swkbdShow(&cfg,text,sizeof text);
  swkbdClose(&cfg);

 }
 clear_bytes(&cfg,sizeof cfg);clear_bytes(&k,sizeof k);
 if(R_SUCCEEDED(rc)){
  deliver_launch(set,env,player,text);
  void (*caret)(void*,void*,int,int)=jni_native("nativeSetInputSelection");
  if(caret)caret(env,player,(int)utf16_len(text),0);
  finish_frames=4;
 }else{
  if(visible)visible(env,player,0);
  cancel(env,player);
 }
 clear_bytes(text,sizeof text);
 debugPrintf("[keyboard] result=%x\n",rc);
}
