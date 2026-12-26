/*
 * Prints the list of the windows and writes the image of the main screen in a
 * file: its argument, or /tmp/screen.raw. It waits 18 seconds first, so that
 * launchd can start it with an application and type-text.
 *
 * The file has the pixels only. The size, the bytes in a row and the format are
 * printed; from WindowServer -virtualonly it is 1280 x 1024, 5120 and BGRA.
 */
typedef unsigned int u32;
typedef unsigned long u64;

extern u32 CGMainDisplayID(void);
extern void *CGDisplayCreateImage(u32 display);
extern void *CGWindowListCopyWindowInfo(u32 option, u32 window);
extern u64 CGImageGetWidth(void *image), CGImageGetHeight(void *image);
extern u64 CGImageGetBytesPerRow(void *image), CGImageGetBitsPerPixel(void *image);
extern u32 CGImageGetBitmapInfo(void *image);
extern void *CGImageGetDataProvider(void *image), *CGDataProviderCopyData(void *provider);
extern long CFArrayGetCount(void *array), CFDataGetLength(void *data);
extern const unsigned char *CFDataGetBytePtr(void *data);
extern void CFShow(void *);
extern int snprintf(char *, u64, const char *, ...), open(const char *, int, ...), close(int);
extern long write(int, const void *, u64);
extern u64 strlen(const char *);
extern unsigned int sleep(unsigned int);
extern void exit(int) __attribute__((noreturn));

#define CREATE_TRUNCATE_WRITE	0x601

#define print(...) do {							\
	char line[300];							\
	snprintf(line, sizeof(line), __VA_ARGS__);			\
	write(1, line, strlen(line));					\
} while (0)

static void fail(const char *what)
{
	print("capture-ecran: %s\n", what);
	exit(1);
}

__attribute__((used)) static void run(long *stack)
{
	const char *name = stack[0] > 1 ? (const char *)stack[2] : "/tmp/screen.raw";
	void *windows, *image, *data;
	long done = 0, size;
	int file;

	sleep(18);
	print("main display 0x%x\n", CGMainDisplayID());
	windows = CGWindowListCopyWindowInfo(0, 0);
	print("%ld windows\n", windows ? CFArrayGetCount(windows) : 0L);
	if (windows)
		CFShow(windows);

	image = CGDisplayCreateImage(CGMainDisplayID());
	if (!image)
		fail("no image");
	data = CGDataProviderCopyData(CGImageGetDataProvider(image));
	if (!data)
		fail("no data in the image");
	size = CFDataGetLength(data);
	print("%s: %lu x %lu, %lu bytes in a row, %lu bits, format 0x%x, %ld bytes\n", name,
	      CGImageGetWidth(image), CGImageGetHeight(image), CGImageGetBytesPerRow(image),
	      CGImageGetBitsPerPixel(image), CGImageGetBitmapInfo(image), size);
	file = open(name, CREATE_TRUNCATE_WRITE, 0644);
	if (file < 0)
		fail("cannot create the file");
	while (done < size) {
		long count = write(file, CFDataGetBytePtr(data) + done, size - done);

		if (count <= 0)
			fail("cannot write the file");
		done += count;
	}
	close(file);
	exit(0);
}

__asm__(".globl start\nstart: xorl %ebp, %ebp\n\tmovq %rsp, %rdi\n\tandq $-16, %rsp\n\tcall _run\n");
