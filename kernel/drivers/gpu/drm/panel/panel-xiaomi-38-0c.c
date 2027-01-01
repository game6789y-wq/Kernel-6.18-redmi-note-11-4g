// SPDX-License-Identifier: GPL-2.0-only
// Copyright (c) 2026 SCOS100
// Generated with linux-mdss-dsi-panel-driver-generator from vendor device tree:
//   Copyright (c) 2013, The Linux Foundation. All rights reserved.

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/init.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/regulator/consumer.h>

#include <drm/display/drm_dsc.h>
#include <drm/display/drm_dsc_helper.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>
#include <drm/drm_probe_helper.h>

/*
 * Panel revision is independent of the power board ID. ABL supplies the
 * downstream DSI node name. A boot image without this argument can set
 * panel_xiaomi_38_0c.revision_b=1 for a known 0B panel.
 */
static bool revision_b;
module_param(revision_b, bool, 0444);
MODULE_PARM_DESC(revision_b, "Use the K7 38 0C 0B command sequence");

#ifndef MODULE
static int __init xiaomi_38_0c_display(char *name)
{
	if (strstr(name, "k7_38_0c_0b") || strstr(name, "k7-38-0c-0b"))
		revision_b = true;
	return 1;
}
__setup("msm_drm.dsi_display0=", xiaomi_38_0c_display);
#endif

struct xiaomi_38_0c {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct drm_dsc_config dsc;
	struct regulator *supply;
	struct gpio_desc *enable_gpio;
	struct gpio_desc *reset_gpio;
};

static inline
struct xiaomi_38_0c *to_xiaomi_38_0c(struct drm_panel *panel)
{
	return container_of_const(panel, struct xiaomi_38_0c, panel);
}

static void xiaomi_38_0c_reset(struct xiaomi_38_0c *ctx)
{
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(10000, 11000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	usleep_range(10000, 11000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(10000, 11000);
}

static void xiaomi_38_0c_dsc_init(struct mipi_dsi_multi_context *dsi_ctx)
{
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0x9d, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0x9e,
				     0x11, 0x00, 0x00, 0x89, 0x30, 0x80, 0x09,
				     0x60, 0x04, 0x38, 0x00, 0x28, 0x02, 0x1c,
				     0x02, 0x1c, 0x02, 0x00, 0x02, 0x0e, 0x00,
				     0x20, 0x03, 0xdd, 0x00, 0x07, 0x00, 0x0c,
				     0x02, 0x77, 0x02, 0x8b, 0x18, 0x00, 0x10,
				     0xf0, 0x03, 0x0c, 0x20, 0x00, 0x06, 0x0b,
				     0x0b, 0x33, 0x0e, 0x1c, 0x2a, 0x38, 0x46,
				     0x54, 0x62, 0x69, 0x70, 0x77, 0x79, 0x7b,
				     0x7d, 0x7e, 0x01, 0x02, 0x01, 0x00, 0x09,
				     0x40, 0x09, 0xbe, 0x19, 0xfc, 0x19, 0xfa,
				     0x19, 0xf8, 0x1a, 0x38, 0x1a, 0x78, 0x1a,
				     0xb6, 0x2a, 0xf6, 0x2b, 0x34, 0x2b, 0x74,
				     0x3b, 0x74, 0x6b, 0xf4, 0x00);
}

static void xiaomi_38_0c_on_a(struct mipi_dsi_multi_context *dsi_ctx)
{
	mipi_dsi_dcs_exit_sleep_mode_multi(dsi_ctx);
	mipi_dsi_msleep(dsi_ctx, 20);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0x5a, 0x5a, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x2c, 0xe0, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xe0, 0x00, 0x03, 0x95, 0x07, 0x85, 0x03, 0x39,
				    0x05, 0x6d, 0x05, 0x51);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x41, 0xe0, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xe0, 0x03);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0xa5, 0xa5, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb2, 0x01, 0x30);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0x5a, 0x5a, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x08, 0xea, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xea, 0xf4, 0x89);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x0a, 0xea, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xea, 0x55, 0x01, 0x04);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x0d, 0xea, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xea, 0xff, 0xff);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x74, 0xe1, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xe1, 0x3f);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x10, 0xea, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xea, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0xa5, 0xa5, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0x5a, 0x5a, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x32, 0xf6, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf6, 0x24, 0x00, 0x19, 0x00, 0x00);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0xa5, 0xa5, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x09, 0xcd);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xcd, 0x08, 0x48, 0x20);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0xa5, 0xa5);
	xiaomi_38_0c_dsc_init(dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0x60, 0x21);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf7, 0x07);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x0d, 0xb2, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb2, 0x20);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x0c, 0xb2, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb2, 0x30);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf1, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0x53, 0x30);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf7, 0x07);
	mipi_dsi_msleep(dsi_ctx, 100);
	mipi_dsi_dcs_set_display_on_multi(dsi_ctx);
}

static void xiaomi_38_0c_on_b(struct mipi_dsi_multi_context *dsi_ctx)
{
	mipi_dsi_dcs_exit_sleep_mode_multi(dsi_ctx);
	mipi_dsi_msleep(dsi_ctx, 80);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb2, 0x01, 0x31);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xfc, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xe1, 0x8b);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xed, 0x00, 0x01);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x06, 0xf4);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf4, 0x1f);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xfc, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xfc, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x11, 0xfe);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xfe, 0x00);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xfc, 0xa5, 0xa5);
	xiaomi_38_0c_dsc_init(dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0x60, 0x21);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf7, 0x0b);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x0d, 0xb2);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb2, 0x20);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb0, 0x00, 0x0c, 0xb2);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xb2, 0x30);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0x53, 0x28);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf7, 0x0b);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xcd, 0x29, 0x00, 0x08);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xfc, 0x5a, 0x5a);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xfe, 0xb0);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xfe, 0x30);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf7, 0x0b);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xfc, 0xa5, 0xa5);
	mipi_dsi_dcs_write_seq_multi(dsi_ctx, 0xf0, 0xa5, 0xa5);
	mipi_dsi_msleep(dsi_ctx, 100);
	mipi_dsi_dcs_set_display_on_multi(dsi_ctx);
	mipi_dsi_msleep(dsi_ctx, 30);
}

static int xiaomi_38_0c_on(struct xiaomi_38_0c *ctx)
{
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = ctx->dsi };

	if (revision_b)
		xiaomi_38_0c_on_b(&dsi_ctx);
	else
		xiaomi_38_0c_on_a(&dsi_ctx);

	return dsi_ctx.accum_err;
}

static int xiaomi_38_0c_off(struct xiaomi_38_0c *ctx)
{
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = ctx->dsi };
	unsigned long flags = ctx->dsi->mode_flags;

	/* The 0B shutdown sequence is transmitted in high-speed mode. */
	if (revision_b)
		ctx->dsi->mode_flags &= ~MIPI_DSI_MODE_LPM;
	mipi_dsi_dcs_set_display_off_multi(&dsi_ctx);
	mipi_dsi_usleep_range(&dsi_ctx, 10000, 11000);
	mipi_dsi_dcs_enter_sleep_mode_multi(&dsi_ctx);
	mipi_dsi_msleep(&dsi_ctx, 150);
	ctx->dsi->mode_flags = flags;

	return dsi_ctx.accum_err;
}

static int xiaomi_38_0c_prepare(struct drm_panel *panel)
{
	struct xiaomi_38_0c *ctx = to_xiaomi_38_0c(panel);
	struct device *dev = &ctx->dsi->dev;
	struct drm_dsc_picture_parameter_set pps;
	int ret;

	ret = regulator_enable(ctx->supply);
	if (ret < 0) {
		dev_err(dev, "Failed to enable regulator: %d\n", ret);
		return ret;
	}

	ret = gpiod_direction_output(ctx->enable_gpio, 1);
	if (ret < 0) {
		regulator_disable(ctx->supply);
		return ret;
	}

	xiaomi_38_0c_reset(ctx);

	ret = xiaomi_38_0c_on(ctx);
	if (ret < 0) {
		dev_err(dev, "Failed to initialize panel: %d\n", ret);
		goto power_off;
	}

	drm_dsc_pps_payload_pack(&pps, &ctx->dsc);
	ret = mipi_dsi_picture_parameter_set(ctx->dsi, &pps);
	if (ret < 0)
		goto power_off;

	ret = mipi_dsi_compression_mode(ctx->dsi, true);
	if (ret < 0)
		goto power_off;

	msleep(28);
	return 0;

power_off:
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	gpiod_set_value_cansleep(ctx->enable_gpio, 0);
	regulator_disable(ctx->supply);
	return ret;
}

static int xiaomi_38_0c_unprepare(struct drm_panel *panel)
{
	struct xiaomi_38_0c *ctx = to_xiaomi_38_0c(panel);
	struct device *dev = &ctx->dsi->dev;
	int ret;

	ret = xiaomi_38_0c_off(ctx);
	if (ret < 0)
		dev_err(dev, "Failed to un-initialize panel: %d\n", ret);

	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	gpiod_set_value_cansleep(ctx->enable_gpio, 0);
	regulator_disable(ctx->supply);

	return 0;
}

static const struct drm_display_mode xiaomi_38_0c_mode = {
	.clock = (1080 + 320 + 32 + 120) * (2400 + 20 + 2 + 10) * 90 / 1000,
	.hdisplay = 1080,
	.hsync_start = 1080 + 320,
	.hsync_end = 1080 + 320 + 32,
	.htotal = 1080 + 320 + 32 + 120,
	.vdisplay = 2400,
	.vsync_start = 2400 + 20,
	.vsync_end = 2400 + 20 + 2,
	.vtotal = 2400 + 20 + 2 + 10,
	.width_mm = 67,
	.height_mm = 149,
	.type = DRM_MODE_TYPE_DRIVER,
};

static int xiaomi_38_0c_get_modes(struct drm_panel *panel,
					struct drm_connector *connector)
{
	return drm_connector_helper_get_modes_fixed(connector, &xiaomi_38_0c_mode);
}

static const struct drm_panel_funcs xiaomi_38_0c_panel_funcs = {
	.prepare = xiaomi_38_0c_prepare,
	.unprepare = xiaomi_38_0c_unprepare,
	.get_modes = xiaomi_38_0c_get_modes,
};

static int xiaomi_38_0c_bl_update_status(struct backlight_device *bl)
{
	struct mipi_dsi_device *dsi = bl_get_data(bl);
	u16 brightness = backlight_get_brightness(bl);
	unsigned long flags = dsi->mode_flags;
	int ret;

	dsi->mode_flags &= ~MIPI_DSI_MODE_LPM;
	ret = mipi_dsi_dcs_set_display_brightness_large(dsi, brightness);
	dsi->mode_flags = flags;
	return ret < 0 ? ret : 0;
}

static const struct backlight_ops xiaomi_38_0c_bl_ops = {
	.update_status = xiaomi_38_0c_bl_update_status,
};

static struct backlight_device *
xiaomi_38_0c_create_backlight(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	const struct backlight_properties props = {
		.type = BACKLIGHT_RAW,
		.brightness = 512,
		.max_brightness = 2047,
	};

	return devm_backlight_device_register(dev, dev_name(dev), dev, dsi,
					      &xiaomi_38_0c_bl_ops, &props);
}

static int xiaomi_38_0c_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct xiaomi_38_0c *ctx;
	int ret;

	ctx = devm_drm_panel_alloc(dev, struct xiaomi_38_0c, panel,
				   &xiaomi_38_0c_panel_funcs,
				   DRM_MODE_CONNECTOR_DSI);
	if (IS_ERR(ctx))
		return PTR_ERR(ctx);

	ctx->supply = devm_regulator_get(dev, "vddio");
	if (IS_ERR(ctx->supply))
		return dev_err_probe(dev, PTR_ERR(ctx->supply),
				     "Failed to get vddio regulator\n");

	ctx->enable_gpio = devm_gpiod_get(dev, "enable", GPIOD_ASIS);
	if (IS_ERR(ctx->enable_gpio))
		return dev_err_probe(dev, PTR_ERR(ctx->enable_gpio),
				     "Failed to get enable-gpios\n");

	ctx->reset_gpio = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(ctx->reset_gpio))
		return dev_err_probe(dev, PTR_ERR(ctx->reset_gpio),
				     "Failed to get reset-gpios\n");

	ctx->dsi = dsi;
	mipi_dsi_set_drvdata(dsi, ctx);

	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_BURST |
			  MIPI_DSI_CLOCK_NON_CONTINUOUS | MIPI_DSI_MODE_LPM;

	ctx->panel.prepare_prev_first = true;

	ctx->panel.backlight = xiaomi_38_0c_create_backlight(dsi);
	if (IS_ERR(ctx->panel.backlight))
		return dev_err_probe(dev, PTR_ERR(ctx->panel.backlight),
				     "Failed to create backlight\n");

	drm_panel_add(&ctx->panel);

	/* This panel only supports DSC; unconditionally enable it */
	dsi->dsc = &ctx->dsc;

	ctx->dsc.dsc_version_major = 1;
	ctx->dsc.dsc_version_minor = 1;

	ctx->dsc.slice_height = 20;
	ctx->dsc.slice_width = 540;
	ctx->dsc.slice_count = xiaomi_38_0c_mode.hdisplay / ctx->dsc.slice_width;
	ctx->dsc.bits_per_component = 8;
	ctx->dsc.bits_per_pixel = 8 << 4; /* 4 fractional bits */
	ctx->dsc.block_pred_enable = true;

	ret = mipi_dsi_attach(dsi);
	if (ret < 0) {
		drm_panel_remove(&ctx->panel);
		return dev_err_probe(dev, ret, "Failed to attach to DSI host\n");
	}

	return 0;
}

static void xiaomi_38_0c_remove(struct mipi_dsi_device *dsi)
{
	struct xiaomi_38_0c *ctx = mipi_dsi_get_drvdata(dsi);
	int ret;

	ret = mipi_dsi_detach(dsi);
	if (ret < 0)
		dev_err(&dsi->dev, "Failed to detach from DSI host: %d\n", ret);

	drm_panel_remove(&ctx->panel);
}

static const struct of_device_id xiaomi_38_0c_of_match[] = {
	{ .compatible = "xiaomi,38-0c" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, xiaomi_38_0c_of_match);

static struct mipi_dsi_driver xiaomi_38_0c_driver = {
	.probe = xiaomi_38_0c_probe,
	.remove = xiaomi_38_0c_remove,
	.driver = {
		.name = "panel-xiaomi-38-0c",
		.of_match_table = xiaomi_38_0c_of_match,
	},
};
module_mipi_dsi_driver(xiaomi_38_0c_driver);

MODULE_AUTHOR("SCOS100 <hsc100zz@gmail.com>");
MODULE_DESCRIPTION("DRM driver for 38 0c video mode fhdp dsi panel");
MODULE_LICENSE("GPL");
