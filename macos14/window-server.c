/* The window server of macOS, without a graphics card: run it with -virtualonly */
#include "common.h"

int main(int argc, char **argv)
{
	int (*server)(int, char **);

	dlopen(SKYLIGHT, RTLD_NOW_GLOBAL);
	server = FIND("SLXServer");
	if (!server) {
		say("window-server: SkyLight has no SLXServer\n");
		return 1;
	}
	argv[0] = "WindowServer";
	return server(argc, argv);
}
