#define _POSIX_C_SOURCE 200809L
#include "dso_transaction.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "dso_plan.h"

static int add_size(size_t a, size_t b, size_t *out) {
  if (a > SIZE_MAX - b) return 0;
  *out = a + b;
  return 1;
}

static int rollback_loaded(LdoeDsoTransaction *tx) {
  if (!tx) return LDOE_DSO_TX_E_ARGUMENT;
  while (tx->initialized_count > 0) {
    const size_t position = tx->initialized_count - 1;
    const size_t i = tx->order[position];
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
  return rollback_loaded(tx);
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

  tx->state = LDOE_DSO_TX_STATE_INITIALIZING;
  for (size_t n = 0; n < tx->count; ++n) {
    const size_t i = tx->order[n];
    if (so_execute_init_array(&tx->modules[i]) != 0) {
      if (report) report->failed_index = i;
      if (rollback_loaded(tx) != 0)
        return LDOE_DSO_TX_E_ROLLBACK;
      return LDOE_DSO_TX_E_INITIALIZE;
    }
    tx->initialized_count++;
  }
  tx->state = LDOE_DSO_TX_STATE_INITIALIZED;
  if (report)
    report->completed_initialization = 1;
  return LDOE_DSO_TX_OK;
}
