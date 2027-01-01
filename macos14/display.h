/* What display and display-linux have in common */
#ifndef DISPLAY_H
#define DISPLAY_H

#define DISPLAY_DIR	"/private/tmp/display"
#define DISPLAY_IMAGE	DISPLAY_DIR "/image"
#define DISPLAY_EVENTS	DISPLAY_DIR "/events"
/* This file appears when somebody presses the power key */
#define DISPLAY_POWER	DISPLAY_DIR "/power"

/* The virtual screen of the window server, 4 bytes for each pixel */
#define DISPLAY_WIDTH	1920
#define DISPLAY_HEIGHT	1080
#define DISPLAY_SIZE	(DISPLAY_WIDTH * DISPLAY_HEIGHT * 4)
#define DISPLAY_OFFSET	16384

struct header {
	unsigned int serial;		/* Changes with the image, 0 before the first one */
	unsigned char unused[DISPLAY_OFFSET - 4];
	unsigned char pixels[];
};

enum { EVENT_MOVE = 1, EVENT_BUTTON, EVENT_KEY, EVENT_WHEEL };

struct event {
	int type;
	int x, y;			/* Of EVENT_MOVE */
	int code;			/* Button from 0, or key as macOS numbers it */
	int value;
};

#endif
