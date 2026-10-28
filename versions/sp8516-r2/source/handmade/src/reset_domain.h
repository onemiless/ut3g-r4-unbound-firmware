#ifndef RESET_DOMAIN_H
#define RESET_DOMAIN_H

#include "types.h"

/* These functions do not return. They are the only persona-transition seam
 * permitted to trigger CC31 CPU reset. */
#ifndef RECOVERY_RAW_ONLY
void reset_domain_restart_raw_after_native_timeout(void);
#endif
void reset_domain_restart_supervisor(reset_reason_t reason);
#ifdef RECOVERY_USERFW
void reset_domain_hold_physical_detach(void);
#endif

#endif /* RESET_DOMAIN_H */
