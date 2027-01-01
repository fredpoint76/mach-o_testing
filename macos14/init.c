/*
 * First process of the virtual machine: mount what programs of macOS expect, then
 * run each line of /cmd in the disk of macOS.
 *
 * A tab separates the words of a line, so they can have spaces:
 *
 *   PROGRAM [ARGUMENT]...	run a program until it ends
 *   & PROGRAM [ARGUMENT]...	run a program, and go on at once
 *   wait SECONDS FILE		wait until there is such a file, at most this time
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#define DISK "/m"
/* Folders of root, that dirhelper makes on a Mac */
#define USER_DIR DISK "/private/var/folders/zz/zyxvpxvq6csfxvn_n0000000000000"

static void try_mount(const char *from, const char *to, const char *type, int flags)
{
	if (mount(from, to, type, flags, NULL))
		printf("init: mount %s: %s\n", to, strerror(errno));
}

static void make_dirs(const char *path, mode_t mode)
{
	char copy[300];

	snprintf(copy, sizeof(copy), "%s", path);
	for (char *p = copy + 1; (p = strchr(p, '/')); p++) {
		*p = 0;
		mkdir(copy, 0755);
		*p = '/';
	}
	mkdir(path, mode);
}

static void copy_file(const char *from, const char *to)
{
	int in = open(from, O_RDONLY), out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0755);
	char buf[65536];
	ssize_t size;

	while ((size = read(in, buf, sizeof(buf))) > 0)
		if (write(out, buf, size) != size)
			printf("init: %s: %s\n", to, strerror(errno));
	close(in);
	close(out);
}

/* Our programs go in /t of the disk, which keeps them only if it is not a snapshot */
static void copy_programs(void)
{
	DIR *dir = opendir("/t");
	struct dirent *entry;
	char from[300], to[300];

	mkdir(DISK "/t", 0755);
	while (dir && (entry = readdir(dir))) {
		if (entry->d_name[0] == '.')
			continue;
		snprintf(from, sizeof(from), "/t/%s", entry->d_name);
		snprintf(to, sizeof(to), DISK "/t/%s", entry->d_name);
		copy_file(from, to);
	}
}

static void mount_all(void)
{
	static const char cryptexes[] = DISK "/System/Volumes/Preboot/Cryptexes";

	mkdir(DISK, 0755);
	try_mount("/dev/vda", DISK, "ext4", 0);
	copy_programs();
	try_mount("proc", DISK "/proc", "proc", 0);
	try_mount("sys", DISK "/sys", "sysfs", 0);
	try_mount("dev", DISK "/dev", "devtmpfs", 0);
	try_mount("tmp", DISK "/private/tmp", "tmpfs", 0);

	make_dirs(USER_DIR "/0", 0700);
	make_dirs(USER_DIR "/T", 0700);
	make_dirs(USER_DIR "/C", 0700);
	/*
	 * lsd keeps its database of applications here. It only makes the folder with the
	 * help of the sandbox, but is content to find it.
	 */
	make_dirs(USER_DIR "/0/com.apple.LaunchServices.dv", 0700);

	/* dyld only takes its cache from a Preboot volume which is not the root one */
	mkdir("/cryptexes", 0755);
	try_mount(cryptexes, "/cryptexes", NULL, MS_BIND);
	try_mount("preboot", DISK "/System/Volumes/Preboot", "tmpfs", 0);
	mkdir(cryptexes, 0755);
	try_mount("/cryptexes", cryptexes, NULL, MS_MOVE);
}

static void wait_file(int seconds, const char *path)
{
	for (int i = 0; i < seconds; i++) {
		if (!access(path, F_OK)) {
			printf("init: %s is there\n", path);
			return;
		}
		/* It will not come if what should make it has stopped */
		if (waitpid(-1, NULL, WNOHANG) > 0) {
			printf("init: a program has stopped\n");
			return;
		}
		sleep(1);
	}
	printf("init: no %s after %d seconds\n", path, seconds);
}

static void run(char *line)
{
	char *env[] = { "PATH=/bin:/usr/bin", "HOME=/private/tmp", "TMPDIR=/private/tmp", NULL };
	char *argv[64], *save, *word;
	int argc = 0, background, status;
	pid_t pid;

	for (word = strtok_r(line, "\t", &save); word; word = strtok_r(NULL, "\t", &save))
		if (argc < 63)
			argv[argc++] = word;
	argv[argc] = NULL;
	if (argc == 3 && !strcmp(argv[0], "wait")) {
		wait_file(atoi(argv[1]), argv[2]);
		return;
	}
	background = argc && !strcmp(argv[0], "&");
	if (argc == background)
		return;

	word = argv[background];
	printf("init: run %s\n", word);
	pid = fork();
	if (!pid) {
		setsid();
		execve(word, argv + background, env);
		printf("init: %s: %s\n", word, strerror(errno));
		_exit(127);
	}
	if (background)
		return;
	waitpid(pid, &status, 0);
	if (WIFEXITED(status))
		printf("init: %s: end code %d\n", word, WEXITSTATUS(status));
	else
		printf("init: %s: signal %d\n", word, WTERMSIG(status));
}

static void load_module(const char *path)
{
	int fd = open(path, O_RDONLY);

	/* It is not there if the kernel has it inside */
	if (fd >= 0 && syscall(SYS_finit_module, fd, "", 0))
		printf("init: %s: %s\n", path, strerror(errno));
	close(fd);
}

int main(void)
{
	char commands[8192], *save, *line;
	int fd, size;

	mkdir("/dev", 0755);
	mount("dev", "/dev", "devtmpfs", 0, NULL);
	fd = open("/dev/console", O_RDWR);
	dup2(fd, 0);
	dup2(fd, 1);
	dup2(fd, 2);
	setvbuf(stdout, NULL, _IOLBF, 0);

	load_module("/binfmt_mach-o.ko");
	load_module("/mach.ko");
	mount_all();
	umount2("/dev", MNT_DETACH);

	fd = open("/cmd", O_RDONLY);
	size = read(fd, commands, sizeof(commands) - 1);
	commands[size > 0 ? size : 0] = 0;
	if (chroot(DISK) || chdir("/"))
		perror("init: chroot");
	for (line = strtok_r(commands, "\n", &save); line; line = strtok_r(NULL, "\n", &save))
		run(line);

	printf("init: end\n");
	sync();
	sleep(1);
	reboot(RB_AUTOBOOT);
	return 1;
}
