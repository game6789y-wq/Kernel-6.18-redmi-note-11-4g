// SPDX-License-Identifier: GPL-2.0-only
/* Tiny freestanding arm64 init for exercising a GKI-derived Image in QEMU. */
#include <asm/unistd.h>
#include <linux/android/binderfs.h>
#include <linux/fcntl.h>
#include <linux/reboot.h>
#include <linux/errno.h>
#include <linux/stat.h>
#include <linux/poll.h>

static long syscall5(long nr, long a, long b, long c, long d, long e)
{
	register long x0 __asm__("x0") = a;
	register long x1 __asm__("x1") = b;
	register long x2 __asm__("x2") = c;
	register long x3 __asm__("x3") = d;
	register long x4 __asm__("x4") = e;
	register long x8 __asm__("x8") = nr;

	__asm__ volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x3),
			 "r"(x4), "r"(x8) : "memory", "cc");
	return x0;
}

static void print(const char *s)
{
	long n = 0;
	while (s[n])
		++n;
	syscall5(__NR_write, 1, (long)s, n, 0, 0);
}

static __attribute__((noreturn)) void stop(const char *s)
{
	print(s);
	print("\n");
	syscall5(__NR_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
		 LINUX_REBOOT_CMD_POWER_OFF, 0, 0);
	for (;;)
		__asm__ volatile("wfe");
}

static long open_file(const char *s, int flags)
{
	long fd = syscall5(__NR_openat, AT_FDCWD, (long)s, flags, 0, 0);
	if (fd < 0) {
		print("Cannot open ");
		stop(s);
	}
	return fd;
}

static void mount_fs(const char *s, const char *where)
{
	if (syscall5(__NR_mount, (long)s, (long)where, (long)s, 0, 0) < 0) {
		print("Cannot mount ");
		stop(s);
	}
}

static const char *const paths[] = {
	"/sys/bus/platform/drivers/gcc-sm6225",
	"/sys/bus/platform/drivers/sm6225-tlmm",
	"/sys/bus/platform/drivers/disp_cc-sm6225",
	"/sys/bus/platform/drivers/sm6225-gpucc",
	"/sys/bus/platform/drivers/ufshcd-qcom",
	"/sys/bus/i2c/drivers/st21nfc",
	"/sys/bus/i2c/drivers/spes-fg",
	"/sys/bus/i2c/drivers/edt_ft5x06",
	"/sys/bus/mipi-dsi/drivers/panel-xiaomi-38-0c",
};

static struct binderfs_device control = { .name = "spes-test" };
static struct binder_version version;

static long read_dev(long fd, char *s, long len)
{
	return syscall5(__NR_read, fd, (long)s, len, 0, 0);
}

static int equal(const char *a, const char *b)
{
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return *a == *b;
}

static void read_text(const char *path, char *text)
{
	long n = read_dev(open_file(path, O_RDONLY), text, 63);
	if (n < 0)
		stop("sysfs read error");
	text[n] = 0;
}

static long nfc_ioctl(long fd, long command)
{
	return syscall5(__NR_ioctl, fd, command, 0, 0, 0);
}

static void test_devices(void)
{
	char buf[64], model[64];
	char cmd[] = { 0x20, 0x00, 0x00 };
	long fd, result, major = 0, minor = 0, i;
	int max, nfc;
	struct pollfd pf;
	long timeout[2] = {0,0};

	fd = open_file("/spes_testbus.ko", O_RDONLY);
	result = syscall5(__NR_finit_module, fd, (long)"", 0, 0, 0);
	if (result)
		stop("testbus module load failed");

	read_text("/sys/firmware/devicetree/base/test-board", model);
	print("SPES TEST: simulated bus for ");
	print(model);
	print("\n");
	max = equal(model, "spes");
	nfc = equal(model, "spesn");
	read_text("/sys/module/panel_xiaomi_38_0c/parameters/revision_b", buf);
	if (!equal(buf, nfc ? "Y\n" : "N\n"))
		stop("Unexpected panel selection");
	print("SPES TEST: panel selection passed\n");
	read_text("/sys/class/power_supply/battery/voltage_now", buf);
	print("SPES TEST: voltage (uV) ");
	print(buf);
	if (!equal(buf, max ? "4000000\n" : "3875000\n"))
		stop("Incorrect voltage");
	read_text("/sys/class/power_supply/battery/capacity", buf);
	print("SPES TEST: capacity (%) ");
	print(buf);
	if (!equal(buf, max ? "69\n" : "42\n"))
		stop("Incorrect capacity");
	read_text("/sys/class/power_supply/battery/voltage_ocv", buf);
	if (!equal(buf, max ? "4100000\n" : "3937500\n"))
		stop("Incorrect open circuit voltage");
	read_text("/sys/class/power_supply/battery/cycle_count", buf);
	if (!equal(buf, max ? "123\n" : "277\n"))
		stop("Incorrect cycle count");
	print("SPES TEST: open circuit voltage and cycle count passed\n");
	if (!nfc) {
		fd = syscall5(__NR_openat, AT_FDCWD, (long)"/sys/class/misc/st21nfc", O_DIRECTORY, 0, 0);
		if (fd != -ENOENT)
			stop("NFC device on global board");
		stop("SPES TEST: PASS - gauge, NFC absent");
	}

	read_text("/sys/class/misc/st21nfc/dev", buf);
	for (i = 0; buf[i] >= '0' && buf[i] <= '9'; ++i)
		major = major * 10 + buf[i] - '0';
	if (buf[i++] != ':')
		stop("bad major");
	for (; buf[i] >= '0' && buf[i] <= '9'; ++i)
		minor = minor * 10 + buf[i] - '0';
	long dev = (major << 8) | (minor & 255) | ((minor & ~255) << 12);
	if (syscall5(__NR_mknodat, AT_FDCWD, (long)"/dev/st21nfc", S_IFCHR | 0600, dev, 0))
		stop("mknod failed");
	fd = open_file("/dev/st21nfc", O_RDWR);
	if (syscall5(__NR_openat, AT_FDCWD, (long)"/dev/st21nfc", O_RDONLY, 0, 0) != -EBUSY)
		stop("NFC exclusivity failed");
	if (nfc_ioctl(fd, _IO(0xea, 2)) || nfc_ioctl(fd, _IO(0xea, 1)) ||
	    nfc_ioctl(fd, _IO(0xea, 7)) != 1 || nfc_ioctl(fd, _IO(0xea, 5)) ||
	    nfc_ioctl(fd, _IO(0xea, 7)) != 4 || nfc_ioctl(fd, _IOR(0xea, 3, unsigned int)) ||
	    nfc_ioctl(fd, _IO(0xea, 7)) != 1 || nfc_ioctl(fd, _IO(0xea, 0xfe)) != -ENOTTY)
		stop("NFC reset or IRQ polarity failed");
	pf.fd = fd;
	pf.events = POLLIN;
	pf.revents = 0;
	if (syscall5(__NR_ppoll, (long)&pf, 1, (long)&timeout, 0, 0))
		stop("NFC idle poll failed");
	if (read_dev(fd, buf, 3) != 3 || buf[0] != 0x7e || buf[1] != 0x7e || buf[2] != 0x7e)
		stop("NFC idle read failed");
	if (syscall5(__NR_write, fd, (long)cmd, 3, 0, 0) != 3)
		stop("NFC write failed");
	syscall5(__NR_close, fd, 0, 0, 0, 0);
	stop("SPES TEST: PASS - gauge, NFC open, reset, IRQ, idle poll/read, write, close");
}

void _start(void)
{
	long fd;
	print("SPES TEST: entered arm64 init\n");
	mount_fs("sysfs", "/sys");
	mount_fs("binder", "/binder");
	fd = open_file("/binder/binder-control", O_RDWR);
	if (syscall5(__NR_ioctl, fd, BINDER_CTL_ADD, (long)&control, 0, 0))
		stop("BINDER_CTL_ADD failed");
	fd = open_file("/binder/spes-test", O_RDWR);
	if (syscall5(__NR_ioctl, fd, BINDER_VERSION, (long)&version, 0, 0) ||
	    version.protocol_version != BINDER_CURRENT_PROTOCOL_VERSION)
		stop("BINDER_VERSION failed");
	print("SPES TEST: binderfs device creation and protocol check passed\n");
	for (unsigned long i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i)
		open_file(paths[i], O_DIRECTORY);
	print("SPES TEST: nine drivers registered\n");
	test_devices();
	stop("Unexpected return from device tests");
}
