#include "../switch/runtime/source/jni_capture.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct JNINativeMethodCompat {
    const char *name;
    const char *signature;
    void *function;
} JNINativeMethodCompat;

typedef int32_t (*VmAttachFn)(void *vm, void **env, void *args);
typedef void *(*FindClassFn)(void *env, const char *name);
typedef int32_t (*GetStringUTFLengthFn)(void *env, void *string_ref);
typedef const char *(*GetStringUTFCharsFn)(void *env, void *string_ref,
                                           uint8_t *is_copy);
typedef void (*ReleaseStringUTFCharsFn)(void *env, void *string_ref,
                                        const char *chars);
typedef int32_t (*RegisterNativesFn)(void *env, void *clazz,
                                     const JNINativeMethodCompat *methods,
                                     int32_t count);
typedef int32_t (*UnregisterNativesFn)(void *env, void *clazz);
typedef void (*ExceptionClearFn)(void *env);

typedef struct JNIBootstrapProbe {
    size_t registrations;
} JNIBootstrapProbe;

static uint8_t native_loader_load_stub(void *env, void *clazz, void *string_ref) {
    static const char expected[] = "sdmc:/LDOE/lib/arm64-v8a";
    void **env_table = *(void ***)env;
    GetStringUTFLengthFn get_length = (GetStringUTFLengthFn)env_table[168];
    GetStringUTFCharsFn get_chars = (GetStringUTFCharsFn)env_table[169];
    ReleaseStringUTFCharsFn release_chars = (ReleaseStringUTFCharsFn)env_table[170];
    uint8_t is_copy = 1;
    const char *chars;
    assert(clazz != NULL);
    chars = get_chars(env, string_ref, &is_copy);
    if (chars == NULL || is_copy != 0)
        return 0;
    const int valid = get_length(env, string_ref) == (int32_t)strlen(expected) &&
                      strcmp(chars, expected) == 0;
    release_chars(env, string_ref, chars);
    return valid ? 1 : 0;
}

static uint8_t native_loader_unload_stub(void *env, void *clazz) {
    return env != NULL && clazz != NULL ? 1 : 0;
}

/* Mirrors the JNI table calls found in this APK's libmain.so::JNI_OnLoad:
 * AttachCurrentThread -> FindClass -> RegisterNatives. The class and method
 * strings below were decoded from the APK's RELA-backed NativeLoader table. */
static int32_t simulated_libmain_onload(JNIBootstrapProbe *probe) {
    static const JNINativeMethodCompat methods[] = {
        {"load", "(Ljava/lang/String;)Z", (void *)native_loader_load_stub},
        {"unload", "()Z", (void *)native_loader_unload_stub},
    };
    void *vm = ldoe_jni_capture_java_vm();
    void **vm_table;
    void *env = NULL;
    void **env_table;
    VmAttachFn attach;
    FindClassFn find_class;
    RegisterNativesFn register_natives;
    void *clazz;

    assert(vm != NULL);
    vm_table = *(void ***)vm;
    attach = (VmAttachFn)vm_table[4];
    assert(attach(vm, &env, NULL) == 0);
    assert(env != NULL);
    env_table = *(void ***)env;
    find_class = (FindClassFn)env_table[6];
    register_natives = (RegisterNativesFn)env_table[215];
    clazz = find_class(env, "com/unity3d/player/NativeLoader");
    assert(clazz != NULL);
    assert(register_natives(env, clazz, methods,
                            (int32_t)(sizeof(methods) / sizeof(methods[0]))) == 0);
    probe->registrations = ldoe_jni_capture_count();
    return probe->registrations == 2 ? LDOE_JNI_VERSION_1_6 : -1;
}

static void test_observed_bootstrap_call_sequence(void) {
    JNIBootstrapProbe probe = {0};
    const LdoeJniCapturedNative *first;

    assert(ldoe_jni_capture_init(NULL) == 0);
    assert(simulated_libmain_onload(&probe) == LDOE_JNI_VERSION_1_6);
    assert(probe.registrations == 2);
    first = ldoe_jni_capture_at(0);
    assert(first != NULL);
    assert(strcmp(first->class_name, "com/unity3d/player/NativeLoader") == 0);
    assert(strcmp(first->name, "load") == 0);
    assert(strcmp(first->signature, "(Ljava/lang/String;)Z") == 0);
}

static void test_native_loader_string_primitives(void) {
    static const char path[] = "sdmc:/LDOE/lib/arm64";
    static const char non_ascii[] = "sdmc:/LDOE/\xc3\xa9";
    LdoeJniString string_ref;
    LdoeJniString invalid_ref;
    uint8_t is_copy = 1;
    void *env;
    void **env_table;
    GetStringUTFLengthFn get_length;
    GetStringUTFCharsFn get_chars;
    ReleaseStringUTFCharsFn release_chars;
    const char *chars;

    assert(ldoe_jni_capture_init(NULL) == 0);
    assert(ldoe_jni_string_init(&string_ref, path) == 0);
    assert(ldoe_jni_string_init(&invalid_ref, non_ascii) == -1);
    env = ldoe_jni_capture_env();
    env_table = *(void ***)env;
    get_length = (GetStringUTFLengthFn)env_table[168];
    get_chars = (GetStringUTFCharsFn)env_table[169];
    release_chars = (ReleaseStringUTFCharsFn)env_table[170];

    assert(get_length(env, &string_ref) == (int32_t)strlen(path));
    chars = get_chars(env, &string_ref, &is_copy);
    assert(chars == path);
    assert(is_copy == 0);
    assert(strcmp(chars, path) == 0);
    release_chars(env, &string_ref, chars);
    assert(get_length(env, &invalid_ref) == 0);
    assert(get_chars(env, &invalid_ref, &is_copy) == NULL);
    assert(is_copy == 0);
}

static void test_native_loader_registered_method_dispatch(void) {
    JNIBootstrapProbe probe = {0};
    assert(ldoe_jni_capture_init(NULL) == 0);
    assert(ldoe_jni_capture_call_native_loader_load("sdmc:/LDOE/lib/arm64-v8a") == -1);
    assert(simulated_libmain_onload(&probe) == LDOE_JNI_VERSION_1_6);
    assert(ldoe_jni_capture_call_native_loader_load("sdmc:/LDOE/lib/arm64-v8a") == 1);
    assert(ldoe_jni_capture_call_native_loader_unload() == 1);
    assert(ldoe_jni_capture_call_native_loader_load("sdmc:/LDOE/\xc3\xa9") == -1);
}

static void test_invalid_class_and_method_leave_capture_unchanged(void) {
    JNINativeMethodCompat valid = {"load", "(Ljava/lang/String;)Z", (void *)native_loader_load_stub};
    JNINativeMethodCompat invalid = {"load", NULL, (void *)native_loader_load_stub};
    void *env;
    void *clazz;
    void **env_table;
    FindClassFn find_class;
    RegisterNativesFn register_natives;

    assert(ldoe_jni_capture_init(NULL) == 0);
    env = ldoe_jni_capture_env();
    env_table = *(void ***)env;
    find_class = (FindClassFn)env_table[6];
    register_natives = (RegisterNativesFn)env_table[215];
    clazz = find_class(env, "com/unity3d/player/NativeLoader");
    assert(clazz != NULL);

    assert(register_natives(env, (void *)(uintptr_t)1, &valid, 1) == -6);
    assert(ldoe_jni_capture_count() == 0);
    assert(register_natives(env, clazz, &invalid, 1) == -6);
    assert(ldoe_jni_capture_count() == 0);
}

static void test_unregister_natives_is_class_scoped(void) {
    JNINativeMethodCompat method_a = {"first", "()V", (void *)native_loader_load_stub};
    JNINativeMethodCompat method_b = {"second", "()V", (void *)native_loader_unload_stub};
    void *env;
    void **env_table;
    FindClassFn find_class;
    RegisterNativesFn register_natives;
    UnregisterNativesFn unregister_natives;
    void *class_a;
    void *class_b;

    assert(ldoe_jni_capture_init(NULL) == 0);
    env = ldoe_jni_capture_env();
    env_table = *(void ***)env;
    find_class = (FindClassFn)env_table[6];
    register_natives = (RegisterNativesFn)env_table[215];
    unregister_natives = (UnregisterNativesFn)env_table[216];
    class_a = find_class(env, "com/example/A");
    class_b = find_class(env, "com/example/B");
    assert(class_a != NULL && class_b != NULL);
    assert(register_natives(env, class_a, &method_a, 1) == 0);
    assert(register_natives(env, class_b, &method_b, 1) == 0);
    assert(ldoe_jni_capture_count() == 2);

    assert(unregister_natives(env, class_a) == 0);
    assert(ldoe_jni_capture_count() == 1);
    assert(strcmp(ldoe_jni_capture_at(0)->class_name, "com/example/B") == 0);
    assert(unregister_natives(env, class_a) == 0);
    assert(ldoe_jni_capture_count() == 1);
    assert(unregister_natives(env, (void *)(uintptr_t)1) == -6);
    assert(unregister_natives(env, class_b) == 0);
    assert(ldoe_jni_capture_count() == 0);
}

static void test_exception_clear_slot_is_callable(void) {
    void *env;
    void **env_table;
    ExceptionClearFn exception_clear;

    assert(ldoe_jni_capture_init(NULL) == 0);
    env = ldoe_jni_capture_env();
    env_table = *(void ***)env;
    exception_clear = (ExceptionClearFn)env_table[17];
    assert(exception_clear != NULL);
    exception_clear(env);
}

static void test_capacity_failure_is_atomic(void) {
    JNINativeMethodCompat *methods;
    JNINativeMethodCompat extra[2];
    void *env;
    void *clazz;
    void **env_table;
    FindClassFn find_class;
    RegisterNativesFn register_natives;
    const size_t capacity = LDOE_JNI_CAPTURE_MAX_NATIVES;

    assert(ldoe_jni_capture_init(NULL) == 0);
    env = ldoe_jni_capture_env();
    env_table = *(void ***)env;
    find_class = (FindClassFn)env_table[6];
    register_natives = (RegisterNativesFn)env_table[215];
    clazz = find_class(env, "com/unity3d/player/NativeLoader");
    assert(clazz != NULL);

    methods = (JNINativeMethodCompat *)calloc(capacity + 1, sizeof(*methods));
    assert(methods != NULL);
    for (size_t i = 0; i < capacity + 1; ++i) {
        methods[i].name = "nativeMethod";
        methods[i].signature = "()V";
        methods[i].function = (void *)native_loader_load_stub;
    }
    extra[0] = methods[capacity - 1];
    extra[1] = methods[capacity];

    assert(register_natives(env, clazz, methods, (int32_t)(capacity - 1)) == 0);
    assert(ldoe_jni_capture_count() == capacity - 1);
    assert(register_natives(env, clazz, extra, 2) == -6);
    assert(ldoe_jni_capture_count() == capacity - 1);
    assert(register_natives(env, clazz, extra, 1) == 0);
    assert(ldoe_jni_capture_count() == capacity);
    assert(register_natives(env, clazz, extra, 1) == -6);
    assert(ldoe_jni_capture_count() == capacity);

    free(methods);
}

int main(void) {
    test_observed_bootstrap_call_sequence();
    test_native_loader_string_primitives();
    test_native_loader_registered_method_dispatch();
    test_invalid_class_and_method_leave_capture_unchanged();
    test_unregister_natives_is_class_scoped();
    test_exception_clear_slot_is_callable();
    test_capacity_failure_is_atomic();
    puts("JNI capture tests passed");
    return 0;
}
