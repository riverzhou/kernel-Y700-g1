// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal initramfs init for Lenovo Legion Y700 (TB-9707F).
 *
 * The kernel's built-in GPU and touch drivers request their firmware before
 * the root filesystem is mounted, so the initramfs carries only those blobs.
 * Everything else (USB gadget debug console, telnetd, udhcpd, DSP firmware)
 * was bring-up scaffolding and is intentionally absent.
 *
 * This init mounts the pseudo filesystems, mounts the persistent ext4 root
 * (userdata partition 18 on the first UFS LUN), moves the mounts into the
 * new root and execs systemd.  If the bootloader passes
 * androidboot.mode=charger, it stays in the initramfs with a minimal text
 * charging screen and powers off when the charger is removed.  It never
 * writes to block devices.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <linux/reboot.h>
#include <unistd.h>

#define NEWROOT "/sysroot"

static void klog(const char *level, const char *fmt, ...)
{
	char buf[512];
	va_list ap;
	int fd, n;

	va_start(ap, fmt);
	n = snprintf(buf, sizeof(buf), "<%s>Y700 init: ", level);
	if (n > 0 && (size_t)n < sizeof(buf))
		vsnprintf(buf + n, sizeof(buf) - (size_t)n, fmt, ap);
	va_end(ap);

	fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
	if (fd >= 0) {
		ssize_t ignored = write(fd, buf, strlen(buf));
		(void)ignored;
		close(fd);
	}
}

static int make_dir(const char *path)
{
	if (mkdir(path, 0755) == 0 || errno == EEXIST)
		return 0;
	klog("3", "mkdir %s failed: %s\n", path, strerror(errno));
	return -1;
}

static int mount_pseudo(void)
{
	if (make_dir("/dev") || make_dir("/proc") || make_dir("/sys") ||
	    make_dir("/run") || make_dir(NEWROOT))
		return -1;

	if (mount("devtmpfs", "/dev", "devtmpfs", 0, NULL) && errno != EBUSY) {
		klog("3", "mount devtmpfs failed: %s\n", strerror(errno));
		return -1;
	}
	if (mount("proc", "/proc", "proc", 0, NULL) && errno != EBUSY) {
		klog("3", "mount proc failed: %s\n", strerror(errno));
		return -1;
	}
	if (mount("sysfs", "/sys", "sysfs", 0, NULL) && errno != EBUSY) {
		klog("3", "mount sysfs failed: %s\n", strerror(errno));
		return -1;
	}
	if (mount("tmpfs", "/run", "tmpfs", 0, "mode=755") && errno != EBUSY) {
		klog("3", "mount tmpfs /run failed: %s\n", strerror(errno));
		return -1;
	}
	return 0;
}

static int read_text(const char *path, char *buf, size_t size)
{
	int fd;
	ssize_t n;

	if (!size)
		return -1;
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return -1;
	n = read(fd, buf, size - 1);
	close(fd);
	if (n < 0)
		return -1;
	buf[n] = '\0';
	return 0;
}

static int read_int(const char *path, int fallback)
{
	char buf[64];
	char *end;
	long value;

	if (read_text(path, buf, sizeof(buf)))
		return fallback;
	value = strtol(buf, &end, 10);
	if (end == buf)
		return fallback;
	return (int)value;
}

static void write_text(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CLOEXEC);

	if (fd < 0)
		return;
	{
		ssize_t ignored = write(fd, text, strlen(text));
		(void)ignored;
	}
	close(fd);
}

static int is_charger_mode(void)
{
	char buf[4096];
	char *token;

	if (read_text("/proc/cmdline", buf, sizeof(buf)))
		return 0;
	token = strtok(buf, " \n");
	while (token) {
		if (!strcmp(token, "androidboot.mode=charger"))
			return 1;
		token = strtok(NULL, " \n");
	}
	return 0;
}

static int open_console(void)
{
	int fd = open("/dev/tty0", O_WRONLY | O_NOCTTY | O_CLOEXEC);

	if (fd < 0)
		fd = open("/dev/console", O_WRONLY | O_NOCTTY | O_CLOEXEC);
	return fd;
}

static void console_write(int fd, const char *text)
{
	if (fd < 0)
		return;
	{
		ssize_t ignored = write(fd, text, strlen(text));
		(void)ignored;
	}
}

static void charger_poweroff(void)
{
	klog("6", "charger removed; powering off\n");
	sync();
	reboot(RB_POWER_OFF);
	syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2,
		LINUX_REBOOT_CMD_POWER_OFF, NULL);
	klog("3", "charger poweroff failed: %s\n", strerror(errno));
	for (;;)
		sleep(3600);
}

/*
 * Bootloader charger mode: stay in the initramfs, show a minimal charging
 * screen, and power off when the charger is removed.  We deliberately do not
 * mount the rootfs or start systemd/GNOME in this mode.
 */
static int charger_mode(void)
{
	const char *online_path =
		"/sys/class/power_supply/pm8150b-charger/online";
	const char *capacity_path =
		"/sys/class/power_supply/bq27z561-0/capacity";
	const char *status_path =
		"/sys/class/power_supply/bq27z561-0/status";
	int fd, online = 0, seen_online = 0, zero_ticks = 0, cap;
	unsigned int i;
	char status[64];
	char line[512];

	for (i = 0; i < 100; i++) {
		if (!access(online_path, R_OK) && !access(capacity_path, R_OK))
			break;
		usleep(100000);
	}
	if (i == 100) {
		klog("3", "charger mode: power_supply not ready; booting system\n");
		return -1;
	}

	for (i = 0; i < 50 && access("/dev/fb0", R_OK); i++)
		usleep(100000);

	write_text("/proc/sys/kernel/printk", "1 4 1 7\n");
	write_text("/sys/class/backlight/ktz8866-backlight/bl_power", "0\n");
	write_text("/sys/class/backlight/ktz8866-backlight/brightness", "628\n");
	/* Panel native orientation is portrait; keep the text console readable. */
	write_text("/sys/class/graphics/fbcon/rotate", "1\n");
	fd = open_console();
	klog("6", "entering charger mode\n");

	for (;;) {
		online = read_int(online_path, -1);
		if (online > 0) {
			seen_online = 1;
			zero_ticks = 0;
		} else if (online == 0) {
			zero_ticks++;
			/*
			 * VBUS/PD negotiation can take several seconds after the
			 * bootloader enters charger mode.  Wait before treating
			 * an initial online=0 as charger removal.
			 */
			if (!seen_online && zero_ticks < 10) {
				online = -1;
			} else if (seen_online && zero_ticks < 2) {
				online = -1;
			} else {
				console_write(fd, "\033[2J\033[H");
				console_write(fd,
					"Y700 charger removed.\r\n\r\nPowering off...\r\n");
				sleep(1);
				charger_poweroff();
			}
		} else {
			zero_ticks = 0;
		}

		cap = read_int(capacity_path, -1);
		if (read_text(status_path, status, sizeof(status)))
			strcpy(status, "Unknown");
		{
			char *nl = strchr(status, '\n');
			if (nl)
				*nl = '\0';
		}

		if (online > 0) {
			if (!strcmp(status, "Full") || cap >= 100) {
				snprintf(line, sizeof(line),
					 "Y700 CHARGER MODE\r\n\r\n"
					 "Battery: %d%% (%s)\r\n\r\n"
					 "Fully charged.\r\n"
					 "Unplug the charger to power off.\r\n",
					 cap, status);
			} else if (cap >= 0) {
				snprintf(line, sizeof(line),
					 "Y700 CHARGER MODE\r\n\r\n"
					 "Battery: %d%% (%s)\r\n\r\n"
					 "Charging...\r\n"
					 "Unplug the charger to power off.\r\n",
					 cap, status);
			} else {
				snprintf(line, sizeof(line),
					 "Y700 CHARGER MODE\r\n\r\n"
					 "Charging...\r\n"
					 "Unplug the charger to power off.\r\n");
			}
		} else {
			snprintf(line, sizeof(line),
				 "Y700 CHARGER MODE\r\n\r\n"
				 "Waiting for charger...\r\n");
		}
		console_write(fd, "\033[2J\033[H");
		console_write(fd, line);
		sleep(1);
	}
}

static const char *find_root(void)
{
	static const char *const candidates[] = {
		"/dev/sda18", "/dev/sdb18", "/dev/sdc18",
		"/dev/sdd18", "/dev/sde18", "/dev/sdf18",
	};
	struct stat st;
	size_t i;

	for (i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
		if (stat(candidates[i], &st) == 0 && S_ISBLK(st.st_mode))
			return candidates[i];
	}
	return NULL;
}

static int move_tree(const char *src, const char *dst)
{
	char path[128];

	snprintf(path, sizeof(path), "%s%s", NEWROOT, dst);
	if (make_dir(path))
		return -1;
	if (mount(src, path, NULL, MS_MOVE, NULL)) {
		klog("3", "move %s to %s failed: %s\n", src, path, strerror(errno));
		return -1;
	}
	return 0;
}

int main(void)
{
	const char *dev;
	char *const argv[] = { "/usr/lib/systemd/systemd", NULL };
	char *const envp[] = {
		"HOME=/",
		"TERM=linux",
		"PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin",
		NULL,
	};

	if (mount_pseudo()) {
		for (;;)
			sleep(3600);
	}

	if (is_charger_mode()) {
		charger_mode();
		klog("3", "charger mode returned; continuing normal boot\n");
	}

	for (;;) {
		int tries = 0;

		while (!(dev = find_root()) && tries++ < 100)
			usleep(100000);
		if (!dev) {
			klog("3", "root device /dev/sd?18 not found; retrying\n");
			sleep(2);
			continue;
		}

		klog("6", "mounting %s on %s\n", dev, NEWROOT);
		if (mount(dev, NEWROOT, "ext4", MS_NOATIME, NULL)) {
			klog("3", "mount %s failed: %s; retrying\n", dev,
			     strerror(errno));
			sleep(2);
			continue;
		}
		if (access(NEWROOT "/usr/lib/systemd/systemd", X_OK)) {
			klog("3", "%s has no executable /usr/lib/systemd/systemd; retrying\n",
			     dev);
			umount(NEWROOT);
			sleep(2);
			continue;
		}
		break;
	}

	if (move_tree("/dev", "/dev") || move_tree("/proc", "/proc") ||
	    move_tree("/sys", "/sys") || move_tree("/run", "/run")) {
		klog("3", "could not move pseudo filesystems into new root\n");
		for (;;)
			sleep(3600);
	}

	if (chdir(NEWROOT) || mount(".", "/", NULL, MS_MOVE, NULL) ||
	    chroot(".") || chdir("/")) {
		klog("3", "switch_root failed: %s\n", strerror(errno));
		for (;;)
			sleep(3600);
	}

	klog("6", "switching to systemd\n");
	execve(argv[0], argv, envp);
	klog("3", "exec %s failed: %s\n", argv[0], strerror(errno));
	for (;;)
		sleep(3600);
}
