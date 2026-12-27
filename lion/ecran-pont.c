/*
 * Shows the virtual screen of WindowServer -virtualonly on the framebuffer of
 * Linux, and sends it the keyboard and the mouse of Linux.
 *
 * The image is read with CGDisplayCreateImage(), and the rows that changed are
 * written to /dev/fb0. The keys, clicks, moves and wheel are read from
 * /dev/input/event* and sent to the session with CGEventPost().
 *
 * The keyboard is a French one of Windows (AZERTY), with its dead keys. As the
 * Windows key does not leave Windows, the left Control key is Command: Ctrl+C
 * copies. The right Control key is Control, the left Alt key is Option.
 *
 * With an argument, it prints the cost of the images every 10 seconds.
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long u64;
typedef struct { double x, y; } point;

extern u32 CGMainDisplayID(void);
extern void *CGDisplayCreateImage(u32 display);
extern u64 CGImageGetWidth(void *image), CGImageGetHeight(void *image);
extern u64 CGImageGetBytesPerRow(void *image), CGImageGetBitsPerPixel(void *image);
extern void *CGImageGetDataProvider(void *image), *CGDataProviderCopyData(void *provider);
extern void CGImageRelease(void *image);
extern void *CGEventCreateKeyboardEvent(void *source, u16 key, u8 down);
extern void *CGEventCreateMouseEvent(void *source, u32 type, point where, u32 button);
extern void *CGEventCreateScrollWheelEvent(void *source, u32 unit, u32 wheels, int lines, ...);
extern void CGEventKeyboardSetUnicodeString(void *event, u64 length, const u16 *text);
extern void CGEventSetFlags(void *event, u64 flags);
extern void CGEventSetLocation(void *event, point where);
extern void CGEventSetIntegerValueField(void *event, u32 field, long value);
extern void CGEventPost(u32 tap, void *event);
extern void CFRelease(const void *);
extern long CFDataGetLength(void *data);
extern const u8 *CFDataGetBytePtr(void *data);

struct pollfd { int fd; short events, revents; };
struct timeval { long seconds; int microseconds; };
extern int snprintf(char *, u64, const char *, ...), open(const char *, int, ...), close(int);
extern int poll(struct pollfd *, u32, int), gettimeofday(struct timeval *, void *);
extern int memcmp(const void *, const void *, u64), *__error(void), usleep(u32);
extern long write(int, const void *, u64), read(int, void *, u64), pwrite(int, const void *, u64, long);
extern void *memcpy(void *, const void *, u64);
extern u64 strlen(const char *);
extern void exit(int) __attribute__((noreturn));

#define print(...) do {							\
	char line_[300];						\
	snprintf(line_, sizeof(line_), __VA_ARGS__);			\
	write(1, line_, strlen(line_));					\
} while (0)

#define O_WRONLY	1
#define O_NONBLOCK	4
#define POLLIN		1
#define SESSION_TAP	1

static double now(void)
{
	struct timeval time;

	gettimeofday(&time, 0);
	return time.seconds + time.microseconds / 1e6;
}

static void fail(const char *what)
{
	print("ecran-pont: %s: error %d\n", what, *__error());
	exit(1);
}

/* The screen */

#define WIDTH_MAX	1920
#define HEIGHT_MAX	1200

static u8 shown[WIDTH_MAX * HEIGHT_MAX * 4];
static long screen_width = 1280, screen_height = 1024;
static long fb_width, fb_height, fb_stride;
static int fb, first_image = 1;
static u32 images, changed_images;
static double time_capture, time_write;

/* Two numbers at most, as in "1280,1024" */
static void read_numbers(const char *path, long *first, long *second)
{
	char text[64];
	int file = open(path, 0);
	long size = file < 0 ? -1 : read(file, text, sizeof(text) - 1), i = 0;

	if (size <= 0)
		fail(path);
	close(file);
	text[size] = 0;
	for (*first = 0; text[i] >= '0' && text[i] <= '9'; i++)
		*first = *first * 10 + text[i] - '0';
	if (second && text[i] == ',')
		for (*second = 0, i++; text[i] >= '0' && text[i] <= '9'; i++)
			*second = *second * 10 + text[i] - '0';
}

static void open_screen(void)
{
	long bits;

	read_numbers("/sys/class/graphics/fb0/virtual_size", &fb_width, &fb_height);
	read_numbers("/sys/class/graphics/fb0/stride", &fb_stride, 0);
	read_numbers("/sys/class/graphics/fb0/bits_per_pixel", &bits, 0);
	print("ecran-pont: framebuffer %ld x %ld, %ld bytes in a row, %ld bits\n",
	      fb_width, fb_height, fb_stride, bits);
	if (bits != 32)
		fail("the framebuffer does not have 32 bits");
	fb = open("/dev/fb0", O_WRONLY);
	if (fb < 0)
		fail("open /dev/fb0");
}

/* Returns whether the image changed. */
static int show_screen(void)
{
	double start = now(), captured;
	void *image = CGDisplayCreateImage(CGMainDisplayID());
	void *data = image ? CGDataProviderCopyData(CGImageGetDataProvider(image)) : 0;
	long width, height, stride, row, first = -1, changed = 0;
	const u8 *pixels;

	if (!data) {
		if (image)
			CGImageRelease(image);
		return 0;
	}
	screen_width = CGImageGetWidth(image);
	screen_height = CGImageGetHeight(image);
	stride = CGImageGetBytesPerRow(image);
	pixels = CFDataGetBytePtr(data);
	captured = now();
	width = screen_width < fb_width ? screen_width : fb_width;
	height = screen_height < fb_height ? screen_height : fb_height;
	if (width > WIDTH_MAX)
		width = WIDTH_MAX;
	if (height > HEIGHT_MAX)
		height = HEIGHT_MAX;
	if (stride == fb_stride && width * 4 == stride) {
		/* The rows follow each other in both: write those that changed at once */
		for (row = 0; row <= height; row++) {
			int differs = row < height &&
				(first_image || memcmp(shown + row * stride, pixels + row * stride, stride));

			if (differs && first < 0) {
				first = row;
			} else if (!differs && first >= 0) {
				long size = (row - first) * stride;

				memcpy(shown + first * stride, pixels + first * stride, size);
				if (pwrite(fb, shown + first * stride, size, first * stride) != size)
					fail("write /dev/fb0");
				first = -1;
				changed = 1;
			}
		}
	} else {
		for (row = 0; row < height; row++) {
			u8 *old = shown + row * WIDTH_MAX * 4;

			if (!first_image && !memcmp(old, pixels + row * stride, width * 4))
				continue;
			memcpy(old, pixels + row * stride, width * 4);
			if (pwrite(fb, old, width * 4, row * fb_stride) != width * 4)
				fail("write /dev/fb0");
			changed = 1;
		}
	}
	if (first_image)
		print("ecran-pont: image %ld x %ld, %ld bytes in a row, %lu bits\n",
		      screen_width, screen_height, stride, CGImageGetBitsPerPixel(image));
	first_image = 0;
	CFRelease(data);
	CGImageRelease(image);
	images++;
	changed_images += changed;
	time_capture += captured - start;
	time_write += now() - captured;
	return changed;
}

/* The keyboard */

#define FLAG_CAPS	0x10000UL
#define FLAG_SHIFT	0x20000UL
#define FLAG_CONTROL	0x40000UL
#define FLAG_OPTION	0x80000UL
#define FLAG_COMMAND	0x100000UL
#define FLAG_KEYPAD	0x200000UL
#define FLAG_FUNCTION	0x800000UL

#define FIELD_CLICKS	1
#define FIELD_REPEAT	8

enum {	/* codes of the keys, in linux/input-event-codes.h */
	KEY_LEFTCTRL = 29, KEY_LEFTSHIFT = 42, KEY_RIGHTSHIFT = 54, KEY_LEFTALT = 56,
	KEY_CAPSLOCK = 58, KEY_102ND = 86, KEY_RIGHTCTRL = 97, KEY_RIGHTALT = 100,
	KEY_LEFTMETA = 125, KEY_RIGHTMETA = 126, KEYS = 256,
};

/* Alone, with Shift, with AltGr. A dead key has DEAD. */
#define DEAD	0x8000
static const u16 french[KEYS][3] = {
	[41] = { 0xb2 },
	[2] = { '&', '1' }, [3] = { 0xe9, '2', '~' | DEAD }, [4] = { '"', '3', '#' },
	[5] = { '\'', '4', '{' }, [6] = { '(', '5', '[' }, [7] = { '-', '6', '|' },
	[8] = { 0xe8, '7', '`' | DEAD }, [9] = { '_', '8', '\\' }, [10] = { 0xe7, '9', '^' },
	[11] = { 0xe0, '0', '@' }, [12] = { ')', 0xb0, ']' }, [13] = { '=', '+', '}' },
	[16] = { 'a', 'A' }, [17] = { 'z', 'Z' }, [18] = { 'e', 'E', 0x20ac }, [19] = { 'r', 'R' },
	[20] = { 't', 'T' }, [21] = { 'y', 'Y' }, [22] = { 'u', 'U' }, [23] = { 'i', 'I' },
	[24] = { 'o', 'O' }, [25] = { 'p', 'P' }, [26] = { '^' | DEAD, 0xa8 | DEAD },
	[27] = { '$', 0xa3, 0xa4 },
	[30] = { 'q', 'Q' }, [31] = { 's', 'S' }, [32] = { 'd', 'D' }, [33] = { 'f', 'F' },
	[34] = { 'g', 'G' }, [35] = { 'h', 'H' }, [36] = { 'j', 'J' }, [37] = { 'k', 'K' },
	[38] = { 'l', 'L' }, [39] = { 'm', 'M' }, [40] = { 0xf9, '%' }, [43] = { '*', 0xb5 },
	[86] = { '<', '>' }, [44] = { 'w', 'W' }, [45] = { 'x', 'X' }, [46] = { 'c', 'C' },
	[47] = { 'v', 'V' }, [48] = { 'b', 'B' }, [49] = { 'n', 'N' }, [50] = { ',', '?' },
	[51] = { ';', '.' }, [52] = { ':', '/' }, [53] = { '!', 0xa7 }, [57] = { ' ', ' ', ' ' },
};

/* The keypad, always with its digits: the character and the key of the Mac */
static const u8 keypad[KEYS][2] = {
	[55] = { '*', 67 }, [71] = { '7', 89 }, [72] = { '8', 91 }, [73] = { '9', 92 },
	[74] = { '-', 78 }, [75] = { '4', 86 }, [76] = { '5', 87 }, [77] = { '6', 88 },
	[78] = { '+', 69 }, [79] = { '1', 83 }, [80] = { '2', 84 }, [81] = { '3', 85 },
	[82] = { '0', 82 }, [83] = { '.', 65 }, [98] = { '/', 75 }, [96] = { '\r', 76 },
};

/* Keys without a character: the key of the Mac, plus one */
static const u8 special[KEYS] = {
	[1] = 53 + 1, [14] = 51 + 1, [15] = 48 + 1, [28] = 36 + 1,
	[59] = 122 + 1, [60] = 120 + 1, [61] = 99 + 1, [62] = 118 + 1, [63] = 96 + 1,
	[64] = 97 + 1, [65] = 98 + 1, [66] = 100 + 1, [67] = 101 + 1, [68] = 109 + 1,
	[87] = 103 + 1, [88] = 111 + 1,
	[102] = 115 + 1, [103] = 126 + 1, [104] = 116 + 1, [105] = 123 + 1, [106] = 124 + 1,
	[107] = 119 + 1, [108] = 125 + 1, [109] = 121 + 1, [111] = 117 + 1,
};

/* An accent, the letters that take it, and the results */
static const struct { u16 accent; const char *letters; u16 results[13]; } accents[] = {
	{ '^', "aeiouAEIOU", { 0xe2, 0xea, 0xee, 0xf4, 0xfb, 0xc2, 0xca, 0xce, 0xd4, 0xdb } },
	{ 0xa8, "aeiouyAEIOU", { 0xe4, 0xeb, 0xef, 0xf6, 0xfc, 0xff, 0xc4, 0xcb, 0xcf, 0xd6, 0xdc } },
	{ '`', "aeiouAEIOU", { 0xe0, 0xe8, 0xec, 0xf2, 0xf9, 0xc0, 0xc8, 0xcc, 0xd2, 0xd9 } },
	{ '~', "anoANO", { 0xe3, 0xf1, 0xf5, 0xc3, 0xd1, 0xd5 } },
};

static u8 held[KEYS];
static u16 sent_text[KEYS];	/* what the key gave when it went down */
static int caps;
static u16 dead;

/* The key of an American keyboard for a character: the shortcuts use it. */
static u16 mac_key(u16 c)
{
	static const char keys[] = "asdfhgzxcv\1bqweryt123465=97-80]ou[ip\1lj'k;\\,/nm.";

	if (c >= 'A' && c <= 'Z')
		c += 'a' - 'A';
	for (u16 i = 0; keys[i]; i++)
		if (keys[i] == c)
			return i;
	return c == ' ' ? 49 : 10;
}

/*
 * A shortcut: the Mac finds the character from the key. With a string of ours
 * AppKit no longer finds the key of the event. So Shift has to be as on the
 * American keyboard: held for ":", which is alone on a key of the French one.
 */
static u16 shortcut_key(u32 code, u64 *with)
{
	static const char shifted[] = "!1@2#3$4%5^6&7*8(9)0_-+={[}]|\\:;\"'<,>.?/";
	u16 text = french[code][0] & ~DEAD;

	if (text >= 'a' && text <= 'z')
		return mac_key(text);
	if ((*with & FLAG_SHIFT) && french[code][1])
		text = french[code][1] & ~DEAD;
	*with &= ~FLAG_SHIFT;
	for (u32 i = 0; shifted[i]; i += 2)
		if (shifted[i] == text) {
			*with |= FLAG_SHIFT;
			return mac_key(shifted[i + 1]);
		}
	return mac_key(text);
}

/* AltGr comes from Windows as left Control and right Alt */
static int command(void)
{
	return (held[KEY_LEFTCTRL] && !held[KEY_RIGHTALT]) || held[KEY_LEFTMETA] || held[KEY_RIGHTMETA];
}

static u64 flags(void)
{
	return (caps ? FLAG_CAPS : 0) | (command() ? FLAG_COMMAND : 0) |
		(held[KEY_LEFTSHIFT] || held[KEY_RIGHTSHIFT] ? FLAG_SHIFT : 0) |
		(held[KEY_RIGHTCTRL] ? FLAG_CONTROL : 0) | (held[KEY_LEFTALT] ? FLAG_OPTION : 0);
}

static void post_key(u16 key, int down, int repeat, u64 with, const u16 *text)
{
	void *event = CGEventCreateKeyboardEvent(0, key, down);

	if (!event)
		return;
	CGEventSetFlags(event, with);
	if (text)
		CGEventKeyboardSetUnicodeString(event, 1, text);
	if (repeat)
		CGEventSetIntegerValueField(event, FIELD_REPEAT, 1);
	CGEventPost(SESSION_TAP, event);
	CFRelease(event);
}

static void type(u16 text)
{
	post_key(mac_key(text), 1, 0, flags(), &text);
	post_key(mac_key(text), 0, 0, flags(), &text);
}

/* Returns the character to send, or 0 if the key waits for the next one. */
static u16 with_accent(u16 text)
{
	u16 accent = dead;

	if (text & DEAD) {
		dead = text & ~DEAD;
		if (accent) {
			type(accent);
			if (accent == dead)
				type(dead);
			dead = 0;
		}
		return 0;
	}
	dead = 0;
	if (!accent)
		return text;
	if (text == ' ')
		return accent;
	for (u32 i = 0; i < sizeof(accents) / sizeof(accents[0]); i++)
		for (u32 j = 0; accents[i].accent == accent && accents[i].letters[j]; j++)
			if (accents[i].letters[j] == text)
				return accents[i].results[j];
	type(accent);
	return text;
}

static void modifier(u32 code, int down)
{
	static u64 before;
	static const struct { u64 flag; u16 key; } keys[] = {
		{ FLAG_COMMAND, 55 }, { FLAG_SHIFT, 56 }, { FLAG_CAPS, 57 },
		{ FLAG_OPTION, 58 }, { FLAG_CONTROL, 59 },
	};
	u64 after;

	if (code == KEY_CAPSLOCK && down)
		caps = !caps;
	after = flags();
	for (u32 i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
		if ((before ^ after) & keys[i].flag)
			post_key(keys[i].key, !!(after & keys[i].flag), 0, after, 0);
	before = after;
}

static void key(u32 code, int value)
{
	int down = value != 0, shift, level;
	u16 text;

	if (code >= KEYS)
		return;
	held[code] = down;
	switch (code) {
	case KEY_LEFTCTRL: case KEY_RIGHTCTRL: case KEY_LEFTSHIFT: case KEY_RIGHTSHIFT:
	case KEY_LEFTALT: case KEY_RIGHTALT: case KEY_CAPSLOCK: case KEY_LEFTMETA:
	case KEY_RIGHTMETA:
		if (value != 2)
			modifier(code, down);
		return;
	}
	if (special[code]) {
		u16 mac = special[code] - 1;
		u64 with = flags();

		if (code >= 102 && code <= 111)
			with |= FLAG_FUNCTION | (mac >= 123 && mac <= 126 ? FLAG_KEYPAD : 0);
		if (down)
			dead = 0;
		post_key(mac, down, value == 2, with, 0);
		return;
	}
	if (keypad[code][0]) {
		text = keypad[code][0];
		post_key(keypad[code][1], down, value == 2, flags() | FLAG_KEYPAD, &text);
		return;
	}
	if (!french[code][0])
		return;
	if (command() || held[KEY_RIGHTCTRL] || held[KEY_LEFTALT]) {
		u64 with = flags();
		u16 mac = shortcut_key(code, &with);

		post_key(mac, down, value == 2, with, 0);
		return;
	}
	if (down) {
		/* Caps Lock of this keyboard is a lock of Shift, digits included */
		shift = held[KEY_LEFTSHIFT] || held[KEY_RIGHTSHIFT];
		if (caps && code != KEY_102ND)
			shift = !shift;
		level = held[KEY_RIGHTALT] ? 2 : shift;
		text = french[code][level];
		if (text)
			text = with_accent(text);
		sent_text[code] = text;
	}
	text = sent_text[code];
	if (text)
		post_key(mac_key(text), down, value == 2, flags(), &text);
}

/* The mouse */

enum { LEFT_DOWN = 1, LEFT_UP, RIGHT_DOWN, RIGHT_UP, MOVED, LEFT_DRAGGED, RIGHT_DRAGGED,
       OTHER_DOWN = 25, OTHER_UP, OTHER_DRAGGED };
#define BTN_LEFT	0x110
#define ABSOLUTE_MAX	32767
#define DOUBLE_CLICK	0.5

static point mouse;
static int buttons, moved, clicks;

static void post_mouse(u32 type, u32 button, int count)
{
	void *event = CGEventCreateMouseEvent(0, type, mouse, button);

	if (!event)
		return;
	CGEventSetFlags(event, flags());
	if (count)
		CGEventSetIntegerValueField(event, FIELD_CLICKS, count);
	CGEventPost(SESSION_TAP, event);
	CFRelease(event);
}

static void send_move(void)
{
	if (!moved)
		return;
	moved = 0;
	if (buttons & 1)
		post_mouse(LEFT_DRAGGED, 0, clicks);
	else if (buttons & 2)
		post_mouse(RIGHT_DRAGGED, 1, clicks);
	else if (buttons & 4)
		post_mouse(OTHER_DRAGGED, 2, clicks);
	else
		post_mouse(MOVED, 0, 0);
}

static void button(u32 number, int down)
{
	static double last;
	static point where;
	static u32 which;
	double time = now(), x = mouse.x - where.x, y = mouse.y - where.y;

	send_move();
	if (down) {
		if (number == which && time - last < DOUBLE_CLICK && x * x + y * y < 25)
			clicks++;
		else
			clicks = 1;
		last = time;
		where = mouse;
		which = number;
		buttons |= 1 << number;
	} else {
		buttons &= ~(1 << number);
	}
	post_mouse((number == 0 ? LEFT_DOWN : number == 1 ? RIGHT_DOWN : OTHER_DOWN) + !down,
		   number, clicks);
}

static void wheel(int vertical, int horizontal)
{
	void *event;

	send_move();
	event = CGEventCreateScrollWheelEvent(0, 1, 2, vertical * 3, horizontal * 3);
	if (!event)
		return;
	CGEventSetLocation(event, mouse);
	CGEventSetFlags(event, flags());
	CGEventPost(SESSION_TAP, event);
	CFRelease(event);
}

/* What Linux gives */

struct input_event { long seconds, microseconds; u16 type, code; int value; };
enum { EV_SYN, EV_KEY, EV_REL, EV_ABS };
enum { REL_HWHEEL = 6, REL_WHEEL = 8 };

static void input(const struct input_event *event)
{
	switch (event->type) {
	case EV_SYN:
		send_move();
		break;
	case EV_KEY:
		if (event->code >= BTN_LEFT && event->code < BTN_LEFT + 3)
			button(event->code - BTN_LEFT, event->value);
		else
			key(event->code, event->value);
		break;
	case EV_REL:
		if (event->code == REL_WHEEL)
			wheel(event->value, 0);
		else if (event->code == REL_HWHEEL)
			wheel(0, -event->value);
		break;
	case EV_ABS:
		if (event->code == 0)
			mouse.x = (double)event->value * (screen_width - 1) / ABSOLUTE_MAX;
		else if (event->code == 1)
			mouse.y = (double)event->value * (screen_height - 1) / ABSOLUTE_MAX;
		else
			break;
		moved = 1;
		break;
	}
}

#define DEVICES		16
#define PERIOD		0.1	/* between images when nothing happens */
#define PERIOD_INPUT	0.03	/* and just after a key or a move */

__attribute__((used)) static void run(long *stack)
{
	static struct pollfd devices[DEVICES];
	static struct input_event events[64];
	double next = 0, active = 0, report = now() + 10, time;
	u32 count = 0, i;

	open_screen();
	for (i = 0; i < DEVICES; i++) {
		char path[40];
		int file;

		snprintf(path, sizeof(path), "/dev/input/event%d", i);
		file = open(path, O_NONBLOCK);
		if (file < 0) {
			if (*__error() != 2)
				print("ecran-pont: open %s: error %d\n", path, *__error());
			continue;
		}
		devices[count].fd = file;
		devices[count++].events = POLLIN;
	}
	print("ecran-pont: %d input devices\n", count);
	for (;;) {
		int ready, wait = (int)((next - now()) * 1000) + 1;

		ready = poll(devices, count, wait > 0 ? wait : 0);
		if (ready < 0 && *__error() != 4)
			fail("poll");
		for (i = 0; ready > 0 && i < count; i++) {
			long size;

			if (!devices[i].revents)
				continue;
			while ((size = read(devices[i].fd, events, sizeof(events))) > 0)
				for (u32 j = 0; j < size / sizeof(events[0]); j++)
					input(&events[j]);
			if (size < 0 && *__error() != 35)
				fail("read /dev/input/event");
			active = now() + 0.5;
			if (next > now() + PERIOD_INPUT)
				next = now() + PERIOD_INPUT;
		}
		time = now();
		if (time >= next) {
			if (show_screen())
				active = now() + 0.5;
			next = now() + (now() < active ? PERIOD_INPUT : PERIOD);
		}
		if (stack[0] > 1 && time >= report) {
			print("ecran-pont: %u images, %u changed, %d us to capture, %d us to write\n",
			      images, changed_images, images ? (int)(time_capture * 1e6 / images) : 0,
			      images ? (int)(time_write * 1e6 / images) : 0);
			images = changed_images = 0;
			time_capture = time_write = 0;
			report = time + 10;
		}
	}
}

__asm__(".globl start\nstart: xorl %ebp, %ebp\n\tmovq %rsp, %rdi\n\tandq $-16, %rsp\n\tcall _run\n");
