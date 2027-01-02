/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ARM64_SPES_HANDOFF_H
#define __ARM64_SPES_HANDOFF_H

#include <linux/init.h>
#include <linux/types.h>

#ifdef CONFIG_XIAOMI_SPES_HANDOFF
bool __init spes_scan_fdt(void *dt, phys_addr_t phys);
#else
#define spes_scan_fdt early_init_dt_scan
#endif

#endif
