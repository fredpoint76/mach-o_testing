/*
 * Types "Un" in the application in front, clicks at (409, 129), then types
 * "Bonjour". In the window that Smultron opens on a screen of 1280 x 1024, that
 * is the button "New": "Bonjour" must be alone in a second document.
 *
 * The events go to the session with CGEventPost(). They do not go through
 * IOHIDSystem, that WindowServer -virtualonly does not open.
 */
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long u64;
typedef struct { double x, y; } point;

enum { SESSION_TAP = 1 };
enum { LEFT_DOWN = 1, LEFT_UP = 2, MOVED = 5 };
#define FLAG_SHIFT	0x20000UL
#define KEY_SPACE	49

extern void *CGEventCreateKeyboardEvent(void *source, u16 key, unsigned char down);
extern void *CGEventCreateMouseEvent(void *source, u32 type, point where, u32 button);
extern void CGEventKeyboardSetUnicodeString(void *event, u64 length, const u16 *text);
extern void CGEventSetFlags(void *event, u64 flags);
extern void CGEventPost(u32 tap, void *event);
extern void CFRelease(const void *);
extern long write(int, const void *, u64);
extern unsigned int sleep(unsigned int);
extern int usleep(unsigned int);
extern void exit(int);

/* The letters in the order of the key codes, with a space where there is another key. */
static u16 key_of(char c)
{
	static const char keys[] = "asdfhgzxcv bqweryt123465=97-80]ou[ip lj'k;\\,/nm.";

	if (c >= 'A' && c <= 'Z')
		c += 'a' - 'A';
	for (u16 i = 0; c != ' ' && keys[i]; i++)
		if (keys[i] == c)
			return i;
	return KEY_SPACE;
}

static void post(void *event)
{
	if (!event) {
		write(1, "type-text: no event\n", 20);
		exit(1);
	}
	CGEventPost(SESSION_TAP, event);
	CFRelease(event);
	usleep(20000);
}

static void type(const char *text)
{
	for (; *text; text++) {
		u16 character = *text;

		for (int down = 1; down >= 0; down--) {
			void *event = CGEventCreateKeyboardEvent(0, key_of(*text), down);

			if (event) {
				CGEventSetFlags(event, *text >= 'A' && *text <= 'Z' ? FLAG_SHIFT : 0);
				CGEventKeyboardSetUnicodeString(event, 1, &character);
			}
			post(event);
		}
	}
}

static void click(double x, double y)
{
	static const u32 types[] = { MOVED, LEFT_DOWN, LEFT_UP };
	point where = { x, y };

	for (int i = 0; i < 3; i++) {
		post(CGEventCreateMouseEvent(0, types[i], where, 0));
		usleep(60000);
	}
}

__attribute__((used)) static void run(void)
{
	sleep(9);
	type("Un");
	sleep(1);
	click(409, 129);
	sleep(2);
	type("Bonjour");
	write(1, "type-text: done\n", 16);
	exit(0);
}

__asm__(".globl start\nstart: xorl %ebp, %ebp\n\tandq $-16, %rsp\n\tcall _run\n");
