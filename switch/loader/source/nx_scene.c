/* Scene management via Unity's managed APIs, never dump account fields. */
#include "so_util.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
extern int debugPrintf(const char*,...);
#define BIND(name,type,args) type (*name)args=(void*)so_try_find_addr_rx(mod,"il2cpp_"#name);if(!name)return
/* Apply an explicit startup preference once, then respect in-game changes. */
static int scene_loading, scene_ready;
static void *set_fps;
#include "nx_loading.h"
extern void nxb_fps_request(int);
extern int nx_salty_fps_limit(void);
void nx_observe_fps(so_module *mod){
 BIND(domain_get,void*,(void));
 BIND(domain_get_assemblies,void**,(void*,size_t*));
 BIND(assembly_get_image,void*,(void*));
 BIND(image_get_name,const char*,(void*));
 BIND(class_from_name,void*,(void*,const char*,const char*));
 BIND(class_get_method_from_name,void*,(void*,const char*,int));
 BIND(runtime_invoke,void*,(void*,void*,void**,void**));
 BIND(object_unbox,void*,(void*));
 static void *getter[3];
 static int bound,prev[4]={-999,-999,-999,-999};
 if(!bound){
   size_t count=0;
   void **as=domain_get_assemblies(domain_get(),&count);
   for(size_t i=0;i<count;i++){
     void *img=assembly_get_image(as[i]);
     if(!img||strcmp(image_get_name(img),"UnityEngine.CoreModule.dll"))continue;
     const char *classes[]={"Application","QualitySettings","OnDemandRendering"};
     const char *names[]={"get_targetFrameRate","get_vSyncCount","get_renderFrameInterval"};
     for(int j=0;j<3;j++){
       void *c=class_from_name(img,j==2?"UnityEngine.Rendering":"UnityEngine",classes[j]);
       if(c && j==0){
         set_fps=class_get_method_from_name(c,"set_targetFrameRate",1);
       }
       if(c)getter[j]=class_get_method_from_name(c,names[j],0);
     }
     bound=1;break;
   }
 }
 if(!bound)return;
 int now[4]={-999,-999,-999,nx_salty_fps_limit()};
 for(int i=0;i<3;i++){
   if(!getter[i])continue;
   void *ex=NULL,*v=runtime_invoke(getter[i],NULL,NULL,&ex);
   if(!ex && v)now[i]=*(int*)object_unbox(v);
 }
 if(scene_ready && !scene_loading && now[0]>0 && set_fps){
   void *setter=set_fps;
   set_fps=NULL;
   FILE *fp=fopen("sdmc:/switch/ldoe/target-fps.txt","rb");
   int target=0;
   if(fp){
     int a=fgetc(fp), b=fgetc(fp), c=fgetc(fp);
     while(c==' ' || c==9 || c==10 || c==13)c=fgetc(fp);
     if(a=='6' && b=='0' && c==EOF && !ferror(fp))target=60;
     fclose(fp);
   }
   if(target==60 && now[0]==30 && now[3]==0){
     void *args[]={&target},*ex=NULL;
     runtime_invoke(setter,NULL,args,&ex);
     debugPrintf("[fps] startup request=60 exception=%d\n",ex!=NULL);
   }
 }
 if(now[0]!=-999)nxb_fps_request(now[0]);
 if(memcmp(now,prev,sizeof now)){
   debugPrintf("[fps] game=%d vsync=%d renderInterval=%d overlay=%d (-999 unavailable)\n",
     now[0],now[1],now[2],now[3]);
   memcpy(prev,now,sizeof now);
 }
}

#include "nx_transition.h"
/* Unity 6 GC handles carry tagged native pointers on ARM64. */
static uintptr_t scene_handle;
static void *request_field;
static void *(*get_manager)(uintptr_t);
static void (*read_field)(void*,void*,void*);
static void (*release_manager)(uintptr_t);
static NxTransition transition;
static int assisting;
extern void nx_transition_priority(int enabled);
int nx_transition_poll(int frame,uint64_t ms,int focused){
 if(!focused || !scene_handle || !(frame%12)){
   void *manager=scene_handle?get_manager(scene_handle):NULL;
   if(!manager && scene_handle){release_manager(scene_handle);scene_handle=0;}
   void *request=NULL;
   if(manager && focused)read_field(manager,request_field,&request);
   uint64_t began=transition.start;
   int mode=nx_transition_update(&transition,request!=NULL,ms);
   int next=!!(mode&NX_ASSIST);
   if(focused && (mode&NX_END))scene_ready=1;
   int active=transition.active && ms-transition.start<45000;
   if(active!=scene_loading){
     scene_loading=active;
     nxb_loading(active);
   }
   if(next || assisting)nx_transition_priority(next);
   assisting=next;
   if(mode&(NX_BEGIN|NX_END|NX_REPORT)){
     debugPrintf("[transition] %s frame=%d elapsed_ms=%llu assist=%d\n",
       mode&NX_BEGIN?"start":mode&NX_END?"cleared":"pending",frame,
       (unsigned long long)(mode&NX_BEGIN?0:ms-began),next);
   }
 }
 return assisting;
}

void nx_scene_probe(so_module *mod,int frame){
 BIND(domain_get,void*,(void));
 BIND(domain_get_assemblies,void**,(void*,size_t*));
 BIND(assembly_get_image,void*,(void*));
 BIND(image_get_name,const char*,(void*));
 BIND(class_from_name,void*,(void*,const char*,const char*));
 BIND(class_get_method_from_name,void*,(void*,const char*,int));
 BIND(runtime_invoke,void*,(void*,void*,void**,void**));
 BIND(object_unbox,void*,(void*));
 BIND(object_get_class,void*,(void*));
 BIND(class_get_name,const char*,(void*));
 BIND(class_get_type,void*,(void*));
 BIND(type_get_object,void*,(void*));
 size_t size=0;
 void **assemblies=domain_get_assemblies(domain_get(),&size);
 void *core=NULL;
 for(size_t i=0;i<size;i++){
   void *img=assembly_get_image(assemblies[i]);
   if(img && !strcmp(image_get_name(img),"UnityEngine.CoreModule.dll"))core=img;
 }
 if(!core)return;
 void *exception=NULL;
 void *clock=class_from_name(core,"UnityEngine","Time");
 const char *getters[]={"get_unscaledTime","get_realtimeSinceStartup","get_unscaledDeltaTime"};
 for(int i=0;clock && i<3;i++){
  void *getter=class_get_method_from_name(clock,getters[i],0);
  if(!getter)continue;
  void *v=runtime_invoke(getter,NULL,NULL,&exception);
  if(v&&!exception)debugPrintf("[scene] %s %.4f\n",getters[i],*(float*)object_unbox(v));
 }
 void *manager=class_from_name(core,"UnityEngine.SceneManagement","SceneManager");
 void *scene=class_from_name(core,"UnityEngine.SceneManagement","Scene");
 if(manager&&scene){
  void *get=class_get_method_from_name(manager,"GetActiveScene",0);
  void *name=class_get_method_from_name(scene,"get_name",0);
  void *box=get?runtime_invoke(get,NULL,NULL,&exception):NULL;
  if(box && name && !exception){
   uint8_t *text=runtime_invoke(name,object_unbox(box),NULL,&exception);
   if(text&&!exception){
    char buf[80]={0};int n=*(int*)(text+16);
    for(int i=0;i<n && i<79;i++)buf[i]=text[20+2*i];
    debugPrintf("[scene] active=%s frame=%d\n",buf,frame);
   }
  }
 }
 if(scene_handle && frame>1800 && (!transition.active || frame%1800))return;
 BIND(gchandle_new_weakref,uintptr_t,(void*,int));
 BIND(gchandle_get_target,void*,(uintptr_t));
 BIND(gchandle_free,void,(uintptr_t));
 BIND(class_get_fields,void*,(void*,void**));
 BIND(field_get_name,const char*,(void*));
 BIND(field_get_type,void*,(void*));
 BIND(type_get_type,int,(void*));
 BIND(field_get_flags,int,(void*));
 BIND(field_get_value,void,(void*,void*,void*));
 void *obj=class_from_name(core,"UnityEngine","Object");
 void *beh=class_from_name(core,"UnityEngine","MonoBehaviour");
 if(!obj||!beh)return;
 void *find=class_get_method_from_name(obj,"FindObjectsOfType",1);
 if(!find)return;
 BIND(method_get_param,void*,(void*,uint32_t));
 BIND(class_from_type,void*,(void*));
 void *param=class_from_type(method_get_param(find,0));
 if(!param||strcmp(class_get_name(param),"Type"))return;
 void *args[]={type_get_object(class_get_type(beh))};
 uintptr_t *array=runtime_invoke(find,NULL,args,&exception);
 if(!array||exception)return;
 debugPrintf("[scene] behaviours=%lu\n",(unsigned long)array[3]);
 void *seen[128];int count=0;
 for(size_t i=0;i<array[3]&&count<128;i++){
  if(!array[i+4])continue;
  void *k=object_get_class((void*)array[i+4]);
  int j=0;while(j<count&&seen[j]!=k)j++;
  if(j!=count)continue;
  const char *label=class_get_name(k);
  if(!strcmp(label,"GameManager")||!strcmp(label,"LoadingScreensManager")||!strcmp(label,"GameSceneManager")){
   void *it=NULL,*field;
   while((field=class_get_fields(k,&it))){
    const char *n=field_get_name(field);
    if(field_get_flags(field)&16)continue;
    int type=type_get_type(field_get_type(field));
    if(type==18){
     void *ref=NULL;field_get_value((void*)array[i+4],field,&ref);
     if(!scene_handle && !strcmp(label,"GameSceneManager") && !strcmp(n,"_currentLoadRequest")){
       request_field=field;get_manager=gchandle_get_target;
       release_manager=gchandle_free;read_field=field_get_value;
       scene_handle=gchandle_new_weakref((void*)array[i+4],0);
       debugPrintf("[transition] observer=%d\n",scene_handle!=0);
     }
     if(ref && (!strcmp(n,"_gameLoader")||strstr(n,"<LoadManager>")||!strcmp(class_get_name(object_get_class(ref)),"GameLoop")||!strcmp(class_get_name(object_get_class(ref)),"GameSessionManager")||!strcmp(class_get_name(object_get_class(ref)),"NetworkContext")||!strcmp(class_get_name(object_get_class(ref)),"GameManagerContext"))){
      void *sub=object_get_class(ref),*subit=NULL,*subf=NULL;
      while((subf=class_get_fields(sub,&subit))){
       if(field_get_flags(subf)&16)continue;
       const char *fieldname=field_get_name(subf);
       int kind=type_get_type(field_get_type(subf));
       if(kind==18||kind==28){
        void *v=NULL;field_get_value(ref,subf,&v);
        debugPrintf("[loader] %s.%s %s\n",class_get_name(sub),fieldname,v?class_get_name(object_get_class(v)):"null");
       }else if(kind==2 || (kind==8 && (strstr(fieldname,"tep")||strstr(fieldname,"tate")))){
        int v=0;field_get_value(ref,subf,&v);
        debugPrintf("[loader] %s.%s %d\n",class_get_name(sub),fieldname,v);
       }
      }
     }
     debugPrintf("[phase] %s.%s => %s\n",label,n,ref?class_get_name(object_get_class(ref)):"null");
    }else if(type==2){
     unsigned char flag=0;field_get_value((void*)array[i+4],field,&flag);
     debugPrintf("[phase] %s.%s => %d\n",label,n,flag);
    }
   }
  }
  seen[count++]=k;debugPrintf("[component] %s\n",class_get_name(k));
 }
}

/* Development-only exception observer. Keep the native exception and
 * its original stack intact. Never include messages or argument values. */
static const char *(*class_label)(void*);
static const char *(*method_label)(void*);
static void *(*method_owner)(void*);
static int (*get_frame)(int,void*);
static void (*trace_original)(void*,void*);
static __thread int tracing;
static unsigned count_seen;
static void trace_observe(void *obj,void *method){
 if(obj&&!tracing&&__atomic_fetch_add(&count_seen,1,__ATOMIC_RELAXED)<64){
  tracing=1;
  const char *name=class_label(*(void**)obj);
  const char *reason="unclassified";
  if(!strcmp(name,"IOException")||!strcmp(name,"ApplicationException")||!strcmp(name,"InitializationException")){
    const uint8_t *msg=((const uint8_t**)obj)[4];
    if(msg){
      int len=*(const int*)(msg+16);
      char text[256]={0};
      for(int j=0;j<len&&j<255;j++)text[j]=msg[20+2*j];
      const char *labels[]={"already exists","Sharing violation","Access denied","not found","File exists","not supported","I/O error","Play services","Play Services","dependency","FirebaseApp","Firebase App","Firebase","AppOptions","options","Java","JNI","configuration","database"};
      for(unsigned j=0;j<sizeof labels/sizeof *labels;j++)if(strstr(text,labels[j])){reason=labels[j];break;}
    }
  }
  debugPrintf("[managed] %s category=%s\n",name,reason);
  for(int i=0;i<8;i++){
   void *entry[16]={0};
   if(!get_frame(i,entry)||!entry[0])break;
   debugPrintf("[site] %s.%s\n",class_label(method_owner(entry[0])),method_label(entry[0]));
  }
  tracing=0;
 }
 trace_original(obj,method);
}
void *nx_trace_resume;
extern void nx_trace_passthrough(void*,void*);
__asm__(
 ".text\n.align 2\n.global nx_trace_passthrough\nnx_trace_passthrough:\n"
 "sub sp,sp,#112\nstp x29,x30,[sp,#16]\nstp x28,x27,[sp,#32]\nstp x26,x25,[sp,#48]\n"
 "adrp x16,nx_trace_resume\nldr x16,[x16,:lo12:nx_trace_resume]\nbr x16\n");
void nx_trace_setup(so_module *mod){
 const uint32_t signature[]={0xd101c3ff,0xa9017bfd,0xa9026ffc,0xa90367fa};
 uint8_t *start=(uint8_t*)mod->load_virtbase+0x44355b4;
 if(mod->load_size!=0xaf81000||memcmp(start,signature,sizeof signature))return;
 class_label=(void*)so_try_find_addr_rx(mod,"il2cpp_class_get_name");
 method_label=(void*)so_try_find_addr_rx(mod,"il2cpp_method_get_name");
 method_owner=(void*)so_try_find_addr_rx(mod,"il2cpp_method_get_class");
 get_frame=(void*)so_try_find_addr_rx(mod,"il2cpp_current_thread_get_frame_at");
 if(!class_label||!method_label||!method_owner||!get_frame)return;
 nx_trace_resume=start+16;trace_original=nx_trace_passthrough;
 const uintptr_t fn=(uintptr_t)trace_observe;
 const uint32_t redirect[]={0x58000050,0xd61f0200,(uint32_t)fn,(uint32_t)(fn>>32)};
 int rc=so_patch_code(start,redirect,sizeof redirect);
 debugPrintf("[scene] exception observer result=%d\n",rc);
}
