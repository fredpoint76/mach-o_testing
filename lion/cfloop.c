/* A CFRunLoop program: repeated timer, signalled source, Mach port source. Exit code 0 if all worked. */
typedef const void *R; typedef unsigned u32;
#ifdef __i386__		/* linked by link386.py, see there */
extern R *__p_kCFRunLoopDefaultMode;
#define kCFRunLoopDefaultMode (*__p_kCFRunLoopDefaultMode)
#else
extern R kCFRunLoopDefaultMode;
#endif
R CFRunLoopGetCurrent(void); void CFRunLoopAddTimer(R,R,R); double CFAbsoluteTimeGetCurrent(void);
R CFRunLoopTimerCreate(R,double,double,unsigned long,long,void(*)(R,void*),void*);
int CFRunLoopRunInMode(R,double,unsigned char); void CFRunLoopStop(R);
struct sctx { long v; void *info; void *f[7]; void (*perform)(void*); };
R CFRunLoopSourceCreate(R,long,struct sctx*); void CFRunLoopAddSource(R,R,R);
void CFRunLoopSourceSignal(R); void CFRunLoopWakeUp(R);
R CFMachPortCreate(R,void(*)(R,void*,long,void*),void*,unsigned char*); R CFMachPortCreateRunLoopSource(R,R,long); u32 CFMachPortGetPort(R);
struct msg { u32 bits,size,remote,local,res; int id; };
int mach_msg(struct msg*,int,u32,u32,u32,u32,u32);
long write(int,const void*,unsigned long); void exit(int) __attribute__((noreturn));
int snprintf(char*,unsigned long,const char*,...); unsigned long strlen(const char*);
int NXArgc; char **NXArgv, **environ; char *__progname = "cfloop";
static int ticks, perf, msgs, rcv_id;
#define P(...) do { char out_[200]; snprintf(out_,sizeof out_,__VA_ARGS__); write(1,out_,strlen(out_)); } while (0)
static void tick(R t, void *i) { P("timer %d\n", ++ticks); if (ticks == 5) CFRunLoopStop(CFRunLoopGetCurrent()); }
static void perform(void *i) { perf++; P("source\n"); }
static void onmsg(R p, void *m, long n, void *i) { msgs++; rcv_id = ((struct msg*)m)->id; P("port message %d\n", rcv_id); }
int cmain(long *sp) {
	NXArgc = (int)sp[0]; NXArgv = (char**)(sp+1); environ = NXArgv+NXArgc+1;
	R rl = CFRunLoopGetCurrent(), mode = kCFRunLoopDefaultMode;
	P("run loop\n");
	struct sctx c = { .perform = perform };
	R s = CFRunLoopSourceCreate(0,0,&c); CFRunLoopAddSource(rl,s,mode); CFRunLoopSourceSignal(s); CFRunLoopWakeUp(rl);
	R mp = CFMachPortCreate(0,onmsg,0,0);
	CFRunLoopAddSource(rl,CFMachPortCreateRunLoopSource(0,mp,0),mode);
	struct msg m = { 20 /* MAKE_SEND */, sizeof m, CFMachPortGetPort(mp), 0, 0, 1234 };
	int kr = mach_msg(&m,1,sizeof m,0,0,0,0); P("send 0x%x\n", kr);
	double t0 = CFAbsoluteTimeGetCurrent();
	CFRunLoopAddTimer(rl,CFRunLoopTimerCreate(0,t0+0.1,0.1,0,0,tick,0),mode);
	int r = CFRunLoopRunInMode(mode,5.0,0);
	int ms = (int)((CFAbsoluteTimeGetCurrent()-t0)*1000);
	P("result %d ticks %d source %d messages %d after %d ms\n", r,ticks,perf,msgs,ms);
	/* 2 is kCFRunLoopRunStopped */
	exit(!(r==2 && ticks==5 && perf==1 && msgs==1 && rcv_id==1234 && ms>=490 && ms<1500));
}
#ifdef __i386__
__asm__(".globl start\nstart: movl %esp,%eax\n xorl %ebp,%ebp\n andl $-16,%esp\n subl $12,%esp\n pushl %eax\n call cmain\n hlt\n");
#else
__asm__(".globl start\nstart: xorl %ebp,%ebp\n movq %rsp,%rdi\n andq $-16,%rsp\n call _cmain\n hlt\n");
#endif
