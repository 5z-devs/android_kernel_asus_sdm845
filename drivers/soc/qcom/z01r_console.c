// SPDX-License-Identifier: GPL-2.0-only
/*
 * Z01R console-to-/metadata writer.
 *
 * The Z01R resets silently a few seconds into a 4.19 boot: no panic, no oops
 * and no watchdog bark, so the only surviving record is the pstore console,
 * and any recovery boot that follows overwrites it.  This appends the printk
 * ring to a file on /metadata every Z01R_CONSOLE_PERIOD_MS and fsyncs it, so
 * the record is on flash before the reset lands and survives whatever boots
 * come after.
 *
 * Recovery does not mount /metadata in first stage ("First stage mount
 * skipped (recovery mode)") and the recovery binary may mount it read-only,
 * so the writer brings the mount up itself: it mounts the logdump partition
 * if /metadata is not a mount point and remounts it read-write if it is
 * read-only.  The partition is also shared with the ASUS boot logger, which
 * fills it to ENOSPC; on ENOSPC the writer drops those boot logs and retries
 * so its own record keeps growing.
 *
 * The periodic path is a delta: kmsg_dump_get_line() advances the iterator, so
 * each tick copies only the lines printed since the last one.  The iterator is
 * not advanced while the file cannot be opened, and is rewound to the tick's
 * starting position when a write fails, so nothing printed before the mount
 * is ready is lost.  The panic and reboot paths dump the whole ring, because
 * there the point is completeness.
 *
 * Diagnostic only.  CONFIG_Z01R_CONSOLE defaults to n.
 */

#include <linux/delay.h>
#include <linux/err.h>
#include <linux/fcntl.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kmsg_dump.h>
#include <linux/kthread.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/mount.h>
#include <linux/namei.h>
#include <linux/notifier.h>
#include <linux/reboot.h>
#include <linux/sched/debug.h>
#include <linux/sched.h>
#include <linux/types.h>
#include <linux/uaccess.h>
#include <linux/vmalloc.h>

#define Z01R_CONSOLE_DIR	"/metadata"
#define Z01R_CONSOLE_DEV	"/dev/block/by-name/logdump"
#define Z01R_CONSOLE_PATH	"/metadata/z01r-console.txt"
#define Z01R_CONSOLE_BUF_SIZE	(1024 * 1024)
#define Z01R_CONSOLE_LINE_SIZE	2048
#define Z01R_CONSOLE_MAX_SIZE	(8 * 1024 * 1024)

extern long do_unlinkat(int dfd, struct filename *name);
extern long do_mkdirat(int dfd, const char __user *pathname, umode_t mode);

static char *z01r_console_buf;
static char *z01r_console_dump_buf;
static struct file *z01r_console_file;
static struct task_struct *z01r_console_task;
static char z01r_console_path[64];
static bool z01r_console_recovery;
static bool z01r_console_dumped;
static DEFINE_MUTEX(z01r_console_lock);

/*
 * Delta iterator for the periodic path, rewound once at init and never again.
 * Private, so kmsg_dump() never touches its state.
 */
static struct kmsg_dumper z01r_console_iter;

/* Full-dump iterator for the reboot path.  Also private. */
static struct kmsg_dumper z01r_console_full_iter;

/*
 * The ASUS boot logger fills /metadata with these on every system boot; they
 * are stale by the time the writer needs room and are the only large files
 * there, so they are what gets dropped on ENOSPC.
 */
static const char * const z01r_console_stale_logs[] = {
	"/metadata/boot_log_full.txt",
	"/metadata/boot_log_kernel.txt",
	"/metadata/boot_log_crash.txt",
	"/metadata/boot_log_avc.txt",
};

static int z01r_console_do_mount(const char *dev, const char *dir,
				 const char *type, unsigned long flags)
{
	mm_segment_t old_fs;
	int ret;

	old_fs = get_fs();
	set_fs(KERNEL_DS);
	ret = do_mount(dev, (const char __user *)dir, type, flags, NULL);
	set_fs(old_fs);

	return ret;
}

static void z01r_console_mkdir(const char *dir)
{
	mm_segment_t old_fs;

	old_fs = get_fs();
	set_fs(KERNEL_DS);
	do_mkdirat(AT_FDCWD, (const char __user *)dir, 0755);
	set_fs(old_fs);
}

/*
 * Make /metadata a writable mount point: mount it if it is not mounted,
 * remount it read-write if it is mounted read-only.  Returns 0 when the
 * directory is a writable mount point afterwards.
 *
 * /metadata is not a mount point when the kthread first runs, so filp_open
 * would create the file in the rootfs directory and the later mount would
 * cover it with a (deleted) inode that accepts writes forever.  Ask the VFS
 * instead of guessing with a timer.
 */
static int z01r_console_ensure_mount(void)
{
	struct path path;
	bool mounted = false;
	bool ro = false;
	int ret;

	if (!kern_path(Z01R_CONSOLE_DIR, LOOKUP_FOLLOW, &path)) {
		mounted = (path.dentry == path.mnt->mnt_root);
		ro = sb_rdonly(path.mnt->mnt_sb);
		path_put(&path);
	} else {
		z01r_console_mkdir(Z01R_CONSOLE_DIR);
	}

	if (mounted && !ro)
		return 0;

	if (mounted) {
		ret = z01r_console_do_mount(Z01R_CONSOLE_DEV, Z01R_CONSOLE_DIR,
					    "ext4", MS_REMOUNT);
		if (!ret)
			pr_info("z01r-console: remounted %s rw\n",
				Z01R_CONSOLE_DIR);
		return ret;
	}

	ret = z01r_console_do_mount(Z01R_CONSOLE_DEV, Z01R_CONSOLE_DIR,
				    "ext4", 0);
	if (!ret)
		pr_info("z01r-console: mounted %s at %s\n",
			Z01R_CONSOLE_DEV, Z01R_CONSOLE_DIR);

	return ret;
}

static void z01r_console_free_space(void)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(z01r_console_stale_logs); i++) {
		struct filename *name;

		name = getname_kernel(z01r_console_stale_logs[i]);
		if (IS_ERR(name))
			continue;
		do_unlinkat(AT_FDCWD, name);
	}
}

static bool z01r_console_stale(void)
{
	struct path path;
	bool stale;

	if (!z01r_console_file)
		return false;

	if (kern_path(Z01R_CONSOLE_DIR, LOOKUP_FOLLOW, &path))
		return true;

	stale = (path.dentry != path.mnt->mnt_root) ||
		(path.mnt != z01r_console_file->f_path.mnt);
	path_put(&path);

	return stale;
}

static void z01r_console_close(void)
{
	if (z01r_console_file) {
		filp_close(z01r_console_file, NULL);
		z01r_console_file = NULL;
	}
}

static bool z01r_console_open(int flags)
{
	struct file *f;

	f = filp_open(z01r_console_path, flags, 0600);
	if (IS_ERR(f))
		return false;

	z01r_console_file = f;

	return true;
}

static int z01r_console_flush(const char *buf, size_t len)
{
	loff_t pos = 0;
	ssize_t ret;

	if (!z01r_console_file) {
		int rc = z01r_console_ensure_mount();

		if (rc)
			return rc;
		if (!z01r_console_open(O_WRONLY | O_CREAT | O_APPEND))
			return -EIO;
	}

	ret = kernel_write(z01r_console_file, buf, len, &pos);
	if (ret == -ENOSPC) {
		z01r_console_free_space();
		pos = 0;
		ret = kernel_write(z01r_console_file, buf, len, &pos);
	} else if (ret == -EROFS) {
		z01r_console_close();
		if (!z01r_console_ensure_mount() &&
		    z01r_console_open(O_WRONLY | O_CREAT | O_APPEND)) {
			pos = 0;
			ret = kernel_write(z01r_console_file, buf, len, &pos);
		}
	}
	if (ret < 0)
		goto err;

	{
		int rc = vfs_fsync(z01r_console_file, 0);

		if (rc) {
			z01r_console_close();
			return rc;
		}
	}

	if (i_size_read(file_inode(z01r_console_file)) > Z01R_CONSOLE_MAX_SIZE) {
		z01r_console_close();
		z01r_console_open(O_WRONLY | O_CREAT | O_TRUNC);
	}

	return 0;

err:
	z01r_console_close();

	return ret;
}

static void z01r_console_mark(u64 prev_ts, int prev_rc)
{
	char line[128];
	int n;

	n = scnprintf(line, sizeof(line),
		      "z01r-write ts=%llu prev_ts=%llu prev_rc=%d\n",
		      ktime_get_boottime_ns(), prev_ts, prev_rc);
	if (n > 0)
		z01r_console_flush(line, n);
}

static size_t z01r_console_collect(void)
{
	size_t used = 0;
	size_t len;

	while (used + Z01R_CONSOLE_LINE_SIZE <= Z01R_CONSOLE_BUF_SIZE) {
		if (!kmsg_dump_get_line(&z01r_console_iter, false,
					z01r_console_buf + used,
					Z01R_CONSOLE_LINE_SIZE, &len))
			break;
		if (!len)
			break;
		used += len;
	}

	return used;
}

static void z01r_console_dump_full(void)
{
	size_t len = 0;

	z01r_console_full_iter.active = true;
	kmsg_dump_rewind(&z01r_console_full_iter);
	if (kmsg_dump_get_buffer(&z01r_console_full_iter, false,
				 z01r_console_buf, Z01R_CONSOLE_BUF_SIZE,
				 &len) && len)
		z01r_console_flush(z01r_console_buf, len);
	z01r_console_full_iter.active = false;
}

static int z01r_console_thread(void *unused)
{
	u64 prev_ts = 0;
	int prev_rc = 0;
	size_t used;

	while (!kthread_should_stop()) {
		mutex_lock(&z01r_console_lock);
		if (z01r_console_stale())
			z01r_console_close();
		if (!z01r_console_file) {
			if (z01r_console_ensure_mount() ||
			    !z01r_console_open(O_WRONLY | O_CREAT | O_APPEND)) {
				mutex_unlock(&z01r_console_lock);
				usleep_range(CONFIG_Z01R_CONSOLE_PERIOD_MS * 1000,
					     CONFIG_Z01R_CONSOLE_PERIOD_MS * 1000 + 1000);
				continue;
			}
		}
		if (!z01r_console_recovery && !z01r_console_dumped &&
		    ktime_get_boottime_ns() > 120ULL * NSEC_PER_SEC) {
			z01r_console_dumped = true;
			pr_info("z01r-console: watchdog dump at %llus\n",
				ktime_get_boottime_ns() / NSEC_PER_SEC);
			show_state_filter(0);
		}
		{
			u64 saved_seq = z01r_console_iter.cur_seq;
			u32 saved_idx = z01r_console_iter.cur_idx;

			used = z01r_console_collect();
			if (used) {
				z01r_console_mark(prev_ts, prev_rc);
				prev_rc = z01r_console_flush(z01r_console_buf, used);
				if (prev_rc) {
					z01r_console_iter.cur_seq = saved_seq;
					z01r_console_iter.cur_idx = saved_idx;
				} else {
					prev_ts = ktime_get_boottime_ns();
				}
			}
		}
		mutex_unlock(&z01r_console_lock);

		usleep_range(CONFIG_Z01R_CONSOLE_PERIOD_MS * 1000,
			     CONFIG_Z01R_CONSOLE_PERIOD_MS * 1000 + 1000);
	}

	return 0;
}

static void z01r_console_dump(struct kmsg_dumper *dumper,
			      enum kmsg_dump_reason reason)
{
	size_t len = 0;

	/*
	 * kmsg_dump() runs on the reboot/panic path while the kthread may be
	 * in the middle of a flush on the same file; trylock so the dumper
	 * never races it and never sleeps in a panic context.
	 */
	if (!mutex_trylock(&z01r_console_lock))
		return;

	if (z01r_console_file &&
	    kmsg_dump_get_buffer(dumper, false, z01r_console_dump_buf,
				 Z01R_CONSOLE_BUF_SIZE, &len) && len)
		z01r_console_flush(z01r_console_dump_buf, len);

	mutex_unlock(&z01r_console_lock);
}

static struct kmsg_dumper z01r_console_dumper = {
	.dump = z01r_console_dump,
	.max_reason = KMSG_DUMP_POWEROFF,
};

static int z01r_console_reboot(struct notifier_block *nb,
			       unsigned long action, void *data)
{
	mutex_lock(&z01r_console_lock);
	z01r_console_dump_full();
	mutex_unlock(&z01r_console_lock);

	return NOTIFY_DONE;
}

static struct notifier_block z01r_console_reboot_nb = {
	.notifier_call = z01r_console_reboot,
};

static int __init z01r_console_init(void)
{
	int ret;

	z01r_console_buf = vmalloc(Z01R_CONSOLE_BUF_SIZE);
	z01r_console_dump_buf = vmalloc(Z01R_CONSOLE_BUF_SIZE);
	if (!z01r_console_buf || !z01r_console_dump_buf) {
		ret = -ENOMEM;
		goto err_free;
	}

	if (strstr(saved_command_line, "recovery_mode=Y")) {
		z01r_console_recovery = true;
		strlcpy(z01r_console_path, "/metadata/z01r-console-recovery.txt",
			sizeof(z01r_console_path));
	} else {
		strlcpy(z01r_console_path, "/metadata/z01r-console.txt",
			sizeof(z01r_console_path));
	}

	z01r_console_iter.active = true;
	kmsg_dump_rewind(&z01r_console_iter);

	ret = kmsg_dump_register(&z01r_console_dumper);
	if (ret)
		goto err_free;

	ret = register_reboot_notifier(&z01r_console_reboot_nb);
	if (ret)
		goto err_unregister;

	z01r_console_task = kthread_run(z01r_console_thread, NULL,
					"z01r-console");
	if (IS_ERR(z01r_console_task)) {
		ret = PTR_ERR(z01r_console_task);
		z01r_console_task = NULL;
		goto err_reboot;
	}

	pr_info("z01r-console: appending to %s every %d ms\n",
		z01r_console_path, CONFIG_Z01R_CONSOLE_PERIOD_MS);

	return 0;

err_reboot:
	unregister_reboot_notifier(&z01r_console_reboot_nb);
err_unregister:
	kmsg_dump_unregister(&z01r_console_dumper);
err_free:
	vfree(z01r_console_buf);
	vfree(z01r_console_dump_buf);
	z01r_console_buf = NULL;
	z01r_console_dump_buf = NULL;

	return ret;
}
subsys_initcall(z01r_console_init);

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("Z01R console to /metadata writer");
