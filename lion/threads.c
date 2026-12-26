/*
 * Threads and libdispatch. Each step prints a line, so the last line shows
 * where a failure is. An argument limits the run to the first N steps.
 * A second argument, of any value, skips step 4, which needs condition variables.
 * With "abort" as argument, it only calls abort().
 * Exit code: 0, or the number of the step that failed.
 */
typedef unsigned long ul; typedef long long ll;
long write(int,const void*,ul); long read(int,void*,ul); void exit(int) __attribute__((noreturn));
int snprintf(char*,ul,const char*,...); ul strlen(const char*); int usleep(unsigned); int pipe(int*);
typedef void *T; typedef unsigned long long u64;
#ifdef __i386__
typedef struct { long o[11]; } M; typedef struct { long o[7]; } C; typedef struct { long o[32]; } RW; /* 44, 28 and 128 bytes */
#else
typedef struct { long o[8]; } M; typedef struct { long o[6]; } C; typedef struct { long o[25]; } RW; /* 64, 48 and 200 bytes */
#endif
int pthread_create(T*,void*,void*(*)(void*),void*); int pthread_join(T,void**); T pthread_self(void);
int pthread_mutex_init(M*,void*); int pthread_mutex_lock(M*); int pthread_mutex_unlock(M*);
int pthread_cond_init(C*,void*); int pthread_cond_wait(C*,M*); int pthread_cond_broadcast(C*);
struct ts { long s, ns; }; struct tv { long s; int us; };
int pthread_cond_signal(C*); int pthread_cond_timedwait(C*,M*,struct ts*); int gettimeofday(struct tv*,void*);
int pthread_rwlock_init(RW*,void*); int pthread_rwlock_rdlock(RW*); int pthread_rwlock_wrlock(RW*); int pthread_rwlock_unlock(RW*);
void abort(void);
typedef void *D; typedef void (*F)(void*);
D dispatch_get_global_queue(long,ul); D dispatch_group_create(void); void dispatch_group_async_f(D,D,void*,F);
long dispatch_group_wait(D,u64); D dispatch_queue_create(const char*,void*); void dispatch_sync_f(D,void*,F);
D dispatch_semaphore_create(long); long dispatch_semaphore_signal(D); long dispatch_semaphore_wait(D,u64);
u64 dispatch_time(u64,ll); D dispatch_source_create(const void*,ul,ul,D); void dispatch_source_set_event_handler_f(D,F);
void dispatch_source_set_timer(D,u64,u64,u64); void dispatch_resume(D); void dispatch_source_cancel(D);
#ifdef __i386__		/* linked by link386.py, see there */
extern const char *__p__dispatch_source_type_timer, *__p__dispatch_source_type_read;
#define _dispatch_source_type_timer (*__p__dispatch_source_type_timer)
#define _dispatch_source_type_read (*__p__dispatch_source_type_read)
#else
extern const char _dispatch_source_type_timer, _dispatch_source_type_read;
#endif
int NXArgc; char **NXArgv, **environ; char *__progname = "threads";
#define P(...) do { char out_[200]; snprintf(out_,sizeof out_,__VA_ARGS__); write(1,out_,strlen(out_)); } while (0)
#define SEC 1000000000LL
static int step, last = 99;
static void check(int ok, const char *what) {
	P("%d %s: %s\n", ++step, what, ok ? "ok" : "FAILED");
	if (!ok) exit(step);
	if (step >= last) exit(0);
}
static M mu; static C cv; static int go, count; static T ids[8];
static void *ret(void *a) { return (char*)a + 1; }
static void *add(void *a) { for (int i = 0; i < 20000; i++) { pthread_mutex_lock(&mu); count++; pthread_mutex_unlock(&mu); } return 0; }
static void *waitgo(void *a) { pthread_mutex_lock(&mu); while (!go) pthread_cond_wait(&cv,&mu); count++; pthread_mutex_unlock(&mu); return 0; }
static int acount; static D serial, sem;
static void inc(void *a) { __sync_fetch_and_add(&acount,1); }
static void plain(void *a) { count++; }
static void onserial(void *a) { dispatch_sync_f(serial,0,plain); }
static void slow(void *a) { usleep(50000); inc(a); }
static void ontimer(void *a) { if (__sync_add_and_fetch(&acount,1) == 5) dispatch_semaphore_signal(sem); }
static int fds[2]; static char got;
static void onread(void *a) { read(fds[0],&got,1); dispatch_semaphore_signal(sem); }
static C cv2; static int turn;
static void *pong(void *a) { for (int i = 0; i < 2000; i++) { pthread_mutex_lock(&mu); while (!turn) pthread_cond_wait(&cv,&mu); turn = 0; count++; pthread_cond_signal(&cv2); pthread_mutex_unlock(&mu); } return 0; }
static void *late(void *a) { usleep(50000); pthread_mutex_lock(&mu); turn = 1; pthread_cond_signal(&cv); pthread_mutex_unlock(&mu); return 0; }
static struct ts in(int ms) { struct tv v; gettimeofday(&v,0); struct ts t = { v.s + ms/1000, v.us*1000L + ms%1000*1000000L };
	if (t.ns >= SEC) { t.s++; t.ns -= SEC; } return t; }
static int elapsed(struct tv *a) { struct tv b; gettimeofday(&b,0); return (int)((b.s-a->s)*1000 + (b.us-a->us)/1000); }
static RW rw; static int ra, rb, torn;
static void *rwuser(void *a) { for (int i = 0; i < 5000; i++) if (i % 10 == 0) { pthread_rwlock_wrlock(&rw); ra++; rb++; pthread_rwlock_unlock(&rw); }
	else { pthread_rwlock_rdlock(&rw); if (ra != rb) torn = 1; pthread_rwlock_unlock(&rw); } return 0; }
int cmain(long *sp) {
	NXArgc = (int)sp[0]; NXArgv = (char**)(sp+1); environ = NXArgv+NXArgc+1;
	if (NXArgc > 1 && NXArgv[1][0] == 'a') { P("abort\n"); abort(); }
	if (NXArgc > 1) { last = 0; for (char *p = NXArgv[1]; *p; p++) last = last*10 + *p-'0'; }
	T t[8]; void *r = 0; int i, bad = 0;
	pthread_mutex_init(&mu,0); pthread_cond_init(&cv,0);
	bad = pthread_create(&t[0],0,ret,(void*)41); if (!bad) bad = pthread_join(t[0],&r);
	check(!bad && r == (void*)42, "pthread create and join");
	for (i = 0; i < 200 && !bad; i++) { bad = pthread_create(&t[0],0,ret,0); if (!bad) bad = pthread_join(t[0],0); }
	check(!bad, "200 threads in turn");
	for (i = 0; i < 4; i++) bad |= pthread_create(&t[i],0,add,0);
	for (i = 0; i < 4; i++) bad |= pthread_join(t[i],0);
	check(!bad && count == 80000, "contended mutex");
	if (NXArgc > 2) { step++; goto dispatch; }
	count = 0; for (i = 0; i < 4; i++) bad |= pthread_create(&t[i],0,waitgo,0);
	usleep(50000); pthread_mutex_lock(&mu); go = 1; pthread_cond_broadcast(&cv); pthread_mutex_unlock(&mu);
	for (i = 0; i < 4; i++) bad |= pthread_join(t[i],0);
	check(!bad && count == 4, "condition variable");
dispatch:;
	D q = dispatch_get_global_queue(0,0), g = dispatch_group_create();
	for (i = 0; i < 1000; i++) dispatch_group_async_f(g,q,0,inc);
	bad = dispatch_group_wait(g,dispatch_time(0,20*SEC)) != 0;
	check(!bad && acount == 1000, "dispatch group");
	acount = 0; for (i = 0; i < 16; i++) dispatch_group_async_f(g,q,0,slow);
	bad = dispatch_group_wait(g,dispatch_time(0,20*SEC)) != 0;
	check(!bad && acount == 16, "dispatch blocks that sleep");
	count = 0; serial = dispatch_queue_create("serial",0);
	for (i = 0; i < 500; i++) dispatch_group_async_f(g,q,0,onserial);
	bad = dispatch_group_wait(g,dispatch_time(0,20*SEC)) != 0;
	check(!bad && count == 500, "serial queue");
	acount = 0; sem = dispatch_semaphore_create(0);
	D s = dispatch_source_create(&_dispatch_source_type_timer,0,0,q);
	dispatch_source_set_event_handler_f(s,ontimer); dispatch_source_set_timer(s,dispatch_time(0,SEC/50),SEC/50,0); dispatch_resume(s);
	bad = dispatch_semaphore_wait(sem,dispatch_time(0,10*SEC)) != 0; dispatch_source_cancel(s);
	check(!bad && acount >= 5, "dispatch timer");
	bad = pipe(fds); s = dispatch_source_create(&_dispatch_source_type_read,fds[0],0,q);
	dispatch_source_set_event_handler_f(s,onread); dispatch_resume(s); usleep(20000); write(fds[1],"x",1);
	bad |= dispatch_semaphore_wait(sem,dispatch_time(0,10*SEC)) != 0; dispatch_source_cancel(s);
	check(!bad && got == 'x', "dispatch read source");
	if (NXArgc > 2) exit(0);
	pthread_cond_init(&cv2,0); count = 0; bad = pthread_create(&t[0],0,pong,0);
	for (i = 0; i < 2000; i++) { pthread_mutex_lock(&mu); turn = 1; pthread_cond_signal(&cv); while (turn) pthread_cond_wait(&cv2,&mu); pthread_mutex_unlock(&mu); }
	bad |= pthread_join(t[0],0);
	check(!bad && count == 2000, "2000 turns with pthread_cond_signal");
	struct tv a; struct ts w = in(200); gettimeofday(&a,0); pthread_mutex_lock(&mu); turn = 0;
	do i = pthread_cond_timedwait(&cv,&mu,&w); while (!i && !turn); pthread_mutex_unlock(&mu); int ms = elapsed(&a);
	P("returned %d after %d ms\n", i, ms);
	check(i == 60 /* ETIMEDOUT */ && ms >= 195 && ms < 1000, "timed wait that expires");
	w = in(5000); gettimeofday(&a,0); bad = pthread_create(&t[0],0,late,0); pthread_mutex_lock(&mu); i = 0;
	while (!i && !turn) i = pthread_cond_timedwait(&cv,&mu,&w); pthread_mutex_unlock(&mu); ms = elapsed(&a); bad |= pthread_join(t[0],0);
	P("returned %d after %d ms\n", i, ms);
	check(!bad && !i && ms < 2000, "timed wait that is signalled");
	pthread_rwlock_init(&rw,0); for (i = 0; i < 4; i++) bad |= pthread_create(&t[i],0,rwuser,0);
	for (i = 0; i < 4; i++) bad |= pthread_join(t[i],0);
	check(!bad && ra == 2000 && rb == 2000 && !torn, "contended read-write lock");
	exit(0);
}
#ifdef __i386__
__asm__(".globl start\nstart: movl %esp,%eax\n xorl %ebp,%ebp\n andl $-16,%esp\n subl $12,%esp\n pushl %eax\n call cmain\n hlt\n");
#else
__asm__(".globl start\nstart: xorl %ebp,%ebp\n movq %rsp,%rdi\n andq $-16,%rsp\n call _cmain\n hlt\n");
#endif
