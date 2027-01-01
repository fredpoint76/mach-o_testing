/*
 * display-linux: the other half of display, a program of Linux. It shows the image
 * and the pointer on /dev/fb0, and sends what comes from /dev/input.
 */
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "display.h"

#define MAX_DEVICES	8
#define NO_KEY		-1

/* The keys of macOS, by those of Linux. The ones without a name follow each other. */
static const short keys[256] = {
	[0 ... 255] = NO_KEY,
	[KEY_ESC] = 53,
	[KEY_1] = 18, 19, 20, 21, 23, 22, 26, 28, 25, 29, 27, 24, 51, 48,
	[KEY_Q] = 12, 13, 14, 15, 17, 16, 32, 34, 31, 35, 33, 30, 36, 59,
	[KEY_A] = 0, 1, 2, 3, 5, 4, 38, 40, 37, 41, 39, 50, 56, 42,
	[KEY_Z] = 6, 7, 8, 9, 11, 45, 46, 43, 47, 44, 60, 67, 58, 49, 57,
	[KEY_F1] = 122, 120, 99, 118, 96, 97, 98, 100, 101, 109, 71,
	[KEY_KP7] = 89, 91, 92, 78, 86, 87, 88, 69, 83, 84, 85, 82, 65,
	[KEY_102ND] = 10,
	[KEY_F11] = 103, 111,
	[KEY_KPENTER] = 76, 62, 75,
	[KEY_RIGHTALT] = 61,
	[KEY_HOME] = 115, 126, 116, 123, 124, 119, 125, 121,
	[KEY_DELETE] = 117,
	[KEY_LEFTMETA] = 55, 54,
};

static const char *const arrow[] = {
	"X",
	"XX",
	"X.X",
	"X..X",
	"X...X",
	"X....X",
	"X.....X",
	"X......X",
	"X.......X",
	"X........X",
	"X.....XXXXX",
	"X..X..X",
	"X.X X..X",
	"XX  X..X",
	"X    X..X",
	"     X..X",
	"      XX",
};
#define ARROW_HEIGHT	((int)(sizeof(arrow) / sizeof(*arrow)))

static struct pollfd devices[MAX_DEVICES];
static struct input_absinfo axes[MAX_DEVICES][2];
static int nr_devices;
static int pointer[2] = { DISPLAY_WIDTH / 2, DISPLAY_HEIGHT / 2 };
static const int limits[2] = { DISPLAY_WIDTH, DISPLAY_HEIGHT };
static int moved, events;

static void open_devices(void)
{
	char path[40];

	for (int i = 0; i < MAX_DEVICES; i++) {
		int fd;

		snprintf(path, sizeof(path), "/dev/input/event%d", i);
		fd = open(path, O_RDONLY | O_NONBLOCK);
		if (fd < 0)
			continue;
		ioctl(fd, EVIOCGRAB, 1);
		ioctl(fd, EVIOCGABS(ABS_X), &axes[nr_devices][0]);
		ioctl(fd, EVIOCGABS(ABS_Y), &axes[nr_devices][1]);
		devices[nr_devices++] = (struct pollfd){ fd, POLLIN };
	}
}

static void send_event(struct event event)
{
	if (write(events, &event, sizeof(event)) != sizeof(event))
		perror("display-linux: " DISPLAY_EVENTS);
}

static void handle(const struct input_absinfo *axis, const struct input_event *in)
{
	if (in->type == EV_ABS && in->code <= ABS_Y) {
		if (axis[in->code].maximum)
			pointer[in->code] = (long)in->value * (limits[in->code] - 1) /
					    axis[in->code].maximum;
		moved = 1;
	} else if (in->type == EV_REL && in->code <= REL_Y) {
		int value = pointer[in->code] + in->value, max = limits[in->code] - 1;

		pointer[in->code] = value < 0 ? 0 : value > max ? max : value;
		moved = 1;
	} else if (in->type == EV_REL && in->code == REL_WHEEL) {
		send_event((struct event){ .type = EVENT_WHEEL, .value = in->value });
	}

	/* A click has to be where the pointer is now */
	if (moved && (in->type == EV_SYN || in->type == EV_KEY)) {
		send_event((struct event){ .type = EVENT_MOVE, .x = pointer[0], .y = pointer[1] });
		moved = 0;
	}
	if (in->type != EV_KEY)
		return;
	if (in->code == KEY_POWER)
		close(open(DISPLAY_POWER, O_WRONLY | O_CREAT, 0600));
	else if (in->code >= BTN_LEFT && in->code <= BTN_MIDDLE)
		send_event((struct event){ .type = EVENT_BUTTON, .code = in->code - BTN_LEFT,
					   .value = in->value });
	else if (in->code < 256 && keys[in->code] != NO_KEY)
		send_event((struct event){ .type = EVENT_KEY, .code = keys[in->code],
					   .value = in->value });
}

static const struct header *open_image(void)
{
	const struct header *header;
	struct stat stat;
	int fd = open(DISPLAY_IMAGE, O_RDONLY);

	if (fd < 0)
		return NULL;
	if (fstat(fd, &stat) || stat.st_size < DISPLAY_OFFSET + DISPLAY_SIZE) {
		close(fd);
		return NULL;
	}
	header = mmap(NULL, stat.st_size, PROT_READ, MAP_SHARED, fd, 0);
	close(fd);
	return header == MAP_FAILED ? NULL : header;
}

int main(void)
{
	unsigned int serial, shown = 0;
	const struct header *image = NULL;
	struct fb_var_screeninfo screen;
	struct fb_fix_screeninfo fixed;
	int width, height, fb, tty, old_x = -1, old_y = -1;
	unsigned char *pixels;

	for (int i = 0; i < 100 && (fb = open("/dev/fb0", O_RDWR)) < 0; i++)
		usleep(100000);
	if (fb < 0 || ioctl(fb, FBIOGET_VSCREENINFO, &screen) ||
	    ioctl(fb, FBIOGET_FSCREENINFO, &fixed) || screen.bits_per_pixel != 32) {
		printf("display-linux: no screen with 32 bits for each pixel\n");
		return 1;
	}
	width = screen.xres < DISPLAY_WIDTH ? screen.xres : DISPLAY_WIDTH;
	height = screen.yres < DISPLAY_HEIGHT ? screen.yres : DISPLAY_HEIGHT;
	pixels = mmap(NULL, fixed.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0);
	if (pixels == MAP_FAILED) {
		perror("display-linux: /dev/fb0");
		return 1;
	}
	/* No text of the console over the image */
	tty = open("/dev/tty0", O_RDWR);
	if (tty >= 0)
		ioctl(tty, KDSETMODE, KD_GRAPHICS);

	mkdir(DISPLAY_DIR, 0755);
	mkfifo(DISPLAY_EVENTS, 0600);
	events = open(DISPLAY_EVENTS, O_RDWR);
	open_devices();

	for (;;) {
		struct input_event in;

		poll(devices, nr_devices, 15);
		for (int i = 0; i < nr_devices; i++)
			while (read(devices[i].fd, &in, sizeof(in)) == sizeof(in))
				handle(axes[i], &in);

		if (!image && !(image = open_image()))
			continue;
		serial = __atomic_load_n(&image->serial, __ATOMIC_ACQUIRE);
		if (!serial || (serial == shown && old_x == pointer[0] && old_y == pointer[1]))
			continue;

		/* If only the pointer moves, put back what was under it */
		for (int y = 0; y < height; y++)
			if (serial != shown || (y >= old_y && y < old_y + ARROW_HEIGHT))
				memcpy(pixels + y * fixed.line_length,
				       image->pixels + y * DISPLAY_WIDTH * 4, width * 4);
		shown = serial;
		old_x = pointer[0];
		old_y = pointer[1];
		for (int y = 0; y < ARROW_HEIGHT && old_y + y < height; y++) {
			unsigned int *line = (void *)(pixels + (old_y + y) * fixed.line_length);

			for (int x = 0; arrow[y][x] && old_x + x < width; x++)
				if (arrow[y][x] != ' ')
					line[old_x + x] = arrow[y][x] == 'X' ? 0xff000000 : 0xffffffff;
		}
	}
}
