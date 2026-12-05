/*
 * Nano Debugger data interface between NDE and NDI.
 *
 * Author: GEDU Shanghai Lab (GSL)
 */

#ifndef __NDB_DBGRDATA_H__
#define __NDB_DBGRDATA_H__

#include <linux/list.h>
#include <linux/types.h>

#define ND_DBGRDATA_VERSION	1
/* 0x340 while NDB was a module; 0x38 since it is built into the kernel */
#define DBGR_DATA_SIZE		0x38
#define NANO_DBGR_DATA_TAG	('NANO')

#pragma pack(1)
typedef struct _tag_dbgrdata_head64_t {
	struct list_head list;
	unsigned int tag;
	unsigned int size;
} dbgrdata_head64_t, *pdbgrdata_head64_t;
#pragma pack()

typedef struct _tag_dbgrdata64_t {
	dbgrdata_head64_t head;		/* 0x000, _DBGKD_DEBUG_DATA_HEADER64 */
	uint16_t Revision;		/* 0x018, version of this struct */
	uint16_t Reserved;
	uint32_t ReservedMore;
	uint64_t KernelBase;		/* 0x020, Uint8B */
	uint64_t KaslrOffset;		/* 0x028, Kernel Address Space Layout Randomization offset */
	uint64_t BuildLabString;	/* 0x030, linux_banner for Linux */
	char reserved[DBGR_DATA_SIZE - 0x30];
} dbgrdata64_t, *pdbgrdata64_t;

#endif /* __NDB_DBGRDATA_H__ */
