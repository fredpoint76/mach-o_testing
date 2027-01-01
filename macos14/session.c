/*
 * session PROGRAM [ARGUMENT]...: run PROGRAM in a session with a screen, as
 * loginwindow does. WindowServer refuses the others.
 */
#include "common.h"

struct auditinfo_addr {
	u32 uid, mask[2];
	struct { u32 port, type, address[4]; } terminal;
	int session;
	ul flags;
};

#define AU_ASSIGN_ASID		-1
#define AU_IPV4			4
#define SESSION_HAS_GRAPHICS	0x10
#define SESSION_HAS_TTY		0x20
#define SESSION_AUTHENTICATED	0x1000

int main(int argc, char **argv)
{
	struct auditinfo_addr info = {
		.terminal.type = AU_IPV4,
		.session = AU_ASSIGN_ASID,
		.flags = SESSION_HAS_GRAPHICS | SESSION_HAS_TTY | SESSION_AUTHENTICATED,
	};

	if (argc < 2)
		return 2;
	if (CALL(int, "setaudit_addr", void *, int)(&info, sizeof(info)))
		say("session: setaudit_addr: error %d\n", *__error());
	execv(argv[1], argv + 1);
	say("session: can not run %s\n", argv[1]);
	return 127;
}
