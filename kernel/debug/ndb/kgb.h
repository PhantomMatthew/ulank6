/*
 * KGB (Kernel Geography Block) for the Nano Debugger.
 *
 * The KGB is a memory page that presents the target's landmarks to the host
 * side of the Nano Debugger.
 *
 * Author: GEDU Shanghai Lab (GSL)
 */

#ifndef __NDB_KGB_H__
#define __NDB_KGB_H__

#include <linux/list.h>
#include <linux/types.h>

#define NDB_PLATFORM_LINUX	3
#define NM_MAX_FILE_PATH	260

/*
 * The layout of this table is part of the debugger interface: it is the one
 * of ndb 3.8 built into the vmlinuz-6.12.69-jiuqi-1108 kernel.
 */
typedef struct ndb_os_struct_sym_tag {
	short vma_size_;
	short vma_file_;		/* file field in VMA struct */
	short module_size_;
	short module_name_;
	short module_version_;
	short module_srcversion_;
	short module_syms_;
	short module_crcs_;
	short module_num_syms_;
	short module_init_;
	short module_core_;
	short module_list_;
	short module_core_size_;
	short module_init_size_;
	short module_core_text_size_;
	short module_init_text_size_;
	short module_args_;
	short module_exit_;
	short module_sect_attrs_;
	short module_attribute_size_;
	short attribute_group_size_;
	uint32_t pcpu_current_task_;

	short task_size;			/* size of task_struct */
	short task_state;		/* offset of .state */
	short task_stack;		/* offset of .stack */
	short task_usage;		/* offset of .usage */
	short task_flags;		/* offset of .flags */
	short task_tasks;		/* offset of .tasks, the list struct */
	short task_pid;			/* offset of .pid */
	short task_comm;		/* offset of .comm, the name of the process */
	short task_mm;			/* struct mm_struct *mm */
	short mm_size;			/* sizeof(mm_struct) */
	short task_real_parent;
	short task_start_time;
	short task_fs;
	short task_files;
	short task_thread;
	short mm_pgd;
	short ns_name;
	short utsname_size;
	short file_path;
	short path_dentry;
	short dentry_d_name;
	short dentry_d_iname;		/* inlined short name of the dentry */
	short task_active_mm;
	short mm_mmap;
	short dentry_size;
	short qstr_size;
	short qstr_name;
	short vma_vm_flags;
} ndb_os_struct_sym, *ptr_ndb_sys_struct_sym;

/* Same here: the fields and their order are what the debugger parses. */
typedef struct ndb_syspara {
	uint32_t ndp_markera_;		/* marker to identify the data structure in memory space */
	uint32_t ndp_markerb_;		/* marker to identify the data structure in memory space */
	uint64_t kgb_base_;		/* kernel geo block */
	uint64_t kernel_base_;
	uint64_t module_list_head_;
	uint64_t module_list_head_orig_;	/* the original head address of Linux */
	uint64_t process_list_head_;
	uint64_t debugger_data_list_head_;
	uint64_t printk_buffer_addr_;	/* base address of the printk buffer */
	uint64_t percpu_offset_;
	uint64_t mailbox_base_;
	uint64_t phys_base_;
	uint64_t init_uts_ns_;
	uint64_t vvar_page_;
	uint64_t entry_task_;		/* __entry_task of arm64 */
	uint8_t ver_major;
	uint8_t platform;
	uint16_t ver_minor;
	uint16_t ver_revison;
	uint16_t ver_distributor;
	uint64_t uptime_;
	uint32_t total_forks_;		/* Handle normal Linux uptimes */
	uint32_t nr_threads_;		/* The idle threads do not count */
	uint64_t reserved[24];
	uint32_t printk_buffer_length_;
	uint32_t kernel_length_;
	uint16_t total_cpu_;
	uint16_t machine_type_;		/* the IMAGE_FILE_MACHINE_AMD64 etc in WinNT.h */
	ndb_os_struct_sym kernelstructs_;
} ndb_syspara_t, *ptr_ndb_syspara_t;

extern ndb_syspara_t ndb_syspara;

typedef struct ndb_gate {
	ndb_syspara_t *syspara_;			/* where the debugger finds the KGB */
	struct list_head full_module_list_head_;	/* head of the full module list including kernel itself */
	struct list_head *orig_module_list_head_;	/* original module list head */
} ndb_gate_t;

void kgb_list_process(void);
int kgb_init(int level);
int kgb_exit(void);
void kgb_list_module(void);
ssize_t kgb_message(char *buf, size_t size);
void kgb_set_mailbox(const void *base);
void ndb_set_iram(int offset, u64 val);

#define RK_IRAM_BASE		0xff090000
#define NDB_NOTE_OFFSET		0x10
/* Address of the ndb_syspara data structure, since ND3 in 2024-5 */
#define IRAM_NDB_SYSPARA	0x20

#endif /* __NDB_KGB_H__ */
