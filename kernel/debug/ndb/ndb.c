/*
 * NDB: the interface of the Nano Debug Beacon.
 *
 * NDB is the target-side agent of the Nano Debugger.  Please visit
 * http://nanocode.cn for more information.
 *
 * Author: GEDU Shanghai Lab (GSL)
 */

#include <linux/ctype.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/ndb.h>
#include <linux/printk.h>
#include <linux/proc_fs.h>
#include <linux/sched.h>
#include <linux/timer.h>
#include <linux/uaccess.h>
#include <asm/sysreg.h>

#include "kgb.h"
#include "mailbox.h"
#include "ndb.h"

#define NDB_VER_MAJOR	3
#define NDB_VER_MINOR	8

static struct proc_dir_entry *proc_ndb_entry;

/*
 * Trap into the external debugger.  The reason travels in x0 and the two
 * parameters in x1 and x2; whatever the debugger leaves in x0 is returned.
 * As in ndb 3.8, every reason traps with the same immediate.
 */
int ndb_breakin(int reason, long para1, long para2)
{
	register long x0 asm("x0") = reason;
	register long x1 asm("x1") = para1;
	register long x2 asm("x2") = para2;

	asm volatile("hlt %1" : "+r" (x0) : "I" (NDB_BRK_IMM_INIT), "r" (x1), "r" (x2));

	return x0;
}

static bool __init ndb_need_init_break(void)
{
	return read_sysreg_s(SYS_DBGWVRn_EL1(0)) == 0xBBBBCCCC;
}

static void ndb_test_percpu(void)
{
	unsigned int cpu;

	pr_info("Num online CPUs %u\n", num_online_cpus());
	for_each_online_cpu(cpu)
		pr_info("percpu offset %px for cpu %d\n",
			(void *)__per_cpu_offset[cpu], cpu);
}

static void ndb_test_current(void)
{
	struct task_struct *cur = current;

	pr_info("current %px\n", cur);
	pr_info("\tmm %px\n", cur->mm);
	pr_info("\tmm offset %zu\n", offsetof(struct task_struct, mm));
}

static ssize_t proc_ndb_read(struct file *file, char __user *buf, size_t count,
			     loff_t *ppos)
{
	ssize_t len, ret;
	char *msg;

	msg = kmalloc(PAGE_SIZE, GFP_KERNEL);
	if (!msg)
		return -ENOMEM;

	len = kgb_message(msg, PAGE_SIZE);
	ret = simple_read_from_buffer(buf, count, ppos, msg, len);
	kfree(msg);

	return ret;
}

/*
 * Read by a touchpad driver that has to keep its hands off the input device
 * for a while after a debug session; there is no such driver in this tree.
 */
bool yl_touchpad_skip;

static void tp_timer_handle(struct timer_list *t)
{
	yl_touchpad_skip = false;
	pr_info("touchpad enabled!\n");
}

static DEFINE_TIMER(tp_disable_timer, tp_timer_handle);

static void touchpad_disable(int seconds)
{
	yl_touchpad_skip = true;

	pr_info("touchpad disable countdown started, %ds!\n", seconds);
	mod_timer(&tp_disable_timer, jiffies + seconds * HZ);
}

static ssize_t proc_ndb_write(struct file *file, const char __user *buffer,
			      size_t count, loff_t *ppos)
{
	char cmd[100] = {};
	unsigned long val = 0;
	size_t len;
	char *arg;

	if (count < 1)
		return -EBADMSG;
	/* Keep room for the NUL terminator. */
	if (count > sizeof(cmd) - 1)
		return -EFBIG;
	if (copy_from_user(cmd, buffer, count))
		return -EFAULT;

	/* "echo lm > /proc/ndb" arrives with a trailing newline. */
	len = strnlen(cmd, sizeof(cmd));
	while (len > 0 && isspace((unsigned char)cmd[len - 1]))
		cmd[--len] = '\0';
	if (!len)
		return count;

	pr_info("ndb: command '%s'\n", cmd);

	/* "iram 0x20": the first word is the command, the rest its argument. */
	arg = strchr(cmd, ' ');
	if (arg) {
		*arg++ = '\0';
		if (kstrtoul(arg, 0, &val))
			val = 0;
	}

	if (!strncmp(cmd, "lm", 2)) {
		kgb_list_module();
	} else if (!strncmp(cmd, "ps", 2)) {
		kgb_list_process();
	} else if (!strncmp(cmd, "percpu", 6)) {
		ndb_test_percpu();
	} else if (!strncmp(cmd, "current", 7)) {
		ndb_test_current();
	} else if (!strncmp(cmd, "break", 5)) {
		pr_info("ndb: triggering break\n");
		ndb_breakin(NDB_BRK_IMM_MANUAL, 0, 1);
	} else if (!strncmp(cmd, "iram", 4)) {
		ndb_set_iram(NDB_NOTE_OFFSET, val);
	} else if (!strncmp(cmd, "tp_", 3)) {	/* checked before "tp" */
		touchpad_disable(3);
	} else if (!strncmp(cmd, "tp", 2)) {
		touchpad_disable(10);
	} else {
		/* Anything else is a file for the debugger to download. */
		ndm_set(cmd);
	}

	return count;
}

static const struct proc_ops proc_ndb_fops = {
	.proc_read = proc_ndb_read,
	.proc_write = proc_ndb_write,
};

/*
 * init_level 0: called from start_kernel() before setup_arch().  Static
 *		 allocations only.
 * init_level 1: called from start_kernel() after setup_arch().  The fixmap
 *		 is available, so the KGB is published to the debugger.
 * init_level 2: late initcall, before the first loadable module can arrive.
 */
int __init ndb_init(int init_level)
{
	int ret;

	pr_info("ndb %d.%d inits @L%d at %px\n", NDB_VER_MAJOR, NDB_VER_MINOR,
		init_level, ndb_init);
	yl_touchpad_skip = true;

	if (init_level == 0) {
		ret = kgb_init(0);
		if (ret)
			return ret;

		if (ndb_need_init_break())
			ndb_breakin(NDB_BRK_IMM_INIT, (long)linux_banner,
				    (long)&ndb_syspara);

		return 0;
	}

	if (init_level == 1)
		return kgb_init(1);

	ret = kgb_init(2);
	if (ret)
		return ret;

	/* The mailbox is optional: NDB works without file download. */
	ret = ndm_init();
	if (ret)
		pr_info("NDB: no mailbox (%d), file download is unavailable\n", ret);
	kgb_set_mailbox(ndm_base());

	proc_ndb_entry = proc_create("ndb", 0600, NULL, &proc_ndb_fops);
	if (!proc_ndb_entry)
		return -ENOMEM;

	return 0;
}

static int __init ndb_module_init(void)
{
	return ndb_init(2);
}

static void __exit ndb_exit(void)
{
	proc_remove(proc_ndb_entry);
	del_timer_sync(&tp_disable_timer);
	kgb_exit();
	ndm_exit();

	pr_info("NDB exits... Bye, GEDU friends\n");
}

module_init(ndb_module_init);
module_exit(ndb_exit);
MODULE_AUTHOR("GEDU Shanghai Lab(GSL)");
MODULE_DESCRIPTION("The beacon of Nano Debugger (NDB)");
MODULE_LICENSE("GPL");
