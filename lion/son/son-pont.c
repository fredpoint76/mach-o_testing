/*
 * son-pont FIFO [DEVICE]: play on the sound card of Linux what the driver of
 * coreaudiod writes in FIFO: 48000 Hz, 2 channels, 16 bits. For Linux, static.
 *
 * coreaudiod writes at the pace of its own clock, and the card has another one. When
 * too much sound waits, some is lost; when there is none, the card starts again.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sound/asound.h>

#define RATE	48000
#define FRAME	4
#define PERIOD	480
/* The sound server of WSL can be late: with 60 ms in advance, there were gaps */
#define BUFFER	19200		/* 400 ms */
#define START	7200		/* 150 ms wait before the card starts */

static struct snd_interval *interval(struct snd_pcm_hw_params *p, int n)
{
	return &p->intervals[n - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
}

static void only(struct snd_pcm_hw_params *p, int n, unsigned int bit)
{
	struct snd_mask *m = &p->masks[n - SNDRV_PCM_HW_PARAM_FIRST_MASK];

	memset(m, 0, sizeof(*m));
	m->bits[bit / 32] = 1U << bit % 32;
}

static void near(struct snd_pcm_hw_params *p, int n, unsigned int min, unsigned int max)
{
	*interval(p, n) = (struct snd_interval){ .min = min, .max = max, .integer = 1 };
}

static int open_card(const char *name)
{
	struct snd_pcm_hw_params hw;
	struct snd_pcm_sw_params sw = {};
	int card = open(name, O_WRONLY);
	unsigned int i, size;

	if (card < 0)
		return -1;
	memset(&hw, 0, sizeof(hw));
	for (i = 0; i < sizeof(hw.masks) / sizeof(hw.masks[0]); i++)
		memset(&hw.masks[i], 0xff, sizeof(hw.masks[i]));
	for (i = 0; i < sizeof(hw.intervals) / sizeof(hw.intervals[0]); i++)
		hw.intervals[i].max = ~0U;
	hw.rmask = ~0U;
	hw.info = ~0U;
	only(&hw, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
	only(&hw, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S16_LE);
	only(&hw, SNDRV_PCM_HW_PARAM_SUBFORMAT, SNDRV_PCM_SUBFORMAT_STD);
	near(&hw, SNDRV_PCM_HW_PARAM_CHANNELS, 2, 2);
	near(&hw, SNDRV_PCM_HW_PARAM_RATE, RATE, RATE);
	near(&hw, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, PERIOD, PERIOD * 2);
	near(&hw, SNDRV_PCM_HW_PARAM_BUFFER_SIZE, BUFFER / 2, BUFFER);
	if (ioctl(card, SNDRV_PCM_IOCTL_HW_PARAMS, &hw)) {
		perror("son-pont: HW_PARAMS");
		close(card);
		return -1;
	}
	size = interval(&hw, SNDRV_PCM_HW_PARAM_BUFFER_SIZE)->min;
	sw.period_step = 1;
	sw.avail_min = PERIOD;
	sw.start_threshold = START < size ? START : size / 2;
	sw.stop_threshold = size;
	sw.boundary = size;
	while (sw.boundary * 2 <= 0x7fffffffUL - size)
		sw.boundary *= 2;
	if (ioctl(card, SNDRV_PCM_IOCTL_SW_PARAMS, &sw) || ioctl(card, SNDRV_PCM_IOCTL_PREPARE)) {
		perror("son-pont: SW_PARAMS");
		close(card);
		return -1;
	}
	return card;
}

int main(int argc, char **argv)
{
	static char data[PERIOD * FRAME];
	const char *name = argc > 2 ? argv[2] : "/dev/snd/pcmC0D0p";
	unsigned long played = 0, errors = 0;
	int fifo, card = -1, size = 0;

	if (argc < 2)
		return 2;
	if (mkfifo(argv[1], 0600) && errno != EEXIST) {
		perror(argv[1]);
		return 1;
	}
	chmod(argv[1], 0622); /* coreaudiod is not root */
	/* also for writing, so that the end of a writer is not the end of the file */
	fifo = open(argv[1], O_RDWR);
	if (fifo < 0) {
		perror(argv[1]);
		return 1;
	}
	fcntl(fifo, F_SETPIPE_SZ, 32768); /* 170 ms: the writer loses what does not fit */

	for (;;) {
		struct pollfd wait = { .fd = fifo, .events = POLLIN };
		struct snd_xferi transfer;
		int n = poll(&wait, 1, card < 0 ? -1 : 500);

		if (n < 0 && errno != EINTR)
			return 1;
		if (n <= 0) {
			/* silence: let the card go */
			if (!n && card >= 0) {
				ioctl(card, SNDRV_PCM_IOCTL_DRAIN);
				close(card);
				card = -1;
				size = 0;
				printf("son-pont: %lu frames played, %lu interruptions\n", played, errors);
				fflush(stdout);
			}
			continue;
		}
		n = read(fifo, data + size, sizeof(data) - size);
		if (n <= 0)
			continue;
		size += n;
		if (size < (int)sizeof(data))
			continue;
		size = 0;
		if (card < 0)
			card = open_card(name);
		if (card < 0)
			continue; /* no sound card: the sound is lost */
		transfer = (struct snd_xferi){ .buf = data, .frames = PERIOD };
		if (ioctl(card, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &transfer)) {
			errors++;
			ioctl(card, SNDRV_PCM_IOCTL_PREPARE);
			ioctl(card, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &transfer);
		}
		played += PERIOD;
	}
}
