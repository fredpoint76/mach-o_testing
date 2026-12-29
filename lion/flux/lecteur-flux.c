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
extern ref CFURLCreateFromFileSystemRepresentation(ref, const u8 *, long, u8);
extern u8 CFURLCreateDataAndPropertiesFromResource(ref, ref, ref *, ref *, ref, int *);
extern ref CFXMLTreeCreateFromData(ref, ref, ref, u32, long), CFXMLTreeGetNode(ref);
extern long CFXMLNodeGetTypeCode(ref);
extern ref CFXMLNodeGetString(ref);
extern const void *CFXMLNodeGetInfoPtr(ref);
extern ref CFTreeGetFirstChild(ref), CFTreeGetNextSibling(ref);
extern ref CFDictionaryGetValue(ref, ref);
extern ref CFArrayCreate(ref, const ref *, long, const void *);
extern ref CFBundleGetMainBundle(void), CFBundleCopyBundleURL(ref);
extern void CFRelease(ref);
extern const char kCFTypeArrayCallBacks[];

struct spec { ref app, items; const void *parameters; u32 flags; void *context; } __attribute__((packed, aligned(2)));
typedef short handler(const void *event, void *reply, void *context);
extern short AEInstallEventHandler(u32, u32, handler *, void *, u8);
extern short AEGetParamPtr(const void *, u32, u32, u32 *, void *, long, long *);
extern int LSRegisterURL(ref, u8), LSSetDefaultHandlerForURLScheme(ref, ref);
extern int LSFindApplicationForInfo(u32, ref, ref, void *, ref *), LSOpenFromURLSpec(const struct spec *, ref *);
extern void RunApplicationEventLoop(void);

extern int open(const char *, int, ...), close(int), mkdir(const char *, unsigned short);
extern long write(int, const void *, unsigned long);
extern int snprintf(char *, unsigned long, const char *, ...);
extern int strcmp(const char *, const char *), strncmp(const char *, const char *, unsigned long);
extern int strncasecmp(const char *, const char *, unsigned long);
extern unsigned long strlen(const char *);
extern char *strrchr(const char *, int), *getenv(const char *);
extern void *malloc(unsigned long), *realloc(void *, unsigned long), free(void *);
extern void *memcpy(void *, const void *, unsigned long);
extern void exit(int) __attribute__((noreturn));

#define UTF8		0x08000100
#define ELEMENT		2
#define TEXT		6
#define CDATA		7
/* no metadata, entities replaced, but no external entity */
#define XML_OPTIONS	(1 << 1 | 1 << 2)
#define MAX_DEPTH	50
#define MAX_ITEMS	200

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

/* all the text under a node */
static void add_content(struct text *t, ref tree, int depth)
{
	if (depth > MAX_DEPTH)
		return;
	for (ref child = CFTreeGetFirstChild(tree); child; child = CFTreeGetNextSibling(child)) {
		ref node = CFXMLTreeGetNode(child);
		long type = CFXMLNodeGetTypeCode(node);

		if (type == TEXT || type == CDATA)
			add_string(t, CFXMLNodeGetString(node));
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

static void show(const char *address)
{
	struct text page = {}, title = {}, articles = {};
	ref url, data = 0, tree = 0, id, file, app = 0;
	char fetch[4096], path[1100];
	const char *home = getenv("HOME");
	int error = 0, count = 0, f, ret;

	/* feed://host/... and feed:http://host/... */
	if (!strncasecmp(address, "feed:", 5))
		address += 5;
	snprintf(fetch, sizeof(fetch), "%s%s", address[0] == '/' ? "http:" : "", address);
	if (!is_web(fetch)) {
		say("not an address of the web", 0);
		return;
	}
	url = CFURLCreateWithBytes(0, (const u8 *)fetch, strlen(fetch), UTF8, 0);
	if (url && CFURLCreateDataAndPropertiesFromResource(0, url, &data, 0, 0, &error) && data)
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

	id = CFStringCreateWithCString(0, "org.mozilla.camino", UTF8);
	ret = LSFindApplicationForInfo(0, id, 0, 0, &app);
	file = CFURLCreateFromFileSystemRepresentation(0, (const u8 *)path, strlen(path), 0);
	if (!ret && app && file) {
		struct spec spec = { .app = app, .items = CFArrayCreate(0, &file, 1, kCFTypeArrayCallBacks), .flags = 1 };

		ret = LSOpenFromURLSpec(&spec, 0);
	}
	say("open in Camino", ret);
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
__asm__(".globl start\nstart: xorl %ebp,%ebp\n movq %rsp,%rdi\n andq $-16,%rsp\n call _cmain\n hlt\n");
