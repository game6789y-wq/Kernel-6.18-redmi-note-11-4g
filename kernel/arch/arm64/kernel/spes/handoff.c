// SPDX-License-Identifier: GPL-2.0-only
/*
 * Khaje boot firmware describes the 4.19 devices, not the ACK bindings.
 * Identify the populated board before probing anything and use the matching
 * pre-merged DTB. Only bootloader-owned data may cross between the trees.
 * The host verifier compiles this same code with the kernel's libfdt.
 */
#ifdef __KERNEL__
#include <linux/cache.h>
#include <linux/kernel.h>
#include <linux/libfdt.h>
#include <linux/of_fdt.h>
#include <asm/memory.h>
#include "handoff.h"
#else
#include <libfdt.h>
#include <stdio.h>
#include <string.h>
#define __init
#endif

#define SPES_SPACE (160 * 1024)
#define SPES_QUP "/soc@0/geniqup@4ac0000"
#define SPES_UFS "/soc@0/ufshc@4804000"
#define SPES_LOG "/reserved-memory/ramoops@5d000000"

enum spes_id {
	UNKNOWN = 0,
	SPES = 0x20022,
	SPESN = 0x30022,
	SPES_SM5602 = 0x40022,
};

static bool __init matches(const void *dt, int node, const char *prop, const char *s)
{
	int len;
	const char *p = fdt_getprop(dt, node, prop, &len);

	return p && len == (int)strlen(s) + 1 && !memcmp(p, s, len);
}

static bool __init enabled(const void *dt, int node)
{
	int len;

	if (node < 0)
		return false;
	if (!fdt_getprop(dt, node, "status", &len))
		return len == -FDT_ERR_NOTFOUND;
	return matches(dt, node, "status", "okay") || matches(dt, node, "status", "ok");
}

static bool __init cell(const void *dt, int node, const char *prop, unsigned int value)
{
	int len;
	const fdt32_t *v = fdt_getprop(dt, node, prop, &len);

	return v && len == 4 && fdt32_to_cpu(*v) == value;
}

/* Reject duplicates, disabled chips and devices on the wrong controller. */
static bool __init client(const void *dt, int bus, const char *compat, unsigned int addr)
{
	int node = fdt_node_offset_by_compatible(dt, -1, compat);

	return enabled(dt, bus) && enabled(dt, node) &&
		fdt_parent_offset(dt, node) == bus && cell(dt, node, "reg", addr) &&
		fdt_node_offset_by_compatible(dt, node, compat) == -FDT_ERR_NOTFOUND;
}

static bool __init absent(const void *dt, const char *compat)
{
	return fdt_node_offset_by_compatible(dt, -1, compat) == -FDT_ERR_NOTFOUND;
}

static bool __init stock(const void *dt)
{
	return !fdt_node_check_compatible(dt, 0, "qcom,khaje");
}

static enum spes_id __init identify(const void *dt)
{
	const fdt32_t *p;
	int len, power, touch, se4, uart;
	bool old, maxim, nfc;
	enum spes_id id;
	const char *model;

	if (!dt || fdt_check_header(dt))
		return UNKNOWN;
	old = stock(dt);
	if (!old && fdt_node_check_compatible(dt, 0, "qcom,sm6225"))
		return UNKNOWN;
	/* The Khaje base lists both 518 and 586. Only the exact pair with
	 * the Redmi wiring is allowed. Never accept 586 on its own. */
	p = fdt_getprop(dt, 0, "qcom,msm-id", &len);
	if (!p || (len != 8 && !(old && len == 16)) ||
	    fdt32_to_cpu(p[0]) != 518 || fdt32_to_cpu(p[1]) != 0x10000 ||
	    (len == 16 && (fdt32_to_cpu(p[2]) != 586 || fdt32_to_cpu(p[3]) != 0x10000)))
		return UNKNOWN;
	/* Overlay match properties are not always copied into the live root. */
	p = fdt_getprop(dt, 0, "qcom,pmic-id", &len);
	if (p ? len != 16 || fdt32_to_cpu(p[0]) != 0x2d || p[1] || p[2] || p[3] :
		!old || len != -FDT_ERR_NOTFOUND)
		return UNKNOWN;
	power = fdt_path_offset(dt, old ? "/soc/i2c@4a84000" : SPES_QUP "/i2c@4a84000");
	touch = fdt_path_offset(dt, old ? "/soc/i2c@4a88000" : SPES_QUP "/i2c@4a88000");
	se4 = fdt_path_offset(dt, old ? "/soc/i2c@4a90000" : SPES_QUP "/i2c@4a90000");
	uart = fdt_path_offset(dt, old ? "/soc/qcom,qup_uart@4a90000" : SPES_QUP "/serial@4a90000");
	if (!enabled(dt, fdt_path_offset(dt, old ? "/soc/ufshc@4804000" : SPES_UFS)) ||
	    !client(dt, touch, old ? "focaltech,fts" : "focaltech,ft3418", 0x38))
		return UNKNOWN;

	nfc = !absent(dt, "st,st21nfc");
	if (nfc) {
		if (uart < 0 || !matches(dt, uart, "status", "disabled") ||
		    !client(dt, se4, "st,st21nfc", 8))
			return UNKNOWN;
	} else {
		/* bengal-qupv3.dtsi enables an empty SE4 I2C controller even
		 * on the UART variants. The native tree disables it entirely.
		 */
		if (!enabled(dt, uart) || (!old && enabled(dt, se4)) ||
		    (se4 >= 0 && fdt_first_subnode(dt, se4) != -FDT_ERR_NOTFOUND))
			return UNKNOWN;
	}
	if (old) {
		maxim = !absent(dt, "maxim,max77729");
		if (!client(dt, power, "sc,sc8551-standalone", maxim ? 0x65 : 0x66))
			return UNKNOWN;
		if (maxim) {
			if (!client(dt, power, "maxim,max77729", 0x66) ||
			    !absent(dt, "sm,sm5602") || !absent(dt, "ti,bq2589x-1") ||
			    !absent(dt, "richtek,rt1711h"))
				return UNKNOWN;
		} else if (!client(dt, power, "sm,sm5602", 0x71) ||
			   !client(dt, power, "ti,bq2589x-1", 0x6a) ||
			   !client(dt, power, "richtek,rt1711h", 0x4e)) {
			return UNKNOWN;
		}
	} else {
		maxim = !absent(dt, "maxim,max77729-fuel-gauge");
		if (maxim ? !client(dt, power, "maxim,max77729-fuel-gauge", 0x36) ||
			    !absent(dt, "siliconmitus,sm5602") :
			    !client(dt, power, "siliconmitus,sm5602", 0x71))
			return UNKNOWN;
	}
	if (maxim && nfc)
		return UNKNOWN;
	id = maxim ? SPES : nfc ? SPESN : SPES_SM5602;
	p = fdt_getprop(dt, 0, "qcom,board-id", &len);
	if (!p || len != 8 || p[1] || (fdt32_to_cpu(p[0]) != id && !(old && !p[0])))
		return UNKNOWN;
	model = maxim ? "xiaomi,spes" : nfc ? "xiaomi,spesn" : "xiaomi,spes-sm5602";
	if (!old && fdt_node_check_compatible(dt, 0, model))
		return UNKNOWN;
	return id;
}

static uint64_t __init read_pair(const fdt32_t *p)
{
	return ((uint64_t)fdt32_to_cpu(p[0]) << 32) | fdt32_to_cpu(p[1]);
}

static bool __init valid_range(const fdt32_t *r)
{
	uint64_t base = read_pair(r);

	return base + read_pair(r + 2) > base;
}

static bool __init contains_range(const fdt32_t *r, int len, uint64_t start, uint64_t end)
{
	int i;

	for (i = 0; i < len / 4; i += 4) {
		uint64_t base = read_pair(r + i);

		if (start >= base && end <= base + read_pair(r + i + 2))
			return true;
	}
	return false;
}

/* Each firmware memory node may have its own linux,usable-memory subset.
 * Keep the banks separate, including RAM above 4 GiB. */
static int __init copy_memory(const void *src, void *dst, uint64_t start, uint64_t end)
{
	int node, target, len, left = 4096, i, bytes;
	const fdt32_t *reg, *usable;
	bool found = false;
	char name[32];

	target = fdt_path_offset(dst, "/memory");
	if (target < 0 || fdt_del_node(dst, target))
		return -1;
	fdt_for_each_subnode(node, src, 0) {
		if (!enabled(src, node) || !matches(src, node, "device_type", "memory"))
			continue;
		reg = fdt_getprop(src, node, "reg", &len);
		if (!reg || len <= 0 || len % 16 || len > left)
			return -1;
		left -= len;
		for (i = 0; i < len / 4; i += 4)
			if (!valid_range(reg + i))
				return -1;
		snprintf(name, sizeof(name), "memory@%llx", (unsigned long long)read_pair(reg));
		target = fdt_add_subnode(dst, 0, name);
		if (target < 0 || fdt_setprop_string(dst, target, "device_type", "memory") ||
		    fdt_setprop(dst, target, "reg", reg, len))
			return -1;
		usable = fdt_getprop(src, node, "linux,usable-memory", &bytes);
		if (usable) {
			if (bytes <= 0 || bytes > 4096 || bytes % 16 ||
			    fdt_setprop(dst, target, "linux,usable-memory", usable, bytes))
				return -1;
			for (i = 0; i < bytes / 4; i += 4) {
				uint64_t base = read_pair(usable + i);

				if (!valid_range(usable + i) ||
				    !contains_range(reg, len, base, base + read_pair(usable + i + 2)))
					return -1;
			}
		} else {
			usable = reg;
			bytes = len;
		}
		found |= contains_range(usable, bytes, start, end);
	}
	return node == -FDT_ERR_NOTFOUND && found ? 0 : -1;
}

/* Preserve the ACK phandles for identical reservations. Never import a
 * downstream driver, phandle or dynamic allocation request. */
static int __init reserve_one(void *dst, const fdt32_t *reg, bool nomap)
{
	int parent = fdt_path_offset(dst, "/reserved-memory");
	int node, len;
	uint64_t base = read_pair(reg), end = base + read_pair(reg + 2);
	char name[40];

	if (parent < 0 || end <= base)
		return -1;
	fdt_for_each_subnode(node, dst, parent) {
		const fdt32_t *p = fdt_getprop(dst, node, "reg", &len);

		if (!p)
			continue;
		if (len != 16 || !valid_range(p))
			return -1;
		if (base >= read_pair(p) + read_pair(p + 2) || end <= read_pair(p))
			continue;
		if (memcmp(p, reg, 16))
			return -1;
		if (nomap && !fdt_getprop(dst, node, "no-map", NULL))
			return fdt_setprop(dst, node, "no-map", NULL, 0);
		return 0;
	}
	if (node != -FDT_ERR_NOTFOUND)
		return -1;
	snprintf(name, sizeof(name), "firmware@%llx", (unsigned long long)base);
	node = fdt_add_subnode(dst, parent, name);
	if (node < 0 || fdt_setprop(dst, node, "reg", reg, 16))
		return -1;
	return nomap ? fdt_setprop(dst, node, "no-map", NULL, 0) : 0;
}

static int __init reservations(const void *src, void *dst, uint64_t start, uint64_t end)
{
	int i, node, len, parent, count = 0, nr = fdt_num_mem_rsv(src);
	uint64_t base, bytes;
	const fdt32_t *r;

	if (nr < 0 || nr > 128)
		return -1;
	for (i = 0; i < nr; ++i) {
		if (fdt_get_mem_rsv(src, i, &base, &bytes) || base + bytes <= base ||
		    fdt_add_mem_rsv(dst, base, bytes))
			return -1;
	}
	/* The native tree also has reservations that the old DT can omit. */
	parent = fdt_path_offset(dst, "/reserved-memory");
	if (parent < 0)
		return -1;
	fdt_for_each_subnode(node, dst, parent) {
		r = fdt_getprop(dst, node, "reg", &len);
		if (!r)
			continue;
		if (len != 16 || !valid_range(r))
			return -1;
		base = read_pair(r);
		if (start < base + read_pair(r + 2) && end > base)
			return -1;
	}
	if (node != -FDT_ERR_NOTFOUND)
		return -1;
	/* Don't write persistent logs to RAM not explicitly designated for it. */
	node = fdt_path_offset(src, SPES_LOG);
	r = node < 0 ? NULL : fdt_getprop(src, node, "reg", &len);
	if (!r || len != 16 || read_pair(r) != 0x5d000000 || read_pair(r + 2) != 0x400000 ||
	    !enabled(src, node) || fdt_node_check_compatible(src, node, "ramoops") ||
	    fdt_getprop(src, node, "no-map", NULL) || fdt_getprop(src, node, "reusable", NULL) ||
	    !cell(src, node, "record-size", 0x80000) || !cell(src, node, "pmsg-size", 0x200000) ||
	    !cell(src, node, "console-size", 0x100000)) {
		node = fdt_path_offset(dst, SPES_LOG);
		if (node < 0 || fdt_delprop(dst, node, "compatible"))
			return -1;
	}
	parent = fdt_path_offset(src, "/reserved-memory");
	if (parent < 0 || fdt_address_cells(src, parent) != 2 || fdt_size_cells(src, parent) != 2)
		return -1;
	fdt_for_each_subnode(node, src, parent) {
		bool nomap = !!fdt_getprop(src, node, "no-map", NULL);

		r = fdt_getprop(src, node, "reg", &len);
		if (!r)
			continue;
		if (len <= 0 || len % 16)
			return -1;
		for (i = 0; i < len / 4; i += 4) {
			base = read_pair(r + i);
			bytes = read_pair(r + i + 2);
			if (++count > 128 || (start < base + bytes && end > base) ||
			    reserve_one(dst, r + i, nomap))
				return -1;
		}
	}
	return node == -FDT_ERR_NOTFOUND ? 0 : -1;
}

static bool __init console_arg(const char *arg, int len, const char *name)
{
	int n = strlen(name);

	return len >= n && (len == n || arg[n] == ',') && !memcmp(arg, name, n);
}

/* The unified Android cmdline enables the debug UART even on K7TN.
 * Suppress only console selectors that claim SE4. Keep offsets stable
 * for firmware that supplied a tightly packed native DTB. */
static int __init nfc_console(void *dt)
{
	int chosen = fdt_path_offset(dt, "/chosen"), len;
	char *s, *p, *end;
	bool quoted = false;

	if (chosen < 0)
		return 0;
	s = fdt_getprop_w(dt, chosen, "bootargs", &len);
	if (!s)
		return len == -FDT_ERR_NOTFOUND ? 0 : -1;
	if (len < 1 || strnlen(s, len) != (size_t)len - 1)
		return -1;
	end = s + len - 1;
	while (s < end) {
		if (*s == ' ' || *s == '\t') {
			s++;
			continue;
		}
		for (p = s; p < end && (quoted || (*p != ' ' && *p != '\t')); ++p)
			if (*p == '"')
				quoted = !quoted;
		if (p - s == 2 && !memcmp(s, "--", 2))
			break;
		if (console_arg(s, p - s, "earlycon=msm_geni_serial,0x4a90000") ||
		    console_arg(s, p - s, "earlycon=msm_geni_serial,0x04a90000") ||
		    console_arg(s, p - s, "console=ttyMSM0") ||
		    console_arg(s, p - s, "androidboot.console=ttyMSM0"))
			memset(s, ' ', p - s);
		s = p;
	}
	return 0;
}

static int __init android_firmware(const void *src, void *dst)
{
	const char *parts;
	int len, i, from, to;

	from = fdt_path_offset(src, "/firmware/android");
	if (from == -FDT_ERR_NOTFOUND)
		return 0;
	if (!enabled(src, from) || fdt_node_check_compatible(src, from, "android,firmware"))
		return -1;
	from = fdt_subnode_offset(src, from, "vbmeta");
	if (from == -FDT_ERR_NOTFOUND)
		return 0;
	if (!enabled(src, from) || fdt_node_check_compatible(src, from, "android,vbmeta"))
		return -1;
	parts = fdt_getprop(src, from, "parts", &len);
	if (!parts || len < 2 || len > 1024 || parts[len - 1] || parts[len - 2] == ',')
		return -1;
	for (i = 0; i < len - 1; i++) {
		char c = parts[i];

		if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		    (c >= '0' && c <= '9') || c == '_' || c == '-' ||
		    (c == ',' && i && parts[i - 1] != ','))
			continue;
		return -1;
	}
	to = fdt_path_offset(dst, "/firmware/android");
	if (to < 0)
		return -1;
	to = fdt_add_subnode(dst, to, "vbmeta");
	if (to < 0 || fdt_setprop_string(dst, to, "compatible", "android,vbmeta"))
		return -1;
	return fdt_setprop(dst, to, "parts", parts, len);
}

static int __init translate(void *src, const void *board, void *dst, int capacity)
{
	const char * const keys[] = {
		"bootargs", "linux,initrd-start", "linux,initrd-end",
		"linux,usable-memory-range", "rng-seed"
	};
	enum spes_id id = identify(src);
	int from, to, len;
	unsigned int i;
	uint64_t start = 0, end = 0;
	const fdt32_t *range = NULL;
	bool seed = false;

	if (!id || !stock(src) || identify(board) != id || stock(board) ||
	    fdt_address_cells(src, 0) != 2 || fdt_size_cells(src, 0) != 2 ||
	    fdt_open_into(board, dst, capacity))
		return -1;
	from = fdt_path_offset(src, "/chosen");
	to = fdt_path_offset(dst, "/chosen");
	if (from < 0 || to < 0)
		return -1;
	for (i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
		const void *v = fdt_getprop(src, from, keys[i], &len);
		const fdt32_t *cells = v;

		if (!v && i >= 3 && len == -FDT_ERR_NOTFOUND)
			continue;
		if (!v || len <= 0 || fdt_setprop(dst, to, keys[i], v, len))
			return -1;
		switch (i) {
		case 0:
			if (len < 2 || strnlen(v, len) != (size_t)len - 1)
				return -1;
			break;
		case 1:
		case 2:
			if (len != 4 && len != 8)
				return -1;
			if (i == 1)
				start = len == 4 ? fdt32_to_cpu(*cells) : read_pair(cells);
			else
				end = len == 4 ? fdt32_to_cpu(*cells) : read_pair(cells);
			break;
		case 3:
			if (len != 16 || !valid_range(cells))
				return -1;
			range = cells;
			break;
		case 4:
			seed = true;
			break;
		}
	}
	if (!start || end <= start || (range && !contains_range(range, 16, start, end)) ||
	    copy_memory(src, dst, start, end) || reservations(src, dst, start, end) ||
	    android_firmware(src, dst) || (id == SPESN && nfc_console(dst)) ||
	    fdt_pack(dst))
		return -1;
	/* early_init_dt_scan_chosen consumes the new copy. Erase the original. */
	return seed ? fdt_nop_property(src, from, "rng-seed") : 0;
}

#ifdef __KERNEL__
extern const unsigned char __dtb_sm6225_xiaomi_spes_begin[];
extern const unsigned char __dtb_sm6225_xiaomi_spesn_begin[];
extern const unsigned char __dtb_sm6225_xiaomi_spes_sm5602_begin[];

/* initial_boot_params and OF properties outlive the init sections. */
static unsigned char live[SPES_SPACE] __aligned(8) __ro_after_init;

bool __init spes_scan_fdt(void *dt, phys_addr_t phys)
{
	const void *board;
	enum spes_id id;

	if (!dt || fdt_check_header(dt))
		return false;
	if (!stock(dt)) {
		if (!fdt_node_check_compatible(dt, 0, "xiaomi,spes-common"))
			return false;
		if (!fdt_node_check_compatible(dt, 0, "xiaomi,spes") ||
		    !fdt_node_check_compatible(dt, 0, "xiaomi,spesn") ||
		    !fdt_node_check_compatible(dt, 0, "xiaomi,spes-sm5602")) {
			id = identify(dt);
			if (!id || (id == SPESN && nfc_console(dt)))
				return false;
		}
		return early_init_dt_scan(dt, phys);
	}
	id = identify(dt);
	switch (id) {
	case SPES:
		board = __dtb_sm6225_xiaomi_spes_begin;
		break;
	case SPESN:
		board = __dtb_sm6225_xiaomi_spesn_begin;
		break;
	case SPES_SM5602:
		board = __dtb_sm6225_xiaomi_spes_sm5602_begin;
		break;
	default:
		pr_crit("spes: unknown or conflicting Khaje board wiring\n");
		return false;
	}
	if (translate(dt, board, live, sizeof(live))) {
		pr_crit("spes: invalid firmware handoff for %#x\n", id);
		return false;
	}
	pr_info("spes: selected embedded board %#x from Khaje firmware\n", id);
	return early_init_dt_scan(live, __pa_symbol(live));
}
#endif
