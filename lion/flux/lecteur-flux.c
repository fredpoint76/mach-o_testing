/*
 * A small reader of news feeds (RSS and Atom), for Camino.
 *
 * Camino does not show feeds: it gives their address, feed://..., to an application.
 * This one receives the Apple event, fetches the feed, writes a page with its
 * articles in the home directory, and opens that page in Camino.
 *
 * With the argument "enregistrer", it only tells LaunchServices that it exists, and
 * becomes the default application for feed: addresses.
 *
 * The text of the feed is not trusted: tags are removed, and only links to http,
 * https and ftp are kept.
 */
typedef unsigned char u8;
typedef unsigned int u32;
typedef const void *ref;

extern ref CFStringCreateWithCString(ref, const char *, u32);
extern u8 CFStringGetCString(ref, char *, long, u32);
extern long CFStringGetLength(ref), CFStringGetMaximumSizeForEncoding(long, u32);
extern ref CFURLCreateWithBytes(ref, const u8 *, long, u32, ref);
extern u8 CFURLCreateDataAndPropertiesFromResource(ref, ref, ref *, ref *, ref, int *);
extern ref CFDataCreate(ref, const void *, long);
extern ref CFXMLTreeCreateFromData(ref, ref, ref, u32, long), CFXMLTreeGetNode(ref);
extern long CFXMLNodeGetTypeCode(ref);
extern ref CFXMLNodeGetString(ref);
extern const void *CFXMLNodeGetInfoPtr(ref);
extern ref CFTreeGetFirstChild(ref), CFTreeGetNextSibling(ref);
extern ref CFDictionaryGetValue(ref, ref);
extern ref CFBundleGetMainBundle(void), CFBundleCopyBundleURL(ref);
extern void CFRelease(ref);

struct desc { u32 type; void *data; } __attribute__((packed, aligned(2)));
struct addrinfo { int flags, family, type, protocol; u32 len; char *name; void *addr; struct addrinfo *next; };
typedef short handler(const void *event, void *reply, void *context);
extern short AEInstallEventHandler(u32, u32, handler *, void *, u8);
extern short AEGetParamPtr(const void *, u32, u32, u32 *, void *, long, long *);
extern int LSRegisterURL(ref, u8), LSSetDefaultHandlerForURLScheme(ref, ref);
extern short AECreateDesc(u32, const void *, long, struct desc *), AEDisposeDesc(struct desc *);
extern short AECreateAppleEvent(u32, u32, const struct desc *, short, int, struct desc *);
extern short AEPutParamPtr(struct desc *, u32, u32, const void *, long);
extern int AESendMessage(const struct desc *, struct desc *, int, long);
extern void RunApplicationEventLoop(void);

extern int open(const char *, int, ...), close(int), mkdir(const char *, unsigned short);
extern long write(int, const void *, unsigned long), read(int, void *, unsigned long);
extern int socket(int, int, int), connect(int, const void *, u32), setsockopt(int, int, int, const void *, u32);
extern int getaddrinfo(const char *, const char *, const struct addrinfo *, struct addrinfo **);
extern void freeaddrinfo(struct addrinfo *);
extern int snprintf(char *, unsigned long, const char *, ...);
extern int strcmp(const char *, const char *), strncmp(const char *, const char *, unsigned long);
extern int strncasecmp(const char *, const char *, unsigned long);
extern unsigned long strlen(const char *);
extern char *strchr(const char *, int), *strstr(const char *, const char *), *getenv(const char *);
extern void *malloc(unsigned long), *realloc(void *, unsigned long), free(void *);
extern void *memcpy(void *, const void *, unsigned long);
extern void exit(int) __attribute__((noreturn));

#define UTF8		0x08000100
#define ELEMENT		2
#define TEXT		6
#define CDATA		7
#define ENTITY		10
#define SPACES		12
/* no metadata, entities replaced, but no external entity */
#define XML_OPTIONS	(1 << 1 | 1 << 2)
#define MAX_DEPTH	50
#define MAX_ITEMS	200
#define MAX_FEED	(8 << 20)

int NXArgc;
char **NXArgv, **environ;
char *__progname = "lecteur-flux";

struct text { char *s; unsigned long size, room; };

static void add(struct text *t, const char *s, unsigned long size)
{
	if (t->size + size + 1 > t->room) {
		char *s2;

		t->room = (t->size + size + 1) * 2;
		s2 = realloc(t->s, t->room);
		if (!s2)
			exit(1);
		t->s = s2;
	}
	memcpy(t->s + t->size, s, size);
	t->size += size;
	t->s[t->size] = 0;
}

static void adds(struct text *t, const char *s)
{
	add(t, s, strlen(s));
}

static void say(const char *what, long value)
{
	char line[200];

	write(2, line, snprintf(line, sizeof(line), "lecteur-flux: %s: %ld\n", what, value));
}

/* an entity of HTML, such as &eacute; or &#233; */
static int entity_size(const char *s)
{
	int i = 1;

	if (s[i] == '#')
		i++;
	while (i < 12 && ((s[i] | 32) >= 'a' && (s[i] | 32) <= 'z' || s[i] >= '0' && s[i] <= '9'))
		i++;
	return i > 1 && s[i] == ';' ? i + 1 : 0;
}

/*
 * Adds a text of the feed. The text can itself be HTML: with @html, the tags are
 * removed and the entities kept. Everything that could make a tag is escaped.
 */
static void add_safe(struct text *t, const char *s, int html, unsigned long max)
{
	unsigned long start = t->size;
	int n;

	for (; s && *s; s++) {
		if (t->size - start > max && (*s & 0xc0) != 0x80) {
			adds(t, "…");
			return;
		}
		if (html && *s == '<') {
			while (*s && *s != '>')
				s++;
			adds(t, " ");
			if (!*s)
				return;
		} else if (html && *s == '&' && (n = entity_size(s))) {
			add(t, s, n);
			s += n - 1;
		} else if (*s == '&') {
			adds(t, "&amp;");
		} else if (*s == '<') {
			adds(t, "&lt;");
		} else if (*s == '>') {
			adds(t, "&gt;");
		} else if (*s == '"') {
			adds(t, "&quot;");
		} else if (*s == '\'') {
			adds(t, "&#39;");
		} else {
			add(t, s, 1);
		}
	}
}

static void add_string(struct text *t, ref string)
{
	long size;
	char *s;

	if (!string)
		return;
	size = CFStringGetMaximumSizeForEncoding(CFStringGetLength(string), UTF8) + 1;
	s = malloc(size);
	if (s && CFStringGetCString(string, s, size, UTF8))
		adds(t, s);
	free(s);
}

/* CoreFoundation leaves &lt; and &#233; as nodes, whose names are "lt" and "#233" */
static void add_entity(struct text *t, ref string)
{
	static const char names[][6] = { "lt", "<", "gt", ">", "amp", "&", "quot", "\"", "apos", "'" };
	char name[16], c[4];
	u32 n = 0;
	int i, digit, hexa;

	if (!string || !CFStringGetCString(string, name, sizeof(name), UTF8))
		return;
	for (i = 0; i < 10; i += 2) {
		if (!strcmp(name, names[i])) {
			adds(t, names[i + 1]);
			return;
		}
	}
	if (name[0] != '#')
		return;
	hexa = (name[1] | 32) == 'x';
	for (i = 1 + hexa; name[i]; i++) {
		digit = name[i] <= '9' ? name[i] - '0' : (name[i] | 32) - 'a' + 10;
		if (digit < 0 || digit >= (hexa ? 16 : 10) || n > 0x10ffff)
			return;
		n = n * (hexa ? 16 : 10) + digit;
	}
	if (n < 32 && n != 9 && n != 10 && n != 13 || n > 0x10ffff || n >> 11 == 0x1b)
		return;
	i = n < 0x80 ? 0 : n < 0x800 ? 1 : n < 0x10000 ? 2 : 3;
	digit = i;
	for (; i > 0; i--, n >>= 6)
		c[i] = 0x80 | (n & 0x3f);
	c[0] = digit ? (0xff00 >> (digit + 1) & 0xff) | n : n;
	add(t, c, digit + 1);
}

/* all the text under a node */
static void add_content(struct text *t, ref tree, int depth)
{
	if (depth > MAX_DEPTH)
		return;
	for (ref child = CFTreeGetFirstChild(tree); child; child = CFTreeGetNextSibling(child)) {
		ref node = CFXMLTreeGetNode(child);
		long type = CFXMLNodeGetTypeCode(node);

		if (type == TEXT || type == CDATA || type == SPACES)
			add_string(t, CFXMLNodeGetString(node));
		else if (type == ENTITY)
			add_entity(t, CFXMLNodeGetString(node));
		else
			add_content(t, child, depth + 1);
	}
}

/* the name of an element, with its prefix; empty for another node */
static void get_name(ref tree, char name[64])
{
	ref node = CFXMLTreeGetNode(tree);

	if (CFXMLNodeGetTypeCode(node) != ELEMENT ||
	    !CFStringGetCString(CFXMLNodeGetString(node), name, 64, UTF8))
		name[0] = 0;
}

static void add_attribute(struct text *t, ref tree, const char *name)
{
	const ref *info = CFXMLNodeGetInfoPtr(CFXMLTreeGetNode(tree));
	ref key;

	if (!info || !info[0])
		return;
	key = CFStringCreateWithCString(0, name, UTF8);
	add_string(t, CFDictionaryGetValue(info[0], key));
	CFRelease(key);
}

static int is_web(const char *s)
{
	return s && (!strncasecmp(s, "http://", 7) || !strncasecmp(s, "https://", 8) ||
		     !strncasecmp(s, "ftp://", 6));
}

static void add_article(struct text *page, ref item)
{
	struct text title = {}, link = {}, date = {}, summary = {}, other = {};
	const char *start;
	char name[64];

	for (ref child = CFTreeGetFirstChild(item); child; child = CFTreeGetNextSibling(child)) {
		get_name(child, name);
		if (!strcmp(name, "title") && !title.size) {
			add_content(&title, child, 0);
		} else if (!strcmp(name, "link") && !link.size) {
			struct text rel = {};

			add_attribute(&rel, child, "rel");
			if (!rel.size || !strcmp(rel.s, "alternate")) {
				add_attribute(&link, child, "href");
				if (!link.size)
					add_content(&link, child, 0);
			}
			free(rel.s);
		} else if ((!strcmp(name, "pubDate") || !strcmp(name, "updated") ||
			    !strcmp(name, "published") || !strcmp(name, "dc:date")) && !date.size) {
			add_content(&date, child, 0);
		} else if ((!strcmp(name, "description") || !strcmp(name, "summary")) && !summary.size) {
			add_content(&summary, child, 0);
		} else if ((!strcmp(name, "content") || !strcmp(name, "content:encoded")) && !other.size) {
			add_content(&other, child, 0);
		}
	}
	for (start = link.s; start && (*start == ' ' || *start == '\n' || *start == '\t' || *start == '\r'); start++)
		;
	adds(page, "<div class=\"article\"><h2>");
	if (is_web(start)) {
		adds(page, "<a href=\"");
		add_safe(page, start, 0, 2000);
		adds(page, "\">");
	}
	if (title.size)
		add_safe(page, title.s, 1, 500);
	else
		adds(page, "Sans titre");
	adds(page, is_web(start) ? "</a></h2><p class=\"date\">" : "</h2><p class=\"date\">");
	add_safe(page, date.s, 0, 100);
	adds(page, "</p><p>");
	add_safe(page, summary.size ? summary.s : other.s, 1, 1500);
	adds(page, "</p></div>\n");
	free(title.s); free(link.s); free(date.s); free(summary.s); free(other.s);
}

/* finds the title of the feed, and its articles */
static void walk(ref tree, struct text *title, struct text *articles, int *count, int depth)
{
	char name[64];

	if (depth > 5)
		return;
	for (ref child = CFTreeGetFirstChild(tree); child; child = CFTreeGetNextSibling(child)) {
		get_name(child, name);
		if (!strcmp(name, "item") || !strcmp(name, "entry")) {
			if (++*count <= MAX_ITEMS)
				add_article(articles, child);
		} else if (!strcmp(name, "title") && !title->size) {
			add_content(title, child, 0);
		} else if (!strcmp(name, "rss") || !strcmp(name, "rdf:RDF") ||
			   !strcmp(name, "feed") || !strcmp(name, "channel")) {
			walk(child, title, articles, count, depth + 1);
		}
	}
}

/*
 * Fetches an http: address without CFNetwork, which finds no network at all when
 * configd does not run. No redirection, and only the answer 200.
 */
static ref fetch_http(const char *address)
{
	struct addrinfo hints = { .type = 1 /* SOCK_STREAM */ }, *list, *a;
	struct { long sec, usec; } limit = { 10, 0 };
	char host[256], request[4600], block[4096], *port;
	const char *path;
	struct text answer = {};
	unsigned long size;
	ref data = 0;
	long n;
	int s = -1;

	if (strncasecmp(address, "http://", 7))
		return 0;
	address += 7;
	for (size = 0; address[size]; size++)
		if ((u8)address[size] <= ' ')
			return 0;
	for (size = 0; address[size] && !strchr("/?#", address[size]); size++)
		;
	path = address + size;
	if (!size || size >= sizeof(host) || *path && *path != '/')
		return 0;
	memcpy(host, address, size);
	host[size] = 0;
	if (strchr(host, '@') || strchr(host, '['))
		return 0;
	n = snprintf(request, sizeof(request), "GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n",
		     *path ? path : "/", host);
	if (n >= (long)sizeof(request))
		return 0;
	port = strchr(host, ':');
	if (port)
		*port++ = 0;
	if (getaddrinfo(host, port && *port ? port : "80", &hints, &list))
		return 0;
	for (a = list; a; a = a->next) {
		s = socket(a->family, a->type, a->protocol);
		if (s < 0)
			continue;
		setsockopt(s, 0xffff, 0x1005, &limit, sizeof(limit)); /* SO_SNDTIMEO */
		setsockopt(s, 0xffff, 0x1006, &limit, sizeof(limit)); /* SO_RCVTIMEO */
		if (!connect(s, a->addr, a->len))
			break;
		close(s);
		s = -1;
	}
	freeaddrinfo(list);
	if (s < 0)
		return 0;
	if (write(s, request, n) == n)
		while (answer.size < MAX_FEED && (n = read(s, block, sizeof(block))) > 0)
			add(&answer, block, n);
	close(s);
	if (answer.size > 12 && !strncmp(answer.s, "HTTP/1.", 7) && !strncmp(answer.s + 8, " 200", 4)) {
		const char *body = strstr(answer.s, "\r\n\r\n");

		if (body)
			data = CFDataCreate(0, body + 4, answer.s + answer.size - body - 4);
	}
	free(answer.s);
	return data;
}

/* Camino already runs: give it the page with the event that opens an address */
static int open_in_camino(const char *path)
{
	static const char id[] = "org.mozilla.camino";
	struct desc target, event, reply = { 'null', 0 };
	char address[1200];
	int ret;

	snprintf(address, sizeof(address), "file://%s", path);
	ret = AECreateDesc('bund', id, sizeof(id) - 1, &target);
	if (ret)
		return ret;
	ret = AECreateAppleEvent('GURL', 'GURL', &target, -1, 0, &event);
	AEDisposeDesc(&target);
	if (ret)
		return ret;
	ret = AEPutParamPtr(&event, '----', 'utf8', address, strlen(address));
	if (!ret)
		ret = AESendMessage(&event, &reply, 1, -1); /* kAENoReply */
	AEDisposeDesc(&event);
	return ret;
}

static void show(const char *address)
{
	struct text page = {}, title = {}, articles = {};
	ref url, data = 0, tree = 0;
	char fetch[4096], path[1100];
	const char *home = getenv("HOME");
	int error = 0, count = 0, f;

	/* feed://host/... and feed:http://host/... */
	if (!strncasecmp(address, "feed:", 5))
		address += 5;
	snprintf(fetch, sizeof(fetch), "%s%s", address[0] == '/' ? "http:" : "", address);
	if (!is_web(fetch)) {
		say("not an address of the web", 0);
		return;
	}
	url = CFURLCreateWithBytes(0, (const u8 *)fetch, strlen(fetch), UTF8, 0);
	data = fetch_http(fetch);
	if (url && !data && !CFURLCreateDataAndPropertiesFromResource(0, url, &data, 0, 0, &error))
		data = 0;
	if (data)
		tree = CFXMLTreeCreateFromData(0, data, url, XML_OPTIONS, 1);
	if (tree)
		walk(tree, &title, &articles, &count, 0);

	adds(&page, "<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\"><title>");
	add_safe(&page, title.size ? title.s : "Flux", 1, 300);
	adds(&page, "</title><style>body{font-family:Lucida Grande,sans-serif;max-width:45em;margin:2em auto;"
		    "color:#222}h2{font-size:1.1em;margin-bottom:0}.date{color:#777;font-size:.8em;margin:.2em 0}"
		    ".article{border-top:1px solid #ddd}</style></head><body><h1>");
	add_safe(&page, title.size ? title.s : "Flux", 1, 300);
	adds(&page, "</h1><p class=\"date\">");
	add_safe(&page, fetch, 0, 2000);
	adds(&page, "</p>\n");
	if (!data)
		adds(&page, "<p>Le flux n’a pas pu être chargé.</p>");
	else if (!count)
		adds(&page, "<p>Aucun article n’a été trouvé dans ce flux.</p>");
	else
		add(&page, articles.s, articles.size);
	adds(&page, "</body></html>\n");
	say("error of the network", error);
	say("articles", count);

	snprintf(path, sizeof(path), "%s/Library/Caches", home ? home : "/tmp");
	mkdir(path, 0700);
	snprintf(path, sizeof(path), "%s/Library/Caches/flux.html", home ? home : "/tmp");
	f = open(path, 0x601, 0600); /* O_WRONLY | O_CREAT | O_TRUNC */
	if (f < 0) {
		say("cannot write the page", f);
		return;
	}
	if (write(f, page.s, page.size) != (long)page.size)
		say("the page is not complete", page.size);
	close(f);

	say("open in Camino", open_in_camino(path));
	free(page.s); free(title.s); free(articles.s);
}

static short get_url(const void *event, void *reply, void *context)
{
	char address[4000];
	long size = 0;
	u32 type;
	short ret = AEGetParamPtr(event, '----', 'utf8', &type, address, sizeof(address) - 1, &size);

	if (ret || size < 0 || size >= (long)sizeof(address)) {
		say("AEGetParamPtr", ret);
		return ret;
	}
	address[size] = 0;
	show(address);
	return 0;
}

void cmain(long *sp)
{
	NXArgc = (int)sp[0];
	NXArgv = (char **)(sp + 1);
	environ = NXArgv + NXArgc + 1;
	if (NXArgc > 1 && !strcmp(NXArgv[1], "enregistrer")) {
		ref bundle = CFBundleCopyBundleURL(CFBundleGetMainBundle());

		say("LSRegisterURL", LSRegisterURL(bundle, 1));
		say("LSSetDefaultHandlerForURLScheme",
		    LSSetDefaultHandlerForURLScheme(CFStringCreateWithCString(0, "feed", UTF8),
						    CFStringCreateWithCString(0, "org.mach-o.lecteur-flux", UTF8)));
		exit(0);
	}
	say("AEInstallEventHandler", AEInstallEventHandler('GURL', 'GURL', get_url, 0, 0));
	RunApplicationEventLoop();
	exit(0);
}
#ifdef __i386__
__asm__(".globl start\nstart: movl %esp,%eax\n xorl %ebp,%ebp\n andl $-16,%esp\n subl $12,%esp\n pushl %eax\n call cmain\n hlt\n");
#else
__asm__(".globl start\nstart: xorl %ebp,%ebp\n movq %rsp,%rdi\n andq $-16,%rsp\n call _cmain\n hlt\n");
#endif
