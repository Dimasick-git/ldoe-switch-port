#ifndef LDOE_SWITCH_PORTLIBS_COMPAT_H
#define LDOE_SWITCH_PORTLIBS_COMPAT_H

#include <stddef.h>
#include "so_util.h"

/* Requires the NRO target to link Switch portlibs: -lz -lGLESv2 -lm. */
DynLibFunction *ldoe_switch_portlibs_imports(size_t *count_out);
const DynLibVersionFunction *ldoe_switch_portlibs_versioned_imports(size_t *count_out);

#endif
