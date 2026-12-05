/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _LINUX_NDB_H
#define _LINUX_NDB_H

/*
 * Nano Debugger beacon (kernel/debug/ndb). start_kernel() drives it through
 * two early levels before its late initcall runs; see kernel/debug/ndb/ndb.c.
 */
#ifdef CONFIG_NDB
int ndb_init(int level);
#else
static inline int ndb_init(int level)
{
	return 0;
}
#endif

#endif /* _LINUX_NDB_H */
