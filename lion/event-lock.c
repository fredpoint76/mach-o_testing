/*
 * The WindowServer of Mac OS X 10.7 has no lock for its events with -virtualonly:
 * CGXEventInitialize() skips the function that allocates it, but the main loop
 * uses it, and writes at address 0.
 *
 * This library gives it one. It is loaded with DYLD_INSERT_LIBRARIES, in
 * WindowServer only, and changes a pointer in memory: no file of Apple is changed.
 *
 * Two things to add in a copy of the .plist of WindowServer: the argument
 * -virtualonly, and in EnvironmentVariables, DYLD_INSERT_LIBRARIES with the path
 * /usr/local/lib/event-lock.dylib.
 *
 * It looks for the symbol of the lock in the symbols of CoreGraphics. Without
 * them, it uses the place that the lock has in the CoreGraphics of 10.7.5, if the
 * library has the UUID of that one.
 */
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long u64;

struct header { u32 magic, cpu, subcpu, type, nr_commands, commands_size, flags, reserved; };
struct command { u32 type, size; };
struct segment { u32 type, size; char name[16]; u64 addr, memsize, offset, filesize; };
struct symtab { u32 type, size, symbols, nr_symbols, strings, strings_size; };
struct uuid { u32 type, size; u8 uuid[16]; };
struct symbol { u32 name; u8 type, section; unsigned short desc; u64 value; };

#define LC_SEGMENT_64	0x19
#define LC_SYMTAB	0x2
#define LC_UUID		0x1b

extern u32 _dyld_image_count(void);
extern const char *_dyld_get_image_name(u32);
extern const struct header *_dyld_get_image_header(u32);
extern long _dyld_get_image_vmaddr_slide(u32);
extern int strcmp(const char *, const char *), memcmp(const void *, const void *, u64);
extern u64 strlen(const char *);
extern long write(int, const void *, u64);

static const u8 uuid_10_7_5[16] = {
	0x57, 0x67, 0x77, 0xea, 0x92, 0x1b, 0x3d, 0x94,
	0x98, 0xc3, 0x40, 0xa9, 0xcf, 0x8e, 0xbd, 0x18,
};
#define LOCK_10_7_5	0x9d89c0UL

static int lock;

static void say(const char *text)
{
	write(2, text, strlen(text));
}

static u64 find_lock(const struct header *header, long slide)
{
	const struct command *command = (const void *)(header + 1);
	const struct segment *linkedit = 0;
	const struct symtab *symtab = 0;
	const struct uuid *uuid = 0;

	for (u32 i = 0; i < header->nr_commands; i++) {
		if (command->type == LC_SEGMENT_64 &&
		    !strcmp(((const struct segment *)command)->name, "__LINKEDIT"))
			linkedit = (const void *)command;
		else if (command->type == LC_SYMTAB)
			symtab = (const void *)command;
		else if (command->type == LC_UUID)
			uuid = (const void *)command;
		command = (const void *)((const u8 *)command + command->size);
	}
	if (linkedit && symtab) {
		const u8 *file = (const u8 *)(linkedit->addr + slide - linkedit->offset);
		const struct symbol *symbols = (const void *)(file + symtab->symbols);
		const char *strings = (const char *)file + symtab->strings;

		for (u32 i = 0; i < symtab->nr_symbols; i++) {
			if (symbols[i].section && symbols[i].name < symtab->strings_size &&
			    !strcmp(strings + symbols[i].name, "_sEventLock")) {
				say("event-lock: found by its symbol\n");
				return symbols[i].value + slide;
			}
		}
	}
	if (uuid && !memcmp(uuid->uuid, uuid_10_7_5, sizeof(uuid_10_7_5))) {
		say("event-lock: no symbol, but this is the library of 10.7.5\n");
		return LOCK_10_7_5 + slide;
	}
	return 0;
}

__attribute__((constructor)) static void set_event_lock(void)
{
	static const char end[] = "/CoreGraphics.framework/Versions/A/CoreGraphics";

	for (u32 i = 0; i < _dyld_image_count(); i++) {
		const char *name = _dyld_get_image_name(i);
		u64 size = name ? strlen(name) : 0;
		int **place;

		if (size < sizeof(end) - 1 || strcmp(name + size - (sizeof(end) - 1), end))
			continue;
		place = (int **)find_lock(_dyld_get_image_header(i), _dyld_get_image_vmaddr_slide(i));
		if (!place)
			break;
		if (!*place)
			*place = &lock;
		return;
	}
	say("event-lock: the lock was not found, nothing was changed\n");
}
