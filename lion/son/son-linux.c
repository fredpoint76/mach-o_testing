/*
 * A sound card for the coreaudiod of Mac OS X 10.7: it writes what the applications
 * play in a FIFO, that son-pont sends to the sound card of Linux.
 *
 * coreaudiod loads it from /Library/Audio/Plug-Ins/HAL/SonLinux.driver. The interface
 * of 10.7 for drivers is not public, and is not the one of 10.8: coreaudiod looks for
 * functions by their names. It has one device, 3, with one output stream, 4.
 */
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long u64;

struct address { u32 selector, scope, element; };
struct format { double rate; u32 id, flags, packet, frames, frame, channels, bits, reserved; };
struct range { double min, max; };
struct ranged_format { struct format format; struct range rate; };
struct timebase { u32 numer, denom; };

/* a block of the runtime of Apple; coreaudiod gives a pointer to three of them */
struct block { void *isa; int flags, reserved; void *call; };
typedef void devices_changed(struct block *, struct block **, u32, const u32 *, u32, const u32 *);

extern const void *CFStringCreateWithCString(const void *, const char *, u32);
extern u64 mach_absolute_time(void);
extern int mach_timebase_info(struct timebase *);
extern int open(const char *, int, ...);
extern long write(int, const void *, u64);
extern void *memcpy(void *, const void *, u64);
extern int memcmp(const void *, const void *, u64);

#define EXPORT		__attribute__((visibility("default")))
#define UTF8		0x08000100
#define PLUGIN		1
#define DEVICE		3
#define STREAM		4
#define RATE		48000
#define FRAME		4
#define RING		16384	/* frames, the period of the clock too */
#define NO_PROPERTY	'who?'
#define NO_OBJECT	'!obj'
#define BAD_SIZE	'!siz'
#define NOT_THIS	'!dat'

static const struct format format = {
	/* signed, packed, little endian */
	RATE, 'lpcm', 0xc, FRAME, 1, FRAME, 2, 16, 0,
};
static int fifo = -1, running;
static u64 start;		/* when the device started, in ticks */
static double ring_ticks;	/* duration of the ring */
static u64 seed = 1;

/*
 * The value of a property, in @value, which has room for 64 bytes. Returns its size,
 * or -1 for a property that does not exist. A string is made only if @make.
 */
static int get(u32 object, const struct address *a, u64 *value, int make)
{
	u32 *v = (u32 *)value;
	const char *text = 0;
	int is_input = a->scope == 'inpt';

	if (object == PLUGIN) {
		switch (a->selector) {
		case 'clas': *v = 'aplg'; return 4;
		case 'bcls': *v = 'aobj'; return 4;
		case 'dev#': *v = DEVICE; return 4;
		}
		return -1;
	}
	if (object == STREAM) {
		switch (a->selector) {
		case 'clas': *v = 'astr'; return 4;
		case 'bcls': *v = 'aobj'; return 4;
		case 'sact': *v = 1; return 4;
		case 'sdir': *v = 0; return 4;	/* output */
		case 'term': *v = 'spkr'; return 4;
		case 'schn': *v = 1; return 4;
		case 'ltnc': *v = 0; return 4;
		case 'pft ':
			memcpy(value, &format, sizeof(format));
			return sizeof(format);
		case 'pfta': {
			struct ranged_format f = { format, { RATE, RATE } };

			memcpy(value, &f, sizeof(f));
			return sizeof(f);
		}
		}
		return -1;
	}
	switch (a->selector) {
	case 'clas': *v = 'adev'; return 4;
	case 'bcls': *v = 'aobj'; return 4;
	case 'tran': *v = 'bltn'; return 4;
	case 'clkd': *v = 0; return 4;
	case 'fsiz': *v = RING; return 4;
	case 'livn': *v = 1; return 4;
	case 'goin':
	case 'gone': *v = running > 0; return 4;
	case 'hidn': *v = 0; return 4;
	case 'ltnc': *v = is_input ? 0 : 7200; return 4;	/* what son-pont keeps */
	case 'saft': *v = is_input ? 0 : 1024; return 4;
	case 'dflt':
	case 'sflt': *v = !is_input; return 4;
	case 'nsrt': *(double *)value = RATE; return 8;
	case 'nsr#':
		*(struct range *)value = (struct range){ RATE, RATE };
		return 16;
	case 'stm#': *v = STREAM; return is_input ? 0 : 4;
	case 'ctrl': return 0;
	case 'uid ': text = "SonLinux"; break;
	case 'muid': text = "SonLinux:1"; break;
	case 'lnam': text = "Son de Linux"; break;
	case 'lmak': text = "mach-o"; break;
	default: return -1;
	}
	if (make)
		*(const void **)value = CFStringCreateWithCString(0, text, UTF8);
	return 8;
}

static int known(u32 object)
{
	return object == PLUGIN || object == DEVICE || object == STREAM;
}

EXPORT u8 AudioServerPlugIn_ObjectHasProperty(u32 object, const struct address *a)
{
	u64 value[8];

	return known(object) && get(object, a, value, 0) >= 0;
}

EXPORT int AudioServerPlugIn_ObjectIsPropertySettable(u32 object, const struct address *a, u8 *out)
{
	u64 value[8];

	if (!known(object))
		return NO_OBJECT;
	if (get(object, a, value, 0) < 0)
		return NO_PROPERTY;
	/* there is only one format and one rate, but one can choose it */
	*out = a->selector == 'pft ' || a->selector == 'nsrt';
	return 0;
}

EXPORT int AudioServerPlugIn_ObjectGetPropertyDataSize(u32 object, const struct address *a, u32 qualifier_size,
						       const void *qualifier, u32 *size)
{
	u64 value[8];
	int n;

	if (!known(object))
		return NO_OBJECT;
	n = get(object, a, value, 0);
	if (n < 0)
		return NO_PROPERTY;
	*size = n;
	return 0;
}

EXPORT int AudioServerPlugIn_ObjectGetPropertyData(u32 object, const struct address *a, u32 qualifier_size,
						   const void *qualifier, u32 room, u32 *size, void *data)
{
	u64 value[8];
	int n;

	if (!known(object))
		return NO_OBJECT;
	n = get(object, a, value, 0);
	if (n < 0)
		return NO_PROPERTY;
	if (room < (u32)n) {
		/* a list can be cut */
		if (a->selector != 'stm#' && a->selector != 'dev#' && a->selector != 'nsr#' && a->selector != 'pfta')
			return BAD_SIZE;
		n = 0;
	} else if (n) {
		get(object, a, value, 1);
		memcpy(data, value, n);
	}
	*size = n;
	return 0;
}

EXPORT int AudioServerPlugIn_ObjectSetPropertyData(u32 object, const struct address *a, u32 qualifier_size,
						   const void *qualifier, u32 size, const void *data)
{
	if (!known(object))
		return NO_OBJECT;
	if (object == STREAM && a->selector == 'pft ') {
		const struct format *f = data;

		if (size < sizeof(*f))
			return BAD_SIZE;
		return f->rate == format.rate && !memcmp(&f->id, &format.id, 7 * 4) ? 0 : NOT_THIS;
	}
	if (object == DEVICE && a->selector == 'nsrt') {
		if (size < 8)
			return BAD_SIZE;
		return *(const double *)data == RATE ? 0 : NOT_THIS;
	}
	return NO_PROPERTY;
}

EXPORT int AudioServerPlugIn_Initialize(struct block **host)
{
	static const u32 device = DEVICE;
	struct timebase t = { 1, 1 };

	mach_timebase_info(&t);
	ring_ticks = (double)RING / RATE * 1e9 * t.denom / t.numer;
	((devices_changed *)host[0]->call)(host[0], host, 1, &device, 0, 0);
	return 0;
}

EXPORT int AudioServerPlugIn_Teardown(void)
{
	return 0;
}

EXPORT int AudioServerPlugIn_PerformDeviceConfigChange(u32 device, u32 action, void *info)
{
	return 0;
}

EXPORT int AudioServerPlugIn_Start(u32 device)
{
	if (device != DEVICE)
		return NO_OBJECT;
	if (__sync_fetch_and_add(&running, 1))
		return 0;
	if (fifo < 0) /* never wait: O_WRONLY | O_NONBLOCK. Without son-pont, there is no sound */
		fifo = open("/private/var/son-linux", 0x5);
	start = mach_absolute_time();
	seed++;
	return 0;
}

EXPORT int AudioServerPlugIn_Stop(u32 device)
{
	if (device != DEVICE)
		return NO_OBJECT;
	__sync_fetch_and_sub(&running, 1);
	return 0;
}

EXPORT int AudioServerPlugIn_GetZeroTimeStamp(u32 device, double *sample_time, u64 *host_time, u64 *out_seed)
{
	u64 rings;

	if (device != DEVICE)
		return NO_OBJECT;
	rings = (double)(mach_absolute_time() - start) / ring_ticks;
	*sample_time = (double)rings * RING;
	*host_time = start + (u64)((double)rings * ring_ticks);
	*out_seed = seed;
	return 0;
}

EXPORT int AudioServerPlugIn_WriteToStream(u32 device, u32 stream, u32 frames, const void *time, const void *data)
{
	if (device != DEVICE || stream != STREAM)
		return NO_OBJECT;
	/* what does not fit in the FIFO is lost */
	if (fifo >= 0)
		write(fifo, data, (u64)frames * FRAME);
	return 0;
}
