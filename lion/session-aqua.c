/*
 * session-aqua PROGRAM [ARGUMENT]...: run PROGRAM in an "Aqua" session of launchd.
 *
 * In Mac OS X, loginwindow makes this session. launchd starts an application for
 * another one, with LaunchServices, only if there is such a session. This program
 * makes it in the same way: a subset of the bootstrap port, that launchd then
 * initializes with launchctl. The session ends with this program.
 */
typedef unsigned int port;
extern port bootstrap_port, mach_task_self_;
extern int bootstrap_subset(port parent, port requestor, port *subset);
extern int task_set_special_port(port task, int which, port special);
extern void *_vprocmgr_init(const char *type);
extern int fork(void), execv(const char *, char *const *), waitpid(int, int *, int);
extern int snprintf(char *, unsigned long, const char *, ...);
extern long write(int, const void *, unsigned long);
extern void exit(int) __attribute__((noreturn));

#define TASK_BOOTSTRAP_PORT	4

int NXArgc;
char **NXArgv, **environ;
char *__progname = "session-aqua";

static void say(const char *what, int value)
{
	char text[100];

	write(2, text, snprintf(text, sizeof(text), "session-aqua: %s: %d\n", what, value));
}

void cmain(long *sp)
{
	int pid, status = 0, ret;
	port subset;

	NXArgc = (int)sp[0];
	NXArgv = (char **)(sp + 1);
	environ = NXArgv + NXArgc + 1;
	if (NXArgc < 2)
		exit(2);

	/* Without the session, the program can still run: only say what failed */
	ret = bootstrap_subset(bootstrap_port, mach_task_self_, &subset);
	if (ret) {
		say("bootstrap_subset", ret);
	} else {
		ret = task_set_special_port(mach_task_self_, TASK_BOOTSTRAP_PORT, subset);
		if (ret)
			say("task_set_special_port", ret);
		bootstrap_port = subset;
		if (_vprocmgr_init("Aqua"))
			say("_vprocmgr_init", 1);
	}

	pid = fork();
	if (!pid) {
		execv(NXArgv[1], NXArgv + 1);
		say("execv", 1);
		exit(127);
	}
	if (pid < 0)
		exit(1);
	while (waitpid(pid, &status, 0) < 0)
		;
	exit(status & 0x7f ? 128 + (status & 0x7f) : status >> 8 & 0xff);
}
__asm__(".globl start\nstart: xorl %ebp,%ebp\n movq %rsp,%rdi\n andq $-16,%rsp\n call _cmain\n hlt\n");
