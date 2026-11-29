#ifndef STYLEOS_TRIAL_WATCHDOG_H
#define STYLEOS_TRIAL_WATCHDOG_H
/* Opt-in QEMU TCG/Q35 virtual PCI watchdog at 00:06.0. No physical
 * hardware support is implied. Only the signed loader and kernel health
 * boundary may call these routines. No SDK or user I/O capability. */
enum tw_result { TW_ABSENT, TW_OK, TW_REFUSED };
enum tw_result tw_arm(void);
enum tw_result tw_disarm(void);
#endif
