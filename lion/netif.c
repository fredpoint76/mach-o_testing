/*
 * Network interfaces, sendfile() and interval timers. Needs the loopback
 * interface to be up; with "eth" as argument, also wants an Ethernet one that
 * is up and has an IPv4 address. Each step prints a line. Exit code: 0, or the
 * number of the step that failed.
 */
typedef unsigned long ul; typedef unsigned u32; typedef unsigned short u16; typedef unsigned char u8; typedef long long ll;
long write(int,const void*,ul); int close(int); void exit(int) __attribute__((noreturn)); int open(const char*,int,...); int unlink(const char*);
int snprintf(char*,ul,const char*,...); ul strlen(const char*); int usleep(unsigned); int fcntl(int,int,...); int strcmp(const char*,const char*);
int *__error(void); void *memset(void*,int,ul); int memcmp(const void*,const void*,ul);
typedef void *T; int pthread_create(T*,void*,void*(*)(void*),void*); int pthread_join(T,void**);
int socket(int,int,int); int bind(int,const void*,u32); int listen(int,int); int accept(int,void*,u32*); int connect(int,const void*,u32);
long recv(int,void*,ul,int); int getsockname(int,void*,u32*); int shutdown(int,int);
struct pfd { int fd; short ev, rev; }; int poll(struct pfd*,u32,int);
struct ifa { struct ifa *next; char *name; u32 flags; u8 *addr, *mask, *dst; void *data; };
int getifaddrs(struct ifa**); void freeifaddrs(struct ifa*); u32 if_nametoindex(const char*); char *if_indextoname(u32,char*);
const char *inet_ntop(int,const void*,char*,u32);
struct iov { void *b; ul n; }; struct hdtr { struct iov *h; int nh; struct iov *t; int nt; };
int sendfile(int,int,ll,ll*,struct hdtr*,int);
struct tv { long s; int us; }; struct itv { struct tv every, in; };
int setitimer(int,const struct itv*,struct itv*); int getitimer(int,struct itv*); void (*signal(int,void(*)(int)))(int); int gettimeofday(struct tv*,void*);
struct in4 { u8 len, fam; u16 port; u32 addr; u8 zero[8]; };
#define LO 0x0100007f
int NXArgc; char **NXArgv, **environ; char *__progname = "netif";
#define errno (*__error())
#define P(...) do { char out_[300]; snprintf(out_,sizeof out_,__VA_ARGS__); write(1,out_,strlen(out_)); } while (0)
static int step;
static void check(int ok, const char *what) {
	int e = errno;
	P("%d %s: %s\n", ++step, what, ok ? "ok" : "FAILED");
	if (!ok) { P("errno %d\n", e); exit(step); }
}
#define SIZE (5 * 1024 * 1024 + 123)
static u8 data[SIZE], back[SIZE + 100]; static int lfd, delay;
static void *reader(void *a) {
	long n = 0, r; int fd = accept(lfd,0,0);
	if (delay) usleep(300000);
	while (n < (long)sizeof back && (r = recv(fd,back+n,sizeof back - n,0)) > 0) n += r;
	close(fd); return (void*)n;
}
static struct in4 at;
static int client(T *t, int wait) {
	int fd = socket(2,1,0); delay = wait; memset(back,0,sizeof back);
	if (pthread_create(t,0,reader,0) || connect(fd,&at,16)) return -1;
	return fd;
}
static volatile int alarms; static void onalarm(int s) { if (s == 14) alarms++; }
int cmain(long *sp) {
	NXArgc = (int)sp[0]; NXArgv = (char**)(sp+1); environ = NXArgv+NXArgc+1;
	int eth = NXArgc > 1, v4 = 0, v6 = 0, mac = 0, cast = 0, local6 = 0, bad = 0, n = 0; char b[80], name[40] = "";
	struct ifa *all, *i;
	int r = getifaddrs(&all);
	for (i = r ? 0 : all; i; i = i->next) {
		u8 *a = i->addr, *m = i->mask, *d = i->dst; n++;
		if (!a) { P("  %s flags 0x%x no address\n", i->name, i->flags); continue; }
		if (a[1] == 18) {		/* AF_LINK */
			P("  %s flags 0x%x link index %d type %d address %02x:%02x:%02x:%02x:%02x:%02x (%d) data %d\n", i->name, i->flags, *(u16*)(a+2), a[4],
			  a[8+a[5]], a[9+a[5]], a[10+a[5]], a[11+a[5]], a[12+a[5]], a[13+a[5]], a[6], !!i->data);
			if (a[5] != strlen(i->name) || memcmp(a+8,i->name,a[5]) || *(u16*)(a+2) != if_nametoindex(i->name)) bad = 1;
			if (a[4] == 6 && a[6] == 6 && !(i->flags & 8)) { mac++; if (!name[0]) snprintf(name,sizeof name,"%s",i->name); }
		} else if (a[1] == 2) {
			u8 *x = m ? m+4 : a+4, *y = d ? d+4 : a+4;
			P("  %s flags 0x%x IPv4 %d.%d.%d.%d mask %d.%d.%d.%d other %d.%d.%d.%d\n", i->name, i->flags, a[4],a[5],a[6],a[7], x[0],x[1],x[2],x[3], y[0],y[1],y[2],y[3]);
			if (*(u32*)(a+4) == LO) v4++;
			else if (m && d && (i->flags & 2) && *(u32*)(d+4) == (*(u32*)(a+4) | ~*(u32*)(m+4))) cast++;
		} else if (a[1] == 30) {
			P("  %s flags 0x%x IPv6 %s scope %d\n", i->name, i->flags, inet_ntop(30,a+8,b,sizeof b), *(u32*)(a+24));
			if (a[8] == 0xfe) local6++; else if (a[23] == 1) v6++;
		} else bad = 1;
	}
	check(!r && !bad && v4 == 1 && v6 == 1, "getifaddrs");
	if (!r) freeifaddrs(all);
	check(!eth || (mac && cast && local6), eth ? "Ethernet address, broadcast and local IPv6" : "(no Ethernet asked for)");
	u32 x = if_nametoindex("lo"); if (!x) x = if_nametoindex("lo0");
	check(x && if_indextoname(x,b) && b[0] == 'l' && b[1] == 'o', "index and name of the loopback interface");
	if (eth) { x = if_nametoindex(name); check(x && if_indextoname(x,b) && !strcmp(b,name), "index and name of the Ethernet one"); }
	else check(!if_nametoindex("none0"), "no index for an unknown name");

	for (n = 0; n < SIZE; n++) data[n] = n * 7 + (n >> 8);
	unlink("/tmp/netif-test"); int f = open("/tmp/netif-test",0x602,0600); long w = 0, k = 1;
	while (w < SIZE && (k = write(f,data+w,SIZE-w)) > 0) w += k;
	at.len = 16; at.fam = 2; at.addr = LO; u32 len = 16; lfd = socket(2,1,0);
	check(w == SIZE && !bind(lfd,&at,16) && !listen(lfd,5) && !getsockname(lfd,&at,&len), "file and listening socket");

	T t; void *got; int fd = client(&t,0); ll l = 0;
	struct iov h[2] = { { "head", 4 }, { "er:", 3 } }, tr = { ":end", 4 }; struct hdtr hd = { h, 2, &tr, 1 };
	r = sendfile(f,fd,0,&l,&hd,0); n = errno; shutdown(fd,1); pthread_join(t,&got); close(fd);
	P("  returned %d errno %d sent %lld received %ld\n", r, r ? n : 0, l, (long)got);
	check(!r && l == SIZE + 11 && (long)got == SIZE + 11 && !memcmp(back,"header:",7) && !memcmp(back+7,data,SIZE) && !memcmp(back+7+SIZE,":end",4), "sendfile with headers and trailers");

	fd = client(&t,0); l = 1000; r = sendfile(f,fd,4097,&l,0,0); shutdown(fd,1); pthread_join(t,&got); close(fd);
	check(!r && l == 1000 && (long)got == 1000 && !memcmp(back,data+4097,1000), "sendfile of a part");

	fd = client(&t,1); fcntl(fd,4,fcntl(fd,3,0) | 4); ll off = 0; int again = 0;
	for (;;) {
		l = 0; r = sendfile(f,fd,off,&l,0,0); n = errno; off += l;
		if (!r) break;
		if (n != 35 || ++again > 100000) break;
		struct pfd p = { fd, 4, 0 }; poll(&p,1,5000);
	}
	shutdown(fd,1); pthread_join(t,&got); close(fd);
	P("  %d times EAGAIN, sent %lld received %ld\n", again, off, (long)got);
	/* On a busy machine the reader may keep up, and then nothing has to wait */
	check(!r && off == SIZE && (long)got == SIZE && !memcmp(back,data,SIZE),
	      again ? "non-blocking sendfile" : "non-blocking sendfile (EAGAIN not observed)");
	close(f); unlink("/tmp/netif-test");

	struct itv it = { { 0, 50000 }, { 0, 100000 } }, o; struct tv t0, t1; signal(14,onalarm); gettimeofday(&t0,0);
	r = setitimer(0,&it,0) || getitimer(0,&o);
	check(!r && o.every.us == 50000 && !o.in.s && o.in.us > 0 && o.in.us <= 100000, "setitimer and getitimer");
	for (n = 0; n < 500 && alarms < 5; n++) usleep(10000);
	gettimeofday(&t1,0); memset(&it,0,sizeof it); r = setitimer(0,&it,&o);
	int ms = (int)((t1.s-t0.s)*1000 + (t1.us-t0.us)/1000); P("  %d alarms in %d ms\n", alarms, ms);
	check(!r && alarms >= 5 && ms >= 295 && ms < 2000 && o.every.us == 50000, "SIGALRM"); n = alarms; usleep(150000);
	check(alarms == n && !getitimer(0,&o) && !o.in.s && !o.in.us, "timer stopped");
	exit(0);
}
#ifdef __i386__
__asm__(".globl start\nstart: movl %esp,%eax\n xorl %ebp,%ebp\n andl $-16,%esp\n subl $12,%esp\n pushl %eax\n call cmain\n hlt\n");
#else
__asm__(".globl start\nstart: xorl %ebp,%ebp\n movq %rsp,%rdi\n andq $-16,%rsp\n call _cmain\n hlt\n");
#endif
