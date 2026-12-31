#ifndef LDOE_DSO_TRANSACTION_H
#define LDOE_DSO_TRANSACTION_H

#include <stddef.h>
#include "dso_plan.h"
#include "jni_capture.h"
#include "so_util.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LDOE_DSO_TX_MAX_MODULES LDOE_DSO_PLAN_MAX_MODULES
#define LDOE_DSO_TX_MISSING_NAME_MAX 128

typedef enum LdoeDsoTransactionState {
  LDOE_DSO_TX_STATE_EMPTY = 0,
  LDOE_DSO_TX_STATE_LOADING,
  LDOE_DSO_TX_STATE_PLANNING,
  LDOE_DSO_TX_STATE_RELOCATING,
  LDOE_DSO_TX_STATE_RESOLVING,
  /* Symbol resolution only; constructors and JNI are still not run. */
  LDOE_DSO_TX_STATE_NAME_RESOLVED_ONLY,
  LDOE_DSO_TX_STATE_FINALIZING,
  /* Executable mappings exist; constructors and JNI are still not run. */
  LDOE_DSO_TX_STATE_EXECUTABLE_READY,
  LDOE_DSO_TX_STATE_INITIALIZING,
  LDOE_DSO_TX_STATE_INITIALIZED,
  LDOE_DSO_TX_STATE_BOOTSTRAPPING,
  LDOE_DSO_TX_STATE_NATIVE_LOADER_ACTIVE,
  LDOE_DSO_TX_STATE_ROLLBACK_FAILED
} LdoeDsoTransactionState;

typedef enum LdoeDsoTransactionResult {
  LDOE_DSO_TX_OK = 0,
  LDOE_DSO_TX_E_ARGUMENT = -1,
  LDOE_DSO_TX_E_STATE = -2,
  LDOE_DSO_TX_E_PREFLIGHT = -3,
  LDOE_DSO_TX_E_BUDGET = -4,
  LDOE_DSO_TX_E_ALLOC = -5,
  LDOE_DSO_TX_E_LOAD = -6,
  LDOE_DSO_TX_E_PLAN = -7,
  LDOE_DSO_TX_E_DEPENDENCY = -8,
  LDOE_DSO_TX_E_RELOCATE = -9,
  LDOE_DSO_TX_E_RESOLVE = -10,
  LDOE_DSO_TX_E_UNRESOLVED = -11,
  LDOE_DSO_TX_E_ROLLBACK = -12,
  LDOE_DSO_TX_E_FINALIZE = -13,
  LDOE_DSO_TX_E_INITIALIZE = -14,
  LDOE_DSO_TX_E_JNI_ONLOAD = -15,
  LDOE_DSO_TX_E_NATIVE_LOAD = -16,
  LDOE_DSO_TX_E_NATIVE_UNLOAD = -17
} LdoeDsoTransactionResult;

typedef struct LdoeDsoTransaction {
  so_module modules[LDOE_DSO_TX_MAX_MODULES];
  void *load_buffers[LDOE_DSO_TX_MAX_MODULES];
  size_t order[LDOE_DSO_TX_MAX_MODULES];
  size_t initialized_order[LDOE_DSO_TX_MAX_MODULES];
  size_t count;
  size_t loaded_count;
  size_t initialized_count;
  int native_loader_active;
  int order_valid;
  LdoeDsoTransactionState state;
} LdoeDsoTransaction;

typedef struct LdoeDsoTransactionReport {
  size_t estimated_bytes; /* PT_LOAD + ELF images + module descriptors; excludes heap overhead. */
  size_t unresolved_imports;
  size_t failed_index;    /* SIZE_MAX if failure is not tied to a particular module. */
  int planner_error;
  int completed_name_resolution;
  int completed_executable_mapping;
  int completed_initialization;
  int completed_jni_onload;
  int completed_native_loader_load;
  char missing_soname[LDOE_DSO_TX_MISSING_NAME_MAX];
} LdoeDsoTransactionReport;

void ldoe_dso_transaction_init(LdoeDsoTransaction *tx);

/*
 * Load all files into a dependency-checked transaction, relocate, then resolve
 * imports using exact GNU versions where required. Paths and sonames correspond
 * index-for-index. `memory_budget`
 * is a conservative preflight of page-rounded PT_LOAD regions + retained ELF
 * images + module descriptors; it does not include all process/heap overhead.
 * Every DT_NEEDED outside the supplied set must be approved by a provider that
 * actually backs that SONAME. On any failure, reverse rollback is attempted.
 *
 * Success is deliberately NAME_RESOLVED_ONLY. This function does not finalize
 * executable mappings, call .init_array, or invoke JNI_OnLoad. Success is not
 * launch/gameplay evidence.
 */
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
    LdoeDsoTransactionReport *report);

/* Map finalized executable permissions in dependency order. Does not run
 * constructors or JNI; on failure reverse rollback is attempted. */
int ldoe_dso_transaction_finalize(
    LdoeDsoTransaction *tx,
    LdoeDsoTransactionReport *report);

/* Initialize a target module and its packaged DT_NEEDED closure in dependency
 * order. Used by dlopen before that module's JNI_OnLoad. */
int ldoe_dso_transaction_initialize_module(
    LdoeDsoTransaction *tx,
    so_module *module);

/* Bulk initialize every module in dependency order. This executes arbitrary DSO
 * code and is not the Android staged bootstrap path. Rollback runs .fini_array
 * in reverse initialization order; JNI_OnUnload remains caller-owned. */
int ldoe_dso_transaction_initialize(
    LdoeDsoTransaction *tx,
    LdoeDsoTransactionReport *report);

/* Explicitly call libmain.so::JNI_OnLoad, then captured NativeLoader.load.
 * This executes APK code and must only be used after validating ABI/platform
 * prerequisites. Success means native loading returned true, not gameplay. */
int ldoe_dso_transaction_bootstrap_native_loader(
    LdoeDsoTransaction *tx,
    const char *library_directory,
    LdoeJniLogFn log_fn,
    LdoeDsoTransactionReport *report);

/* Invoke captured NativeLoader.unload before reverse transaction rollback. */
int ldoe_dso_transaction_stop_native_loader(LdoeDsoTransaction *tx);

/* Run .fini_array for initialized modules in reverse dependency order, then
 * reverse-unload every module. Call JNI_OnUnload first when applicable. If an
 * SVC unmap/close fails, state is retained for retry and its load buffer stays. */
int ldoe_dso_transaction_rollback(LdoeDsoTransaction *tx);

#ifdef __cplusplus
}
#endif

#endif
