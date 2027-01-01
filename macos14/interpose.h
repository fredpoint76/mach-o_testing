/* dyld reads this section: calls to the second function go to the first one */
#define INTERPOSE(new, old)						\
	__attribute__((used, section("__DATA,__interpose")))		\
	static const struct { const void *a, *b; } interpose_##old =	\
		{ (const void *)new, (const void *)old };
