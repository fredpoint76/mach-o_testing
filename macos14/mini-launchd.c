/*
 * mini-launchd [-v] [-j JOB]... PROGRAM [ARGUMENT]... [-- CLIENT [ARGUMENT]...]
 *
 * A small launchd: the register of Mach services, where each program finds the
 * others. It runs PROGRAM, then CLIENT once PROGRAM is ready to have windows, and
 * ends with either of them.
 *
 * -j JOB  a service of macOS, as JOB.plist in LaunchDaemons or LaunchAgents
 *         describes it. It starts when somebody first looks for it.
 * -v      write all requests
 *
 * The kernel shows the messages of whoever receives on the bootstrap port as those
 * of process 1, so this does not have to be process 1.
 */
#include "common.h"

/* Requests of libxpc to launchd. The numbers are those of macOS 14. */
#define LEGACY_LOOK_UP		207
#define LEGACY_CHECK_IN		206
#define PROPERTY		301
#define EVENT_STREAM		403
#define LOOK_UP			804
#define CHECK_IN		805

/* The property of a program that tells which launchd it has */
#define PROPERTY_MANAGER_NAME	6

/* Errors of launchd */
#define NO_SERVICE		3
#define BAD_REQUEST		22
#define ALREADY_ACTIVE		1100

#define WINDOW_SERVER_READY	"com.apple.windowserver.active"

#define TASK_BOOTSTRAP_PORT	4
#define RECEIVE_RIGHT		1
#define MAKE_SEND		20
#define SEND_MSG		1
#define RECEIVE_MSG		2
#define RECEIVE_TIMEOUT		0x100
#define RECEIVE_AUDIT_TRAILER	0x3000000
#define TIMED_OUT		0x10004003
#define MIG_BAD_ID		-303
#define XPC_MESSAGE		0x40000000
/* An XPC message with this waits for events, that never come here */
#define XPC_EVENT_WAIT		0x10000000

extern int mach_msg(void *, int, u32, u32, port, u32, port);
extern int mach_port_allocate(port, int, port *);
extern int mach_port_insert_right(port, port, port, int);
extern int task_set_special_port(port, int, port);

static struct service {
	char *name;
	port port;
	int checked_in, job;		/* job: -1 if it is not for one */
} services[900];
static int nr_services;

static struct job {
	char *argv[12], *name;
	int pid, is_daemon;
} jobs[40];
static int nr_jobs;

static port new_port(void)
{
	port port;

	mach_port_allocate(mach_task_self_, RECEIVE_RIGHT, &port);
	mach_port_insert_right(mach_task_self_, port, port, MAKE_SEND);
	return port;
}

static struct service *find_service(const char *name)
{
	for (int i = 0; i < nr_services; i++)
		if (!strcmp(services[i].name, name))
			return &services[i];
	return 0;
}

static struct service *add_service(const char *name, int job)
{
	struct service *service = find_service(name);

	if (!service && nr_services < 900) {
		service = &services[nr_services++];
		*service = (struct service){ strdup(name), new_port(), 0, -1 };
	}
	if (service && job >= 0)
		service->job = job;
	return service;
}

static int run(char **argv)
{
	int pid = fork();

	if (!pid) {
		execv(argv[0], argv);
		say("mini-launchd: can not run %s\n", argv[0]);
		_exit(127);
	}
	return pid;
}

static void start_job(const struct service *service)
{
	struct job *job = &jobs[service->job];

	if (service->job < 0 || job->pid)
		return;
	say("mini-launchd: %s starts for %s\n", job->argv[0], service->name);
	/* The stand-ins are for other programs: this one is as on a Mac */
	setenv("XPC_SERVICE_NAME", job->name, 1);
	job->pid = run(job->argv);
	unsetenv("XPC_SERVICE_NAME");
}

/* Property lists */

static const void *cf_string(const char *text)
{
	return CALL(void *, "CFStringCreateWithCString", void *, const char *, u32)
		(0, text, 0x8000100);
}

static char *c_string(const void *string)
{
	char text[1000] = "";

	if (string)
		CALL(u8, "CFStringGetCString", const void *, char *, long, u32)
			(string, text, sizeof(text), 0x8000100);
	return strdup(text);
}

static const void *value_of(const void *dictionary, const char *key)
{
	return CALL(void *, "CFDictionaryGetValue", const void *, const void *)
		(dictionary, cf_string(key));
}

static const void *read_plist(const char *path)
{
	static u8 buf[200000];
	int fd = open(path, 0);
	const void *data;
	long size;

	if (fd < 0)
		return 0;
	size = read(fd, buf, sizeof(buf));
	close(fd);
	data = CALL(void *, "CFDataCreate", void *, void *, long)(0, buf, size);
	return CALL(void *, "CFPropertyListCreateWithData", void *, const void *, ul, void *, void *)
		(0, data, 0, 0, 0);
}

static void add_job(const char *name)
{
	static const char *const dirs[] = { "LaunchDaemons", "LaunchAgents" };
	long (*length)(const void *) = FIND("CFArrayGetCount");
	void *(*item)(const void *, long) = FIND("CFArrayGetValueAtIndex");
	const void *plist = 0, *program, *arguments, *provided, *keys[200];
	struct job *job = &jobs[nr_jobs];
	int argc = 0, count = 0;
	char path[500];

	for (int i = 0; i < 2 && !plist; i++) {
		snprintf(path, sizeof(path), "/System/Library/%s/%s.plist", dirs[i], name);
		plist = read_plist(path);
		job->is_daemon = !i;
	}
	if (!plist || nr_jobs == 40) {
		say("mini-launchd: no job %s\n", name);
		return;
	}

	program = value_of(plist, "Program");
	arguments = value_of(plist, "ProgramArguments");
	if (program)
		job->argv[argc++] = c_string(program);
	for (long i = argc; arguments && i < length(arguments) && argc < 11; i++)
		job->argv[argc++] = c_string(item(arguments, i));
	job->name = strdup(name);

	provided = value_of(plist, "MachServices");
	if (provided) {
		count = CALL(long, "CFDictionaryGetCount", const void *)(provided);
		if (count > 200)
			count = 0;
		CALL(void, "CFDictionaryGetKeysAndValues", const void *, const void **, void *)
			(provided, keys, 0);
	}
	for (int i = 0; i < count; i++)
		add_service(c_string(keys[i]), nr_jobs);
	nr_jobs++;
}

/* Requests */

struct reply {
	void *message;
	void (*set_int)(void *, const char *, long);
	void (*set_uint)(void *, const char *, ul);
	void (*set_bool)(void *, const char *, int);
	void (*set_string)(void *, const char *, const char *);
	void (*set_value)(void *, const char *, void *);
	void (*give_send)(void *, const char *, port);
	void (*give_receive)(void *, const char *, port);
};

static struct reply reply;
static void *(*create_reply)(void *);
static int (*send_reply)(void *);
static const char *(*get_string)(void *, const char *);
static ul (*get_uint)(void *, const char *);
static void (*get_audit_token)(void *, u32 *);
static char *(*describe)(void *);
static void (*release)(void *);

static void find_functions(void)
{
	create_reply = FIND("xpc_dictionary_create_reply");
	send_reply = FIND("xpc_pipe_routine_reply");
	get_string = FIND("xpc_dictionary_get_string");
	get_uint = FIND("xpc_dictionary_get_uint64");
	get_audit_token = FIND("xpc_dictionary_get_audit_token");
	describe = FIND("xpc_copy_description");
	release = FIND("xpc_release");
	reply.set_int = FIND("xpc_dictionary_set_int64");
	reply.set_uint = FIND("xpc_dictionary_set_uint64");
	reply.set_bool = FIND("xpc_dictionary_set_bool");
	reply.set_string = FIND("xpc_dictionary_set_string");
	reply.set_value = FIND("xpc_dictionary_set_value");
	reply.give_send = FIND("xpc_dictionary_set_mach_send");
	reply.give_receive = FIND("xpc_dictionary_set_mach_recv");
}

/* Returns an error, or 0 with *message, which stays null if there is nothing to do */
static int receive(port from, void **message, int *request)
{
	static u32 buf[20000] __attribute__((aligned(16)));
	void *handle = 0, *wrapped;
	int ret;

	*message = 0;
	ret = mach_msg(buf, RECEIVE_MSG | RECEIVE_TIMEOUT | RECEIVE_AUDIT_TRAILER, 0,
		       sizeof(buf), from, 50, 0);
	if (ret)
		return ret;
	*request = buf[5] & 0xffff;
	if ((buf[5] & 0xf0000000) == XPC_EVENT_WAIT)
		return 0;
	if (!(buf[5] & XPC_MESSAGE)) {
		/* From before XPC: say that there is no such request */
		u32 refusal[9] = { buf[0] & 0x1f, sizeof(refusal), buf[2], 0, 0, buf[5] + 100,
				   0, 0, MIG_BAD_ID };

		if (buf[2])
			mach_msg(refusal, SEND_MSG, sizeof(refusal), 0, 0, 0, 0);
		return 0;
	}
	/* The low bits are the request, which the library does not expect */
	buf[5] = XPC_MESSAGE;
	wrapped = CALL(void *, "dispatch_mach_msg_create", void *, ul, void *, void **)
		(buf, ((buf[1] + 3) & ~3) + 52, 0, &handle);
	return CALL(int, "xpc_receive_mach_msg", void *, int, void *, void *, void **)
		(wrapped, 0, 0, 0, message);
}

static int is_in_system(int pid, int server)
{
	for (int i = 0; i < nr_jobs; i++)
		if (jobs[i].pid == pid)
			return jobs[i].is_daemon;
	return pid == server;
}

static long answer(void *message, int request, const u32 *sender, int server)
{
	const char *name = get_string(message, "name");
	struct service *service;

	if (request == EVENT_STREAM && !name) {
		reply.set_value(reply.message, "events",
				CALL(void *, "xpc_array_create", void *, ul)(0, 0));
		reply.set_bool(reply.message, "initial-load-completed", 1);
		return 0;
	}
	if (request == PROPERTY && !name && get_uint(message, "outgsk") == PROPERTY_MANAGER_NAME) {
		reply.set_string(reply.message, "out",
				 is_in_system(sender[5], server) ? "System" : "Aqua");
		return 0;
	}
	if (!name)
		return NO_SERVICE;

	switch (request) {
	case CHECK_IN:
	case LEGACY_CHECK_IN:
		service = add_service(name, -1);
		if (!service || service->checked_in)
			return ALREADY_ACTIVE;
		service->checked_in = 1;
		reply.give_receive(reply.message, "port", service->port);
		return 0;
	case LOOK_UP:
	case LEGACY_LOOK_UP:
		service = find_service(name);
		if (!service)
			return NO_SERVICE;
		start_job(service);
		reply.give_send(reply.message, "port", service->port);
		return 0;
	}
	return BAD_REQUEST;
}

int main(int argc, char **argv)
{
	int verbose = 0, i = 1, server, client = -1, request, status, pid, ret;
	char **client_argv = 0;
	port bootstrap;

	dlopen(FRAMEWORK("CoreFoundation"), RTLD_NOW_GLOBAL);
	find_functions();
	for (; i < argc && argv[i][0] == '-'; i++) {
		if (!strcmp(argv[i], "-v"))
			verbose = 1;
		else if (!strcmp(argv[i], "-j") && i + 1 < argc)
			add_job(argv[++i]);
	}
	if (i == argc)
		return 2;
	for (int k = i; k < argc; k++) {
		if (!strcmp(argv[k], "--")) {
			argv[k] = 0;
			client_argv = argv + k + 1;
			break;
		}
	}

	bootstrap = new_port();
	task_set_special_port(mach_task_self_, TASK_BOOTSTRAP_PORT, bootstrap);
	server = run(argv + i);

	for (;;) {
		const char *name;
		u32 sender[8] = {};
		void *message;
		long error;

		ret = receive(bootstrap, &message, &request);
		if (!message) {
			if (ret && ret != TIMED_OUT)
				say("mini-launchd: error %x of a request\n", ret);
			pid = waitpid(-1, &status, WNOHANG);
			if (pid > 0)
				say("mini-launchd: process %d ended, status %x\n", pid, status);
			if (pid > 0 && (pid == server || pid == client))
				return status >> 8;
			continue;
		}

		if (verbose) {
			char *text = describe(message);

			say("mini-launchd: request %d %s\n", request, text);
		}
		reply.message = create_reply(message);
		if (!reply.message) {
			release(message);
			continue;
		}
		get_audit_token(message, sender);
		error = answer(message, request, sender, server);
		name = get_string(message, "name");
		if (error && verbose)
			say("mini-launchd: request %d of %u, %s: error %ld\n", request, sender[5],
			    name ? name : "no name", error);
		reply.set_uint(reply.message, "req_pid", sender[5]);
		reply.set_uint(reply.message, "rec_execcnt", sender[7]);
		if (error)
			reply.set_int(reply.message, "error", error);
		send_reply(reply.message);

		if (client_argv && name && !error && request == LEGACY_CHECK_IN &&
		    !strcmp(name, WINDOW_SERVER_READY)) {
			client = run(client_argv);
			client_argv = 0;
		}
		release(reply.message);
		release(message);
	}
}
