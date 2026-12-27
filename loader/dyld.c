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
#elif defined(__aarch64__)
# define MAGIC		0xfeedfacf
# define HEADER_SIZE	32
# define PC_WORD	64
/* sp must be aligned to be used: the program gets its stack in x0 instead */
__asm__(".globl _start\n_start: mov x19, sp\n mov x0, x19\n and sp, x19, #-16\n"
	" bl start_c\n mov x1, x0\n add x0, x19, #8\n br x1\n");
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

#if defined(__aarch64__) && defined(DARWIN)
/* What the kernel must give as TASK_DYLD_INFO: elf2macho.py makes a section */
__attribute__((section("__all_image_info"))) static int all_image_info[10] = { 15 };

static void check_dyld_info(void)
{
	struct {
		unsigned bits, size, remote, local, voucher, id;
		unsigned ndr[2], flavor, count;		/* reply: status, count */
		unsigned info[5 + 8];
	} msg = { 0x1513, 40 };
	const unsigned *reply = (const unsigned *)&msg;

	msg.remote = sys7(-28, 0, 0, 0, 0, 0, 0, 0);
	msg.local = sys7(-26, 0, 0, 0, 0, 0, 0, 0);
	msg.id = 3405;
	msg.ndr[1] = 1;
	msg.flavor = 17;
	msg.count = 5;
	if (sys7(-31, (long)&msg, 3, 40, sizeof(msg), msg.local, 0, 0))
		fail("mach_msg");
	/* Not aligned on 8 bytes */
	if (reply[8] || reply[9] != 5 ||
	    (reply[10] | (ulong)reply[11] << 32) != (ulong)all_image_info ||
	    reply[12] != sizeof(all_image_info) || reply[13] || reply[14] != 1)
		fail("TASK_DYLD_INFO");
	put("dyld: list of libraries found\n");
}

/* Without the instructions, these hints do nothing */
static void check_pointers(unsigned subtype)
{
	int i, a = 0, b = 0, e = (subtype & 0xffffff) == 2;

	for (i = 0; i < 16; i++) {
		register ulong x17 __asm__("x17") = (ulong)&data + i;
		register ulong x16 __asm__("x16") = i;

		__asm__("hint #8" : "+r"(x17) : "r"(x16));	/* pacia1716 */
		a |= x17 != (ulong)&data + i;
		x17 = (ulong)&data + i;
		__asm__("hint #10" : "+r"(x17) : "r"(x16));	/* pacib1716 */
		b |= x17 != (ulong)&data + i;
	}
	put(a ? "dyld: key A signs\n" : "dyld: key A does nothing\n");
	put(b ? "dyld: key B signs\n" : "dyld: key B does nothing\n");
# ifdef ARM64E
	put("dyld: built for arm64e\n");
	if (!b || a != e)
		fail("pointer authentication");
	for (i = a = 0; i < 16; i++) {
		ulong x = (ulong)&data + i;

		__asm__(".arch armv8.3-a\n pacda %0, %1\n autda %0, %1\n"
			" pacdb %0, %1" : "+r"(x) : "r"((ulong)i));
		a |= x != (ulong)&data + i;
	}
	if (a != e)
		fail("authentication of data pointers");
# else
	put("dyld: built for arm64\n");
	if (a || b || e)
		fail("the CPU has pointer authentication");
# endif
}
#endif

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

#if defined(__aarch64__) && defined(DARWIN)
	check_dyld_info();
	check_pointers(h->sub);
#endif

#ifdef __x86_64__
	__asm__("lea _start(%%rip), %0" : "=r"(here));
#elif defined(__aarch64__)
	__asm__("adr %0, _start" : "=r"(here));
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
