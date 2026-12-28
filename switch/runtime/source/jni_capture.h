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
#define LDOE_JNI_STRING_MAGIC 0x4c444a53u
#define LDOE_JNI_STRING_MAX_UTF8 4096u

typedef void (*LdoeJniLogFn)(const char *message);
typedef int32_t (*LdoeJniOnLoadFn)(void *java_vm, void *reserved);

/* Narrow, borrowed ASCII-only jstring handle for the observed NativeLoader path. */
typedef struct LdoeJniString {
    uint32_t magic;
    const char *utf8;
    size_t length;
} LdoeJniString;

typedef struct LdoeJniCapturedNative {
    char class_name[LDOE_JNI_CAPTURE_CLASS_CAP];
    char name[LDOE_JNI_CAPTURE_NAME_CAP];
    char signature[LDOE_JNI_CAPTURE_SIG_CAP];
    uintptr_t function;
} LdoeJniCapturedNative;

/*
 * Initialize a deliberately minimal JNI environment for invoking a target
 * library's JNI_OnLoad and capturing native registrations. Observed
 * RegisterNatives/UnregisterNatives paths are captured; JNI FatalError logs and
 * terminates. Other unimplemented JNIEnv slots return zero and are logged once.
 * This is not a complete Java runtime. Only ASCII-backed NativeLoader paths are
 * supported; the JNI string helpers do not implement general Java strings.
 */
int ldoe_jni_capture_init(LdoeJniLogFn log_fn);
int ldoe_jni_string_init(LdoeJniString *string, const char *ascii);
int32_t ldoe_jni_capture_call_onload(LdoeJniOnLoadFn on_load);
/* Return 1/0 for the native Java boolean result, or -1 if unavailable/invalid. */
int ldoe_jni_capture_call_native_loader_load(const char *library_directory);
int ldoe_jni_capture_call_native_loader_unload(void);
void *ldoe_jni_capture_java_vm(void);
void *ldoe_jni_capture_env(void);
size_t ldoe_jni_capture_count(void);
const LdoeJniCapturedNative *ldoe_jni_capture_at(size_t index);

#ifdef __cplusplus
}
#endif

#endif
