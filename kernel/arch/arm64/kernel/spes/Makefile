# SPDX-License-Identifier: GPL-2.0-only
# Use the same composite DTB definitions as the standalone Kbuild targets.
# A separate object directory also supports a clean parallel Image build.
spes_src := $(srctree)/arch/arm64/boot/dts/qcom
include $(spes_src)/spes.mk
obj-y := handoff.o $(addsuffix .o,$(dtb-y))

$(obj)/sm6225-xiaomi-spes-common.dtb: $(spes_src)/sm6225-xiaomi-spes-common.dts FORCE
	$(call if_changed_dep,dtc)

$(obj)/%-board.dtbo: $(spes_src)/%-board.dtso FORCE
	$(call if_changed_dep,dtc)
