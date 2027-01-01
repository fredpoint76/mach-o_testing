/*
 * What these programs use of macOS 14, without its headers. Most functions are
 * looked up when the program runs: no library of Apple is needed to build them.
 */
#ifndef COMMON_H
#define COMMON_H

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long ul;
typedef u32 port;

struct point { double x, y; };
struct rect { double x, y, w, h; };

extern int printf(const char *, ...), dprintf(int, const char *, ...);
extern int snprintf(char *, ul, const char *, ...), fflush(void *);
extern void *dlopen(const char *, int), *dlsym(void *, const char *);
extern void *malloc(ul), *memcpy(void *, const void *, ul), *memset(void *, int, ul);
extern int memcmp(const void *, const void *, ul);
extern int strcmp(const char *, const char *);
extern char *strdup(const char *), *strchr(const char *, int), *getenv(const char *);
extern int setenv(const char *, const char *, int), unsetenv(const char *);
extern int open(const char *, int, ...), close(int), ftruncate(int, long);
extern int mkdir(const char *, u16), unlink(const char *);
extern long read(int, void *, ul);
extern void *mmap(void *, ul, int, int, int, long);
extern int munmap(void *, ul);
extern int fork(void), getpid(void), execv(const char *, char *const *);
extern int waitpid(int, int *, int), usleep(u32);
extern void _exit(int) __attribute__((noreturn));
extern int *__error(void);
extern port mach_task_self_;

#define O_RDWR		2
#define O_CREAT		0x200
#define O_TRUNC		0x400
#define O_EXCL		0x800
#define PROT_RW		3
#define MAP_SHARED	1
#define MAP_FAILED	((void *)-1)
#define WNOHANG		1

/* Say something at once: the output is the log of the virtual machine */
#define say(...)	(printf(__VA_ARGS__), fflush(0))

/* A function of a library that is already in the process */
#define FIND(name)	dlsym((void *)-2, name)
#define CALL(type, name, ...)	((type (*)(__VA_ARGS__))FIND(name))

#define FRAMEWORK(name)	"/System/Library/Frameworks/" name ".framework/" name
#define SKYLIGHT	"/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight"
#define RTLD_NOW_GLOBAL	(2 | 8)

#endif
