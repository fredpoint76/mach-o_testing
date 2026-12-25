/*
 * Loader test: a tiny replacement of the dynamic linker of Darwin.
 *
 * It checks what the kernel gives to dyld, then starts the program as dyld
 * does: through the LC_UNIXTHREAD command of the Mach-O header that it was
 * given. It links nothing. It must run at any address, so no relocation.
 *
 * Exit status: 43 when a check fails, else that of the program.
 */
#include "sys.h"

struct header { unsigned magic, cpu, sub, type, count, size, flags; };
struct command { unsigned cmd, size, flavor, words, state[]; };

#ifdef __x86_64__
# define MAGIC		0xfeedfacf
# define HEADER_SIZE	32
# define PC_WORD	32
__asm__(".globl _start\n_start: mov %rsp, %rbx\n mov %rsp, %rdi\n"
	" and $-16, %rsp\n call start_c\n lea 8(%rbx), %rsp\n jmp *%rax\n");
#else
# define MAGIC		0xfeedface
# define HEADER_SIZE	28
# define PC_WORD	10
__asm__(".globl _start\n_start: mov %esp, %ebx\n mov %esp, %eax\n"
	" and $-16, %esp\n sub $12, %esp\n push %eax\n call start_c\n"
	" lea 4(%ebx), %esp\n jmp *%eax\n");
#endif

static char bss[4096];			/* must read as zeroes */
static int data = 0x1234;		/* must come from the file */

static void fail(const char *why)
{
	put("FAIL: dyld: ");
	put(why);
	put("\n");
	sys3(NR_exit, 43, 0, 0);
}

ulong start_c(ulong *sp)
{
	const struct header *h = (const void *)sp[0];
	const char *p = (const char *)h + HEADER_SIZE;
	ulong here;
	unsigned i;

	if ((ulong)(sp + 1) & 15)
		fail("argc is not aligned");
	if (h->magic != MAGIC || h->type != 2)
		fail("no Mach-O header");
	for (i = 0; i < sizeof(bss); i++)
		if (bss[i])
			fail("bss is not zeroed");
	bss[0] = 1;
	if (data != 0x1234)
		fail("bad data");

#ifdef __x86_64__
	__asm__("lea _start(%%rip), %0" : "=r"(here));
#else
	__asm__("call 1f\n1: pop %0" : "=r"(here));
#endif
	put(here - DYLD_BASE < 0x100000 ? "dyld: at its address\n"
					: "dyld: moved\n");

	for (i = 0; i < h->count; i++) {
		const struct command *c = (const void *)p;

		if (c->cmd == 5)
			return *(const ulong *)&c->state[PC_WORD];
		p += c->size;
	}
	fail("no entry point");
	return 0;
}
