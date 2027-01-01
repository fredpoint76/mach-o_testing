/*
 * stubs.dylib: what programs of macOS 14.6.1 ask from a Mac and that the virtual
 * machine does not have. with-stubs puts it in them, and dyld then calls these
 * functions in place of those of the libraries.
 */
#include "common.h"
#include "interpose.h"

/* Work intervals tell the scheduler when an image has to be ready */

static long succeed(void)
{
	return 0;
}

static int create_interval(void **interval)
{
	*interval = malloc(256);
	return 0;
}

static void *new_instance(void)
{
	return memset(malloc(256), 0, 256);
}

extern int work_interval_create(), work_interval_destroy(), work_interval_join(),
	work_interval_join_port(), work_interval_leave(), work_interval_notify(),
	work_interval_notify_simple(), work_interval_copy_port(),
	work_interval_instance_alloc(), work_interval_instance_clear(),
	work_interval_instance_finish(), work_interval_instance_free(),
	work_interval_instance_set_deadline(), work_interval_instance_set_finish(),
	work_interval_instance_set_start(), work_interval_instance_start(),
	work_interval_instance_update();
INTERPOSE(create_interval, work_interval_create)
INTERPOSE(new_instance, work_interval_instance_alloc)
INTERPOSE(succeed, work_interval_destroy)
INTERPOSE(succeed, work_interval_join)
INTERPOSE(succeed, work_interval_join_port)
INTERPOSE(succeed, work_interval_leave)
INTERPOSE(succeed, work_interval_notify)
INTERPOSE(succeed, work_interval_notify_simple)
INTERPOSE(succeed, work_interval_copy_port)
INTERPOSE(succeed, work_interval_instance_clear)
INTERPOSE(succeed, work_interval_instance_finish)
INTERPOSE(succeed, work_interval_instance_free)
INTERPOSE(succeed, work_interval_instance_set_deadline)
INTERPOSE(succeed, work_interval_instance_set_finish)
INTERPOSE(succeed, work_interval_instance_set_start)
INTERPOSE(succeed, work_interval_instance_start)
INTERPOSE(succeed, work_interval_instance_update)

/*
 * Without a graphics card, WindowServer waits for one in the first block of
 * WSSystemCanCompositeWithMetal(), and stops after 30 seconds. Say that it came:
 * with -virtualonly, all is drawn by the processor. Windows that do not change
 * would be kept as one image, which needs a card: this is turned off.
 *
 * These addresses are those of macOS 14.6.1 (23G93), before the cache is moved.
 */
#define CACHE_BASE		0x180000000
#define METAL_WAIT_START	0x185f91228
#define METAL_WAIT_END		0x185f91400
#define SET_DEBUG_OPTIONS	0x185d3be30	/* WSFlatteningSetDebugOptions() */
#define NO_FLATTENING		0x8000015d

extern long dispatch_semaphore_wait(void *, ul);
extern const void *_dyld_get_shared_cache_range(ul *);

static long wait_semaphore(void *semaphore, ul timeout)
{
	ul caller = (ul)__builtin_return_address(0) & 0x7fffffffffff;
	static ul slide;
	ul size;

	if (!slide)
		slide = (ul)_dyld_get_shared_cache_range(&size) - CACHE_BASE;
	if (caller < METAL_WAIT_START + slide || caller >= METAL_WAIT_END + slide)
		return dispatch_semaphore_wait(semaphore, timeout);
	((void (*)(u32))(SET_DEBUG_OPTIONS + slide))(NO_FLATTENING);
	return 0;
}
INTERPOSE(wait_semaphore, dispatch_semaphore_wait)

/* A hint for the scheduler, that the kernel only takes from the real WindowServer */
#define MPO_TG_BLOCK_TRACKING	0x200

struct mach_port_options {
	u32 flags, limit;
	ul reserved[2];
};

extern int mach_port_construct(port, struct mach_port_options *, ul, port *);

static int construct_port(port task, const struct mach_port_options *options, ul context,
			  port *name)
{
	struct mach_port_options copy = *options;

	copy.flags &= ~MPO_TG_BLOCK_TRACKING;
	return mach_port_construct(task, &copy, context, name);
}
INTERPOSE(construct_port, mach_port_construct)

/* Without tccd, which asks the user about privacy: all is allowed in this machine */

#define TCC_GRANTED	0

static int preflight(void)
{
	return TCC_GRANTED;
}

static u8 check_token(void)
{
	return 1;
}

static void request_access(const void *service, const void *options, void (^answer)(u8))
{
	if (answer)
		answer(1);
}

extern int TCCAccessPreflight(), TCCAccessPreflightWithAuditToken(),
	TCCAccessCheckAuditToken(), TCCAccessRequest();
INTERPOSE(preflight, TCCAccessPreflight)
INTERPOSE(preflight, TCCAccessPreflightWithAuditToken)
INTERPOSE(check_token, TCCAccessCheckAuditToken)
INTERPOSE(request_access, TCCAccessRequest)
