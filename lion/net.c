/*
 * Sockets, on the loopback interface, which has to be up. Each step prints a
 * line. Exit code: 0, or the number of the step that failed.
 */
typedef unsigned long ul; typedef unsigned u32; typedef unsigned short u16; typedef unsigned char u8;
long write(int,const void*,ul); long read(int,void*,ul); int close(int); void exit(int) __attribute__((noreturn));
int snprintf(char*,ul,const char*,...); ul strlen(const char*); int usleep(unsigned); int unlink(const char*); int fcntl(int,int,...);
int *__error(void); void *memset(void*,int,ul); int memcmp(const void*,const void*,ul);
typedef void *T; int pthread_create(T*,void*,void*(*)(void*),void*); int pthread_join(T,void**);
int socket(int,int,int); int bind(int,const void*,u32); int listen(int,int); int accept(int,void*,u32*); int connect(int,const void*,u32);
long send(int,const void*,ul,int); long recv(int,void*,ul,int); long sendto(int,const void*,ul,int,const void*,u32); long recvfrom(int,void*,ul,int,void*,u32*);
int getsockname(int,void*,u32*); int getpeername(int,void*,u32*); int setsockopt(int,int,int,const void*,u32); int getsockopt(int,int,int,void*,u32*);
int shutdown(int,int); int socketpair(int,int,int,int*); int pipe(int*);
struct tv { long s; int us; }; struct pfd { int fd; short ev, rev; };
int select(int,u32*,u32*,u32*,struct tv*); int poll(struct pfd*,u32,int);
struct iov { void *b; ul n; };
struct mh { void *name; u32 nlen; struct iov *iov; int iovlen; void *ctl; u32 clen; int flags; };
long sendmsg(int,const struct mh*,int); long recvmsg(int,struct mh*,int);
const char *inet_ntop(int,const void*,char*,u32);
/* Darwin addresses start with their length */
struct in4 { u8 len, fam; u16 port; u32 addr; u8 zero[8]; };
struct in6 { u8 len, fam; u16 port; u32 flow; u8 addr[16]; u32 scope; };
struct un { u8 len, fam; char path[104]; };
#define SOL 0xffff
#define LO 0x0100007f
int NXArgc; char **NXArgv, **environ; char *__progname = "net";
#define errno (*__error())
#define P(...) do { char out_[200]; snprintf(out_,sizeof out_,__VA_ARGS__); write(1,out_,strlen(out_)); } while (0)
static int step;
static void check(int ok, const char *what) {
	int e = errno;
	P("%d %s: %s\n", ++step, what, ok ? "ok" : "FAILED");
	if (!ok) { P("errno %d\n", e); exit(step); }
}
#define SIZE (1 << 20)
static char data[SIZE], back[SIZE]; static int lfd;
static long all(int fd, char *b, long n, int out) {
	long done = 0, r;
	while (done < n && (r = out ? send(fd,b+done,n-done,0) : recv(fd,b+done,n-done,0)) > 0) done += r;
	return done;
}
/* Accept one connection and send back what comes, until the end */
static void *echo(void *a) {
	static char b[8192]; long r; int fd = accept(lfd,0,0);
	if (fd < 0) return (void*)1;
	while ((r = recv(fd,b,sizeof b,0)) > 0) if (all(fd,b,r,1) != r) return (void*)2;
	close(fd); return (void*)(r ? 3l : 0l);
}
static void *sender(void *a) { return (void*)(long)(all((int)(long)a,data,SIZE,1) != SIZE || shutdown((int)(long)a,1)); }
static int stream(const void *addr, u32 len) {
	T t, s; void *r1 = 0, *r2 = 0; int fd = socket(((u8*)addr)[1],1,0); long n; char c;
	memset(back,0,SIZE);
	if (fd < 0 || pthread_create(&t,0,echo,0) || connect(fd,addr,len) || pthread_create(&s,0,sender,(void*)(long)fd)) return 0;
	n = all(fd,back,SIZE,0);
	int end = recv(fd,&c,1,0) == 0;
	pthread_join(s,&r1); pthread_join(t,&r2); close(fd); close(lfd);
	return n == SIZE && end && !r1 && !r2 && !memcmp(data,back,SIZE);
}
int cmain(long *sp) {
	NXArgc = (int)sp[0]; NXArgv = (char**)(sp+1); environ = NXArgv+NXArgc+1;
	int i, one = 1, v, fd, fds[2]; u32 len; long n; char b[64];
	for (i = 0; i < SIZE; i++) data[i] = i * 7 + (i >> 8);

	struct in4 a = { sizeof a, 2, 0, LO }, p; lfd = socket(2,1,0); len = sizeof a;
	check(lfd >= 0 && !setsockopt(lfd,SOL,4,&one,4) && !bind(lfd,&a,sizeof a) && !listen(lfd,5), "TCP socket, bind and listen");
	check(!getsockname(lfd,&a,&len) && len == 16 && a.len == 16 && a.fam == 2 && a.port && a.addr == LO, "getsockname");
	check(inet_ntop(2,&a.addr,b,sizeof b) && !memcmp(b,"127.0.0.1",10), "inet_ntop");
	check(stream(&a,sizeof a), "1 MB through TCP and back");
	fd = socket(2,1,0);
	check(connect(fd,&a,sizeof a) < 0 && errno == 61, "connection refused"); close(fd);

	struct in6 s = { sizeof s, 30 }; s.addr[15] = 1; lfd = socket(30,1,0); len = sizeof s;
	check(lfd >= 0 && !bind(lfd,&s,sizeof s) && !listen(lfd,5) && !getsockname(lfd,&s,&len) && s.len == 28 && s.fam == 30 && stream(&s,sizeof s), "TCP over IPv6");

	struct un u = { sizeof u, 1, "/tmp/net-test" }; unlink(u.path); lfd = socket(1,1,0);
	check(lfd >= 0 && !bind(lfd,&u,sizeof u) && !listen(lfd,5) && stream(&u,sizeof u), "Unix socket"); unlink(u.path);

	/* UDP, with the address of the sender */
	int x = socket(2,2,0), y = socket(2,2,0); struct in4 ax = { 16, 2, 0, LO }, ay = ax; len = 16;
	v = !bind(x,&ax,16) && !bind(y,&ay,16) && !getsockname(x,&ax,&len) && !getsockname(y,&ay,&len);
	n = sendto(x,"hello",5,0,&ay,16); len = sizeof p; memset(&p,0,sizeof p);
	check(v && n == 5 && recvfrom(y,b,sizeof b,0,&p,&len) == 5 && !memcmp(b,"hello",5) && len == 16 && p.len == 16 && p.fam == 2 && p.port == ax.port, "UDP");

	/* select and poll: nothing, then a datagram */
	u32 set[32]; struct tv t = { 0, 50000 }; struct pfd q = { y, 1, 0 };
	memset(set,0,sizeof set); set[y/32] = 1u << y%32; i = select(y+1,set,0,0,&t); v = poll(&q,1,50);
	sendto(x,"a",1,0,&ay,16); set[y/32] = 1u << y%32; t.s = 5;
	check(!i && !v && select(y+1,set,0,0,&t) == 1 && set[y/32] == 1u << y%32 && poll(&q,1,5000) == 1 && q.rev == 1, "select and poll");
	recv(y,b,1,0);

	i = fcntl(y,3,0); v = fcntl(y,4,i | 4);
	check(!v && recv(y,b,1,0) < 0 && errno == 35, "non-blocking receive"); fcntl(y,4,i);
	t.s = 0; t.us = 100000;
	check(!setsockopt(y,SOL,0x1006,&t,sizeof t) && recv(y,b,1,0) < 0 && errno == 35, "SO_RCVTIMEO");
	len = 4; check(!getsockopt(y,SOL,0x1008,&v,&len) && v == 2 && len == 4, "SO_TYPE");

	check(!socketpair(1,1,0,fds) && write(fds[0],"xy",2) == 2 && read(fds[1],b,9) == 2 && b[1] == 'y', "socketpair");
	/* Give the read end of a pipe to the other side */
	int pp[2]; pipe(pp); struct { u32 len; int level, type, fd; } c = { 16, SOL, 1, pp[0] };
	struct iov io = { b, 1 }; struct mh m = { 0, 0, &io, 1, &c, 16, 0 };
	n = sendmsg(fds[0],&m,0); memset(&c,0,sizeof c); m.clen = 16; i = recvmsg(fds[1],&m,0) == 1;
	check(n == 1 && i && c.level == SOL && c.type == 1 && c.fd != pp[0] && write(pp[1],"z",1) == 1 && read(c.fd,b,1) == 1 && *b == 'z', "sendmsg and recvmsg with a descriptor");
	v = setsockopt(fds[0],SOL,0x1022,&one,4); close(fds[1]);
	check(!v && write(fds[0],"x",1) < 0 && errno == 32, "SO_NOSIGPIPE");
	exit(0);
}
#ifdef __i386__
__asm__(".globl start\nstart: movl %esp,%eax\n xorl %ebp,%ebp\n andl $-16,%esp\n subl $12,%esp\n pushl %eax\n call cmain\n hlt\n");
#else
__asm__(".globl start\nstart: xorl %ebp,%ebp\n movq %rsp,%rdi\n andq $-16,%rsp\n call _cmain\n hlt\n");
#endif
