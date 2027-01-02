// SPDX-License-Identifier: GPL-2.0-only
/*
 * Read-only battery telemetry for Redmi Note 11 4G.
 * Preserve the gauge calibration, alert thresholds and charger state
 * left by the boot firmware. The two gauges use different voltage units.
 */
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/power_supply.h>

struct spes_gauge {
	u8 soc_reg;
	u8 voltage_reg;
	u8 ocv_reg;
	u8 cycles_reg;
	int (*voltage_uv)(u16 value);
};

static int max77729_voltage_uv(u16 value)
{
	/* 78.125 uV per LSB */
	return DIV_ROUND_CLOSEST(value * 625, 8);
}

static int sm5602_voltage_uv(u16 value)
{
	/* Sign-magnitude, relative to 2.7 V. */
	int delta = DIV_ROUND_CLOSEST((value & 0x7fff) * 11750, 128);

	return 2700000 + ((value & BIT(15)) ? -delta : delta);
}

static const struct spes_gauge max77729 = {
	.soc_reg = 0x06,
	.voltage_reg = 0x09,
	.ocv_reg = 0xfb,
	.cycles_reg = 0x17,
	.voltage_uv = max77729_voltage_uv,
};

static const struct spes_gauge sm5602 = {
	.soc_reg = 0x05,
	.voltage_reg = 0x07,
	.ocv_reg = 0x06,
	.cycles_reg = 0x0b,
	.voltage_uv = sm5602_voltage_uv,
};

static enum power_supply_property spes_properties[] = {
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_CAPACITY,
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_VOLTAGE_OCV,
	POWER_SUPPLY_PROP_CYCLE_COUNT,
};

static int spes_get_property(struct power_supply *psy,
			     enum power_supply_property prop,
			     union power_supply_propval *val)
{
	struct i2c_client *client = power_supply_get_drvdata(psy);
	const struct spes_gauge *gauge = i2c_get_match_data(client);
	int raw;

	switch (prop) {
	case POWER_SUPPLY_PROP_STATUS:
		/* Charging state is owned by a separate charger controller. */
		val->intval = POWER_SUPPLY_STATUS_UNKNOWN;
		return 0;
	case POWER_SUPPLY_PROP_PRESENT:
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		raw = i2c_smbus_read_word_data(client, gauge->voltage_reg);
		if (raw < 0)
			return raw;
		val->intval = gauge->voltage_uv(raw);
		if (prop == POWER_SUPPLY_PROP_PRESENT)
			val->intval = val->intval > 0;
		return 0;
	case POWER_SUPPLY_PROP_VOLTAGE_OCV:
		raw = i2c_smbus_read_word_data(client, gauge->ocv_reg);
		if (raw < 0)
			return raw;
		/* MAX VFOCV uses VCELL units. SM OCV uses 1/2048 V per LSB,
		 * unlike its sign-magnitude terminal voltage.
		 */
		val->intval = gauge == &max77729 ? max77729_voltage_uv(raw) :
			DIV_ROUND_CLOSEST(raw * 15625, 32);
		return 0;
	case POWER_SUPPLY_PROP_CYCLE_COUNT:
		raw = i2c_smbus_read_word_data(client, gauge->cycles_reg);
		if (raw < 0)
			return raw;
		/* MAX counts hundredths, SM stores cycles in bits 8:0. */
		val->intval = gauge == &max77729 ? raw / 100 : (raw & 0x1ff);
		return 0;
	case POWER_SUPPLY_PROP_CAPACITY:
		raw = i2c_smbus_read_word_data(client, gauge->soc_reg);
		if (raw < 0)
			return raw;
		/* Both report 8.8 percent. SM5602 can report negative SoC. */
		val->intval = clamp((int)(s16)raw >> 8, 0, 100);
		return 0;
	default:
		return -EINVAL;
	}
}

static const struct power_supply_desc spes_battery = {
	.name = "battery",
	.type = POWER_SUPPLY_TYPE_BATTERY,
	.properties = spes_properties,
	.num_properties = ARRAY_SIZE(spes_properties),
	.get_property = spes_get_property,
};

static int spes_fg_probe(struct i2c_client *client)
{
	const struct spes_gauge *gauge = i2c_get_match_data(client);
	struct power_supply_config cfg = { .drv_data = client };
	struct device *dev = &client->dev;
	int ret;

	if (!i2c_check_functionality(client->adapter, I2C_FUNC_SMBUS_READ_WORD_DATA))
		return -EOPNOTSUPP;

	ret = i2c_smbus_read_word_data(client, gauge->voltage_reg);
	if (ret < 0)
		return dev_err_probe(dev, ret, "fuel gauge did not respond\n");

	return PTR_ERR_OR_ZERO(devm_power_supply_register(dev, &spes_battery, &cfg));
}

static const struct of_device_id spes_fg_of_match[] = {
	{ .compatible = "maxim,max77729-fuel-gauge", .data = &max77729 },
	{ .compatible = "siliconmitus,sm5602", .data = &sm5602 },
	{ }
};
MODULE_DEVICE_TABLE(of, spes_fg_of_match);

static struct i2c_driver spes_fg_driver = {
	.driver = {
		.name = "spes-fg",
		.of_match_table = spes_fg_of_match,
	},
	.probe = spes_fg_probe,
};
module_i2c_driver(spes_fg_driver);

MODULE_DESCRIPTION("Redmi Note 11 4G battery telemetry");
MODULE_LICENSE("GPL");
