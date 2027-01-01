/*
 * display PROGRAM [ARGUMENT]...: run PROGRAM, and share the virtual screen of the
 * window server with display-linux, through two files:
 *
 *   image   struct header, then the pixels
 *   events  a pipe of struct event, from the mouse and the keyboard
 */
#include "common.h"
#include "display.h"

extern int pthread_create(void **, void *, void *(*)(void *), void *);

/* Types of events of CoreGraphics */
enum {
	LEFT_DOWN = 1, LEFT_UP, RIGHT_DOWN, RIGHT_UP, MOVED, LEFT_DRAGGED, RIGHT_DRAGGED,
	OTHER_DOWN = 25, OTHER_UP, OTHER_DRAGGED,
};
#define FIELD_CLICKS		1
#define FIELD_KEY_REPEAT	8
/* Events start at the session: without a real screen, nothing reads those of the hardware */
#define AT_SESSION		1
#define KEY_CAPS_LOCK		57
#define FLAG_CAPS_LOCK		0x10000
#define FLAG_ALWAYS		0x100
#define DOUBLE_CLICK		0.5	/* In seconds */

/* Both the kind of the key, and which one of the two */
static const struct { int key; ul flags; } modifiers[] = {
	{ 56, 0x20002 }, { 60, 0x20004 },	/* Shift */
	{ 59, 0x40001 }, { 62, 0x42000 },	/* Control */
	{ 58, 0x80020 }, { 61, 0x80040 },	/* Option */
	{ 55, 0x100008 }, { 54, 0x100010 },	/* Command */
};

static struct {
	int x, y, pressed[3];
	int clicks, click_x, click_y;
	double click_time;
	ul flags;
} input;

static double now(void)
{
	return CALL(double, "CFAbsoluteTimeGetCurrent", void)();
}

static void release(void *object)
{
	CALL(void, "CFRelease", void *)(object);
}

static void post(void *event)
{
	if (!event)
		return;
	CALL(void, "SLEventPost", u32, void *)(AT_SESSION, event);
	release(event);
}

static void *mouse_event(int type, int button)
{
	return CALL(void *, "SLEventCreateMouseEvent", void *, u32, struct point, u32)
		(0, type, (struct point){ input.x, input.y }, button);
}

static void set_field(void *event, int field, long value)
{
	CALL(void, "SLEventSetIntegerValueField", void *, u32, long)(event, field, value);
}

static void move(const struct event *event)
{
	input.x = event->x;
	input.y = event->y;
	if (input.pressed[0])
		post(mouse_event(LEFT_DRAGGED, 0));
	else if (input.pressed[1])
		post(mouse_event(RIGHT_DRAGGED, 1));
	else if (input.pressed[2])
		post(mouse_event(OTHER_DRAGGED, 2));
	else
		post(mouse_event(MOVED, 0));
}

static int is_near(int a, int b)
{
	return a - b < 5 && b - a < 5;
}

static void button(int button, int down)
{
	static const int types[3][2] = {
		{ LEFT_UP, LEFT_DOWN }, { RIGHT_UP, RIGHT_DOWN }, { OTHER_UP, OTHER_DOWN },
	};
	double time = now();
	void *event;

	if (button < 0 || button > 2)
		return;
	input.pressed[button] = down;
	if (down) {
		if (time - input.click_time < DOUBLE_CLICK && is_near(input.x, input.click_x) &&
		    is_near(input.y, input.click_y))
			input.clicks++;
		else
			input.clicks = 1;
		input.click_time = time;
		input.click_x = input.x;
		input.click_y = input.y;
	}
	event = mouse_event(types[button][!!down], button);
	set_field(event, FIELD_CLICKS, input.clicks);
	post(event);
}

/* state: 0 up, 1 down, 2 repeated */
static void key(int code, int state)
{
	void *event;

	for (int i = 0; i < 8; i++) {
		if (modifiers[i].key != code)
			continue;
		if (state)
			input.flags |= modifiers[i].flags;
		else
			input.flags &= ~modifiers[i].flags;
	}
	if (code == KEY_CAPS_LOCK && state == 1)
		input.flags ^= FLAG_CAPS_LOCK;

	event = CALL(void *, "SLEventCreateKeyboardEvent", void *, u16, int)(0, code, !!state);
	CALL(void, "SLEventSetFlags", void *, ul)(event, input.flags | FLAG_ALWAYS);
	if (state == 2)
		set_field(event, FIELD_KEY_REPEAT, 1);
	post(event);
}

static void *read_events(void *unused)
{
	struct event event;
	int fd;

	while ((fd = open(DISPLAY_EVENTS, 0)) < 0)
		usleep(100000);
	while (read(fd, &event, sizeof(event)) == sizeof(event)) {
		switch (event.type) {
		case EVENT_MOVE:
			move(&event);
			break;
		case EVENT_BUTTON:
			button(event.code, event.value);
			break;
		case EVENT_KEY:
			key(event.code, event.value);
			break;
		case EVENT_WHEEL:
			post(CALL(void *, "SLEventCreateScrollWheelEvent2", void *, u32, u32, int,
				  int, int)(0, 1, 1, event.value, 0, 0));
			break;
		}
	}
	return 0;
}

int main(int argc, char **argv)
{
	static u8 pixels[DISPLAY_SIZE];
	struct rect all = { 0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT };
	struct header *header;
	void *context, *thread;
	int fd, pid, status, count;
	u32 screen = 0;

	if (argc < 2)
		return 2;
	mkdir(DISPLAY_DIR, 0755);
	fd = open(DISPLAY_IMAGE, O_RDWR | O_CREAT, 0644);
	ftruncate(fd, DISPLAY_OFFSET + DISPLAY_SIZE);
	header = mmap(0, DISPLAY_OFFSET + DISPLAY_SIZE, PROT_RW, MAP_SHARED, fd, 0);
	if (header == MAP_FAILED) {
		say("display: no %s\n", DISPLAY_IMAGE);
		return 1;
	}

	dlopen(SKYLIGHT, RTLD_NOW_GLOBAL);
	CALL(int, "SLSMainConnectionID", void)();
	CALL(int, "SLSGetActiveDisplayList", u32, u32 *, int *)(1, &screen, &count);
	/* Without alpha, and blue first: as /dev/fb0 */
	context = CALL(void *, "CGBitmapContextCreate", void *, ul, ul, ul, ul, void *, u32)
		(pixels, DISPLAY_WIDTH, DISPLAY_HEIGHT, 8, DISPLAY_WIDTH * 4,
		 CALL(void *, "CGColorSpaceCreateDeviceRGB", void)(), 2 | 2 << 12);

	pthread_create(&thread, 0, read_events, 0);
	pid = fork();
	if (!pid) {
		execv(argv[1], argv + 1);
		say("display: can not run %s\n", argv[1]);
		_exit(127);
	}

	while (waitpid(pid, &status, WNOHANG) != pid) {
		void *pool = CALL(void *, "objc_autoreleasePoolPush", void)();
		void *image = CALL(void *, "CGDisplayCreateImage", u32)(screen);

		if (image) {
			CALL(void, "CGContextDrawImage", void *, struct rect, void *)
				(context, all, image);
			release(image);
			if (!header->serial || memcmp(header->pixels, pixels, sizeof(pixels))) {
				memcpy(header->pixels, pixels, sizeof(pixels));
				__atomic_add_fetch(&header->serial, 1, __ATOMIC_RELEASE);
			}
		}
		CALL(void, "objc_autoreleasePoolPop", void *)(pool);
		usleep(20000);
	}
	say("display: %s ended, status %x\n", argv[1], status);
	return status >> 8;
}
