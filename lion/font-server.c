/*
 * Font server for Smultron. This is not fontd: the text of the fontd of Mac OS X 10.7
 * is encrypted, so it cannot run here. This program only calls the function that
 * fontd imports, in the libATSServer.dylib of 10.7, which is neither encrypted nor
 * modified. launchd starts it with the two ports of fontd.
 */
int ATSServerMain(int, char **);
void exit(int) __attribute__((noreturn));
int NXArgc; char **NXArgv, **environ; char *__progname = "font-server";
int cmain(long *sp)
{
	NXArgc = (int)sp[0]; NXArgv = (char **)(sp + 1); environ = NXArgv + NXArgc + 1;
	exit(ATSServerMain(NXArgc, NXArgv));
}
__asm__(".globl start\nstart: xorl %ebp,%ebp\n movq %rsp,%rdi\n andq $-16,%rsp\n call _cmain\n hlt\n");
