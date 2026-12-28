#include "jni_capture.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

/* JNI 1.6 JNIEnv slots through GetObjectRefType (slot 232). */
#define JNI_ENV_SLOTS 233u
#define JNI_VM_SLOTS 8u
#define JNI_REGISTER_NATIVES_SLOT 215u
#define JNI_GET_JAVA_VM_SLOT 219u
#define JNI_EXCEPTION_CHECK_SLOT 228u
#define JNI_OK 0
#define JNI_EVERSION (-3)
#define JNI_EINVAL (-6)
#define JNI_CLASS_MAGIC 0x4c444f45u
#define CLASS_CACHE_CAP 256u

struct JNINativeMethodCompat {
    const char *name;
    const char *signature;
    void *function;
};

typedef struct FakeClass {
    uint32_t magic;
    char name[LDOE_JNI_CAPTURE_CLASS_CAP];
} FakeClass;

typedef uintptr_t (*GenericJniStub)(void *env, ...);

static void *g_env_table[JNI_ENV_SLOTS];
static void *g_vm_table[JNI_VM_SLOTS];
static void **g_env_table_ptr = g_env_table;
static void **g_vm_table_ptr = g_vm_table;
static void *g_env = &g_env_table_ptr;
static void *g_vm = &g_vm_table_ptr;
static FakeClass g_classes[CLASS_CACHE_CAP];
static size_t g_class_count;
static LdoeJniCapturedNative g_natives[LDOE_JNI_CAPTURE_MAX_NATIVES];
static size_t g_native_count;
static LdoeJniLogFn g_log;
static atomic_flag g_lock = ATOMIC_FLAG_INIT;
static unsigned char g_reported[JNI_ENV_SLOTS];
static int g_initialized;

static void lock_capture(void) {
    while (atomic_flag_test_and_set_explicit(&g_lock, memory_order_acquire)) {
    }
}

static void unlock_capture(void) {
    atomic_flag_clear_explicit(&g_lock, memory_order_release);
}

static void log_message(const char *message) {
    if (g_log != NULL)
        g_log(message);
}

static uintptr_t unimplemented_slot(unsigned slot) {
    int should_log = 0;
    if (slot < JNI_ENV_SLOTS) {
        lock_capture();
        should_log = !g_reported[slot];
        g_reported[slot] = 1;
        unlock_capture();
    }
    if (should_log) {
        char msg[96];
        (void)snprintf(msg, sizeof(msg), "JNI capture: unimplemented JNIEnv slot %u invoked", slot);
        log_message(msg);
    }
    return 0;
}

#define DECL_STUB(n) static uintptr_t jni_stub_##n(void *env, ...) { (void)env; return unimplemented_slot(n); }

DECL_STUB(0)
DECL_STUB(1)
DECL_STUB(2)
DECL_STUB(3)
DECL_STUB(4)
DECL_STUB(5)
DECL_STUB(6)
DECL_STUB(7)
DECL_STUB(8)
DECL_STUB(9)
DECL_STUB(10)
DECL_STUB(11)
DECL_STUB(12)
DECL_STUB(13)
DECL_STUB(14)
DECL_STUB(15)
DECL_STUB(16)
DECL_STUB(17)
DECL_STUB(18)
DECL_STUB(19)
DECL_STUB(20)
DECL_STUB(21)
DECL_STUB(22)
DECL_STUB(23)
DECL_STUB(24)
DECL_STUB(25)
DECL_STUB(26)
DECL_STUB(27)
DECL_STUB(28)
DECL_STUB(29)
DECL_STUB(30)
DECL_STUB(31)
DECL_STUB(32)
DECL_STUB(33)
DECL_STUB(34)
DECL_STUB(35)
DECL_STUB(36)
DECL_STUB(37)
DECL_STUB(38)
DECL_STUB(39)
DECL_STUB(40)
DECL_STUB(41)
DECL_STUB(42)
DECL_STUB(43)
DECL_STUB(44)
DECL_STUB(45)
DECL_STUB(46)
DECL_STUB(47)
DECL_STUB(48)
DECL_STUB(49)
DECL_STUB(50)
DECL_STUB(51)
DECL_STUB(52)
DECL_STUB(53)
DECL_STUB(54)
DECL_STUB(55)
DECL_STUB(56)
DECL_STUB(57)
DECL_STUB(58)
DECL_STUB(59)
DECL_STUB(60)
DECL_STUB(61)
DECL_STUB(62)
DECL_STUB(63)
DECL_STUB(64)
DECL_STUB(65)
DECL_STUB(66)
DECL_STUB(67)
DECL_STUB(68)
DECL_STUB(69)
DECL_STUB(70)
DECL_STUB(71)
DECL_STUB(72)
DECL_STUB(73)
DECL_STUB(74)
DECL_STUB(75)
DECL_STUB(76)
DECL_STUB(77)
DECL_STUB(78)
DECL_STUB(79)
DECL_STUB(80)
DECL_STUB(81)
DECL_STUB(82)
DECL_STUB(83)
DECL_STUB(84)
DECL_STUB(85)
DECL_STUB(86)
DECL_STUB(87)
DECL_STUB(88)
DECL_STUB(89)
DECL_STUB(90)
DECL_STUB(91)
DECL_STUB(92)
DECL_STUB(93)
DECL_STUB(94)
DECL_STUB(95)
DECL_STUB(96)
DECL_STUB(97)
DECL_STUB(98)
DECL_STUB(99)
DECL_STUB(100)
DECL_STUB(101)
DECL_STUB(102)
DECL_STUB(103)
DECL_STUB(104)
DECL_STUB(105)
DECL_STUB(106)
DECL_STUB(107)
DECL_STUB(108)
DECL_STUB(109)
DECL_STUB(110)
DECL_STUB(111)
DECL_STUB(112)
DECL_STUB(113)
DECL_STUB(114)
DECL_STUB(115)
DECL_STUB(116)
DECL_STUB(117)
DECL_STUB(118)
DECL_STUB(119)
DECL_STUB(120)
DECL_STUB(121)
DECL_STUB(122)
DECL_STUB(123)
DECL_STUB(124)
DECL_STUB(125)
DECL_STUB(126)
DECL_STUB(127)
DECL_STUB(128)
DECL_STUB(129)
DECL_STUB(130)
DECL_STUB(131)
DECL_STUB(132)
DECL_STUB(133)
DECL_STUB(134)
DECL_STUB(135)
DECL_STUB(136)
DECL_STUB(137)
DECL_STUB(138)
DECL_STUB(139)
DECL_STUB(140)
DECL_STUB(141)
DECL_STUB(142)
DECL_STUB(143)
DECL_STUB(144)
DECL_STUB(145)
DECL_STUB(146)
DECL_STUB(147)
DECL_STUB(148)
DECL_STUB(149)
DECL_STUB(150)
DECL_STUB(151)
DECL_STUB(152)
DECL_STUB(153)
DECL_STUB(154)
DECL_STUB(155)
DECL_STUB(156)
DECL_STUB(157)
DECL_STUB(158)
DECL_STUB(159)
DECL_STUB(160)
DECL_STUB(161)
DECL_STUB(162)
DECL_STUB(163)
DECL_STUB(164)
DECL_STUB(165)
DECL_STUB(166)
DECL_STUB(167)
DECL_STUB(168)
DECL_STUB(169)
DECL_STUB(170)
DECL_STUB(171)
DECL_STUB(172)
DECL_STUB(173)
DECL_STUB(174)
DECL_STUB(175)
DECL_STUB(176)
DECL_STUB(177)
DECL_STUB(178)
DECL_STUB(179)
DECL_STUB(180)
DECL_STUB(181)
DECL_STUB(182)
DECL_STUB(183)
DECL_STUB(184)
DECL_STUB(185)
DECL_STUB(186)
DECL_STUB(187)
DECL_STUB(188)
DECL_STUB(189)
DECL_STUB(190)
DECL_STUB(191)
DECL_STUB(192)
DECL_STUB(193)
DECL_STUB(194)
DECL_STUB(195)
DECL_STUB(196)
DECL_STUB(197)
DECL_STUB(198)
DECL_STUB(199)
DECL_STUB(200)
DECL_STUB(201)
DECL_STUB(202)
DECL_STUB(203)
DECL_STUB(204)
DECL_STUB(205)
DECL_STUB(206)
DECL_STUB(207)
DECL_STUB(208)
DECL_STUB(209)
DECL_STUB(210)
DECL_STUB(211)
DECL_STUB(212)
DECL_STUB(213)
DECL_STUB(214)
DECL_STUB(215)
DECL_STUB(216)
DECL_STUB(217)
DECL_STUB(218)
DECL_STUB(219)
DECL_STUB(220)
DECL_STUB(221)
DECL_STUB(222)
DECL_STUB(223)
DECL_STUB(224)
DECL_STUB(225)
DECL_STUB(226)
DECL_STUB(227)
DECL_STUB(228)
DECL_STUB(229)
DECL_STUB(230)
DECL_STUB(231)
DECL_STUB(232)
#undef DECL_STUB

static GenericJniStub const g_stub_fns[JNI_ENV_SLOTS] = {
    jni_stub_0,
    jni_stub_1,
    jni_stub_2,
    jni_stub_3,
    jni_stub_4,
    jni_stub_5,
    jni_stub_6,
    jni_stub_7,
    jni_stub_8,
    jni_stub_9,
    jni_stub_10,
    jni_stub_11,
    jni_stub_12,
    jni_stub_13,
    jni_stub_14,
    jni_stub_15,
    jni_stub_16,
    jni_stub_17,
    jni_stub_18,
    jni_stub_19,
    jni_stub_20,
    jni_stub_21,
    jni_stub_22,
    jni_stub_23,
    jni_stub_24,
    jni_stub_25,
    jni_stub_26,
    jni_stub_27,
    jni_stub_28,
    jni_stub_29,
    jni_stub_30,
    jni_stub_31,
    jni_stub_32,
    jni_stub_33,
    jni_stub_34,
    jni_stub_35,
    jni_stub_36,
    jni_stub_37,
    jni_stub_38,
    jni_stub_39,
    jni_stub_40,
    jni_stub_41,
    jni_stub_42,
    jni_stub_43,
    jni_stub_44,
    jni_stub_45,
    jni_stub_46,
    jni_stub_47,
    jni_stub_48,
    jni_stub_49,
    jni_stub_50,
    jni_stub_51,
    jni_stub_52,
    jni_stub_53,
    jni_stub_54,
    jni_stub_55,
    jni_stub_56,
    jni_stub_57,
    jni_stub_58,
    jni_stub_59,
    jni_stub_60,
    jni_stub_61,
    jni_stub_62,
    jni_stub_63,
    jni_stub_64,
    jni_stub_65,
    jni_stub_66,
    jni_stub_67,
    jni_stub_68,
    jni_stub_69,
    jni_stub_70,
    jni_stub_71,
    jni_stub_72,
    jni_stub_73,
    jni_stub_74,
    jni_stub_75,
    jni_stub_76,
    jni_stub_77,
    jni_stub_78,
    jni_stub_79,
    jni_stub_80,
    jni_stub_81,
    jni_stub_82,
    jni_stub_83,
    jni_stub_84,
    jni_stub_85,
    jni_stub_86,
    jni_stub_87,
    jni_stub_88,
    jni_stub_89,
    jni_stub_90,
    jni_stub_91,
    jni_stub_92,
    jni_stub_93,
    jni_stub_94,
    jni_stub_95,
    jni_stub_96,
    jni_stub_97,
    jni_stub_98,
    jni_stub_99,
    jni_stub_100,
    jni_stub_101,
    jni_stub_102,
    jni_stub_103,
    jni_stub_104,
    jni_stub_105,
    jni_stub_106,
    jni_stub_107,
    jni_stub_108,
    jni_stub_109,
    jni_stub_110,
    jni_stub_111,
    jni_stub_112,
    jni_stub_113,
    jni_stub_114,
    jni_stub_115,
    jni_stub_116,
    jni_stub_117,
    jni_stub_118,
    jni_stub_119,
    jni_stub_120,
    jni_stub_121,
    jni_stub_122,
    jni_stub_123,
    jni_stub_124,
    jni_stub_125,
    jni_stub_126,
    jni_stub_127,
    jni_stub_128,
    jni_stub_129,
    jni_stub_130,
    jni_stub_131,
    jni_stub_132,
    jni_stub_133,
    jni_stub_134,
    jni_stub_135,
    jni_stub_136,
    jni_stub_137,
    jni_stub_138,
    jni_stub_139,
    jni_stub_140,
    jni_stub_141,
    jni_stub_142,
    jni_stub_143,
    jni_stub_144,
    jni_stub_145,
    jni_stub_146,
    jni_stub_147,
    jni_stub_148,
    jni_stub_149,
    jni_stub_150,
    jni_stub_151,
    jni_stub_152,
    jni_stub_153,
    jni_stub_154,
    jni_stub_155,
    jni_stub_156,
    jni_stub_157,
    jni_stub_158,
    jni_stub_159,
    jni_stub_160,
    jni_stub_161,
    jni_stub_162,
    jni_stub_163,
    jni_stub_164,
    jni_stub_165,
    jni_stub_166,
    jni_stub_167,
    jni_stub_168,
    jni_stub_169,
    jni_stub_170,
    jni_stub_171,
    jni_stub_172,
    jni_stub_173,
    jni_stub_174,
    jni_stub_175,
    jni_stub_176,
    jni_stub_177,
    jni_stub_178,
    jni_stub_179,
    jni_stub_180,
    jni_stub_181,
    jni_stub_182,
    jni_stub_183,
    jni_stub_184,
    jni_stub_185,
    jni_stub_186,
    jni_stub_187,
    jni_stub_188,
    jni_stub_189,
    jni_stub_190,
    jni_stub_191,
    jni_stub_192,
    jni_stub_193,
    jni_stub_194,
    jni_stub_195,
    jni_stub_196,
    jni_stub_197,
    jni_stub_198,
    jni_stub_199,
    jni_stub_200,
    jni_stub_201,
    jni_stub_202,
    jni_stub_203,
    jni_stub_204,
    jni_stub_205,
    jni_stub_206,
    jni_stub_207,
    jni_stub_208,
    jni_stub_209,
    jni_stub_210,
    jni_stub_211,
    jni_stub_212,
    jni_stub_213,
    jni_stub_214,
    jni_stub_215,
    jni_stub_216,
    jni_stub_217,
    jni_stub_218,
    jni_stub_219,
    jni_stub_220,
    jni_stub_221,
    jni_stub_222,
    jni_stub_223,
    jni_stub_224,
    jni_stub_225,
    jni_stub_226,
    jni_stub_227,
    jni_stub_228,
    jni_stub_229,
    jni_stub_230,
    jni_stub_231,
    jni_stub_232
};


static int32_t jni_get_version(void *env) {
    (void)env;
    return LDOE_JNI_VERSION_1_6;
}

static void *jni_find_class(void *env, const char *name) {
    size_t i;
    (void)env;
    if (name == NULL)
        return NULL;
    lock_capture();
    for (i = 0; i < g_class_count; ++i) {
        if (strcmp(g_classes[i].name, name) == 0) {
            unlock_capture();
            return &g_classes[i];
        }
    }
    if (g_class_count == CLASS_CACHE_CAP) {
        unlock_capture();
        log_message("JNI capture: fake class cache full");
        return NULL;
    }
    FakeClass *cls = &g_classes[g_class_count++];
    cls->magic = JNI_CLASS_MAGIC;
    (void)snprintf(cls->name, sizeof(cls->name), "%s", name);
    unlock_capture();
    return cls;
}

static int32_t jni_register_natives(void *env, void *clazz,
                                    const struct JNINativeMethodCompat *methods,
                                    int32_t count) {
    char class_name[LDOE_JNI_CAPTURE_CLASS_CAP] = "<unknown-class>";
    char msg[160];
    size_t i;
    (void)env;
    if (count < 0 || (count != 0 && methods == NULL))
        return JNI_EINVAL;

    lock_capture();
    for (i = 0; i < g_class_count; ++i) {
        if (clazz == &g_classes[i]) {
            (void)snprintf(class_name, sizeof(class_name), "%s", g_classes[i].name);
            break;
        }
    }
    for (i = 0; i < (size_t)count; ++i) {
        if (g_native_count == LDOE_JNI_CAPTURE_MAX_NATIVES) {
            unlock_capture();
            log_message("JNI capture: native method capacity exceeded");
            return JNI_EINVAL;
        }
        LdoeJniCapturedNative *dst = &g_natives[g_native_count++];
        (void)snprintf(dst->class_name, sizeof(dst->class_name), "%s", class_name);
        (void)snprintf(dst->name, sizeof(dst->name), "%s",
                       methods[i].name != NULL ? methods[i].name : "");
        (void)snprintf(dst->signature, sizeof(dst->signature), "%s",
                       methods[i].signature != NULL ? methods[i].signature : "");
        dst->function = (uintptr_t)methods[i].function;
    }
    unlock_capture();
    (void)snprintf(msg, sizeof(msg), "JNI capture: RegisterNatives class=%s count=%d",
                   class_name, count);
    log_message(msg);
    return JNI_OK;
}

static int32_t jni_get_java_vm(void *env, void **vm) {
    (void)env;
    if (vm == NULL)
        return JNI_EINVAL;
    *vm = g_vm;
    return JNI_OK;
}

static uint32_t jni_exception_check(void *env) {
    (void)env;
    return 0;
}

static int32_t vm_destroy(void *vm) {
    (void)vm;
    return JNI_EINVAL;
}

static int32_t vm_attach(void *vm, void **env, void *args) {
    (void)vm;
    (void)args;
    if (env != NULL)
        *env = g_env;
    return env != NULL ? JNI_OK : JNI_EINVAL;
}

static int32_t vm_detach(void *vm) {
    (void)vm;
    return JNI_OK;
}

static int32_t vm_get_env(void *vm, void **env, int32_t version) {
    (void)vm;
    if (env == NULL)
        return JNI_EINVAL;
    if (version > LDOE_JNI_VERSION_1_6)
        return JNI_EVERSION;
    *env = g_env;
    return JNI_OK;
}

int ldoe_jni_capture_init(LdoeJniLogFn log_fn) {
    unsigned i;
    lock_capture();
    memset(g_env_table, 0, sizeof(g_env_table));
    memset(g_vm_table, 0, sizeof(g_vm_table));
    memset(g_classes, 0, sizeof(g_classes));
    memset(g_natives, 0, sizeof(g_natives));
    memset(g_reported, 0, sizeof(g_reported));
    g_class_count = 0;
    g_native_count = 0;
    g_log = log_fn;
    for (i = 4; i < JNI_ENV_SLOTS; ++i)
        g_env_table[i] = (void *)g_stub_fns[i];
    g_env_table[4] = (void *)jni_get_version;
    g_env_table[6] = (void *)jni_find_class;
    g_env_table[JNI_REGISTER_NATIVES_SLOT] = (void *)jni_register_natives;
    g_env_table[JNI_GET_JAVA_VM_SLOT] = (void *)jni_get_java_vm;
    g_env_table[JNI_EXCEPTION_CHECK_SLOT] = (void *)jni_exception_check;
    g_vm_table[3] = (void *)vm_destroy;
    g_vm_table[4] = (void *)vm_attach;
    g_vm_table[5] = (void *)vm_detach;
    g_vm_table[6] = (void *)vm_get_env;
    g_vm_table[7] = (void *)vm_attach;
    g_initialized = 1;
    unlock_capture();
    log_message("JNI capture: minimal JNI 1.6 VM/env initialized");
    return 0;
}

int32_t ldoe_jni_capture_call_onload(LdoeJniOnLoadFn on_load) {
    char msg[96];
    int32_t result;
    if (!g_initialized || on_load == NULL)
        return JNI_EINVAL;
    result = on_load(g_vm, NULL);
    (void)snprintf(msg, sizeof(msg), "JNI capture: JNI_OnLoad returned 0x%08x",
                   (unsigned)result);
    log_message(msg);
    return result;
}

void *ldoe_jni_capture_java_vm(void) {
    return g_initialized ? g_vm : NULL;
}

void *ldoe_jni_capture_env(void) {
    return g_initialized ? g_env : NULL;
}

size_t ldoe_jni_capture_count(void) {
    size_t count;
    lock_capture();
    count = g_native_count;
    unlock_capture();
    return count;
}

const LdoeJniCapturedNative *ldoe_jni_capture_at(size_t index) {
    const LdoeJniCapturedNative *result;
    lock_capture();
    result = index < g_native_count ? &g_natives[index] : NULL;
    unlock_capture();
    return result;
}
