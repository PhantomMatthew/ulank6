/*
 * KGB (Kernel Geography Block) for the Nano Debugger.
 *
 * The KGB is a memory page that presents the target's landmarks to the host
 * side of the Nano Debugger.
 *
 * Being built into the kernel, NDB refers to the landmarks directly rather
 * than looking them up through kallsyms, so data symbols such as "modules",
 * total_forks and __bss_stop are found whatever CONFIG_KALLSYMS_ALL says.
 * The values published here are the ones of ndb 3.8 built into the
 * vmlinuz-6.12.69-jiuqi-1108 kernel, which the host side was validated
 * against; keep them unchanged without updating the host side.
 *
 * Author: GEDU Shanghai Lab (GSL)
 */

#include <linux/dcache.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/ktime.h>
#include <linux/list.h>
#include <linux/mm.h>
#include <linux/mm_types.h>
#include <linux/module.h>
#include <linux/percpu.h>
#include <linux/printk.h>
#include <linux/rcupdate.h>
#include <linux/sched.h>
#include <linux/sched/stat.h>
#include <linux/sysfs.h>
#include <linux/utsname.h>
#include <asm/fixmap.h>
#include <asm/io.h>
#include <asm/memory.h>
#include <asm/sections.h>
#include <asm/sysreg.h>

#include "dbgrdata.h"
#include "kgb.h"

/* The list of loadable modules (kernel/module/main.c). */
extern struct list_head modules;

/* Fake "vmlinux" module that heads the module list handed to the debugger. */
static struct module module_kernel;
static ndb_gate_t g_ndb;

/* The KGB.  Page aligned: ndb_init(1) maps its page through a fixmap slot. */
ndb_syspara_t ndb_syspara __page_aligned_data;

#define NDP_MARKER_A		0x20180821
#define NDP_MARKER_B		0x47454455	/* 'GEDU' */
#define IMAGE_FILE_MACHINE_ARM64	0xaa64	/* machine_type_, as in WinNT.h */

static LIST_HEAD(g_dbgrdatalist);
static dbgrdata64_t g_dbgrdataentry;	/* entry for the Nano Debugger */

/*
 * Write a 64-bit value to the SRAM scratch area that the debugger polls.
 * Needs the early fixmap, i.e. it works from ndb_init(1) on.
 */
void ndb_set_iram(int offset, u64 val)
{
	u64 __iomem *slot;

	set_fixmap_io(FIX_NDB_IRAM, RK_IRAM_BASE & PAGE_MASK);
	slot = (u64 __iomem *)(__fix_to_virt(FIX_NDB_IRAM) +
			       (RK_IRAM_BASE & ~PAGE_MASK) + offset);

	writeq(val, slot);
	pr_info("NDB sets IRAM+%d to %llx reads %llx\n", offset, val, readq(slot));
}

static void __init kgb_init_dbgrdata(void)
{
	INIT_LIST_HEAD(&g_dbgrdataentry.head.list);
	g_dbgrdataentry.Revision = ND_DBGRDATA_VERSION;

	list_add_tail(&g_dbgrdataentry.head.list, &g_dbgrdatalist);
}

static unsigned long kgb_kernel_base(void)
{
	return (unsigned long)_stext;
}

/* Text, rodata, data and BSS of the kernel image. */
static unsigned long kgb_kernel_length(void)
{
	return (unsigned long)__bss_stop - kgb_kernel_base();
}

/*
 * Point the tail of the fake module list at the first module that is not on
 * its way out.  A module is unlinked and freed right after its last notifier
 * call, so a pointer kept to it would dangle.
 */
static void kgb_sync_module_list(void)
{
	struct list_head *head = g_ndb.orig_module_list_head_;
	struct list_head *next = head->next;

	while (next != head &&
	       list_entry(next, struct module, list)->state > MODULE_STATE_COMING)
		next = next->next;

	module_kernel.list.next = next;
}

/* Build "vmlinux" followed by the loaded modules; the tail ends at "modules". */
static unsigned long kgb_module_head(void)
{
	module_kernel.state = MODULE_STATE_UNFORMED;
	module_kernel.mem[MOD_TEXT].base = (void *)kgb_kernel_base();
	module_kernel.mem[MOD_TEXT].size = kgb_kernel_length();
	strscpy(module_kernel.name, "vmlinux", sizeof(module_kernel.name));

	INIT_LIST_HEAD(&module_kernel.list);
	INIT_LIST_HEAD(&g_ndb.full_module_list_head_);

	g_ndb.full_module_list_head_.next = &module_kernel.list;
	module_kernel.list.prev = &g_ndb.full_module_list_head_;
	kgb_sync_module_list();

	return (unsigned long)&g_ndb.full_module_list_head_;
}

static void __init kgb_init_syspara(ptr_ndb_syspara_t psyspara)
{
	ndb_os_struct_sym *sym = &psyspara->kernelstructs_;

	g_ndb.orig_module_list_head_ = &modules;

	psyspara->ndp_markera_ = NDP_MARKER_A;
	psyspara->ndp_markerb_ = NDP_MARKER_B;
	psyspara->kgb_base_ = (uint64_t)psyspara;
	psyspara->kernel_base_ = kgb_kernel_base();
	psyspara->kernel_length_ = kgb_kernel_length();
	psyspara->module_list_head_orig_ = (uint64_t)g_ndb.orig_module_list_head_;
	psyspara->module_list_head_ = kgb_module_head();
	psyspara->process_list_head_ = (uint64_t)&init_task.tasks;
	psyspara->debugger_data_list_head_ = (uint64_t)&g_dbgrdatalist;
	psyspara->printk_buffer_addr_ = (uint64_t)log_buf_addr_get();
	psyspara->printk_buffer_length_ = log_buf_len_get();
	psyspara->percpu_offset_ = (uint64_t)__per_cpu_offset;
	psyspara->mailbox_base_ = 0;	/* set by kgb_set_mailbox() */
	psyspara->phys_base_ = 0;	/* x86 only */
	psyspara->init_uts_ns_ = (uint64_t)&init_uts_ns;
	psyspara->vvar_page_ = 0;	/* not published by ndb 3.8 */
	psyspara->entry_task_ = 0;	/* per-cpu on arm64; ndb 3.8 publishes 0 */

	/* Kernel major 6, ndb revision 1.1: the values of the 1108 kernel. */
	psyspara->ver_major = 6;
	psyspara->platform = NDB_PLATFORM_LINUX;
	psyspara->ver_minor = 1;
	psyspara->ver_revison = 1;
	psyspara->ver_distributor = 0;
	psyspara->uptime_ = ktime_get_mono_fast_ns();
	psyspara->total_forks_ = (uint32_t)total_forks;
	psyspara->nr_threads_ = (uint32_t)nr_threads;
	psyspara->total_cpu_ = (uint16_t)num_possible_cpus();
	psyspara->machine_type_ = IMAGE_FILE_MACHINE_ARM64;

	sym->vma_size_ = sizeof(struct vm_area_struct);
	sym->vma_file_ = offsetof(struct vm_area_struct, vm_file);
	sym->module_size_ = sizeof(struct module);
	sym->module_name_ = offsetof(struct module, name);
	sym->module_version_ = offsetof(struct module, version);
	sym->module_srcversion_ = offsetof(struct module, srcversion);
	sym->module_syms_ = offsetof(struct module, syms);
	sym->module_crcs_ = offsetof(struct module, crcs);
	sym->module_num_syms_ = offsetof(struct module, num_syms);
	sym->module_init_ = offsetof(struct module, init);
	/* 6.4: core_layout and init_layout were replaced by mem[] */
	sym->module_core_ = offsetof(struct module, mem);
	sym->module_list_ = offsetof(struct module, list);
	sym->module_core_size_ = offsetof(struct module, mem[MOD_TEXT].size);
	sym->module_init_size_ = offsetof(struct module, mem[MOD_INIT_TEXT].size);
	/* module_memory has no text size; ndb 3.8 publishes .size twice. */
	sym->module_core_text_size_ = offsetof(struct module, mem[MOD_TEXT].size);
	sym->module_init_text_size_ = offsetof(struct module, mem[MOD_INIT_TEXT].size);
	sym->module_args_ = offsetof(struct module, args);
#ifdef CONFIG_MODULE_UNLOAD
	sym->module_exit_ = offsetof(struct module, exit);
#else
	sym->module_exit_ = 0;
#endif
#ifdef CONFIG_KALLSYMS
	sym->module_sect_attrs_ = offsetof(struct module, sect_attrs);
#else
	sym->module_sect_attrs_ = 0;
#endif
	sym->module_attribute_size_ = sizeof(module_kernel.name); /* 0x38, as in ndb 3.8 */
	sym->attribute_group_size_ = sizeof(struct attribute_group);
	sym->pcpu_current_task_ = 0;	/* arm64 has no per-cpu current_task */

	sym->task_size = sizeof(struct task_struct);
	sym->task_state = offsetof(struct task_struct, __state);
	sym->task_stack = offsetof(struct task_struct, stack);
	sym->task_usage = offsetof(struct task_struct, usage);
	sym->task_flags = offsetof(struct task_struct, flags);
	sym->task_tasks = offsetof(struct task_struct, tasks);
	sym->task_pid = offsetof(struct task_struct, pid);
	sym->task_comm = offsetof(struct task_struct, comm);
	sym->task_mm = offsetof(struct task_struct, mm);
	sym->mm_size = sizeof(struct mm_struct);
	sym->task_real_parent = offsetof(struct task_struct, real_parent);
	sym->task_start_time = offsetof(struct task_struct, start_time);
	sym->task_fs = offsetof(struct task_struct, fs);
	sym->task_files = offsetof(struct task_struct, files);
	sym->task_thread = offsetof(struct task_struct, thread);
	sym->mm_pgd = offsetof(struct mm_struct, pgd);
	sym->ns_name = offsetof(struct uts_namespace, name);
	sym->utsname_size = sizeof(struct new_utsname);
	sym->file_path = offsetof(struct file, f_path);
	sym->path_dentry = offsetof(struct path, dentry);
	sym->dentry_d_name = offsetof(struct dentry, d_name);
	sym->dentry_d_iname = offsetof(struct dentry, d_iname);
	sym->task_active_mm = offsetof(struct task_struct, active_mm);
	sym->mm_mmap = 0;	/* mm_struct.mmap was removed in 6.1 */
	sym->dentry_size = sizeof(struct dentry);
	sym->qstr_size = sizeof(struct qstr);
	sym->qstr_name = offsetof(struct qstr, name);
	sym->vma_vm_flags = offsetof(struct vm_area_struct, vm_flags);

	pr_info("NDB: syspara is inited. Kernel base:%px length:%x module head:%px task head:%px\n",
		(void *)psyspara->kernel_base_, psyspara->kernel_length_,
		g_ndb.orig_module_list_head_, (void *)psyspara->process_list_head_);
}

/* Tell the debugger where the download mailbox is (NULL if there is none). */
void kgb_set_mailbox(const void *base)
{
	g_ndb.syspara_->mailbox_base_ = (uint64_t)base;
}

void kgb_list_process(void)
{
	struct task_struct *task, *thread;

	rcu_read_lock();
	for_each_process_thread(task, thread)
		pr_info("pid = %d, process name = %s\n", thread->pid, thread->comm);
	rcu_read_unlock();
}

void kgb_list_module(void)
{
	struct module *mod;

	pr_info("module %s @ %px\n", module_kernel.name, &module_kernel.list);

	/* Modules are freed only after a RCU grace period, like /proc/modules. */
	rcu_read_lock();
	list_for_each_entry_rcu(mod, g_ndb.orig_module_list_head_, list)
		pr_info("module %s @ %px\n", mod->name, &mod->list);
	rcu_read_unlock();
}

/* Summary of the KGB for /proc/ndb, in the text form of ndb 3.8. */
ssize_t kgb_message(char *buf, size_t size)
{
	ptr_ndb_syspara_t syspara = g_ndb.syspara_;
	ndb_os_struct_sym *sym = &syspara->kernelstructs_;

	return scnprintf(buf, size,
		"marker_=%x,%x kgb=%px kernel=%px\n"
		"module list=%px orig %px,process list_=%px\n"
		"vma_size_=%d,vma_file_=%d\n"
		"srcversion_=%d, syms_=%d\n"
		"crcs_=%d,num_syms_=%d\n"
		"module_init_=%d, module_list_=%d\n"
		"args_=%d, exit_=%d\n"
		"module_core_=%d, core_size_=%d\n"
		"core_text_size_=%d, init_size_=%d\n"
		"printk_buffer_addr_=%llx, printk_buffer_length_=%d\n"
		"total_cpu_=%d, machine_type_=%d, platform=%d\n",
		syspara->ndp_markera_, syspara->ndp_markerb_,
		(void *)syspara->kgb_base_, (void *)syspara->kernel_base_,
		(void *)syspara->module_list_head_,
		(void *)syspara->module_list_head_orig_,
		(void *)syspara->process_list_head_,
		sym->vma_size_, sym->vma_file_,
		sym->module_srcversion_, sym->module_syms_,
		sym->module_crcs_, sym->module_num_syms_,
		sym->module_init_, sym->module_list_,
		sym->module_args_, sym->module_exit_,
		sym->module_core_, sym->module_core_size_,
		sym->module_core_text_size_, sym->module_init_size_,
		syspara->printk_buffer_addr_, syspara->printk_buffer_length_,
		syspara->total_cpu_, syspara->machine_type_, syspara->platform);
}

static int kgb_on_module_event(struct notifier_block *self, unsigned long val,
			       void *data)
{
	kgb_sync_module_list();

	return NOTIFY_DONE;
}

static struct notifier_block kgb_module_nb = {
	.notifier_call = kgb_on_module_event,
};

static int __init kgb_plant(void)
{
	g_ndb.syspara_ = &ndb_syspara;

	/*
	 * Also park the KGB address in watchpoint register 0, so that a
	 * debugger attached at reset finds it before the SRAM pointer is up.
	 */
	write_sysreg_s(g_ndb.syspara_, SYS_DBGWVRn_EL1(0));

	kgb_init_dbgrdata();
	kgb_init_syspara(g_ndb.syspara_);

	pr_info("NDB: KGB is at %px\n", g_ndb.syspara_);

	return 0;
}

/*
 * Hand the KGB over: map its page at a fixed virtual address and store that
 * address in the SRAM slot.  The KGB is accessed through the alias from here
 * on, by the kernel and the debugger alike.
 */
static int __init kgb_publish(void)
{
	set_fixmap(FIX_NDB_SYS_PARA, sym_to_pfn(&ndb_syspara) << PAGE_SHIFT);

	g_ndb.syspara_ = (ptr_ndb_syspara_t)__fix_to_virt(FIX_NDB_SYS_PARA);
	g_ndb.syspara_->kgb_base_ = (uint64_t)g_ndb.syspara_;

	pr_info("NDB: KGB page %lx mapped to %px\n",
		sym_to_pfn(&ndb_syspara), g_ndb.syspara_);
	ndb_set_iram(IRAM_NDB_SYSPARA, g_ndb.syspara_->kgb_base_);

	return 0;
}

/*
 * level 0: called from start_kernel() before setup_arch().  Nothing but
 *	    statically allocated memory exists, so just fill in the KGB.
 * level 1: called from start_kernel() after setup_arch().  The fixmap is up,
 *	    so the KGB can be published to the debugger.
 * others:  late initcall.  Loadable modules are about to arrive.
 */
int __init kgb_init(int level)
{
	if (level == 0)
		return kgb_plant();

	if (level == 1)
		return kgb_publish();

	/* The number of possible CPUs may have changed since level 0. */
	g_ndb.syspara_->total_cpu_ = (uint16_t)num_possible_cpus();

	return register_module_notifier(&kgb_module_nb);
}

int kgb_exit(void)
{
	unregister_module_notifier(&kgb_module_nb);

	return 0;
}
