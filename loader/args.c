/*
 * Loader test: a freestanding program which prints what it was started with.
 *
 * It uses the native Linux system calls, so that the Mach-O loader can be
 * tested alone, without the translation of the Darwin system calls. It is
 * built as an ELF file, then converted by elf2macho.py.
 *
 * Exit status: 42 when all the checks are good.
 */
typedef unsigned long ulong;

static char bss[3 * 4096];		/* must read as zeroes */
static int data = 0x1234;		/* must come from the file */

#if defined(__x86_64__)
__asm__(".globl _start\n_start: mov %rsp, %rdi\n and $-16, %rsp\n call start_c\n");
static long sys3(long n, long a, long b, long c)
{
	long r;
	__asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c)
			 : "rcx", "r11", "memory");
	return r;
}
#define NR_write 1
#define NR_exit 60
#elif defined(__i386__)
__asm__(".globl _start\n_start: mov %esp, %eax\n and $-16, %esp\n"
	" sub $12, %esp\n push %eax\n call start_c\n");
static long sys3(long n, long a, long b, long c)
{
	long r;
	__asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "b"(a), "c"(b), "d"(c)
			 : "memory");
	return r;
}
#define NR_write 4
#define NR_exit 1
#elif defined(__aarch64__)
__asm__(".globl _start\n_start: mov x0, sp\n bl start_c\n");
static long sys3(long n, long a, long b, long c)
{
	register long x8 __asm__("x8") = n;
	register long x0 __asm__("x0") = a;
	register long x1 __asm__("x1") = b;
	register long x2 __asm__("x2") = c;
	__asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2)
			 : "memory");
	return x0;
}
#define NR_write 64
#define NR_exit 93
#endif

static void put(const char *s)
{
	long n = 0;

	while (s[n])
		n++;
	sys3(NR_write, 1, (long)s, n);
}

static void put_list(const char *name, char **list)
{
	for (; *list; list++) {
		put(name);
		put("=");
		put(*list);
		put("\n");
	}
}

void start_c(ulong *sp)
{
	ulong argc = sp[0], i;
	char **argv = (char **)&sp[1];
	char **envp = argv + argc + 1;
	char **apple = envp;
	int status = 42;

	while (*apple++)
		;
	if ((ulong)sp & 15) {
		put("FAIL: stack is not aligned\n");
		status = 1;
	}
	if (argv[argc]) {
		put("FAIL: argv is not terminated\n");
		status = 1;
	}
	for (i = 0; i < sizeof(bss); i++)
		if (bss[i]) {
			put("FAIL: bss is not zeroed\n");
			status = 1;
			break;
		}
	bss[sizeof(bss) - 1] = 1;
	if (data != 0x1234) {
		put("FAIL: bad data\n");
		status = 1;
	}
	put_list("argv", argv);
	put_list("envp", envp);
	put_list("apple", apple);
	sys3(NR_exit, status, 0, 0);
	for (;;)
		;
}
