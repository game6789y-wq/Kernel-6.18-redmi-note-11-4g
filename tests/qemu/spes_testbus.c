// SPDX-License-Identifier: GPL-2.0-only
/* Virtual I2C bus for QEMU only. No handset hardware or firmware access. */
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/unaligned.h>

static u32 simulated_functionality(struct i2c_adapter *adap)
{
	return I2C_FUNC_I2C | I2C_FUNC_SMBUS_READ_WORD_DATA;
}

static int simulated_transfer(struct i2c_adapter *bus, struct i2c_msg *msgs, int n)
{
	u16 sample;
	u8 reg;

	if (n == 1 && msgs[0].addr == 0x08 && !(msgs[0].flags & I2C_M_RD) &&
	    msgs[0].len == 3 && msgs[0].buf[0] == 0x20)
		return 1;
	if (n != 2 || msgs[0].addr != msgs[1].addr ||
	    (msgs[0].flags & I2C_M_RD) || !(msgs[1].flags & I2C_M_RD) ||
	    msgs[0].len != 1 || msgs[1].len != 2)
		return -EOPNOTSUPP;

	reg = msgs[0].buf[0];
	if (msgs[0].addr == 0x36 && reg == 0x09)
		sample = 51200; /* 4 V */
	else if (msgs[0].addr == 0x36 && reg == 0x06)
		sample = 0x4580; /* 69.5 percent */
	else if (msgs[0].addr == 0x36 && reg == 0xfb)
		sample = 52480; /* 4.1 V open circuit */
	else if (msgs[0].addr == 0x36 && reg == 0x17)
		sample = 12399; /* 123 whole cycles */
	else if (msgs[0].addr == 0x71 && reg == 0x06)
		sample = 8064; /* 3.9375 V open circuit */
	else if (msgs[0].addr == 0x71 && reg == 0x0b)
		sample = 0xa115; /* 277 cycles, high bits are not part of the count */
	else if (msgs[0].addr == 0x71 && reg == 0x07)
		sample = 12800; /* 3.875 V */
	else if (msgs[0].addr == 0x71 && reg == 0x05)
		sample = 0x2a40; /* 42.25 percent */
	else
		return -EOPNOTSUPP;
	put_unaligned_le16(sample, msgs[1].buf);
	return 2;
}

static const struct i2c_algorithm algo = {
	.xfer = simulated_transfer,
	.functionality = simulated_functionality,
};

static int sim_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct i2c_adapter *adap;

	adap = devm_kzalloc(dev, sizeof(*adap), GFP_KERNEL);
	if (!adap)
		return -ENOMEM;
	adap->owner = THIS_MODULE;
	adap->algo = &algo;
	adap->dev.parent = dev;
	adap->dev.of_node = dev->of_node;
	strscpy(adap->name, "QEMU simulated I2C");
	return devm_i2c_add_adapter(dev, adap);
}

static const struct of_device_id matches[] = {
	{ .compatible = "test,spes-qemu-bus" },
	{}
};
MODULE_DEVICE_TABLE(of, matches);

static struct platform_driver sim_driver = {
	.driver = { .name = "simulated-spes", .of_match_table = matches },
	.probe = sim_probe,
};
module_platform_driver(sim_driver);
MODULE_LICENSE("GPL");
