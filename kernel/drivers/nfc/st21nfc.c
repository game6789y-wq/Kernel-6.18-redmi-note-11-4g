// SPDX-License-Identifier: GPL-2.0-only
/*
 * ST21NFC I2C transport for the Android ST HAL.
 *
 * Based on the ST21NFC interface in the Xiaomi SM6225 kernel.
 * Copyright (C) 2020 ST Microelectronics S.A.
 * Copyright (C) 2010 Stollmann E+V GmbH
 * Copyright (C) 2010 Trusted Logic S.A.
 */
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/kref.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/poll.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#define ST21_MAX_XFER	260
#define ST21_MAGIC	0xea
#define ST21_WAKEUP	0x01
#define ST21_RESET	0x02
#define ST21_RISING	0x03
#define ST21_HIGH	0x05
#define ST21_POLARITY	0x07

struct st21nfc {
	struct miscdevice misc;
	struct i2c_client *client;
	struct gpio_desc *irq_gpio;
	struct gpio_desc *reset;
	struct kref refs;
	struct mutex lock; /* Serializes HAL transfers, reset and unbind. */
	wait_queue_head_t wait;
	atomic_t armed;
	unsigned int polarity;
	bool opened;
	bool removed;
};

static void st21_free(struct kref *ref)
{
	kfree(container_of(ref, struct st21nfc, refs));
}

static void st21_put(void *data)
{
	struct st21nfc *nfc = data;

	kref_put(&nfc->refs, st21_free);
}

static void st21_disarm(struct st21nfc *nfc)
{
	if (atomic_xchg(&nfc->armed, 0))
		disable_irq_nosync(nfc->client->irq);
}

static irqreturn_t st21_irq(int irq, void *data)
{
	struct st21nfc *nfc = data;

	/* High level remains asserted until the HAL reads the message. */
	st21_disarm(nfc);
	pm_wakeup_event(&nfc->client->dev, 500);
	wake_up_interruptible(&nfc->wait);
	return IRQ_HANDLED;
}

static int st21_open(struct inode *inode, struct file *file)
{
	struct st21nfc *nfc = container_of(file->private_data,
					  struct st21nfc, misc);

	guard(mutex)(&nfc->lock);
	if (nfc->removed)
		return -ENODEV;
	if (nfc->opened)
		return -EBUSY;

	kref_get(&nfc->refs);
	nfc->opened = true;
	file->private_data = nfc;
	return stream_open(inode, file);
}

static int st21_release(struct inode *inode, struct file *file)
{
	struct st21nfc *nfc = file->private_data;

	mutex_lock(&nfc->lock);
	if (!nfc->removed)
		st21_disarm(nfc);
	nfc->opened = false;
	mutex_unlock(&nfc->lock);
	st21_put(nfc);
	return 0;
}

static __poll_t st21_poll(struct file *file, poll_table *pt)
{
	struct st21nfc *nfc = file->private_data;
	int level;

	poll_wait(file, &nfc->wait, pt);
	guard(mutex)(&nfc->lock);
	if (nfc->removed)
		return EPOLLHUP | EPOLLERR;

	/* Arm before sampling to avoid missing a rising edge. */
	if (!atomic_xchg(&nfc->armed, 1))
		enable_irq(nfc->client->irq);
	level = gpiod_get_value_cansleep(nfc->irq_gpio);
	if (!level)
		return 0;
	st21_disarm(nfc);
	return level < 0 ? EPOLLERR : EPOLLIN | EPOLLRDNORM;
}

static ssize_t st21_read(struct file *file, char __user *buf, size_t len,
			 loff_t *off)
{
	struct st21nfc *nfc = file->private_data;
	u8 *data __free(kfree) = NULL;
	int ret;

	if (!len)
		return 0;

	len = min_t(size_t, len, ST21_MAX_XFER);
	data = kmalloc(len, GFP_KERNEL);
	if (!data)
		return -ENOMEM;

	scoped_guard(mutex, &nfc->lock) {
		if (nfc->removed)
			return -ENODEV;
		ret = gpiod_get_value_cansleep(nfc->irq_gpio);
		if (ret < 0)
			return ret;
		if (ret) {
			ret = i2c_master_recv(nfc->client, data, len);
			if (ret < 0)
				return ret;
			if (ret != len)
				return -EIO;
		} else {
			/* ST idle bytes are part of the userspace ABI. */
			memset(data, 0x7e, len);
		}
	}

	if (copy_to_user(buf, data, len))
		return -EFAULT;
	return len;
}

static ssize_t st21_write(struct file *file, const char __user *buf, size_t len,
			  loff_t *off)
{
	struct st21nfc *nfc = file->private_data;
	u8 *data __free(kfree) = NULL;
	int ret;

	if (!len)
		return 0;
	if (len > ST21_MAX_XFER)
		return -EMSGSIZE;
	data = memdup_user(buf, len);
	if (IS_ERR(data))
		return PTR_ERR(data);

	guard(mutex)(&nfc->lock);
	if (nfc->removed)
		return -ENODEV;
	ret = i2c_master_send(nfc->client, data, len);
	if (ret < 0)
		return ret;
	return ret == len ? ret : -EIO;
}

static long st21_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct st21nfc *nfc = file->private_data;
	unsigned int nr = _IOC_NR(cmd);
	unsigned int type;
	int ret;

	/* Older HALs used _IOR for these same argument-free requests. */
	if (cmd != _IO(ST21_MAGIC, nr) && cmd != _IOR(ST21_MAGIC, nr, unsigned int))
		return -ENOTTY;

	guard(mutex)(&nfc->lock);
	if (nfc->removed)
		return -ENODEV;

	switch (nr) {
	case ST21_WAKEUP:
		return gpiod_get_value_cansleep(nfc->irq_gpio);
	case ST21_POLARITY:
		return nfc->polarity;
	case ST21_RISING:
	case ST21_HIGH:
		type = nr == ST21_HIGH ? IRQ_TYPE_LEVEL_HIGH : IRQ_TYPE_EDGE_RISING;
		st21_disarm(nfc);
		synchronize_irq(nfc->client->irq);
		ret = irq_set_irq_type(nfc->client->irq, type);
		if (!ret)
			nfc->polarity = type;
		wake_up_interruptible(&nfc->wait);
		return ret;
	case ST21_RESET:
		/* RESET_N is described as active-low in the board overlay. */
		gpiod_set_value_cansleep(nfc->reset, 1);
		msleep(20);
		gpiod_set_value_cansleep(nfc->reset, 0);
		usleep_range(10000, 11000);
		gpiod_set_value_cansleep(nfc->reset, 1);
		msleep(20);
		gpiod_set_value_cansleep(nfc->reset, 0);
		return 0;
	default:
		return -ENOTTY;
	}
}

static const struct file_operations st21_fops = {
	.owner = THIS_MODULE,
	.open = st21_open,
	.release = st21_release,
	.poll = st21_poll,
	.read = st21_read,
	.write = st21_write,
	.unlocked_ioctl = st21_ioctl,
	.compat_ioctl = compat_ptr_ioctl,
};

static int st21_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct gpio_desc *clkreq;
	struct st21nfc *nfc;
	int ret;

	if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C))
		return -EOPNOTSUPP;
	if (client->irq <= 0)
		return -EINVAL;

	nfc = kzalloc(sizeof(*nfc), GFP_KERNEL);
	if (!nfc)
		return -ENOMEM;
	kref_init(&nfc->refs);
	ret = devm_add_action_or_reset(dev, st21_put, nfc);
	if (ret)
		return ret;

	nfc->client = client;
	mutex_init(&nfc->lock);
	init_waitqueue_head(&nfc->wait);
	nfc->irq_gpio = devm_gpiod_get(dev, "irq", GPIOD_IN);
	if (IS_ERR(nfc->irq_gpio))
		return dev_err_probe(dev, PTR_ERR(nfc->irq_gpio), "IRQ GPIO\n");
	nfc->reset = devm_gpiod_get(dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(nfc->reset))
		return dev_err_probe(dev, PTR_ERR(nfc->reset), "reset GPIO\n");
	clkreq = devm_gpiod_get_optional(dev, "clkreq", GPIOD_IN);
	if (IS_ERR(clkreq))
		return dev_err_probe(dev, PTR_ERR(clkreq), "clock request GPIO\n");

	nfc->polarity = IRQ_TYPE_EDGE_RISING;
	ret = devm_request_irq(dev, client->irq, st21_irq,
			       IRQF_NO_AUTOEN | IRQF_TRIGGER_RISING,
			       "st21nfc", nfc);
	if (ret)
		return dev_err_probe(dev, ret, "cannot request NFC IRQ\n");

	i2c_set_clientdata(client, nfc);
	nfc->misc.minor = MISC_DYNAMIC_MINOR;
	nfc->misc.name = "st21nfc";
	nfc->misc.parent = dev;
	nfc->misc.fops = &st21_fops;
	return misc_register(&nfc->misc);
}

static void st21_remove(struct i2c_client *client)
{
	struct st21nfc *nfc = i2c_get_clientdata(client);

	misc_deregister(&nfc->misc);
	guard(mutex)(&nfc->lock);
	nfc->removed = true;
	st21_disarm(nfc);
	wake_up_interruptible_all(&nfc->wait);
}

static const struct of_device_id st21_of_match[] = {
	{ .compatible = "st,st21nfc" },
	{ }
};
MODULE_DEVICE_TABLE(of, st21_of_match);

static struct i2c_driver st21_driver = {
	.driver = {
		.name = "st21nfc",
		.of_match_table = st21_of_match,
	},
	.probe = st21_probe,
	.remove = st21_remove,
};
module_i2c_driver(st21_driver);

MODULE_DESCRIPTION("Android ST21NFC I2C transport");
MODULE_LICENSE("GPL");
