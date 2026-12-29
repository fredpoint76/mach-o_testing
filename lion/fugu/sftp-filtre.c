/*
 * sftp-filtre SFTP-SERVER [ARGUMENT]...: between sshd and sftp-server, for old clients.
 *
 * Before it renames a file, Cyberduck 4.7.3 asks for the REALPATH of the new name, to
 * know if it exists. sftp-server of OpenSSH answers even for a name that does not
 * exist, so Cyberduck tries to delete that file first, and stops. Here, REALPATH of a
 * name that does not exist becomes STAT, and the answer is "No such file".
 */
#include <arpa/inet.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define REALPATH	16
#define STAT		17

static char packet[300000];	/* sftp-server refuses more than 256 KB */

static int copy(int fd, char *data, size_t size, int out)
{
	while (size) {
		ssize_t n = out ? write(fd, data, size) : read(fd, data, size);

		if (n < 0 && errno == EINTR)
			continue;
		if (n <= 0)
			return 0;
		data += n;
		size -= n;
	}
	return 1;
}

int main(int argc, char **argv)
{
	uint32_t size, length;
	struct stat st;
	int p[2];

	if (argc < 2 || pipe(p))
		return 1;
	/* the parent becomes sftp-server: sshd waits for it */
	switch (fork()) {
	case -1:
		return 1;
	case 0:
		break;
	default:
		dup2(p[0], 0);
		close(p[0]);
		close(p[1]);
		execv(argv[1], argv + 1);
		return 1;
	}
	close(p[0]);
	close(1);

	/* size, type, number of the request, then for REALPATH the size of the name and the name */
	while (copy(0, packet, 4, 0)) {
		memcpy(&size, packet, 4);
		size = ntohl(size);
		if (!size || size > sizeof(packet) - 5 || !copy(0, packet + 4, size, 0))
			break;
		if (packet[4] == REALPATH && size > 9) {
			memcpy(&length, packet + 9, 4);
			packet[4 + size] = 0;
			if (ntohl(length) == size - 9 && packet[13] == '/' &&
			    lstat(packet + 13, &st) && errno == ENOENT)
				packet[4] = STAT;
		}
		if (!copy(p[1], packet, size + 4, 1))
			break;
	}
	return 0;
}
