/*
 * IOSurfaceRoot, the driver for images that processes share, as part of
 * stubs.dylib. Each image is a file, /tmp/iosurface/ID: a page that describes it,
 * then the pixels.
 *
 * Each process that maps an image counts itself in the first page, and the last one
 * removes the file. The port of an image is its memory, so it stays valid
 * without the file. A number is never used again.
 */
#include "common.h"
#include "interpose.h"

#define DIR		"/tmp/iosurface"
#define PAGE		16384ul
#define MAX_IMAGES	4096
#define MAX_PLANES	20
#define MAGIC		0x10505
#define UTF8		0x8000100
#define NUMBER_LONG	4		/* kCFNumberSInt64Type */

/* Names of ports that no process has */
#define THE_CONNECTION	0x7105000u
#define THE_SERVICE	0x7105001u
#define THE_ITERATOR	0x7105002u

#define NO_MEMORY	0xe00002bdu
#define BAD_ARGUMENT	0xe00002c2u
#define UNSUPPORTED	0xe00002c7u
#define NOT_FOUND	0xe00002f0u

/* Requests to the driver */
enum {
	CREATE = 0, RELEASE_OLD = 1, LOOK_UP = 4, SET_VALUE_OLD = 5, SET_VALUE = 9,
	GET_VALUE = 10, REMOVE_VALUE = 11, GET_LIMITS = 13, GET_TILE_FORMAT = 26,
	FROM_PORT = 34, TO_PORT = 35, GET_OWNER = 44, GET_BULK = 54,
};

/* The short ones */
enum {
	TRAP_LOCK = 2, TRAP_UNLOCK, TRAP_END_NOTIFY, TRAP_RELEASE, TRAP_USE, TRAP_UNUSE,
};
#define LOCK_READ_ONLY	1

struct plane {
	ul width, height, unknown, offset, bytes_per_row, size;
	u8 unused[104];
};

/* What the library gets for an image */
struct description {
	u8 *pixels;
	struct shared *shared;
	u8 *values;
	u32 id;
	ul size, width, height, bytes_per_row, offset;
	u32 format, unused, unused2[2];
	u32 nr_planes, unused3;
	u16 bytes_per_element;
	u8 element_width, element_height;
	u32 unused4, one, unused5, options, unused6[5];
	struct plane planes[MAX_PLANES];
};
_Static_assert(__builtin_offsetof(struct description, planes) == 136, "planes");
_Static_assert(sizeof(struct description) == 3176, "description");

/* The first page of the file */
struct shared {
	ul global_id;
	u32 unused, seed;
	ul unused2, nr_uses;
	u8 unused3[12], valid, unused4[979];
	struct description description;
	u8 unused5[3992];
	u32 magic, id;			/* Of this file only */
	int nr_processes;
	u8 unused6[4084];
	u8 values[4096];
};
_Static_assert(__builtin_offsetof(struct shared, valid) == 44, "valid");
_Static_assert(__builtin_offsetof(struct shared, description) == 1024, "description");
_Static_assert(__builtin_offsetof(struct shared, magic) == 8192, "magic");
_Static_assert(sizeof(struct shared) == PAGE, "shared");

extern const void *CFDictionaryGetValue(const void *, const void *);
extern const void *CFStringCreateWithCString(void *, const char *, u32);
extern u8 CFNumberGetValue(const void *, long, void *);
extern u8 CFStringGetCString(const void *, char *, long, u32);
extern ul CFGetTypeID(const void *), CFNumberGetTypeID(void), CFStringGetTypeID(void);
extern long CFArrayGetCount(const void *);
extern const void *CFArrayGetValueAtIndex(const void *, long);
extern void CFRelease(const void *);
extern const void *IOCFUnserializeWithSize(const void *, ul, void *, ul, void *);

extern int mach_make_memory_entry_64(port, ul *, ul, int, port *, port);
extern int mach_vm_map(port, ul *, ul, ul, int, port, ul, int, int, int, int);
extern int mach_vm_deallocate(port, ul, ul);
extern void os_unfair_lock_lock(u32 *), os_unfair_lock_unlock(u32 *);

/* The images that this process has. The lock is for all of this. */
static struct image {
	struct shared *shared;		/* Null if the place is free */
	u32 id;
	ul size;
	int references;
} images[MAX_IMAGES];
static u32 lock;

static struct image *find(u32 id)
{
	for (int i = 0; i < MAX_IMAGES; i++)
		if (images[i].shared && images[i].id == id)
			return &images[i];
	return 0;
}

static struct shared *add(u32 id, struct shared *shared, ul size)
{
	for (int i = 0; i < MAX_IMAGES; i++) {
		if (images[i].shared)
			continue;
		__atomic_add_fetch(&shared->nr_processes, 1, __ATOMIC_SEQ_CST);
		images[i] = (struct image){ shared, id, size, 1 };
		return shared;
	}
	munmap(shared, size);
	return 0;
}

/* The description is the same for all, but for the addresses */
static int describe(struct shared *shared, void *out, ul *size)
{
	struct description description;

	if (!shared)
		return BAD_ARGUMENT;
	description = shared->description;
	description.pixels = (u8 *)shared + PAGE;
	description.shared = shared;
	description.values = shared->values;
	memcpy(out, &description, *size < sizeof(description) ? *size : sizeof(description));
	return 0;
}

static void path_of(u32 id, char path[64])
{
	snprintf(path, 64, DIR "/%u", id);
}

static struct shared *map_file(u32 id)
{
	struct shared *shared, *first;
	char path[64];
	ul size;
	int fd;

	path_of(id, path);
	fd = open(path, O_RDWR);
	if (fd < 0)
		return 0;
	first = mmap(0, PAGE, PROT_RW, MAP_SHARED, fd, 0);
	if (first == MAP_FAILED) {
		close(fd);
		return 0;
	}
	size = first->description.size + PAGE;
	munmap(first, PAGE);
	shared = mmap(0, size, PROT_RW, MAP_SHARED, fd, 0);
	close(fd);
	return shared == MAP_FAILED ? 0 : add(id, shared, size);
}

static struct shared *get(u32 id)
{
	struct image *image = find(id);

	if (!image)
		return map_file(id);
	image->references++;
	return image->shared;
}

static int put(u32 id)
{
	struct image *image = find(id);
	char path[64];

	if (!image)
		return BAD_ARGUMENT;
	if (--image->references)
		return 0;
	if (!__atomic_sub_fetch(&image->shared->nr_processes, 1, __ATOMIC_SEQ_CST)) {
		path_of(id, path);
		unlink(path);
	}
	munmap(image->shared, image->size);
	image->shared = 0;
	return 0;
}

static u32 new_id(void)
{
	static u32 *last;
	int fd;

	if (!last) {
		mkdir(DIR, 0777);
		fd = open(DIR "/last", O_RDWR | O_CREAT, 0666);
		if (fd < 0)
			return 0;
		ftruncate(fd, PAGE);
		last = mmap(0, PAGE, PROT_RW, MAP_SHARED, fd, 0);
		close(fd);
		if (last == MAP_FAILED) {
			last = 0;
			return 0;
		}
	}
	return __atomic_add_fetch(last, 1, __ATOMIC_SEQ_CST);
}

static const void *value_of(const void *dictionary, const char *key)
{
	const void *name = CFStringCreateWithCString(0, key, UTF8);
	const void *value = CFDictionaryGetValue(dictionary, name);

	CFRelease(name);
	return value;
}

static ul number(const void *dictionary, const char *key, ul missing)
{
	const void *value = value_of(dictionary, key);
	long result = missing;

	if (value && CFGetTypeID(value) == CFNumberGetTypeID())
		CFNumberGetValue(value, NUMBER_LONG, &result);
	return result;
}

static ul align(ul value, ul to)
{
	return (value + to - 1) & ~(to - 1);
}

/* The sizes that the program does not give are those of an image without holes */
static void fill_description(struct description *image, const void *wanted)
{
	const void *planes = value_of(wanted, "IOSurfacePlaneInfo");
	ul end = 0;

	image->width = number(wanted, "IOSurfaceWidth", 1) ?: 1;
	image->height = number(wanted, "IOSurfaceHeight", 1) ?: 1;
	image->element_width = number(wanted, "IOSurfaceElementWidth", 1) ?: 1;
	image->element_height = number(wanted, "IOSurfaceElementHeight", 1) ?: 1;
	image->bytes_per_element = number(wanted, "IOSurfaceBytesPerElement", 1);
	image->format = number(wanted, "IOSurfacePixelFormat", 0);
	image->offset = number(wanted, "IOSurfaceOffset", 0);
	image->bytes_per_row = number(wanted, "IOSurfaceBytesPerRow",
				      align(image->width / image->element_width *
					    image->bytes_per_element, 64));
	image->size = number(wanted, "IOSurfaceAllocSize",
			     image->offset + image->bytes_per_row * image->height /
			     image->element_height);
	image->one = 1;

	image->nr_planes = planes ? CFArrayGetCount(planes) : 0;
	if (image->nr_planes > MAX_PLANES)
		image->nr_planes = MAX_PLANES;
	for (u32 i = 0; i < image->nr_planes; i++) {
		const void *info = CFArrayGetValueAtIndex(planes, i);
		struct plane *plane = &image->planes[i];
		ul bytes = number(info, "IOSurfacePlaneBytesPerElement", 1);

		plane->width = number(info, "IOSurfacePlaneWidth", image->width);
		plane->height = number(info, "IOSurfacePlaneHeight", image->height);
		plane->bytes_per_row = number(info, "IOSurfacePlaneBytesPerRow",
					      align(plane->width * bytes, 64));
		plane->offset = number(info, "IOSurfacePlaneOffset",
				       number(info, "IOSurfacePlaneBase", end));
		plane->size = plane->bytes_per_row * plane->height;
		end = plane->offset + plane->size;
		if (end > image->size)
			image->size = end;
	}
	image->size = align(image->size, PAGE);
}

static int create(const ul *options, const void *in, ul in_size, void *out, ul *out_size)
{
	const void *wanted = IOCFUnserializeWithSize(in, in_size, 0, 0, 0);
	struct description image = {};
	struct shared *shared;
	char path[64];
	int fd;

	if (!wanted)
		return BAD_ARGUMENT;
	fill_description(&image, wanted);
	CFRelease(wanted);
	if (image.size > 1ul << 31)
		return BAD_ARGUMENT;
	image.options = options ? *options : 0;
	image.id = new_id();
	if (!image.id)
		return NO_MEMORY;

	path_of(image.id, path);
	fd = open(path, O_RDWR | O_CREAT | O_EXCL, 0666);
	if (fd < 0)
		return NO_MEMORY;
	ftruncate(fd, image.size + PAGE);
	shared = mmap(0, image.size + PAGE, PROT_RW, MAP_SHARED, fd, 0);
	close(fd);
	if (shared == MAP_FAILED) {
		unlink(path);
		return NO_MEMORY;
	}
	shared->global_id = 1ul << 32 | image.id;
	shared->seed = 1;
	shared->valid = 1;
	shared->description = image;
	shared->magic = MAGIC;
	shared->id = image.id;
	if (!add(image.id, shared, image.size + PAGE)) {
		unlink(path);
		return NO_MEMORY;
	}
	return describe(shared, out, out_size);
}

static struct shared *map_port(port memory, ul size)
{
	ul address = 0;

	if (mach_vm_map(mach_task_self_, &address, size, 0, 1, memory, 0, 0, PROT_RW, PROT_RW, 2))
		return 0;
	return (struct shared *)address;
}

static int from_port(port memory, void *out, ul *out_size)
{
	struct shared *first = map_port(memory, PAGE), *shared;
	u32 id = 0;
	ul size;

	if (!first)
		return BAD_ARGUMENT;
	if (first->magic == MAGIC) {
		id = first->id;
		size = first->description.size + PAGE;
	}
	mach_vm_deallocate(mach_task_self_, (ul)first, PAGE);
	if (!id)
		return BAD_ARGUMENT;
	if (find(id))
		return describe(get(id), out, out_size);
	shared = map_port(memory, size);
	return describe(shared ? add(id, shared, size) : 0, out, out_size);
}

static int to_port(u32 id, ul *out, u32 *nr_out)
{
	struct image *image = find(id);
	port memory = 0;
	ul size;
	int ret;

	if (!image)
		return BAD_ARGUMENT;
	size = image->size;
	ret = mach_make_memory_entry_64(mach_task_self_, &size, (ul)image->shared, PROT_RW,
					&memory, 0);
	out[0] = memory;
	if (nr_out)
		*nr_out = 1;
	return ret;
}

static int get_limits(void *out, ul *out_size)
{
	struct {
		u32 address_alignment, bytes_per_row_alignment;
		ul max_bytes_per_row, max_width, max_height;
		u16 page_mask, unknown;
		u32 unused;
	} limits = { PAGE, 63, 65536 * 16, 16384, 16384, PAGE - 1, 1 };

	memcpy(out, &limits, *out_size < sizeof(limits) ? *out_size : sizeof(limits));
	return 0;
}

static int request(u32 number, const ul *in, const void *in_data, ul in_size, ul *out,
		   u32 *nr_out, void *out_data, ul *out_size)
{
	switch (number) {
	case CREATE:
		return create(in, in_data, in_size, out_data, out_size);
	case LOOK_UP:
		return describe(get(*in), out_data, out_size);
	case FROM_PORT:
		return from_port(*in, out_data, out_size);
	case TO_PORT:
		return to_port(*in, out, nr_out);
	case GET_LIMITS:
		return get_limits(out_data, out_size);
	case RELEASE_OLD:
	case SET_VALUE_OLD:
		return 0;
	case SET_VALUE:
		/* Values, such as the color space, only matter to real hardware */
		if (out_data && out_size && *out_size >= 4)
			*(u32 *)out_data = 1;
		return 0;
	case GET_VALUE:
	case REMOVE_VALUE:
	case GET_TILE_FORMAT:
	case GET_OWNER:
	case GET_BULK:
		return NOT_FOUND;
	}
	if (out_data && out_size)
		memset(out_data, 0, *out_size);
	for (u32 i = 0; out && nr_out && i < *nr_out; i++)
		out[i] = 0;
	return 0;
}

static int locked_request(u32 number, const ul *in, const void *in_data, ul in_size, ul *out,
			  u32 *nr_out, void *out_data, ul *out_size)
{
	int ret;

	os_unfair_lock_lock(&lock);
	ret = request(number, in, in_data, in_size, out, nr_out, out_data, out_size);
	os_unfair_lock_unlock(&lock);
	return ret;
}

static int trap(u32 number, ul id, ul options, u32 *seed)
{
	struct image *image;
	int ret = 0;

	os_unfair_lock_lock(&lock);
	image = find(id);
	switch (number) {
	case TRAP_LOCK:
	case TRAP_UNLOCK:
		if (!image) {
			ret = BAD_ARGUMENT;
			break;
		}
		if (number == TRAP_UNLOCK && !(options & LOCK_READ_ONLY))
			image->shared->seed++;
		if (seed)
			*seed = image->shared->seed;
		break;
	case TRAP_RELEASE:
		ret = put(id);
		break;
	case TRAP_USE:
		if (image)
			__atomic_add_fetch(&image->shared->nr_uses, 1, __ATOMIC_SEQ_CST);
		break;
	case TRAP_UNUSE:
		if (image && image->shared->nr_uses)
			__atomic_sub_fetch(&image->shared->nr_uses, 1, __ATOMIC_SEQ_CST);
		break;
	}
	os_unfair_lock_unlock(&lock);
	return ret;
}

/* The functions of IOKit: only what is for this driver is not for the kernel */

extern int IOServiceGetMatchingServices(port, const void *, port *);
extern port IOServiceGetMatchingService(port, const void *);
extern port IOIteratorNext(port);
extern int IOServiceOpen(port, port, u32, port *), IOServiceClose(port), IOObjectRelease(port);
extern int IOConnectCallMethod(port, u32, const ul *, u32, const void *, ul, ul *, u32 *,
			       void *, ul *);
extern int IOConnectCallStructMethod(port, u32, const void *, ul, void *, ul *);
extern int IOConnectCallScalarMethod(port, u32, const ul *, u32, ul *, u32 *);
extern int IOConnectSetNotificationPort(port, u32, port, ul);
extern int IOConnectTrap0(port, u32), IOConnectTrap1(port, u32, ul),
	IOConnectTrap2(port, u32, ul, ul), IOConnectTrap3(port, u32, ul, ul, ul);

static int iterator_done;

static int is_string(const void *dictionary, const char *key, const char *expected)
{
	const void *value = value_of(dictionary, key);
	char text[64] = "";

	if (value && CFGetTypeID(value) == CFStringGetTypeID())
		CFStringGetCString(value, text, sizeof(text), UTF8);
	return !strcmp(text, expected);
}

static int is_wanted(const void *matching)
{
	return matching && (is_string(matching, "IOProviderClass", "IOSurfaceRoot") ||
			    is_string(matching, "IONameMatch", "IOSurfaceRoot"));
}

static int get_services(port main, const void *matching, port *iterator)
{
	if (!is_wanted(matching))
		return IOServiceGetMatchingServices(main, matching, iterator);
	iterator_done = 0;
	*iterator = THE_ITERATOR;
	return 0;
}

static port get_service(port main, const void *matching)
{
	return is_wanted(matching) ? THE_SERVICE : IOServiceGetMatchingService(main, matching);
}

static port next_service(port iterator)
{
	if (iterator != THE_ITERATOR)
		return IOIteratorNext(iterator);
	return iterator_done++ ? 0 : THE_SERVICE;
}

static int open_service(port service, port task, u32 type, port *connection)
{
	if (service != THE_SERVICE)
		return IOServiceOpen(service, task, type, connection);
	*connection = THE_CONNECTION;
	return 0;
}

static int close_service(port connection)
{
	return connection == THE_CONNECTION ? 0 : IOServiceClose(connection);
}

static int release_object(port object)
{
	return object == THE_SERVICE || object == THE_ITERATOR ? 0 : IOObjectRelease(object);
}

static int call_method(port connection, u32 number, const ul *in, u32 nr_in, const void *in_data,
		       ul in_size, ul *out, u32 *nr_out, void *out_data, ul *out_size)
{
	if (connection == THE_CONNECTION)
		return locked_request(number, in, in_data, in_size, out, nr_out, out_data,
				      out_size);
	return IOConnectCallMethod(connection, number, in, nr_in, in_data, in_size, out, nr_out,
				   out_data, out_size);
}

static int call_struct(port connection, u32 number, const void *in_data, ul in_size,
		       void *out_data, ul *out_size)
{
	if (connection == THE_CONNECTION)
		return locked_request(number, 0, in_data, in_size, 0, 0, out_data, out_size);
	return IOConnectCallStructMethod(connection, number, in_data, in_size, out_data, out_size);
}

static int call_scalar(port connection, u32 number, const ul *in, u32 nr_in, ul *out, u32 *nr_out)
{
	if (connection == THE_CONNECTION)
		return locked_request(number, in, 0, 0, out, nr_out, 0, 0);
	return IOConnectCallScalarMethod(connection, number, in, nr_in, out, nr_out);
}

static int set_notification(port connection, u32 type, port port, ul reference)
{
	if (connection == THE_CONNECTION)
		return 0;
	return IOConnectSetNotificationPort(connection, type, port, reference);
}

static int trap0(port connection, u32 number)
{
	return connection == THE_CONNECTION ? 0 : IOConnectTrap0(connection, number);
}

static int trap1(port connection, u32 number, ul a)
{
	return connection == THE_CONNECTION ? trap(number, a, 0, 0) :
		IOConnectTrap1(connection, number, a);
}

static int trap2(port connection, u32 number, ul a, ul b)
{
	return connection == THE_CONNECTION ? trap(number, a, b, 0) :
		IOConnectTrap2(connection, number, a, b);
}

static int trap3(port connection, u32 number, ul a, ul b, ul c)
{
	return connection == THE_CONNECTION ? trap(number, a, b, (u32 *)c) :
		IOConnectTrap3(connection, number, a, b, c);
}

INTERPOSE(get_services, IOServiceGetMatchingServices)
INTERPOSE(get_service, IOServiceGetMatchingService)
INTERPOSE(next_service, IOIteratorNext)
INTERPOSE(open_service, IOServiceOpen)
INTERPOSE(close_service, IOServiceClose)
INTERPOSE(release_object, IOObjectRelease)
INTERPOSE(call_method, IOConnectCallMethod)
INTERPOSE(call_struct, IOConnectCallStructMethod)
INTERPOSE(call_scalar, IOConnectCallScalarMethod)
INTERPOSE(set_notification, IOConnectSetNotificationPort)
INTERPOSE(trap0, IOConnectTrap0)
INTERPOSE(trap1, IOConnectTrap1)
INTERPOSE(trap2, IOConnectTrap2)
INTERPOSE(trap3, IOConnectTrap3)
