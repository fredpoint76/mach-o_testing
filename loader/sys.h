/*
 * System calls of the test programs. They are the native ones of Linux, so that
 * the Mach-O loader can be tested alone, or those of Darwin with -DDARWIN, for
 * a kernel which translates them. Darwin returns a second value in edx or x1.
 */
typedef unsigned long ulong;

#if defined(__x86_64__)
static long sys3(long n, long a, long b, long c)
{
	long r;
	__asm__ volatile("syscall" : "=a"(r), "+d"(c) : "a"(n), "D"(a), "S"(b)
			 : "rcx", "r11", "memory", "cc");
	return r;
}
# ifdef DARWIN
#  define NR_write 0x2000004
#  define NR_exit 0x2000001
# else
#  define NR_write 1
#  define NR_exit 60
# endif
#elif defined(__i386__)
static long sys3(long n, long a, long b, long c)
{
	long r;
# ifdef DARWIN
	/* The arguments are on the stack, after a return address */
	__asm__ volatile("push %1\n push %4\n push %3\n push $0\n int $0x80\n"
			 " add $16, %%esp"
			 : "=a"(r), "+d"(c) : "a"(n), "r"(a), "r"(b)
			 : "ecx", "memory", "cc");
# else
	__asm__ volatile("int $0x80" : "=a"(r) : "a"(n), "b"(a), "c"(b), "d"(c)
			 : "memory");
# endif
	return r;
}
# define NR_write 4
# define NR_exit 1
#elif defined(__aarch64__) && defined(DARWIN)
static long sys7(long n, long a, long b, long c, long d, long e, long f, long g)
{
	register long x16 __asm__("x16") = n;
	register long x0 __asm__("x0") = a;
	register long x1 __asm__("x1") = b;
	register long x2 __asm__("x2") = c;
	register long x3 __asm__("x3") = d;
	register long x4 __asm__("x4") = e;
	register long x5 __asm__("x5") = f;
	register long x6 __asm__("x6") = g;
	__asm__ volatile("svc #0x80" : "+r"(x0), "+r"(x1) : "r"(x16), "r"(x2),
			 "r"(x3), "r"(x4), "r"(x5), "r"(x6) : "memory", "cc");
	return x0;
}
# define sys3(n, a, b, c) sys7(n, a, b, c, 0, 0, 0, 0)
# define NR_write 4
# define NR_exit 1
#elif defined(__aarch64__)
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
# define NR_write 64
# define NR_exit 93
#endif

static void put(const char *s)
{
	long n = 0;

	while (s[n])
		n++;
	sys3(NR_write, 1, (long)s, n);
}
