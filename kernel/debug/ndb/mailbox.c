/*
 * NDB mailbox: a buffer shared between the debugger's host side (NDSrv,
 * through /dev/ndbbox), the debugger itself and the kernel, used to download
 * files from the target.
 *
 * Author: GEDU Shanghai Lab (GSL)
 */

#include <linux/errno.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/printk.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <asm/io.h>

#include "mailbox.h"

#define NDM_BUF_SIZE	(1024 * 1024)

static ndb_mailbox_t *g_ptr_mailbox;

static int ndbox_open(struct inode *inode, struct file *file)
{
	struct mm_struct *mm = current->mm;

	pr_info("ndb: mailbox client %s (%d)\n", current->comm, current->pid);
	if (!mm)
		return 0;

	pr_info("code  section: [0x%lx   0x%lx]\n", mm->start_code, mm->end_code);
	pr_info("data  section: [0x%lx   0x%lx]\n", mm->start_data, mm->end_data);
	pr_info("brk   section: s: 0x%lx, c: 0x%lx\n", mm->start_brk, mm->brk);
	pr_info("mmap  section: s: 0x%lx\n", mm->mmap_base);
	pr_info("stack section: s: 0x%lx\n", mm->start_stack);
	pr_info("arg   section: [0x%lx   0x%lx]\n", mm->arg_start, mm->arg_end);
	pr_info("env   section: [0x%lx   0x%lx]\n", mm->env_start, mm->env_end);

	return 0;
}

static int ndbox_mmap(struct file *file, struct vm_area_struct *vma)
{
	/* The mailbox takes this many pages; nothing beyond it may be mapped. */
	unsigned long max_pgoff = NDM_BUF_SIZE >> PAGE_SHIFT;
	unsigned long size = vma->vm_end - vma->vm_start;
	unsigned long pfn;
	int ret;

	if (!g_ptr_mailbox || vma->vm_pgoff >= max_pgoff ||
	    size > (max_pgoff - vma->vm_pgoff) << PAGE_SHIFT)
		return -EINVAL;

	pfn = virt_to_phys(g_ptr_mailbox) >> PAGE_SHIFT;
	ret = remap_pfn_range(vma, vma->vm_start, pfn + vma->vm_pgoff, size,
			      vma->vm_page_prot);
	if (ret)
		pr_err("ndb: remap_pfn_range failed at [0x%lx 0x%lx]\n",
		       vma->vm_start, vma->vm_end);
	else
		pr_info("ndb: mailbox 0x%lx mapped to 0x%lx, size 0x%lx\n",
			(pfn + vma->vm_pgoff) << PAGE_SHIFT, vma->vm_start, size);

	return ret;
}

static const struct file_operations ndbox_fops = {
	.owner = THIS_MODULE,
	.open = ndbox_open,
	.mmap = ndbox_mmap,
};

static struct miscdevice ndbox_misc = {
	.minor = MISC_DYNAMIC_MINOR,
	.name = "ndbbox",
	.fops = &ndbox_fops,
	.mode = 0600,
};

int ndm_init(void)
{
	int ret;

	g_ptr_mailbox = kzalloc(NDM_BUF_SIZE, GFP_KERNEL | __GFP_NOWARN);
	if (!g_ptr_mailbox)
		return -ENOMEM;

	pr_info("NDB: mailbox is created at %px\n", g_ptr_mailbox);

	ret = misc_register(&ndbox_misc);
	if (ret) {
		pr_err("ndb: failed to register the mailbox device (%d)\n", ret);
		kfree(g_ptr_mailbox);
		g_ptr_mailbox = NULL;
	}

	return ret;
}

/*
 * Only for a teardown that never happens with NDB built in: a process that
 * still has the mailbox mapped would be left with freed kernel memory.
 */
void ndm_exit(void)
{
	if (!g_ptr_mailbox)
		return;

	misc_deregister(&ndbox_misc);
	kfree(g_ptr_mailbox);
	g_ptr_mailbox = NULL;
}

void *ndm_base(void)
{
	return g_ptr_mailbox;
}

/* Ask the debugger's host side for a file: it answers through the mailbox. */
void ndm_set(const char *file_name)
{
	if (!g_ptr_mailbox)
		return;

	strscpy(g_ptr_mailbox->file_para_.full_path, file_name, NM_MAX_FILE_PATH);
	g_ptr_mailbox->task_type_ = nt_readfile;
	g_ptr_mailbox->state_ = nm_request;

	pr_info("NDB: mailbox request for %s\n", file_name);
}
