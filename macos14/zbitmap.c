// SPDX-License-Identifier: MIT
/*
 * zbitmap FILE: decompress a file of APFS that 7z leaves compressed with LZBITMAP,
 * which it does not know. 7z writes FILE empty, and next to it:
 *
 *   FILE:com.apple.decmpfs		the kind of compression, and the size
 *   FILE:com.apple.ResourceFork	the compressed blocks, of 64 KB once decompressed
 *
 * They are removed at the end. The format is as libzbitmap describes it:
 * https://github.com/eafer/libzbitmap, Copyright (c) 2022 Corellium LLC, by
 * Ernesto A. Fernández, under the MIT license.
 *
 * A block is made of chunks. In a chunk, each group of 8 bytes has a bitmap: a bit
 * tells if the byte is a new one, or the one a period before. Nibbles say which
 * bitmap comes next: 0 to 2 for a new one, with as many bytes of a new period,
 * 3 to 14 for one of those at the end of the chunk, and 15 to repeat the last one.
 */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define BLOCK_SIZE	65536
#define KIND_LZBITMAP	14	/* In the resource fork */
#define NOT_COMPRESSED	0xff
#define NR_COMMON	12
#define COMMON_SIZE	17	/* 12 times 10 bits */

struct bitmap {
	uint8_t bits, period_size;
};

struct input {
	const uint8_t *data, *periods, *bitmaps, *nibbles, *end;
	int odd;
	struct bitmap common[NR_COMMON];
};

static void __attribute__((noreturn)) fail(const char *what)
{
	fprintf(stderr, "zbitmap: %s\n", what);
	exit(1);
}

static uint32_t read24(const uint8_t *p)
{
	return p[0] | p[1] << 8 | p[2] << 16;
}

static uint8_t next_byte(const uint8_t **p, const uint8_t *end)
{
	if (*p >= end)
		fail("bad chunk");
	return *(*p)++;
}

static int next_nibble(struct input *in)
{
	uint8_t value;

	if (in->nibbles >= in->end)
		fail("bad chunk");
	value = *in->nibbles;
	in->nibbles += in->odd;
	in->odd = !in->odd;
	return in->odd ? value & 15 : value >> 4;
}

static int next_count(struct input *in)
{
	const uint8_t *start = in->nibbles;
	int odd = in->odd, count = 4, more;

	if (next_nibble(in) != 15) {
		in->nibbles = start;
		in->odd = odd;
		return 1;
	}
	do {
		more = next_nibble(in);
		count += more;
	} while (more == 15);
	return count;
}

static void read_chunk(const uint8_t *chunk, size_t size, uint8_t *out, size_t out_size,
		       size_t before)
{
	struct input in = { .end = chunk + size };
	size_t done = 0, period = 8;
	uint32_t offsets[3];

	if (size < 15 + COMMON_SIZE)
		fail("short chunk");
	for (int i = 0; i < 3; i++) {
		offsets[i] = read24(chunk + 6 + 3 * i);
		if (offsets[i] >= size)
			fail("bad chunk");
	}
	in.data = chunk + 15;
	in.periods = chunk + offsets[0];
	in.bitmaps = chunk + offsets[1];
	in.nibbles = chunk + offsets[2];
	for (int i = 0, bit = 0; i < NR_COMMON; i++) {
		for (int j = 0; j < 10; j++, bit++) {
			int value = in.end[bit / 8 - COMMON_SIZE] >> bit % 8 & 1;

			if (j < 8)
				in.common[i].bits |= value << j;
			else
				in.common[i].period_size |= value << (j - 8);
		}
		if (in.common[i].period_size > 2)
			fail("bad chunk");
	}

	while (done < out_size) {
		int kind = next_nibble(&in);
		/* For the last 8 bytes, there is no place for a count */
		int count = out_size - done <= 8 ? 1 : next_count(&in);

		if (kind == 15)
			fail("bad chunk");
		for (; count && done < out_size; count--) {
			struct bitmap bitmap;

			if (kind > 2)
				bitmap = in.common[kind - 3];
			else
				bitmap = (struct bitmap){ next_byte(&in.bitmaps, in.end), kind };
			if (bitmap.period_size) {
				period = next_byte(&in.periods, in.end);
				if (bitmap.period_size == 2)
					period |= next_byte(&in.periods, in.end) << 8;
			}
			for (int i = 0; i < 8 && done < out_size; i++, done++) {
				if (bitmap.bits >> i & 1)
					out[done] = next_byte(&in.data, in.end);
				else if (period && period <= before + done)
					out[done] = *(out + done - period);
				else
					fail("bad period");
			}
		}
	}
}

static void read_block(const uint8_t *in, size_t size, uint8_t *out, size_t out_size)
{
	const uint8_t *end = in + size;
	size_t done = 0;

	/* Compression would have made this one longer */
	if (size == out_size + 1 && *in == NOT_COMPRESSED) {
		memcpy(out, in + 1, out_size);
		return;
	}
	if (size < 4 || memcmp(in, "ZBM\x09", 4))
		fail("a block is not LZBITMAP");
	for (in += 4; done < out_size;) {
		size_t length, chunk_size;

		if (end - in < 6)
			fail("short block");
		length = read24(in);
		chunk_size = read24(in + 3);
		if (length < 6 || length > (size_t)(end - in) || !chunk_size ||
		    chunk_size > out_size - done)
			fail("bad block");
		if (length == chunk_size + 6)
			memcpy(out + done, in + 6, chunk_size);
		else
			read_chunk(in, length, out + done, chunk_size, done);
		in += length;
		done += chunk_size;
	}
}

static const uint8_t *map_file(const char *path, size_t *size)
{
	struct stat stat;
	void *data;
	int fd = open(path, O_RDONLY);

	if (fd < 0 || fstat(fd, &stat) || !stat.st_size)
		fail(path);
	*size = stat.st_size;
	data = mmap(NULL, *size, PROT_READ, MAP_PRIVATE, fd, 0);
	if (data == MAP_FAILED)
		fail(path);
	close(fd);
	return data;
}

int main(int argc, char **argv)
{
	char info_path[4096], fork_path[4096];
	const uint8_t *info, *fork;
	size_t info_size, fork_size, nr_blocks;
	uint32_t kind, *offsets;
	uint64_t size;
	uint8_t *out;
	int fd;

	if (argc != 2)
		fail("use: zbitmap FILE");
	snprintf(info_path, sizeof(info_path), "%s:com.apple.decmpfs", argv[1]);
	snprintf(fork_path, sizeof(fork_path), "%s:com.apple.ResourceFork", argv[1]);
	info = map_file(info_path, &info_size);
	fork = map_file(fork_path, &fork_size);
	if (info_size < 16 || memcmp(info, "fpmc", 4))
		fail("not a compressed file");
	memcpy(&kind, info + 4, 4);
	memcpy(&size, info + 8, 8);
	if (kind != KIND_LZBITMAP || !size)
		fail("another compression");

	/* First, where each block starts, and where the last one ends */
	nr_blocks = (size + BLOCK_SIZE - 1) / BLOCK_SIZE;
	offsets = malloc((nr_blocks + 1) * 4);
	if (!offsets || fork_size < (nr_blocks + 1) * 4)
		fail("short resource fork");
	memcpy(offsets, fork, (nr_blocks + 1) * 4);

	fd = open(argv[1], O_RDWR | O_CREAT | O_TRUNC, 0755);
	if (fd < 0 || ftruncate(fd, size))
		fail(argv[1]);
	out = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (out == MAP_FAILED)
		fail(argv[1]);
	for (size_t i = 0; i < nr_blocks; i++) {
		size_t left = size - i * BLOCK_SIZE;

		if (offsets[i] > offsets[i + 1] || offsets[i + 1] > fork_size)
			fail("bad resource fork");
		read_block(fork + offsets[i], offsets[i + 1] - offsets[i], out + i * BLOCK_SIZE,
			   left < BLOCK_SIZE ? left : BLOCK_SIZE);
	}
	if (munmap(out, size) || close(fd))
		fail(argv[1]);
	unlink(info_path);
	unlink(fork_path);
	return 0;
}
