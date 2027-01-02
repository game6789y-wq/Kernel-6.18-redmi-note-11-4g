# SPDX-License-Identifier: GPL-2.0-only
sm6225-xiaomi-spes-dtbs := sm6225-xiaomi-spes-common.dtb sm6225-xiaomi-spes-board.dtbo
sm6225-xiaomi-spesn-dtbs := sm6225-xiaomi-spes-common.dtb sm6225-xiaomi-spesn-board.dtbo
sm6225-xiaomi-spes-sm5602-dtbs := sm6225-xiaomi-spes-common.dtb sm6225-xiaomi-spes-sm5602-board.dtbo
dtb-$(CONFIG_ARCH_QCOM)	+= sm6225-xiaomi-spes.dtb
dtb-$(CONFIG_ARCH_QCOM)	+= sm6225-xiaomi-spesn.dtb
dtb-$(CONFIG_ARCH_QCOM)	+= sm6225-xiaomi-spes-sm5602.dtb
