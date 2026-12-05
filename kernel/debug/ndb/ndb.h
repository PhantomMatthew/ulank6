/*
 * NDB: the Nano Debug Beacon, by GEDU Tech.
 */

#ifndef __NDB_NDB_H__
#define __NDB_NDB_H__

/* 16-bit immediates for an NDB break-in, i.e. of the HLT instruction. */
#define NDB_BRK_IMM_INIT		0xE000
#define NDB_BRK_IMM_MOD_LOAD		0xE001
#define NDB_BRK_IMM_MOD_UNLD		0xE002
#define NDB_BRK_IMM_PROCESS_BORN	0xE003
#define NDB_BRK_IMM_PROCESS_EXIT	0xE004
#define NDB_BRK_IMM_THREAD_BORN		0xE005
#define NDB_BRK_IMM_THREAD_EXIT		0xE006
#define NDB_BRK_IMM_OOPS		0xE007
#define NDB_BRK_IMM_UNKOWN		0xE008
#define NDB_BRK_IMM_MANUAL		0xE009
#define NDB_BRK_IMM_BOOKED		0xE00A

int ndb_breakin(int reason, long para1, long para2);

/*
 * Set for a while by the "tp" and "tp_" commands of /proc/ndb.  A touchpad
 * driver that conflicts with the debugger reads it to stay off the device.
 */
extern bool yl_touchpad_skip;

#endif /* __NDB_NDB_H__ */
