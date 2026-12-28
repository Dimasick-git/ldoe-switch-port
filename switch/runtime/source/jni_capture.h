#ifndef LDOE_JNI_CAPTURE_H
#define LDOE_JNI_CAPTURE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LDOE_JNI_VERSION_1_4 0x00010004
#define LDOE_JNI_VERSION_1_6 0x00010006
#define LDOE_JNI_CAPTURE_MAX_NATIVES 1024
#define LDOE_JNI_CAPTURE_NAME_CAP 128
#define LDOE_JNI_CAPTURE_SIG_CAP 192
#define LDOE_JNI_CAPTURE_CLASS_CAP 192

typedef void (*LdoeJniLogFn)(const char *message);
typedef int32_t (*LdoeJniOnLoadFn)(void *java_vm, void *reserved);

typedef struct LdoeJniCapturedNative {
    char class_name[LDOE_JNI_CAPTURE_CLASS_CAP];
    char name[LDOE_JNI_CAPTURE_NAME_CAP];
    char signature[LDOE_JNI_CAPTURE_SIG_CAP];
    uintptr_t function;
} LdoeJniCapturedNative;

/*
 * Initialize a deliberately minimal JNI environment for invoking a target
 * library's JNI_OnLoad and capturing RegisterNatives calls. Unimplemented
 * JNIEnv slots return zero and are logged once; this is diagnostic capture,
 * not a complete Java runtime.
 */
int ldoe_jni_capture_init(LdoeJniLogFn log_fn);
int32_t ldoe_jni_capture_call_onload(LdoeJniOnLoadFn on_load);
void *ldoe_jni_capture_java_vm(void);
void *ldoe_jni_capture_env(void);
size_t ldoe_jni_capture_count(void);
const LdoeJniCapturedNative *ldoe_jni_capture_at(size_t index);

#ifdef __cplusplus
}
#endif

#endif
