/*
 * Loader test runner.
 *
 *	run PROGRAM [ARG...]	start a program and tell how it ended
 *	run -b DIR PROGRAM	damage the program in known ways, in DIR: exec
 *				must fail with ENOEXEC
 *	run -f COUNT DIR PROGRAM
 *				damage the headers at random: exec may do
 *				anything, but the kernel must survive
 *	run -d COUNT PROGRAM DYLD
 *				the same with the dynamic linker DYLD that
 *				PROGRAM asks for; DYLD is lost
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static unsigned char image[1 << 20];
static size_t image_size;

/* Return the wait status, or -errno when exec fails */
static int run(const char *path, char **argv, int quiet)
{
	char *envp[] = { "HOME=/", "TEST=yes", NULL };
	int fds[2], err = 0, status;
	pid_t pid;

	if (pipe2(fds, O_CLOEXEC))
		exit(1);
	pid = fork();
	if (!pid) {
		if (quiet) {
			int null = open("/dev/null", O_RDWR);

			dup2(null, 1);
			dup2(null, 2);
		}
		alarm(2);
		execve(path, argv, envp);
		err = errno;
		if (write(fds[1], &err, sizeof(err)) < 0)
			exit(1);
		_exit(0);
	}
	close(fds[1]);
	if (read(fds[0], &err, sizeof(err)) != sizeof(err))
		err = 0;
	close(fds[0]);
	waitpid(pid, &status, 0);
	return err ? -err : status;
}

static void store(const char *path, const unsigned char *data, size_t size)
{
	int fd;

	unlink(path);
	fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0755);
	if (fd < 0 || write(fd, data, size) != (ssize_t)size) {
		perror(path);
		exit(1);
	}
	close(fd);
}

static int run_image(const char *dir, const unsigned char *data, size_t size)
{
	char path[256];
	char *argv[] = { path, NULL };

	snprintf(path, sizeof(path), "%s/damaged", dir);
	store(path, data, size);
	return run(path, argv, 1);
}

static void report(const char *name, int ret)
{
	if (ret < 0)
		printf("%s: exec failed: %s\n", name, strerror(-ret));
	else if (WIFSIGNALED(ret))
		printf("%s: killed by signal %d\n", name, WTERMSIG(ret));
	else
		printf("%s: exit status %d\n", name, WEXITSTATUS(ret));
	fflush(stdout);
}

static void load(const char *path)
{
	int fd = open(path, O_RDONLY);
	ssize_t n = fd < 0 ? -1 : read(fd, image, sizeof(image));

	if (n <= 0) {
		perror(path);
		exit(1);
	}
	image_size = n;
	close(fd);
}

static uint32_t *word(unsigned char *data, size_t off)
{
	return (uint32_t *)(data + off);
}

/* Offset of the first load command of this type, from the second segment */
static size_t find_cmd(uint32_t cmd, int skip)
{
	size_t off = *word(image, 0) == 0xfeedfacf ? 32 : 28;
	uint32_t i;

	for (i = 0; i < *word(image, 16); i++) {
		if (*word(image, off) == cmd && !skip--)
			return off;
		off += *word(image, off + 4);
	}
	fprintf(stderr, "load command not found\n");
	exit(1);
}

static int bad(const char *dir)
{
	int is64 = *word(image, 0) == 0xfeedfacf;
	size_t hdr = is64 ? 32 : 28;
	size_t seg = find_cmd(is64 ? 0x19 : 1, 1), thread = find_cmd(5, 0);
	/* Fields of a segment: vm address and size, file offset and size */
	size_t w = is64 ? 8 : 4;
	size_t addr = seg + 24, size = addr + w, off = size + w, fsize = off + w;
	const struct {
		const char *name;
		size_t off;
		uint32_t val;
	} t[] = {
		{ "wrong endianness",		0, __builtin_bswap32(*word(image, 0)) },
		{ "unknown CPU",		4, 0x12345 },
		{ "not an executable",		12, 6 },
		{ "too many commands",		16, 1000000 },
		{ "no command size",		20, 0 },
		{ "huge command size",		20, 0xfffffffc },
		{ "commands past the end",	20, 0xffff0 },
		{ "empty command",		hdr + 4, 0 },
		{ "unaligned command",		hdr + 4, 57 },
		{ "command too long",		hdr + 4, 0x7ffffffc },
		{ "short segment command",	hdr + 4, 16 },
		{ "segment of the other size",	seg, is64 ? 1 : 0x19 },
		{ "unaligned address",		addr, 0x1000010 },
		{ "address overflow",		is64 ? addr + 4 : addr, 0xfffff000 },
		{ "unaligned offset",		off, 0x10 },
		{ "file size over vm size",	fsize, 0x10000000 },
		{ "size overflow",		is64 ? size + 4 : size, 0xfffff000 },
		{ "thread state too long",	thread + 12, 0xffffffff },
		{ "thread state too short",	thread + 12, 2 },
		{ "unknown thread flavor",	thread + 8, 99 },
		{ "no entry point",		thread, 0x7f },
	};
	static unsigned char copy[sizeof(image)];
	int failed = 0;
	size_t i;

	for (i = 0; i < sizeof(t) / sizeof(*t); i++) {
		int ret;

		memcpy(copy, image, image_size);
		*word(copy, t[i].off) = t[i].val;
		ret = run_image(dir, copy, image_size);
		if (ret != -ENOEXEC) {
			failed++;
			report(t[i].name, ret);
		}
	}
	for (i = 4; i < 64; i += 20) {
		int ret = run_image(dir, image, i);

		if (ret != -ENOEXEC) {
			failed++;
			report("truncated file", ret);
		}
	}
	printf("damaged files: %d not refused\n", failed);
	return failed != 0;
}

/* With a dir, start the damaged file. Else write it to dyld, start program */
static int fuzz(int count, const char *dir, char *program, const char *dyld)
{
	char *argv[] = { program, NULL };
	static unsigned char copy[sizeof(image)];
	int refused = 0, killed = 0, ended = 0, i;
	size_t head = 32 + *word(image, 20);

	srand(1);
	for (i = 0; i < count; i++) {
		int n = 1 + rand() % 4, ret;

		memcpy(copy, image, image_size);
		while (n--)
			copy[rand() % head] = rand() % 3 ? rand() : 0xff;
		if (dir) {
			ret = run_image(dir, copy, image_size);
		} else {
			store(dyld, copy, image_size);
			ret = run(program, argv, 1);
		}
		if (ret < 0)
			refused++;
		else if (WIFSIGNALED(ret))
			killed++;
		else
			ended++;
	}
	printf("fuzz: %d refused, %d killed, %d ended\n", refused, killed, ended);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc == 4 && !strcmp(argv[1], "-b")) {
		load(argv[3]);
		return bad(argv[2]);
	}
	if (argc == 5 && !strcmp(argv[1], "-f")) {
		load(argv[4]);
		return fuzz(atoi(argv[2]), argv[3], NULL, NULL);
	}
	if (argc == 5 && !strcmp(argv[1], "-d")) {
		load(argv[4]);
		return fuzz(atoi(argv[2]), NULL, argv[3], argv[4]);
	}
	if (argc >= 2 && argv[1][0] != '-') {
		report(argv[1], run(argv[1], argv + 1, 0));
		return 0;
	}
	fprintf(stderr, "usage: run PROGRAM [ARG...] | -b DIR PROGRAM | -f COUNT DIR PROGRAM\n"
		"           | -d COUNT PROGRAM DYLD\n");
	return 1;
}
