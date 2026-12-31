#define _POSIX_C_SOURCE 200809L
#include "dso_transaction.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "dso_plan.h"
#include "android_loader_compat.h"
#include "jni_capture.h"

static int add_size(size_t a, size_t b, size_t *out) {
  if (a > SIZE_MAX - b) return 0;
  *out = a + b;
  return 1;
}

static int rollback_loaded(LdoeDsoTransaction *tx) {
  if (!tx) return LDOE_DSO_TX_E_ARGUMENT;
  if (tx->native_loader_active) return LDOE_DSO_TX_E_STATE;
  while (tx->initialized_count > 0) {
    const size_t position = tx->initialized_count - 1;
    const size_t i = tx->initialized_order[position];
    if (so_execute_fini_array(&tx->modules[i]) != 0) {
      tx->state = LDOE_DSO_TX_STATE_ROLLBACK_FAILED;
      return LDOE_DSO_TX_E_ROLLBACK;
    }
    tx->initialized_count--;
  }
  while (tx->loaded_count > 0) {
    const size_t position = tx->loaded_count - 1;
    const size_t i = tx->order_valid ? tx->order[position] : position;
    if (so_unload(&tx->modules[i]) != 0) {
      tx->state = LDOE_DSO_TX_STATE_ROLLBACK_FAILED;
      return LDOE_DSO_TX_E_ROLLBACK;
    }
    free(tx->load_buffers[i]);
    tx->load_buffers[i] = NULL;
    tx->loaded_count--;
  }
  tx->count = 0;
  tx->initialized_count = 0;
  tx->order_valid = 0;
  tx->state = LDOE_DSO_TX_STATE_EMPTY;
  return 0;
}

void ldoe_dso_transaction_init(LdoeDsoTransaction *tx) {
  if (tx) memset(tx, 0, sizeof(*tx));
}

int ldoe_dso_transaction_rollback(LdoeDsoTransaction *tx) {
  if (!tx) return LDOE_DSO_TX_E_ARGUMENT;
  if (tx->native_loader_active) return LDOE_DSO_TX_E_STATE;
  return rollback_loaded(tx);
}

static so_module *transaction_find_module(
    LdoeDsoTransaction *tx, const char *soname) {
  so_module *module = so_find_module_by_name(soname);
  if (!module) return NULL;
  for (size_t i = 0; i < tx->loaded_count; ++i)
    if (module == &tx->modules[i]) return module;
  return NULL;
}

static size_t transaction_module_index(
    const LdoeDsoTransaction *tx, const so_module *module) {
  for (size_t i = 0; i < tx->loaded_count; ++i)
    if (module == &tx->modules[i]) return i;
  return SIZE_MAX;
}

typedef struct LdoeDsoClosureContext {
  LdoeDsoTransaction *tx;
  unsigned char needed[LDOE_DSO_TX_MAX_MODULES];
  unsigned char visited[LDOE_DSO_TX_MAX_MODULES];
} LdoeDsoClosureContext;

static int transaction_mark_closure(LdoeDsoClosureContext *context, size_t index);

static int transaction_mark_needed(const char *soname, void *userdata) {
  LdoeDsoClosureContext *context = (LdoeDsoClosureContext *)userdata;
  so_module *dependency = transaction_find_module(context->tx, soname);
  if (!dependency) return 0; /* External names were checked by the planner. */
  const size_t index = transaction_module_index(context->tx, dependency);
  return index == SIZE_MAX ? -1 : transaction_mark_closure(context, index);
}

static int transaction_mark_closure(LdoeDsoClosureContext *context, size_t index) {
  if (index >= context->tx->loaded_count) return -1;
  if (context->visited[index]) return 0;
  context->visited[index] = 1;
  context->needed[index] = 1;
  return so_for_each_needed(&context->tx->modules[index],
                            transaction_mark_needed, context);
}

static int transaction_is_initialized(const LdoeDsoTransaction *tx, size_t index) {
  for (size_t i = 0; i < tx->initialized_count; ++i)
    if (tx->initialized_order[i] == index) return 1;
  return 0;
}

int ldoe_dso_transaction_initialize_module(
    LdoeDsoTransaction *tx, so_module *module) {
  LdoeDsoClosureContext context;
  const size_t target = tx ? transaction_module_index(tx, module) : SIZE_MAX;
  if (!tx || target == SIZE_MAX || !tx->order_valid ||
      tx->loaded_count != tx->count ||
      (tx->state != LDOE_DSO_TX_STATE_EXECUTABLE_READY &&
       tx->state != LDOE_DSO_TX_STATE_BOOTSTRAPPING))
    return LDOE_DSO_TX_E_STATE;
  memset(&context, 0, sizeof(context));
  context.tx = tx;
  if (transaction_mark_closure(&context, target) != 0)
    return LDOE_DSO_TX_E_DEPENDENCY;
  for (size_t n = 0; n < tx->count; ++n) {
    const size_t i = tx->order[n];
    if (!context.needed[i] || transaction_is_initialized(tx, i)) continue;
    if (so_execute_init_array(&tx->modules[i]) != 0)
      return LDOE_DSO_TX_E_INITIALIZE;
    tx->initialized_order[tx->initialized_count++] = i;
  }
  return LDOE_DSO_TX_OK;
}

int ldoe_dso_transaction_load(
    LdoeDsoTransaction *tx,
    const char *const paths[],
    const char *const sonames[],
    size_t module_count,
    size_t memory_budget_bytes,
    DynLibFunction *imports,
    int import_count,
    const DynLibVersionFunction *versioned_imports,
    size_t versioned_import_count,
    LdoeDsoPlatformProviderFn platform_provider,
    void *provider_userdata,
    LdoeDsoTransactionReport *report) {
  size_t image_sizes[LDOE_DSO_TX_MAX_MODULES];
  size_t load_sizes[LDOE_DSO_TX_MAX_MODULES];
  so_module *module_ptrs[LDOE_DSO_TX_MAX_MODULES];
  size_t planned_order[LDOE_DSO_TX_MAX_MODULES];
  size_t order_count = 0;
  size_t budget = 0;
  int result = LDOE_DSO_TX_OK;

  if (report) {
    memset(report, 0, sizeof(*report));
    report->failed_index = SIZE_MAX;
  }
  if (!tx || !paths || !sonames || !memory_budget_bytes ||
      module_count == 0 || module_count > LDOE_DSO_TX_MAX_MODULES ||
      import_count < 0 || (import_count > 0 && !imports) ||
      (versioned_import_count > 0 && !versioned_imports))
    return LDOE_DSO_TX_E_ARGUMENT;
  if (tx->state != LDOE_DSO_TX_STATE_EMPTY || tx->loaded_count != 0)
    return LDOE_DSO_TX_E_STATE;

  /* Preflight every file and aggregate both the PT_LOAD reservation and the
   * retained ELF file image before mapping any module. */
  for (size_t i = 0; i < module_count; ++i) {
    struct stat st;
    if (!paths[i] || !sonames[i] || !sonames[i][0] ||
        so_measure_file(paths[i], &load_sizes[i]) != 0 ||
        stat(paths[i], &st) != 0 || st.st_size < 0 ||
        (uintmax_t)st.st_size > SIZE_MAX) {
      result = LDOE_DSO_TX_E_PREFLIGHT;
      if (report) report->failed_index = i;
      goto fail;
    }
    image_sizes[i] = (size_t)st.st_size;
    if (load_sizes[i] == 0 ||
        !add_size(budget, load_sizes[i], &budget) ||
        !add_size(budget, image_sizes[i], &budget) ||
        !add_size(budget, sizeof(so_module), &budget)) {
      result = LDOE_DSO_TX_E_BUDGET;
      if (report) report->failed_index = i;
      goto fail;
    }
    for (size_t j = 0; j < i; ++j) {
      if (strcmp(sonames[i], sonames[j]) == 0) {
        result = LDOE_DSO_TX_E_ARGUMENT;
        if (report) report->failed_index = i;
        goto fail;
      }
    }
  }
  if (report) report->estimated_bytes = budget;
  if (budget > memory_budget_bytes) {
    result = LDOE_DSO_TX_E_BUDGET;
    goto fail;
  }

  tx->state = LDOE_DSO_TX_STATE_LOADING;
  tx->count = module_count;
  tx->initialized_count = 0;
  memset(tx->initialized_order, 0, sizeof(tx->initialized_order));
  tx->order_valid = 0;
  for (size_t i = 0; i < module_count; ++i) {
    tx->load_buffers[i] = calloc(1, load_sizes[i]);
    if (!tx->load_buffers[i]) {
      result = LDOE_DSO_TX_E_ALLOC;
      if (report) report->failed_index = i;
      goto fail;
    }
    if (so_load(&tx->modules[i], paths[i], tx->load_buffers[i], load_sizes[i]) != 0) {
      free(tx->load_buffers[i]);
      tx->load_buffers[i] = NULL;
      result = LDOE_DSO_TX_E_LOAD;
      if (report) report->failed_index = i;
      goto fail;
    }
    tx->loaded_count++;
    module_ptrs[i] = &tx->modules[i];
  }

  tx->state = LDOE_DSO_TX_STATE_PLANNING;
  result = ldoe_dso_build_order(module_ptrs, sonames, module_count,
                                platform_provider, provider_userdata,
                                planned_order, LDOE_DSO_TX_MAX_MODULES,
                                &order_count,
                                report ? report->missing_soname : NULL,
                                report ? sizeof(report->missing_soname) : 0);
  if (result != 0) {
    if (report) report->planner_error = result;
    result = result == -3 ? LDOE_DSO_TX_E_DEPENDENCY : LDOE_DSO_TX_E_PLAN;
    goto fail;
  }
  if (order_count != module_count) {
    result = LDOE_DSO_TX_E_PLAN;
    goto fail;
  }
  memcpy(tx->order, planned_order, module_count * sizeof(planned_order[0]));
  tx->order_valid = 1;

  tx->state = LDOE_DSO_TX_STATE_RELOCATING;
  for (size_t n = 0; n < module_count; ++n) {
    const size_t i = tx->order[n];
    if (so_relocate(&tx->modules[i]) != 0) {
      result = LDOE_DSO_TX_E_RELOCATE;
      if (report) report->failed_index = i;
      goto fail;
    }
  }

  /* Name-only providers may satisfy only unversioned imports. Versioned imports
   * require an exact symbol/SONAME/version entry. Even if all imports resolve,
   * this is NOT permission to finalize code, invoke constructors, or call
   * JNI_OnLoad. */
  tx->state = LDOE_DSO_TX_STATE_RESOLVING;
  for (size_t n = 0; n < module_count; ++n) {
    const size_t i = tx->order[n];
    const int unresolved = so_resolve_versioned(
        &tx->modules[i], imports, import_count,
        versioned_imports, versioned_import_count, 0);
    if (unresolved < 0) {
      result = LDOE_DSO_TX_E_RESOLVE;
      if (report) report->failed_index = i;
      goto fail;
    }
    if (report) report->unresolved_imports += (size_t)unresolved;
  }
  if (report && report->unresolved_imports != 0) {
    result = LDOE_DSO_TX_E_UNRESOLVED;
    goto fail;
  }

  tx->state = LDOE_DSO_TX_STATE_NAME_RESOLVED_ONLY;
  if (report) report->completed_name_resolution = 1;
  return LDOE_DSO_TX_OK;

fail:
  if (tx && tx->loaded_count != 0 && rollback_loaded(tx) != 0)
    return LDOE_DSO_TX_E_ROLLBACK;
  if (tx && tx->loaded_count == 0)
    tx->state = LDOE_DSO_TX_STATE_EMPTY;
  return result;
}

int ldoe_dso_transaction_finalize(
    LdoeDsoTransaction *tx,
    LdoeDsoTransactionReport *report) {
  if (report) {
    report->failed_index = SIZE_MAX;
    report->completed_executable_mapping = 0;
  }
  if (!tx)
    return LDOE_DSO_TX_E_ARGUMENT;
  if (tx->state != LDOE_DSO_TX_STATE_NAME_RESOLVED_ONLY ||
      !tx->order_valid || tx->loaded_count == 0 ||
      tx->loaded_count != tx->count)
    return LDOE_DSO_TX_E_STATE;

  tx->state = LDOE_DSO_TX_STATE_FINALIZING;
  for (size_t n = 0; n < tx->count; ++n) {
    const size_t i = tx->order[n];
    if (so_finalize(&tx->modules[i]) != 0) {
      if (report) report->failed_index = i;
      if (rollback_loaded(tx) != 0)
        return LDOE_DSO_TX_E_ROLLBACK;
      return LDOE_DSO_TX_E_FINALIZE;
    }
  }
  tx->state = LDOE_DSO_TX_STATE_EXECUTABLE_READY;
  if (report)
    report->completed_executable_mapping = 1;
  return LDOE_DSO_TX_OK;
}

int ldoe_dso_transaction_initialize(
    LdoeDsoTransaction *tx,
    LdoeDsoTransactionReport *report) {
  if (report) {
    report->failed_index = SIZE_MAX;
    report->completed_initialization = 0;
  }
  if (!tx)
    return LDOE_DSO_TX_E_ARGUMENT;
  if (tx->state != LDOE_DSO_TX_STATE_EXECUTABLE_READY ||
      !tx->order_valid || tx->loaded_count == 0 ||
      tx->loaded_count != tx->count)
    return LDOE_DSO_TX_E_STATE;

  for (size_t n = 0; n < tx->count; ++n) {
    const size_t i = tx->order[n];
    tx->state = LDOE_DSO_TX_STATE_EXECUTABLE_READY;
    if (ldoe_dso_transaction_initialize_module(tx, &tx->modules[i]) !=
        LDOE_DSO_TX_OK) {
      if (report) report->failed_index = i;
      if (rollback_loaded(tx) != 0)
        return LDOE_DSO_TX_E_ROLLBACK;
      return LDOE_DSO_TX_E_INITIALIZE;
    }
  }
  tx->state = LDOE_DSO_TX_STATE_INITIALIZED;
  if (report)
    report->completed_initialization = 1;
  return LDOE_DSO_TX_OK;
}

static int transaction_prepare_dlopen(so_module *module, void *userdata) {
  return ldoe_dso_transaction_initialize_module(
      (LdoeDsoTransaction *)userdata, module);
}

int ldoe_dso_transaction_bootstrap_native_loader(
    LdoeDsoTransaction *tx,
    const char *library_directory,
    LdoeJniLogFn log_fn,
    LdoeDsoTransactionReport *report) {
  LdoeJniString path_check;
  so_module *libmain;
  uintptr_t on_load;
  int32_t jni_version;
  int load_result;

  if (report) {
    report->failed_index = SIZE_MAX;
    report->completed_jni_onload = 0;
    report->completed_native_loader_load = 0;
  }
  if (!tx || !library_directory ||
      ldoe_jni_string_init(&path_check, library_directory) != 0)
    return LDOE_DSO_TX_E_ARGUMENT;
  if (tx->state != LDOE_DSO_TX_STATE_EXECUTABLE_READY ||
      !tx->order_valid || tx->loaded_count == 0 ||
      tx->loaded_count != tx->count ||
      tx->initialized_count != 0)
    return LDOE_DSO_TX_E_STATE;
  if (!transaction_find_module(tx, "libmain.so") ||
      !transaction_find_module(tx, "libunity.so") ||
      !transaction_find_module(tx, "libil2cpp.so"))
    return LDOE_DSO_TX_E_DEPENDENCY;

  libmain = transaction_find_module(tx, "libmain.so");
  on_load = so_try_find_addr_rx(libmain, "JNI_OnLoad");
  if (!on_load) {
    if (rollback_loaded(tx) != 0) return LDOE_DSO_TX_E_ROLLBACK;
    return LDOE_DSO_TX_E_JNI_ONLOAD;
  }
  if (ldoe_jni_capture_init(log_fn) != 0) {
    if (rollback_loaded(tx) != 0) return LDOE_DSO_TX_E_ROLLBACK;
    return LDOE_DSO_TX_E_JNI_ONLOAD;
  }
  if (ldoe_android_loader_compat_reset() != 0)
    return LDOE_DSO_TX_E_STATE;
  if (ldoe_dso_transaction_initialize_module(tx, libmain) != LDOE_DSO_TX_OK) {
    if (rollback_loaded(tx) != 0) return LDOE_DSO_TX_E_ROLLBACK;
    return LDOE_DSO_TX_E_INITIALIZE;
  }

  tx->state = LDOE_DSO_TX_STATE_BOOTSTRAPPING;
  jni_version = ldoe_jni_capture_call_onload((LdoeJniOnLoadFn)on_load);
  if (jni_version != LDOE_JNI_VERSION_1_4 &&
      jni_version != LDOE_JNI_VERSION_1_6) {
    if (rollback_loaded(tx) != 0) return LDOE_DSO_TX_E_ROLLBACK;
    return LDOE_DSO_TX_E_JNI_ONLOAD;
  }
  if (report) report->completed_jni_onload = 1;

  ldoe_android_loader_compat_set_prepare(transaction_prepare_dlopen, tx);
  load_result = ldoe_jni_capture_call_native_loader_load(library_directory);
  if (load_result < 0) {
    ldoe_android_loader_compat_set_prepare(NULL, NULL);
    if (ldoe_android_loader_compat_reset() != 0) {
      tx->native_loader_active = 1;
      tx->state = LDOE_DSO_TX_STATE_NATIVE_LOADER_ACTIVE;
      return LDOE_DSO_TX_E_NATIVE_UNLOAD;
    }
    if (rollback_loaded(tx) != 0) return LDOE_DSO_TX_E_ROLLBACK;
    return LDOE_DSO_TX_E_NATIVE_LOAD;
  }
  if (load_result == 1) {
    tx->native_loader_active = 1;
    tx->state = LDOE_DSO_TX_STATE_NATIVE_LOADER_ACTIVE;
    if (report) report->completed_native_loader_load = 1;
    return LDOE_DSO_TX_OK;
  }

  /* A false return may follow partial Unity/IL2CPP loading; never unmap until
   * NativeLoader.unload confirms that those JNI_OnLoad handles were released. */
  tx->native_loader_active = 1;
  tx->state = LDOE_DSO_TX_STATE_NATIVE_LOADER_ACTIVE;
  if (ldoe_jni_capture_call_native_loader_unload() != 1)
    return LDOE_DSO_TX_E_NATIVE_UNLOAD;
  ldoe_android_loader_compat_set_prepare(NULL, NULL);
  if (ldoe_android_loader_compat_reset() != 0)
    return LDOE_DSO_TX_E_NATIVE_UNLOAD;
  tx->native_loader_active = 0;
  if (rollback_loaded(tx) != 0)
    return LDOE_DSO_TX_E_ROLLBACK;
  return LDOE_DSO_TX_E_NATIVE_LOAD;
}

int ldoe_dso_transaction_stop_native_loader(LdoeDsoTransaction *tx) {
  if (!tx) return LDOE_DSO_TX_E_ARGUMENT;
  if (tx->state != LDOE_DSO_TX_STATE_NATIVE_LOADER_ACTIVE ||
      !tx->native_loader_active)
    return LDOE_DSO_TX_E_STATE;
  if (ldoe_jni_capture_call_native_loader_unload() != 1)
    return LDOE_DSO_TX_E_NATIVE_UNLOAD;
  ldoe_android_loader_compat_set_prepare(NULL, NULL);
  if (ldoe_android_loader_compat_reset() != 0)
    return LDOE_DSO_TX_E_NATIVE_UNLOAD;
  tx->native_loader_active = 0;
  return rollback_loaded(tx) == 0 ? LDOE_DSO_TX_OK : LDOE_DSO_TX_E_ROLLBACK;
}
