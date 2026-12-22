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
 * new root and execs systemd.  It never writes to block devices.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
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
