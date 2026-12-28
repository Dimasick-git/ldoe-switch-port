#include "dso_plan.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
  size_t from;
  size_t module_count;
  const char *const *sonames;
  uint8_t (*edges)[LDOE_DSO_PLAN_MAX_MODULES];
  size_t *indegree;
  LdoeDsoPlatformProviderFn platform_provider;
  void *provider_userdata;
  char *missing_soname;
  size_t missing_soname_capacity;
  int failure;
} DsoDependencyContext;

static int dso_record_needed(const char *needed, void *userdata) {
  DsoDependencyContext *ctx = userdata;
  for (size_t i = 0; i < ctx->module_count; ++i) {
    if (strcmp(needed, ctx->sonames[i]) == 0) {
      if (!ctx->edges[i][ctx->from]) {
        ctx->edges[i][ctx->from] = 1;
        ctx->indegree[ctx->from]++;
      }
      return 0;
    }
  }

  if (ctx->platform_provider) {
    const int provided = ctx->platform_provider(needed, ctx->provider_userdata);
    if (provided > 0)
      return 0;
    if (provided < 0) {
      ctx->failure = -1;
      return -1;
    }
  }

  if (ctx->missing_soname && ctx->missing_soname_capacity > 0)
    snprintf(ctx->missing_soname, ctx->missing_soname_capacity, "%s", needed);
  ctx->failure = -3;
  return -3;
}

int ldoe_dso_build_order(
    so_module *const modules[],
    const char *const sonames[],
    size_t module_count,
    LdoeDsoPlatformProviderFn platform_provider,
    void *provider_userdata,
    size_t *order,
    size_t order_capacity,
    size_t *order_count,
    char *missing_soname,
    size_t missing_soname_capacity) {
  uint8_t edges[LDOE_DSO_PLAN_MAX_MODULES][LDOE_DSO_PLAN_MAX_MODULES] = {{0}};
  size_t indegree[LDOE_DSO_PLAN_MAX_MODULES] = {0};
  uint8_t emitted[LDOE_DSO_PLAN_MAX_MODULES] = {0};

  if (order_count)
    *order_count = 0;
  if (missing_soname && missing_soname_capacity > 0)
    missing_soname[0] = '\0';
  if ((!modules && module_count) || (!sonames && module_count) ||
      (!order && module_count) || !order_count ||
      module_count > LDOE_DSO_PLAN_MAX_MODULES ||
      order_capacity < module_count)
    return -1;

  for (size_t i = 0; i < module_count; ++i) {
    if (!modules[i] || !sonames[i] || !sonames[i][0])
      return -1;
    for (size_t j = 0; j < i; ++j)
      if (strcmp(sonames[i], sonames[j]) == 0)
        return -1;
  }

  for (size_t i = 0; i < module_count; ++i) {
    DsoDependencyContext ctx = {
      .from = i,
      .module_count = module_count,
      .sonames = sonames,
      .edges = edges,
      .indegree = indegree,
      .platform_provider = platform_provider,
      .provider_userdata = provider_userdata,
      .missing_soname = missing_soname,
      .missing_soname_capacity = missing_soname_capacity,
      .failure = 0
    };
    const int rc = so_for_each_needed(modules[i], dso_record_needed, &ctx);
    if (rc != 0) {
      if (ctx.failure == -3)
        return -3;
      if (ctx.failure < 0)
        return -1;
      return -2;
    }
  }

  for (size_t out = 0; out < module_count; ++out) {
    size_t selected = module_count;
    for (size_t i = 0; i < module_count; ++i) {
      if (!emitted[i] && indegree[i] == 0) {
        selected = i;
        break;
      }
    }
    if (selected == module_count)
      return -4;

    emitted[selected] = 1;
    order[out] = selected;
    for (size_t dependent = 0; dependent < module_count; ++dependent) {
      if (edges[selected][dependent])
        indegree[dependent]--;
    }
  }

  *order_count = module_count;
  return 0;
}
