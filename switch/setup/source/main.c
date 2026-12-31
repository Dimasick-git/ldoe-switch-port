#include <switch.h>
#include <sys/stat.h>
#include <stdio.h>
#include <zlib.h>
#include <string.h>
#include "../../runtime/source/apk_zip.h"
#define ROOT "sdmc:/switch/ldoe/"
static FILE *logfile;
static int valid_file(const char *path, const apk_zip_entry *e) {
    static unsigned char block[65536];
    FILE *fp=fopen(path,"rb");
    if(!fp)return 0;
    uLong crc=crc32(0L,Z_NULL,0);
    size_t n;
    while((n=fread(block,1,sizeof block,fp)))crc=crc32(crc,block,n);
    int ok=!ferror(fp)&&crc==e->crc32;
    fclose(fp);
    return ok;
}
static int check_apk(void){
    static const u8 expected[]={0x70,0x3,0x21,0xdb,0x58,0x7a,0x3f,0xe5,0xe4,0x52,0xb4,0xca,0xe7,0x28,0xa2,0xf2,0xce,0x88,0x98,0xe4,0xb4,0xaf,0x6e,0xe2,0x94,0xdc,0x96,0xba,0x77,0x36,0xa0,0xc3};
    static u8 block[512*1024];
    FILE *fp=fopen("sdmc:/LDOE/.apk","rb");
    if(!fp)return 1;
    Sha256Context ctx;sha256ContextCreate(&ctx);
    size_t n=0,total=0;
    while((n=fread(block,1,sizeof block,fp))){
        sha256ContextUpdate(&ctx,block,n);
        total+=n;
        if(total%(16*1024*1024)==0){
            if(!appletMainLoop()){fclose(fp);return 7;}
            printf("\x1b[3;1HVerifying APK 1.55.2: %lu MiB    ",(unsigned long)(total>>20));
            consoleUpdate(NULL);
        }
    }
    int failed=ferror(fp);
    fclose(fp);
    u8 digest[32];sha256ContextGetHash(&ctx,digest);
    if(failed||memcmp(expected,digest,sizeof expected)){
        fprintf(logfile,"Unexpected APK, need 1.55.2 ARM64 build 5000024 (verified file)\n");
        return 9;
    }
    return 0;
}
static int extract(apk_zip *archive){
    apk_zip z={0};
    int rc=apk_zip_open(&z,"sdmc:/LDOE/.apk");
    if(rc){printf("APK: %s\n",apk_zip_result_string(rc));return 1;}
    *archive=z;
    char path[640],tmp[650]; unsigned n=0; u64 bytes=0;
    for(size_t i=0;i<z.entry_count;i++){
        const apk_zip_entry *e=&z.entries[i];
        if(!(i%25)){
            if(!appletMainLoop())return 7;
            printf("\x1b[4;1HAPK entries: %zu / %zu    Files ready: %u    Written: %lu MiB     ",i,z.entry_count,n,(unsigned long)(bytes>>20));
            consoleUpdate(NULL);
        }
        if(e->is_directory)continue;
        const char *name=e->name;
        if(!strncmp(name,"lib/arm64-v8a/",14)){
            name+=14;
            if(strcmp(name,"libmain.so") && strcmp(name,"libunity.so") && strcmp(name,"libil2cpp.so")
                && strcmp(name,"libFirebaseCppApp-13_17_0.so")
                && strcmp(name,"libFirebaseCppAnalytics.so")
                && strcmp(name,"libFirebaseCppAuth.so")
                && strcmp(name,"libFirebaseCppDatabase.so")
                && strcmp(name,"libFirebaseCppMessaging.so")
                && strcmp(name,"libFirebaseCppCrashlytics.so")
                && strcmp(name,"libenet.so"))continue;
        }else if(strncmp(name,"assets/",7))continue;
        if(strstr(e->name,"..")||strpbrk(e->name,"\\:")||strlen(e->name)>550)return 2;
        snprintf(path,sizeof path,ROOT "%s",name);
        struct stat st;
        if(!stat(path,&st)){
            if(st.st_size!=e->uncompressed_size||!valid_file(path,e)){fprintf(logfile,"Mismatch %s\n",path);printf("Existing: %s\n",path);return 3;}
            n++;continue;
        }
        for(char *p=path+strlen(ROOT);*p;p++)if(*p=='/'){*p=0;mkdir(path,0777);*p='/';}
        snprintf(tmp,sizeof tmp,"%s.part",path);
        FILE *out=fopen(tmp,"wb");
        if(!out){printf("Create failed %s\n",path);return 4;}
        uint64_t written=0;
        rc=apk_zip_extract_entry(&z,e,out,&written);
        if(fclose(out)||rc||rename(tmp,path)){printf("Failed %s %s\n",path,apk_zip_result_string(rc));return 5;}
        bytes+=written;
        if(!(++n%100)){fprintf(logfile,"%u files %lu MiB\n",n,(unsigned long)(bytes>>20));fflush(logfile);}
    }
    fprintf(logfile,"Complete %u files %lu bytes\n",n,(unsigned long)bytes);
    return n?0:6;
}
int main(void){
    mkdir("sdmc:/switch/ldoe",0777);
    consoleInit(NULL);
    printf("LDOE setup - keep the console awake and the SD card inserted.\n");
    consoleUpdate(NULL);
    logfile=fopen(ROOT "setup.log","w");
    apk_zip archive={0};
    int rc=logfile?check_apk():8;
    if(!rc)rc=extract(&archive);
    if(archive.file)apk_zip_close(&archive);
    if(logfile){fprintf(logfile,"result=%d\n",rc);fclose(logfile);}
    if(rc!=7){
        printf("\n%s (result=%d)\n",rc?"Setup failed. Check /switch/ldoe/setup.log":"Setup complete",rc);
        consoleUpdate(NULL);
        svcSleepThread(rc?5000000000LL:1000000000LL);
    }
    consoleExit(NULL);
    return rc;
}
