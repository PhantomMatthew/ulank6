NDB (Nano Debug Beacon) for the Nano Debugger, rev 3.8
ARM64 Linux 6.12 (jiuqi), built into the kernel

NDB is the target-side agent of the Nano Debugger, developed by GEDU Lab. It
is built into the kernel: there is no loadable module any more. NDB provides
the following services to the Nano Debugger:
- Kernel geography information (the KGB) for kernel debugging
- Downloading kernel modules or other files through the kernel debug session
- Other miscellaneous tasks

Configuration:
    CONFIG_NDB=y       (arch/arm64/configs/yourland.config has it on)
NDB can only be built in and depends on ARM64, MODULES and PROC_FS.

What happens at boot:
    start_kernel()   ndb_init(0)   the KGB is filled in
                     ndb_init(1)   its address is published in SRAM at 0xff090020
    late initcall    ndb_init(2)   /proc/ndb and /dev/ndbbox are created

Check on the target (as root):
    dmesg | grep -i ndb          # KGB address and SRAM publication
    cat /proc/ndb                # KGB summary
    echo lm > /proc/ndb          # list modules (also: ps, percpu, current)
    echo break > /proc/ndb       # hlt #0xe000, needs halting debug enabled
    echo iram 0x1234 > /proc/ndb # store a 64-bit value in SRAM at 0xff090010
    echo /path/file > /proc/ndb  # ask the debugger's host side for a file

The address published to the debugger is the one in the "NDB sets IRAM+32 to
..." line of dmesg; it can also be given to the debugger by hand with
"!kgb 0x<address>".

/dev/ndbbox is the mailbox that NDSrv, the host side of the Nano Debugger,
maps to download files from the target. ndsrv.service in this directory runs
NDSrv from /opt/gedu/gdk.

Requirements:
NDB writes to SRAM at an RK3588 address and is only tested on the yourland
board. It exposes kernel internals to root. Please don't enable it when you
are not debugging.

Please find more information at:
http://nanocode.cn
http://advdbg.org/gdk

Contacts:
yinkui.zhang@nanocode.cn
zhiqiang.chunyu@nanocode.cn
