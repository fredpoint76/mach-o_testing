/*
 * with-stubs [NAME=VALUE]... PROGRAM [ARGUMENT]...: run PROGRAM with the library
 * that stands in for what a Mac has and the virtual machine does not. STUBS is
 * the library: programs of Apple, which are arm64e, need stubs-arm64e.dylib.
 */
#include "common.h"

int main(int argc, char **argv)
{
	char *stubs, *value;

	for (argv++; *argv && **argv != '/' && (value = strchr(*argv, '=')); argv++) {
		*value = 0;
		setenv(*argv, value + 1, 1);
	}
	if (!*argv)
		return 2;
	stubs = getenv("STUBS");
	setenv("DYLD_INSERT_LIBRARIES", stubs ? stubs : "/t/stubs.dylib", 1);
	execv(argv[0], argv);
	say("with-stubs: can not run %s\n", argv[0]);
	return 127;
}
