/* What PicoLyne programs need: texts, lists, pins, time. Included by libc.c.
 * A variable owns its text or list. What an expression makes on the way is on a chain and goes away at the end of
 * the statement (mark, release), so there is no garbage collector and no pause. */
struct temp { struct temp *next; int what; };		/* in front of every text and list; what: 0 for a text */
enum { L_INT = 1, L_FLOAT, L_TEXT, L_BOOL, L_RECORD, L_LIST, L_DICT = 128 };	/* what: the size of an element << 8 | what it is; a dictionary has L_DICT and what its values are */
struct list { u32 n, room; char *p; u32 own; };	/* the compiler knows these places; own: which words of an element are texts or lists of their own */
struct dict { struct list l; u16 *ix; u32 nix; };	/* elements are key and value, in the order in which they came; from 9 on ix finds them */
#define HEAD(t) ((struct temp *)((char *)(t) - 8))
#define WHAT(l) (HEAD(l)->what)
#define ESIZE(l) ((u32)WHAT(l) >> 8)
#define KIND(l) (WHAT(l) & 127)
/* An error ends the program, or inside of try it is remembered: then everybody returns something harmless and the
 * program looks at S->failed after each call that can go wrong. */
static void scr_end(void);
void pl_stop(const char *m, int line)
{ if (S->catch) { if (!S->failed) { S->failed = 1; S->why = strdup(m); S->line_ = line; } return; } scr_end(); fflush(NULL); if (line) snprintf32(S->small, 64, "line %d: ", line), fputs_err(S->small); fputs_err(m); fputs_err("\n"); exit(1); }
static void stop_(int line, const char *f, ...) { char b[96]; va_list a; va_start(a, f); tomem(b, 96, f, a, 2); va_end(a); pl_stop(b, line); }
FAST static void *need(u32 n) { void *p = malloc(n); if (!p) S->catch = 0, pl_stop("out of memory", 0); return p; }
FAST void *pl_mark(void) { return S->temps; }
FAST static void drop(void *v) { struct list *l = v; u32 i, k, o; if (!v) return; if (WHAT(l)) { if (l->own) for (i = 0; i < l->n; i++) for (k = 0, o = l->own; o; k++, o >>= 1) if (o & 1) drop(((void **)(l->p + i * ESIZE(l)))[k]); free(l->p); if (WHAT(l) & L_DICT) free(((struct dict *)l)->ix); } free(HEAD(v)); }
FAST void pl_release(void *m) { struct temp *t; while ((t = S->temps) != m && t) { S->temps = t->next; drop(t + 1); } }
static void *chain(void *v) { HEAD(v)->next = S->temps; S->temps = HEAD(v); return v; } static void *unchain(void *v) { S->temps = HEAD(v)->next; return v; }	/* v is the last one */
static char *room_(u32 n) { struct temp *t = need(n + 9); t->what = 0; ((char *)(t + 1))[n] = 0; return chain(t + 1); }	/* a text on the chain */
FAST static char *bring(const char *s, u32 n) { char *p = room_(n); memcpy(p, s, n); return p; }
FAST static struct temp **onchain(const void *v) { struct temp **p; int k = 0; if (v) for (p = &S->temps; *p && k < 8; p = &(*p)->next, k++) if (*p == HEAD(v)) return p; return NULL; }
char *pl_keep(const char *s) { return onchain(s) ? (char *)s : bring(s ? s : "", s ? strlen(s) : 0); }
char *pl_new(const char *s) { return bring(s ? s : "", s ? strlen(s) : 0); }
char *pl_own(char *old, const char *s)	/* the new content of a variable; what is on the chain is taken as it is */
{ char *p; struct temp **t; if (!s) { drop(old); return NULL; } if ((t = onchain(s))) *t = (*t)->next, p = (char *)s; else p = unchain(bring(s, strlen(s))); drop(old); return p; }
FAST char *pl_tack(char *old, const char *s)	/* old += s, mostly without moving it; where the chain would go on is its length, with the highest bit set */
{ struct temp *t = old ? HEAD(old) : NULL; u32 n = !t ? 0 : (u32)t->next >> 31 ? (u32)t->next << 1 >> 1 : strlen(old), m, r; if (!s) s = ""; m = strlen(s); if (!m && old) return old; r = t ? (((u32 *)t)[-2] & ~3u) - 8 : 0; if (n + m + 9 > r) { if (!(t = realloc(t, n + m + 9 + n / 4))) S->catch = 0, pl_stop("out of memory", 0); t->what = 0; old = (char *)(t + 1); } memcpy(old + n, s, m + 1); t->next = (struct temp *)(n + m | 1u << 31); return old; }
static const char *T0(const char *s) { return s ? s : ""; }
int pl_len(const char *s) { return strlen(T0(s)); }
char *pl_fmt(const char *f, ...) { va_list a, b; u32 n; char *p, t[100]; va_start(a, f); va_copy(b, a); n = tomem(t, 100, f, a, 2); if (n < 100) return bring(t, n); p = room_(n); tomem(p, n + 1, f, b, 2); return p; }
int pl_print(const char *f, ...) { va_list a; int r; va_start(a, f); r = tofile(&S->f[1], f, a, 2); va_end(a); return r; }
char *pl_cat(const char *a, const char *b) { u32 n = pl_len(a), m = pl_len(b); char *p = room_(n + m); memcpy(p, T0(a), n); memcpy(p + n, T0(b), m); return p; }
char *pl_times(const char *a, int k) { u32 n = pl_len(a); char *p; int i; if (k < 0) k = 0; p = room_(n * k); for (i = 0; i < k; i++) memcpy(p + i * n, a, n); return p; }
char *pl_sub(const char *s, int a, int b) { int n = pl_len(s); if (a < 0) a += n; if (b < 0) b += n; if (a < 0) a = 0; if (b > n) b = n; return b > a ? bring(s + a, b - a) : room_(0); }
char *pl_char(const char *s, int i, int line) { int n = pl_len(s); if (i < 0) i += n; if (i < 0 || i >= n) { stop_(line, "no character %d in a text of %d", i, n); return room_(0); } return bring(s + i, 1); }
char *pl_chr(int c) { char *p = room_(1); p[0] = c; return p; } int pl_ord(const char *s) { return s ? (u8)*s : 0; }
FAST int pl_cmp(const char *a, const char *b) { return strcmp(T0(a), T0(b)); }
char *pl_upper(const char *s) { char *p = bring(T0(s), pl_len(s)), *q; for (q = p; *q; q++) *q = toupper((u8)*q); return p; } char *pl_lower(const char *s) { char *p = bring(T0(s), pl_len(s)), *q; for (q = p; *q; q++) *q = tolower((u8)*q); return p; }
char *pl_strip(const char *s) { u32 n; s = T0(s); while (isspace((u8)*s)) s++; for (n = strlen(s); n && isspace((u8)s[n - 1]); n--) ; return bring(s, n); }
int pl_find(const char *s, const char *t) { const char *p = strstr(T0(s), T0(t)); return p ? p - s : -1; } int pl_has(const char *s, const char *t) { return pl_find(s, t) >= 0; }
int pl_starts(const char *s, const char *t) { return !strncmp(T0(s), T0(t), pl_len(t)); } int pl_ends(const char *s, const char *t) { int n = pl_len(s), m = pl_len(t); return n >= m && !strcmp(T0(s) + n - m, T0(t)); }
int pl_count(const char *s, const char *t) { int n = 0, m = pl_len(t); if (m) for (s = T0(s); (s = strstr(s, t)); s += m) n++; return n; }
char *pl_replace(const char *s, const char *a, const char *b) { u32 m = pl_len(a), k = pl_len(b); char *p = room_(pl_len(s) + pl_count(s, a) * ((int)k - (int)m)), *o = p; const char *q; s = T0(s); if (m) while ((q = strstr(s, a))) { memcpy(o, s, q - s); o += q - s; memcpy(o, b, k); o += k; s = q + m; } strcpy(o, s); return p; }
int pl_isnum(const char *s) { char *e; s = T0(s); strtod64(s, &e); if (e == s) return 0; while (isspace((u8)*e)) e++; return !*e; }
int pl_base(const char *s, int base, int line) { char *e; int v; s = T0(s); v = strtol(s, &e, base); if (!base && *s == '0' && isdigit((u8)s[1])) v = strtol(s, &e, 10); while (isspace((u8)*e)) e++; if (!base && *e == '.') { double d = strtod64(s, &e); v = d; } if (e == s || *e) { stop_(line, "\"%.40s\" is not a number", s); return 0; } return v; }
int pl_int(const char *s, int line) { return pl_base(s, 0, line); }
int pl_pos(const char *s, const char *t, int line) { int k = pl_find(s, t); if (k < 0) stop_(line, "\"%.40s\" is not in this text", t); return k; }
float pl_float(const char *s, int line) { if (!pl_isnum(s)) { stop_(line, "\"%.40s\" is not a number", s); return 0; } return strtod64(s, NULL); }
static char *cut(const char *s, int l, int r) { u32 n; s = T0(s); if (l) while (isspace((u8)*s)) s++; n = strlen(s); if (r) while (n && isspace((u8)s[n - 1])) n--; return bring(s, n); }
char *pl_lstrip(const char *s) { return cut(s, 1, 0); } char *pl_rstrip(const char *s) { return cut(s, 0, 1); } int pl_isdigit(const char *s) { s = T0(s); if (!*s) return 0; while (isdigit((u8)*s)) s++; return !*s; }
char *pl_pad(const char *s, int w, int how, int fill) { int n = pl_len(s), l = how == '<' ? 0 : how == '^' ? (w - n) / 2 : w - n; char *p; if (w <= n) return pl_new(s); p = room_(w); memset(p, fill, w); memcpy(p + l, T0(s), n); return p; }
char *pl_ljust(const char *s, int w) { return pl_pad(s, w, '<', ' '); } char *pl_rjust(const char *s, int w) { return pl_pad(s, w, '>', ' '); } char *pl_center(const char *s, int w) { return pl_pad(s, w, '^', ' '); }
char *pl_bin(int v) { char b[36], *p = b + 35; u32 u = v < 0 ? -(u32)v : (u32)v; *p = 0; do *--p = '0' + (u & 1); while (u >>= 1); *--p = 'b'; *--p = '0'; if (v < 0) *--p = '-'; return bring(p, strlen(p)); }
/* a part, as in Python: [a:b:step]; NONE stands for what is not written */
#define NONE (-0x7fffffff - 1)
static int part(int n, int *a, int *b, int st) { if (*a == NONE) *a = st > 0 ? 0 : n - 1; else { if (*a < 0) *a += n; if (*a < 0) *a = st > 0 ? 0 : -1; if (*a >= n) *a = st > 0 ? n : n - 1; } if (*b == NONE) *b = st > 0 ? n : -1; else { if (*b < 0) *b += n; if (*b < 0) *b = st > 0 ? 0 : -1; if (*b >= n) *b = st > 0 ? n : n - 1; } return st > 0 ? *b > *a ? (*b - *a + st - 1) / st : 0 : *a > *b ? (*a - *b - st - 1) / -st : 0; }
char *pl_step(const char *s, int a, int b, int st) { int n, i; char *p; if (!st) st = 1; s = T0(s); n = part(strlen(s), &a, &b, st); p = room_(n); for (i = 0; i < n; i++, a += st) p[i] = s[a]; return p; }
/* lists */
static struct list *list_(int what, u32 own) { u32 z = what & L_DICT ? sizeof(struct dict) : sizeof(struct list); struct temp *t = need(z + 8); memset(t, 0, z + 8); t->what = what; ((struct list *)(t + 1))->own = own; return (struct list *)(t + 1); }
struct list *pl_list(int what, u32 own) { return chain(list_(what, own)); }
static void room(struct list *l, u32 n) { char *p; if (n <= l->room) return; if (n < l->room + l->room / 2) n = l->room + l->room / 2; if (!(p = realloc(l->p, n * ESIZE(l)))) S->catch = 0, pl_stop("out of memory", 0); l->p = p; l->room = n; }
FAST void *pl_more(struct list *l) { u32 s = ESIZE(l); if (l->n == l->room) room(l, l->room ? l->room * 2 : 4); return l->p + l->n++ * s; }
static void *dup_(void *v); static void owned(void *p, u32 own) { void **w = p; for (; own; own >>= 1, w++) if (own & 1) *w = dup_(*w); }	/* the words of a new copy */
static void unowned(void *p, u32 own) { void **w = p; for (; own; own >>= 1, w++) if (own & 1) drop(*w); }
static struct list *copy(struct list *l, u32 from, u32 n) { struct list *c = list_(WHAT(l), l->own); u32 i, s = ESIZE(l); if (n) { c->p = need(n * s); c->room = c->n = n; memcpy(c->p, l->p + from * s, n * s); if (l->own) for (i = 0; i < n; i++) owned(c->p + i * s, l->own); } return c; }
static void *dup_(void *v) { if (!v) return NULL; if (WHAT(v)) return copy(v, 0, ((struct list *)v)->n); return unchain(bring(v, strlen(v))); }
struct list *pl_lcopy(struct list *l) { return chain(copy(l, 0, l->n)); }
struct list *pl_lkeep(struct list *l) { return onchain(l) ? l : pl_lcopy(l); }
struct list *pl_lown(struct list *old, struct list *l) { struct temp **t; if (l) { if ((t = onchain(l))) *t = (*t)->next; else l = copy(l, 0, l->n); } drop(old); return l; }
struct list *pl_swap(struct list *old, struct list *l) { l = pl_lown(NULL, l); if (old) HEAD(old)->next = S->late, S->late = HEAD(old); return l; }	/* a function replaces a list of the main program: its caller may still look at the old one */
void pl_late(void) { struct temp *t; while ((t = S->late)) S->late = t->next, drop(t + 1); }
void *pl_take(void **v) { void *r = *v; *v = NULL; return r ? chain(r) : room_(0); }	/* a further result of a function */
FAST struct list *pl_add(struct list *l, int v) { *(int *)pl_more(l) = v; return l; }
struct list *pl_addt(struct list *l, const char *s) { char *t = pl_own(NULL, T0(s)); *(char **)pl_more(l) = t; return l; }
struct list *pl_addl(struct list *l, struct list *v) { v = pl_lown(NULL, v); *(struct list **)pl_more(l) = v; return l; }
struct list *pl_addr(struct list *l, const void *r) { u32 at = (const char *)r - l->p, s = ESIZE(l); int in = l->p && (const char *)r >= l->p && at < l->n * s; void *d = pl_more(l); memcpy(d, in ? l->p + at : r, s); owned(d, l->own); return l; }
void pl_rset(void *d, const void *s, int size, u32 own) { u32 t[32]; if (d == s) return; memcpy(t, s, size); owned(t, own); unowned(d, own); memcpy(d, t, size); }	/* a record gets the value of another one */
void pl_rdrop(void *d, u32 own) { unowned(d, own); }
struct list *pl_rec(int what, u32 own, const void *r) { return pl_addr(pl_list(what, own), r); }	/* a record that is a result: the only element of a list */
struct list *pl_from(int what, const void *p, int n) { struct list *l = pl_list(what, 0); room(l, n); l->n = n; memcpy(l->p, p, n * ESIZE(l)); return l; }
static int where_(struct list *l, int i, int line) { int k = i < 0 ? i + (int)l->n : i; if (k < 0 || k >= (int)l->n) { if (l->n) stop_(line, "no element %d in a list of %d", i, l->n); else pl_stop("the list is empty", line); return -1; } return k; }
void *pl_at(struct list *l, int i, int line) { int k = where_(l, i, line); return k < 0 ? memset(room_(ESIZE(l)), 0, ESIZE(l)) : l->p + k * ESIZE(l); }
static void out_(struct list *l, u32 k) { u32 s = ESIZE(l); char *p = l->p + k * s; memmove(p, p + s, (--l->n - k) * s); memset(l->p + l->n * s, 0, s); }
void pl_del(struct list *l, int i, int line) { int k = where_(l, i, line); if (k < 0) return; unowned(l->p + k * ESIZE(l), l->own); out_(l, k); }
int pl_pop(struct list *l, int i, int line) { int k = where_(l, i, line), v; if (k < 0) return KIND(l) == L_LIST ? (int)pl_list(4 << 8 | L_INT, 0) : l->own ? (int)room_(0) : 0; v = ((int *)l->p)[k]; if (l->own) chain((void *)v); out_(l, k); return v; }
struct list *pl_rpop(struct list *l, int i, int line) { int k = where_(l, i, line); struct list *r; if (k < 0) k = 0, r = pl_list(WHAT(l), l->own), memset(pl_more(r), 0, ESIZE(l)); else r = pl_rec(WHAT(l), l->own, l->p + k * ESIZE(l)), pl_del(l, k, line); return r; }
void *pl_open(struct list *l, int i) { u32 s = ESIZE(l); char *p; pl_more(l); if (i < 0) i += l->n - 1; if (i < 0) i = 0; if (i > (int)l->n - 1) i = l->n - 1; p = l->p + i * s; memmove(p + s, p, (l->n - 1 - i) * s); return memset(p, 0, s); }	/* room for a new element */
void pl_insert(struct list *l, int i, int v) { if (l->own) v = KIND(l) == L_LIST ? (int)pl_lown(NULL, (struct list *)v) : (int)pl_own(NULL, T0((char *)v)); *(int *)pl_open(l, i) = v; }
void pl_clear(struct list *l) { u32 i; if (l->own) for (i = 0; i < l->n; i++) unowned(l->p + i * ESIZE(l), l->own); l->n = 0; if (WHAT(l) & L_DICT) free(((struct dict *)l)->ix), ((struct dict *)l)->ix = NULL; }
struct list *pl_lsub(struct list *l, int a, int b, int st) { u32 s = ESIZE(l); struct list *c; int n, i; if (!st) st = 1; n = part(l->n, &a, &b, st); if (st == 1) return chain(copy(l, n ? a : 0, n)); c = pl_list(WHAT(l), l->own); if (n) room(c, n); for (i = 0; i < n; i++, a += st) memcpy(c->p + i * s, l->p + a * s, s), owned(c->p + i * s, l->own); c->n = n; return c; }
struct list *pl_extend(struct list *l, struct list *m) { u32 s = ESIZE(l), i, n = m->n; if (n) { room(l, l->n + n); for (i = 0; i < n; i++) { char *d = l->p + l->n * s; memcpy(d, m->p + i * s, s); owned(d, l->own); l->n++; } } return l; }
struct list *pl_fill(int what, int v, int n);
struct list *pl_ltimes(struct list *l, int k) { struct list *c = pl_list(WHAT(l), l->own); if (k <= 0 || !l->n) return c; if (!l->own && l->n == 1 && ESIZE(l) == 4) return S->temps = HEAD(c)->next, drop(c), pl_fill(WHAT(l), *(int *)l->p, k); room(c, l->n * k); while (k-- > 0) pl_extend(c, l); return c; }
static int byint(const void *a, const void *b) { int x = *(int *)a, y = *(int *)b; return x < y ? -1 : x > y; } static int byfloat(const void *a, const void *b) { float x = *(float *)a, y = *(float *)b; return x < y ? -1 : x > y; } static int bytext(const void *a, const void *b) { return pl_cmp(*(char **)a, *(char **)b); }
int pl_lcmp(struct list *a, struct list *b);
static int cell(const void *a, const void *b, int k) { return k == L_FLOAT ? byfloat(a, b) : k == L_TEXT ? bytext(a, b) : k == L_LIST ? pl_lcmp(*(void **)a, *(void **)b) : byint(a, b); }
int pl_lcmp(struct list *a, struct list *b) { u32 i; int r; for (i = 0; i < a->n && i < b->n; i++) if ((r = cell(a->p + i * 4, b->p + i * 4, KIND(a)))) return r; return a->n < b->n ? -1 : a->n > b->n; }
/* sorting keeps equal elements in their order: pieces of 8 by insertion, then they are merged */
void pl_sortby(struct list *l, int at, int k, int down)	/* at: which word of a record decides */
{
	u32 s = ESIZE(l), n = l->n, i, j, w; char *a = l->p, *b, t[128]; if (n < 2) return; down = down ? -1 : 1;
	for (i = 0; i < n; i += 8) for (j = i + 1; j < i + 8 && j < n; j++) { u32 m = j; memcpy(t, a + j * s, s); while (m > i && cell(a + (m - 1) * s + at, t + at, k) * down > 0) memcpy(a + m * s, a + (m - 1) * s, s), m--; memcpy(a + m * s, t, s); }
	if (n <= 8) return; b = need(n * s);
	for (w = 8; w < n; w *= 2) { for (i = 0; i < n; i += 2 * w) { u32 m = i + w < n ? i + w : n, e = i + 2 * w < n ? i + 2 * w : n, x = i, y = m, o = i; while (x < m || y < e) if (y >= e || (x < m && cell(a + x * s + at, a + y * s + at, k) * down <= 0)) memcpy(b + o++ * s, a + x++ * s, s); else memcpy(b + o++ * s, a + y++ * s, s); } { char *q = a; a = b; b = q; } }
	free(b); l->p = a; l->room = n;
}
FAST static void sort4(int *a, u32 n, int k)	/* numbers: fractions are ordered like whole numbers once the ones below 0 are turned around */
{
	u32 i, j, w; int *b, *o = a, *to; if (k == L_FLOAT) for (i = 0; i < n; i++) a[i] ^= a[i] >> 31 & 0x7fffffff;
	for (i = 0; i < n; i += 8) for (j = i + 1; j < i + 8 && j < n; j++) { int v = a[j]; u32 m = j; while (m > i && a[m - 1] > v) a[m] = a[m - 1], m--; a[m] = v; }
	if (n > 8) { b = need(n * 4); for (w = 8; w < n; w *= 2) { for (i = 0, to = b; i < n; i += 2 * w) { int *x = a + i, *xe = a + (i + w < n ? i + w : n), *y = xe, *ye = a + (i + 2 * w < n ? i + 2 * w : n); while (x < xe && y < ye) *to++ = *x <= *y ? *x++ : *y++; while (x < xe) *to++ = *x++; while (y < ye) *to++ = *y++; } to = a; a = b; b = to; } if (a != o) memcpy(o, a, n * 4), b = a; free(b); }
	if (k == L_FLOAT) for (i = 0; i < n; i++) o[i] ^= o[i] >> 31 & 0x7fffffff;
}
void pl_sort(struct list *l) { int k = KIND(l); if (k == L_TEXT || k == L_LIST) pl_sortby(l, 0, k, 0); else sort4((int *)l->p, l->n, k); }
void pl_reverse(struct list *l) { u32 s = ESIZE(l) / 4, i, j, k; for (i = 0, j = l->n - 1; i + 1 < l->n && i < j; i++, j--) for (k = 0; k < s; k++) { int *p = (int *)l->p + i * s + k, *q = (int *)l->p + j * s + k, t = *p; *p = *q; *q = t; } }
int pl_index(struct list *l, int v) { u32 i; int k = KIND(l); if (k == L_INT || k == L_BOOL) { int *p = (int *)l->p; for (i = 0; i < l->n; i++) if (p[i] == v) return i; } else for (i = 0; i < l->n; i++) if (!cell(l->p + i * 4, &v, k)) return i; return -1; } int pl_in(struct list *l, int v) { return pl_index(l, v) >= 0; }
int pl_lcount(struct list *l, int v) { u32 i; int n = 0; for (i = 0; i < l->n; i++) n += !cell(l->p + i * 4, &v, KIND(l)); return n; }
int pl_anyof(struct list *l) { u32 i; for (i = 0; i < l->n; i++) if (((int *)l->p)[i] << (KIND(l) == L_FLOAT)) return 1; return 0; }
void pl_remove(struct list *l, int v, int line) { int i = pl_index(l, v); if (i < 0) pl_stop("this value is not in the list", line); else pl_del(l, i, line); }
FAST int pl_sum(struct list *l) { int *p = (int *)l->p, *e = p + l->n, s = 0; while (p < e) s += *p++; return s; } FAST float pl_fsum(struct list *l) { float *p = (float *)l->p, *e = p + l->n, s = 0; while (p < e) s += *p++; return s; }
int pl_best(struct list *l, int max, int line) { u32 i; int *b = pl_at(l, 0, line); if (S->failed) return KIND(l) == L_TEXT ? (int)"" : 0; for (i = 1; i < l->n; i++) { int *p = (int *)l->p + i, c = cell(p, b, KIND(l)); if (max ? c > 0 : c < 0) b = p; } return *b; }
/* as it is printed: o is NULL to count only */
static u32 shown(char *o, void *v); static u32 value_(char *o, int *w, int k) { char *b = o ? o : S->small; if (k == L_LIST) return shown(o, *(void **)w); return snprintf32(b, 32, k == L_FLOAT ? "%k" : k == L_BOOL ? *w ? "true" : "false" : k == L_RECORD ? "{..}" : "%d", *w); }
static u32 quoted(char *o, const char *s) { u32 n = 0; s = T0(s); if (o) o[n] = '"'; n++; for (; *s; s++) { if (*s == '"' || *s == '\\' || *s == '\n') { if (o) o[n] = '\\'; n++; } if (o) o[n] = *s == '\n' ? 'n' : *s; n++; } if (o) o[n] = '"'; return n + 1; }
static u32 one(char *o, int *w, int k) { return k == L_TEXT ? quoted(o, *(char **)w) : value_(o, w, k); }
static u32 shown(char *o, void *v) { struct list *l = v; u32 i, n = 1; int d = WHAT(l) & L_DICT; if (o) *o = d ? '{' : '['; for (i = 0; i < l->n; i++) { int *w = (int *)(l->p + i * ESIZE(l)); if (i) { if (o) memcpy(o + n, ", ", 2); n += 2; } if (d) { n += one(o ? o + n : o, w, l->own & 1 ? L_TEXT : L_INT); if (o) memcpy(o + n, ": ", 2); n += 2; w++; } n += one(o ? o + n : o, w, KIND(l)); } if (o) o[n] = d ? '}' : ']'; return n + 1; }
char *pl_ltext(struct list *l) { char *p = room_(shown(NULL, l)); shown(p, l); return p; }
/* max: how often it is cut; -1 as often as possible, -2 the same, but an end without anything behind it is no piece (lines) */
struct list *pl_cut(const char *s, const char *sep, int max) { struct list *l = pl_list(4 << 8 | L_TEXT, 1); u32 m = pl_len(sep); s = T0(s); for (;; max -= max > 0) { const char *e; char *c; if (!m) { while (isspace((u8)*s)) s++; if (!*s) break; for (e = s; *e && (!max || !isspace((u8)*e)); e++) ; } else if (max == -2 && !*s) break; else if (!max) e = s + strlen(s); else if (!(e = strstr(s, sep))) e = s + strlen(s); c = unchain(bring(s, e - s)); *(char **)pl_more(l) = c; if (!*e) break; s = e + m; } return l; }
struct list *pl_split(const char *s, const char *sep) { return pl_cut(s, sep, -1); }
char *pl_join(const char *sep, struct list *l) { u32 i, n = 0, m = pl_len(sep); char *p, *o; for (i = 0; i < l->n; i++) n += pl_len(((char **)l->p)[i]) + (i ? m : 0); o = p = room_(n); for (i = 0; i < l->n; i++) { if (i) memcpy(o, sep, m), o += m; strcpy(o, T0(((char **)l->p)[i])); o += strlen(o); } return p; }
struct list *pl_fill(int what, int v, int n) { struct list *l = pl_list(what, 0); if (n > 0) { int *p; room(l, n); p = (int *)l->p; l->n = n; for (; n >= 4; n -= 4, p += 4) p[0] = p[1] = p[2] = p[3] = v; while (n--) *p++ = v; } return l; }
/* dictionaries */
#define HASH(k) ((u32)(k) * 2654435769u >> 7)
FAST static u32 hash(struct list *d, int k) { u32 h; const char *s; if (!(d->own & 1)) return HASH(k); for (h = 5381, s = T0((char *)k); *s; s++) h = h * 33 ^ (u8)*s; return h ^ h >> 15; }
#define KEY(d, i) (*(int *)((d)->p + (i) * ESIZE(d)))
static void index_all(struct dict *d) { u32 i, h; if (d->l.n < 9) { free(d->ix); d->ix = NULL; return; } if (!d->ix || d->nix < d->l.n * 3 / 2 || d->nix > d->l.n * 8) { d->nix = 32; while (d->nix < d->l.n * 2) d->nix *= 2; free(d->ix); d->ix = need(d->nix * 2); } memset(d->ix, 0, d->nix * 2); for (i = 0; i < d->l.n; i++) { for (h = hash(&d->l, KEY(&d->l, i)); d->ix[h & (d->nix - 1)]; h++) ; d->ix[h & (d->nix - 1)] = i + 1; } }
FAST static int search(struct list *l, int k)
{
	struct dict *d = (struct dict *)l; u32 i, h, z = ESIZE(l), m; char *p = l->p; if (l->n > 8 && !d->ix) index_all(d);
	if (!(l->own & 1)) { if (!d->ix) { for (i = 0; i < l->n; i++, p += z) if (*(int *)p == k) return i; return -1; } for (m = d->nix - 1, h = HASH(k); (i = d->ix[h & m]); h++) if (*(int *)(p + (i - 1) * z) == k) return i - 1; return -1; }
	if (d->ix) { for (m = d->nix - 1, h = hash(l, k); (i = d->ix[h & m]); h++) if (!pl_cmp(*(char **)(p + (i - 1) * z), (char *)k)) return i - 1; return -1; } for (i = 0; i < l->n; i++, p += z) if (!pl_cmp(*(char **)p, (char *)k)) return i; return -1;
}
int pl_haskey(struct list *d, int k) { return search(d, k) >= 0; }
static void nokey(struct list *d, int k, int line) { if (d->own & 1) stop_(line, "no key \"%.40s\" in the dictionary", k); else stop_(line, "no key %d in the dictionary", k); }
FAST void *pl_get(struct list *d, int k, int line) { int i = search(d, k); if (i >= 0) return d->p + i * ESIZE(d) + 4; nokey(d, k, line); return memset(room_(ESIZE(d)), 0, ESIZE(d)); }
void *pl_getor(struct list *d, int k, void *other) { int i = search(d, k); return i < 0 ? other : d->p + i * ESIZE(d) + 4; }
FAST void *pl_put(struct list *d, int k) { struct dict *x = (struct dict *)d; int i = search(d, k), *p; if (i >= 0) return d->p + i * ESIZE(d) + 4; if (d->own & 1) k = (int)pl_own(NULL, T0((char *)k)); if (d->n > 65000) S->catch = 0, pl_stop("out of memory", 0); p = pl_more(d); memset(p, 0, ESIZE(d)); *p = k; if (x->ix) { if (d->n * 3 / 2 > x->nix) index_all(x); else { u32 h; for (h = hash(d, k); x->ix[h & (x->nix - 1)]; h++) ; x->ix[h & (x->nix - 1)] = d->n; } } return p + 1; }
void pl_unkey(struct list *d, int k, int line) { int i = search(d, k); if (i < 0) { nokey(d, k, line); return; } unowned(d->p + i * ESIZE(d), d->own); out_(d, i); if (((struct dict *)d)->ix) index_all((struct dict *)d); }
struct list *pl_column(struct list *d, int v)	/* the keys, or the values */
{ int text = d->own >> !!v & 1, k = v ? KIND(d) : text ? L_TEXT : L_INT; struct list *l = pl_list(4 << 8 | k, text); u32 i; if (d->n) room(l, d->n); for (i = 0; i < d->n; i++) { void *w = ((void **)(d->p + i * ESIZE(d)))[!!v]; ((void **)l->p)[i] = text ? dup_(w) : w; l->n++; } return l; }
int pl_dcmp(struct list *a, struct list *b) { u32 i; int j; if (a->n != b->n) return 1; for (i = 0; i < a->n; i++) if ((j = search(b, KEY(a, i))) < 0 || cell(&KEY(a, i) + 1, &KEY(b, j) + 1, KIND(a))) return 1; return 0; }
/* a[i] outside of the list: from the end when i is below 0, else it is over. On the stack are the length and i,
 * in r12 is the line; i becomes the right one, the length goes away, all other registers stay as they are. */
int __attribute__((used)) index_(int line, int n, int i) { if (i < 0 && i + n >= 0) return i + n; if (n) stop_(line, "no element %d in a list of %d", i, n); else pl_stop("the list is empty", line); return 0; }
void __attribute__((naked)) pl_index_(void) { __asm__("push {r0-r3, r12, lr}\n mov r0, r12\n ldrd r1, r2, [sp, #24]\n bl index_\n str r0, [sp, #28]\n pop {r0-r3, r12, lr}\n add sp, #4\n bx lr"); }
void pl_zero(int line) { pl_stop("division by zero", line); }
/* try */
void *pl_try(void) { S->catch++; return S->temps; } void pl_tried(void) { S->catch--; } void pl_raise(const char *m, int line) { pl_stop(T0(m), line); }
char *pl_caught(void *m) { char *w = S->why, *t; S->failed = 0; S->catch--; S->why = NULL; pl_release(m); t = bring(T0(w), pl_len(w)); free(w); return t; }
/* for the compiler, when one types at it */
static void began(void)	/* the state of the library at the beginning */
{ S->f[1].fd = 1; S->f[2].fd = 2; S->f[1].wr = S->f[2].wr = 1; S->f[1].buf = S->out; S->f[1].size = 192; S->f[2].buf = S->out + 192; S->f[2].size = 64; S->f[1].line = isatty(1); S->f[2].line = 2; S->seed = 1; }
void pl_begin(char **env) { S->env = env; began(); } void pl_break(int s) { (void)s; S->failed = 1; S->line_ = 0; }
int pl_after(void) { int r = S->failed; pl_release(NULL); fflush(&S->f[1]); if (r) { fputs_err(S->why ? "error: " : "stopped"); fputs_err(T0(S->why)); fputs_err("\n"); free(S->why); S->why = NULL; } S->failed = S->catch = 0; if (S->web > 0) close(S->web - 1); S->web = 0; return r; }
/* numbers */
float fmodf(float, float);
int pl_ipow(int a, int n) { int r = 1; if (n < 0) return a == 1 ? 1 : a == -1 ? n & 1 ? -1 : 1 : 0; for (; n; n >>= 1, a *= a) if (n & 1) r *= a; return r; }
int pl_idiv(int a, int b, int line) { int q; if (!b) { pl_zero(line); return 0; } if (b == -1) return -(u32)a; q = a / b; return q * b != a && (a ^ b) < 0 ? q - 1 : q; } int pl_imod(int a, int b, int line) { int r; if (!b) { pl_zero(line); return 0; } if (b == -1) return 0; r = a % b; return r && (r ^ b) < 0 ? r + b : r; }
float pl_fdiv(float a, float b, int line) { if (b == 0) { pl_zero(line); return 0; } return a / b; } float pl_fmod(float a, float b, int line) { float r; if (b == 0) { pl_zero(line); return 0; } r = fmodf(a, b); return r != 0 && (r < 0) != (b < 0) ? r + b : r; }
void pl_seed(int n) { S->seed = n == 1 ? 2 : n; } int pl_random(int a, int b) { if (S->seed == 1) { int fd = open("/dev/urandom", 0, 0); read(fd, &S->seed, 4); close(fd); S->seed |= 2; } return b < a ? a : a + rand() % (b - a + 1); }
/* files and commands */
char *pl_read(const char *f) { int fd = open(f, 0, 0), r; u32 n = 0, k = 1024; struct temp *t; char *p; if (fd < 0) { stop_(0, "cannot read %.60s", f); return room_(0); } t = need(k + 9); while ((r = read(fd, (char *)(t + 1) + n, k - n)) > 0) if ((n += r) == k) { if (!(t = realloc(t, (k *= 2) + 9))) S->catch = 0, pl_stop("out of memory", 0); } close(fd); t->what = 0; t->next = S->temps; S->temps = t; p = (char *)(t + 1); p[n] = 0; return p; }
static void put_(const char *f, const char *s, int how) { int fd = open(f, 01 | 0100 | how, 0644), n = pl_len(s); if (fd < 0 || write(fd, T0(s), n) != n) stop_(0, "cannot write %.60s", f); if (fd >= 0) close(fd); }
void pl_write(const char *f, const char *s) { put_(f, s, 01000); } void pl_append(const char *f, const char *s) { put_(f, s, 02000); } int pl_exists(const char *f) { u32 k[26]; int e = E, r = SYS(195, f, k, 0); E = e; return r == 0; }
int pl_run(const char *c) { int r = system(c); return r < 0 ? r : r >> 8 & 255; }
/* a file in /tmp that is new and ours: another user may have put one, or a link, where its name can be guessed */
static void ours(const char *t) { int fd; unlink(t); fd = open(t, 01 | 0100 | 0200, 0600); if (fd < 0) stop_(0, "cannot write %.60s", t); else close(fd); }
char *pl_output(const char *c) { char *p, t[24]; u32 n; snprintf32(t, 24, "/tmp/.pl%d", getpid()); ours(t); p = pl_cat("{ ", c); p = pl_cat(p, "\n} >"); pl_run(pl_cat(p, t)); p = pl_read(t); unlink(t); n = strlen(p); if (n && p[n - 1] == '\n') p[n - 1] = 0; return p; }
static char *quote(const char *t) { return pl_cat(pl_cat("'", pl_replace(t, "'", "'\\''")), "'"); }
static char *sent(const char *c, int *st) { char *p, t[24]; snprintf32(t, 24, "/tmp/.pl%d", getpid()); ours(t); *st = pl_run(pl_cat(pl_cat(c, " >"), t)); p = pl_read(t); unlink(t); return p; }
static char *curl(const char *u, const char *body)	/* what is wanted stands before the address: our curl reads no options after it; @ at the beginning would be the name of a file */
{ char *c = "curl -sfL "; if (pl_len(body)) c = *body == '@' ? pl_cat(pl_cat("printf %s ", quote(body)), " | curl -sfL -d @- ") : pl_cat(pl_cat("curl -sfL -d ", quote(body)), " "); return pl_cat(c, quote(u)); }
/* in the background, one after the other; the answer is in a file that gets its name when it is complete */
static char *slot(void) { return pl_fmt("/tmp/.pf%d", getpid()); }
static void onward(void) { if (S->busy || !S->queue || !S->queue->n) return; unlink(slot()); ours(pl_cat(slot(), "t")); pl_run(((char **)S->queue->p)[0]); pl_del(S->queue, 0, 0); S->busy = 1; }
void pl_ask(const char *u, const char *body) { char *f = slot(), *c = pl_cat("{ ", curl(u, body)); if (!S->queue) S->queue = list_(4 << 8 | L_TEXT, 1); pl_addt(S->queue, pl_fmt("%s > %st || : > %st; mv %st %s; } &", c, f, f, f, f)); onward(); }
int pl_answer(void) { return S->busy && pl_exists(slot()); }
char *pl_fetched(void) { char *p; if (!S->busy) return room_(0); while (!pl_exists(slot())) usleep(20000); p = pl_read(slot()); unlink(slot()); S->busy = 0; onward(); return p; }
char *pl_fetch(const char *u, const char *body) { int st; char *p; while (S->busy && !pl_answer()) usleep(20000); p = sent(curl(u, body), &st); if (st) stop_(0, "cannot fetch %.60s", u); return p; }
char *pl_time(const char *f) { return pl_output(pl_len(f) ? pl_cat("date ", quote(pl_cat("+", f))) : "date '+%H:%M:%S'"); }
/* ---- the screen of a terminal: clear, draw, box, colour, key, width, height ----
 * The first of them turns the terminal around: no echo, every key at once, a page of its own. exit() turns it back,
 * and so does Ctrl-C. Places count from 0, 0; what lies outside is not drawn, and a text cannot bring commands along. */
struct scr { u32 old[15]; int raw, page, w, h, now, style, ends; };	/* style: text + 1, ground + 1 << 9, bold, underline, reverse from bit 18; now: what the terminal has */
static struct scr *scr_(void) { if (!S->scr) { S->scr = need(sizeof *S->scr); memset(S->scr, 0, sizeof *S->scr); S->scr->w = 80; S->scr->h = 24; S->scr->now = -1; } return S->scr; }
static void raw_(struct scr *c, int on) { u32 t[15]; if (on) { if (ioctl(0, 0x5401, c->old)) return; memcpy(t, c->old, 60); t[0] &= ~0x400; t[3] &= ~10; ioctl(0, 0x5404, t); c->raw = 1; } else if (c->raw) ioctl(0, 0x5404, c->old), c->raw = 0; }	/* no change of Enter, no lines, no echo; Ctrl-C stays a signal */
static void scr_end(void) { struct scr *c = S->scr; if (!c) return; if (c->page) fputs("\033[0m\033[?25h\033[?1049l", &S->f[1]); fflush(&S->f[1]); raw_(c, 0); c->page = 0; }
static void scr_sig(int s) { exit(128 + s); }
static int sized(struct scr *c) { u16 z[4]; int w = c->w, h = c->h; if (!ioctl(1, 0x5413, z) && z[0] && z[1]) c->w = z[1], c->h = z[0]; return w != c->w || h != c->h; }
static struct scr *page_(int page)
{
	struct scr *c = scr_(); u32 a[5] = { (u32)scr_sig };
	if (!c->raw && !c->page) { if (!c->ends) atexit(scr_end), c->ends = 1; syscall(174, 2, (long)a, 0, 8, 0, 0); syscall(174, 15, (long)a, 0, 8, 0, 0); raw_(c, 1); sized(c); }
	if (page && !c->page) { c->page = 1; S->f[1].line = 0; fputs("\033[?1049h\033[?25l\033[0m\033[2J", &S->f[1]); c->now = 0; }
	return c;
}
static int colour_(const char *s)	/* "red", "white on blue", "bold 204 on 17" */
{
	static const char names[] = "black\0\20red\0\313green\0\116yellow\0\335blue\0\113magenta\0\257cyan\0\120white\0\377grey\0\365gray\0\365orange\0\327pink\0\314brown\0\202dark\0\353"; int st = 0, on = 0; char w[12]; u32 n;
	for (s = T0(s); ; s += n) {
		const char *p; int v = -1; while (*s == ' ') s++; if (!*s) return st; for (n = 0; s[n] && s[n] != ' '; n++) if (n < 11) w[n] = s[n]; w[n < 11 ? n : 11] = 0;
		if (!strcmp(w, "on")) { on = 1; continue; } if (!strcmp(w, "bold")) { st |= 1 << 18; continue; } if (!strcmp(w, "underline")) { st |= 1 << 19; continue; } if (!strcmp(w, "reverse")) { st |= 1 << 20; continue; }
		if (pl_isdigit(w) && atoi(w) < 256) v = atoi(w); else for (p = names; *p; p += strlen(p) + 2) if (!strcmp(p, w)) v = (u8)p[strlen(p) + 1];
		if (v < 0) { stop_(0, "there is no colour \"%.20s\"; there are red green blue .., 0 to 255", w); return st; }
		st = on ? (st & ~(511 << 9)) | (v + 1) << 9 : (st & ~511) | (v + 1);
	}
}
static void wear(struct scr *c, int st) { struct file *f = &S->f[1]; if (c->now == st) return; c->now = st; fputs("\033[0", f); if (st & 1 << 18) fputs(";1", f); if (st & 1 << 19) fputs(";4", f); if (st & 1 << 20) fputs(";7", f); if (st & 511) fprintf32(f, ";38;5;%d", (st & 511) - 1); if (st >> 9 & 511) fprintf32(f, ";48;5;%d", (st >> 9 & 511) - 1); fputs("m", f); }
static void goto_(int x, int y) { fprintf32(&S->f[1], "\033[%d;%dH", y + 1, x + 1); }
void pl_colour(const char *s) { page_(1)->style = colour_(s); }
void pl_leave(void) { if (!S->scr) return; scr_end(); S->scr->style = 0; S->scr->now = -1; S->f[1].line = isatty(1); }	/* back to the lines that stood there before */
void pl_clear_(void) { struct scr *c = page_(1); wear(c, c->style); fputs("\033[2J", &S->f[1]); }
int pl_width(void) { struct scr *c = scr_(); sized(c); return c->w; } int pl_height(void) { struct scr *c = scr_(); sized(c); return c->h; }
void pl_draw(int x, int y, const char *s, const char *how)	/* \n goes on below, at the same x */
{
	struct scr *c = page_(1); struct file *f = &S->f[1]; int st = pl_len(how) ? colour_(how) : c->style, k = x, at = 0; if (S->failed) return; if (!(st >> 9 & 511)) st |= c->style & 511 << 9;
	if (!*(s = T0(s))) goto_(x < 0 ? 0 : x, y < 0 ? 0 : y);
	while (*s) {
		u32 n = 1; u8 b = *s; if (b == '\n') { s++; y++; k = x; at = 0; continue; }
		if (b >= 0xc0) while ((s[n] & 0xc0) == 0x80 && n < 4) n++;
		if (k >= 0 && k < c->w && y >= 0 && y < c->h) { if (!at) { wear(c, st); goto_(k, y); at = 1; } if (b < 32 || b == 127 || (b >= 0x80 && n == 1) || (b == 0xc2 && (u8)s[1] < 0xa0)) fputc(' ', f); else fwrite(s, 1, n, f); }
		k++; s += n;
	}
}
void pl_box(int x, int y, int w, int h)	/* a frame, and nothing inside */
{
	static const char part[] = "\342\224\214\0\342\224\200\0\342\224\220\0\342\224\202\0 \0\0\0\342\224\202\0\342\224\224\0\342\224\200\0\342\224\230"; struct scr *c = page_(1); int i, j; if (w < 2 || h < 2) return;
	for (j = 0; j < h; j++) { int r = (j ? j == h - 1 ? 2 : 1 : 0) * 3, at = 0; if (y + j < 0 || y + j >= c->h) continue; wear(c, c->style); for (i = 0; i < w; i++) if (x + i >= 0 && x + i < c->w) { if (!at) goto_(x + i, y + j), at = 1; fputs(part + 4 * (r + (i ? i == w - 1 ? 2 : 1 : 0)), &S->f[1]); } }
}
static int more_(int ms) { struct { int fd; short want, got; } p = { 0, 1, 0 }; return poll(&p, 1, ms) > 0; }
static int get_(void) { u8 b; int r; while ((r = read(0, &b, 1)) < 0 && E == 4) ; if (r != 1) exit(0); return b; }	/* nobody is there any more */
char *pl_key(int ms)	/* "a", "up", "enter", ..; "" when none came within ms; below 0 it waits as long as it takes */
{
	static const char let[] = "Aup\0Bdown\0Cright\0Dleft\0Hhome\0Fend\0Zshift-tab\0", num[] = "1home\0" "2insert\0" "3delete\0" "4end\0" "5pageup\0" "6pagedown\0" "7home\0" "8end\0";
	struct scr *c = page_(0); u32 from = millis(); int b, n, d = 0; const char *p; char t[8]; fflush(&S->f[1]);
	for (;;) {
		int left = ms < 0 ? 200 : ms - (int)(millis() - from); if (left < 0) left = 0; if (left > 200) left = 200;
		if (sized(c)) return pl_new("resize"); if (!more_(left)) { if (ms >= 0 && (int)(millis() - from) >= ms) return room_(0); continue; }
		b = get_(); if (b == '\r' || b == '\n') return pl_new("enter"); if (b == 9) return pl_new("tab"); if (b == 8 || b == 127) return pl_new("backspace"); if (b && b < 27) { snprintf32(t, 8, "ctrl-%c", b + 96); return pl_new(t); }
		if (b != 27) { if (b < 32) continue; for (t[0] = b, n = 1; b >= 0xc0 && n < (b >= 0xf0 ? 4 : b >= 0xe0 ? 3 : 2) && more_(50); ) t[n++] = get_(); t[n] = 0; return pl_new(t); }
		if (!more_(40)) return pl_new("esc"); b = get_(); if (b != '[' && b != 'O') continue;	/* Alt and a letter */
		for (d = 0; more_(40) && (b = get_()) < '@'; ) if (!d && b >= '0' && b <= '9') d = b;	/* ESC [ 5 ~, ESC [ 1 ; 5 C */
		if (b == '~') { for (p = num; *p; p += strlen(p) + 1) if (*p == d) return pl_new(p + 1); } else for (p = let; *p; p += strlen(p) + 1) if (*p == b) return pl_new(p + 1);
	}
}
char *pl_input(const char *q) { char *p = NULL, b[128]; int n, raw = S->scr && S->scr->raw; if (raw) raw_(S->scr, 0); if (S->scr && S->scr->page) fputs("\033[?25h", &S->f[1]); fputs(T0(q), &S->f[1]); fflush(&S->f[1]); p = fgets(b, 128, &S->f[0]); if (raw) raw_(S->scr, 1); if (S->scr && S->scr->page) fputs("\033[?25l", &S->f[1]); if (!p) { S->eof = 1; return room_(0); } n = strlen(b); if (n == 127 && b[126] != '\n') {	/* longer than most: as much as the line has, up to 16 KB */
		int cap = 512; char *q = room_(cap), *r; memcpy(q, b, n); while (fgets(q + n, cap - n, &S->f[0])) { n += strlen(q + n); if (q[n - 1] == '\n' || n < cap - 1 || cap >= 16384) break; r = room_(cap * 2); memcpy(r, q, n); q = r; cap *= 2; }
		if (q[n - 1] == '\n') n--; q[n] = 0; return q; }
	if (n && b[n - 1] == '\n') n--; p = bring(b, n); return p; } int pl_eof(void) { int c; if (S->eof) return 1; if (isatty(0)) return 0; /* at a keyboard input() finds out: looking ahead would wait for the next line */ c = fgetc(&S->f[0]); if (c == EOF) return 1; ungetc(c, &S->f[0]); return 0; }
char *pl_arg(int i) { return bring(i < S->argc ? S->argv[i] : "", i < S->argc ? strlen(S->argv[i]) : 0); } int pl_args(void) { return S->argc - 1; }
/* time and pins */
int pl_pins(int p, int line), pl_level(int p, int line);
void pl_wait(int ms) { fflush(NULL); if (ms > 0) { while (ms > 1000000) sleep(1000), ms -= 1000000; usleep(ms * 1000); } }
int pl_due(u32 *t, int ms) { u32 now = millis(); int left; if (ms < 1) ms = 1; if (!t[1]) t[1] = 1, t[0] = now + ms; left = t[0] - now; if (left > 0) { if (!S->rest || left < S->rest) S->rest = left; return 0; } t[0] += ms; if ((int)(t[0] - now) <= 0) t[0] = now + ms; left = t[0] - now; if (!S->rest || left < S->rest) S->rest = left; return 1; }
static int waiting(int fd) { struct { int fd; short want, got; } p = { fd, 1, 0 }; return poll(&p, 1, 0) > 0; }
int pl_ready(void) { S->tty = 1; if (S->eof) return 0; return S->f[0].r < S->f[0].n || waiting(0); }	/* is there a line to read? */
/* ---- a web server: one request at a time; the events of the program answer it ---- */
/* On the board the network is not Linux's: its own web server runs an executable file in /root/www for a page. That file,
 * a script, puts the question into WEB and waits for the answer to appear beside it. Elsewhere it is a normal socket. */
#define WEB "/tmp/.web"
static const char asks[] = "#!/bin/sh\n# made by PicoLyne: asks the program with 'when request' for this page\nf=" WEB "/$$; i=0\n{ echo \"$SCRIPT_NAME\"; echo \"$QUERY_STRING\"; cat; } > $f.t; mv $f.t $f.q\nwhile [ ! -e $f.a ] && [ $i -lt 100 ]; do sleep 0.05; i=$((i+1)); done\nif [ -e $f.a ]; then cat $f.a; else echo 'Status: 503 Not Running'; echo; echo 'the program for this page is not running'; fi\nrm -f $f.*\n";
static void page(const char *p) { char *f = pl_cat("/root/www", p); if (f[strlen(f) - 1] == '/') f = pl_cat(f, "index.cgi"); if (!pl_exists(f)) { pl_write(f, asks); SYS(15, f, 0755, 0); } }
static void waited(void) { struct dir *d; struct dirent *e; char *f, *t, *q; int n; if (!(d = opendir(WEB))) return; while ((e = readdir(d))) if ((n = strlen(e->d_name)) > 2 && !strcmp(e->d_name + n - 2, ".q")) break; if (!e) { closedir(d); return; }
	f = pl_fmt("%s/%s", WEB, e->d_name); closedir(d); t = pl_read(f); unlink(f); q = strchr(t, '\n'); if (!q) return; *q++ = 0; f[strlen(f) - 1] = 0; if (!strcmp(t + (strlen(t) > 9 ? strlen(t) - 9 : 0), "index.cgi")) t[strlen(t) - 9] = 0; free(S->path); free(S->query); S->path = strdup(t); { char *b = strchr(q, '\n'); if (b) *b++ = 0; S->query = strdup(b && *b ? b : q); } S->file = pl_own(S->file, f); S->conn = -1; }
void pl_serve(int port, int line) { u16 a[8] = { 2, (u16)(port >> 8 | port << 8) }; int one = 1, f = syscall(281, 2, 1, 0, 0, 0, 0); if (S->web > 0) close(S->web - 1); S->web = 0; if (f < 0) { if (!mkdir(WEB, 0)) SYS(198, WEB, 0, 33), SYS(15, WEB, 0770, 0); /* pages run as www */ mkdir("/root/www", 0755); pico("web 1", NULL, 0); S->web = -1; return; } syscall(294, f, 1, 2, (long)&one, 4, 0); if (syscall(282, f, (long)a, 16, 0, 0, 0) < 0 || SYS(284, f, 2, 0) < 0) { close(f); stop_(line, "port %d is taken", port); return; } S->web = f + 1; }
static void answer(const char *head, const char *t, const char *type) { int n = pl_len(t), i = 0, r; char b[160]; if (!S->conn) return; if (!pl_len(type)) type = *T0(t) == '<' ? "text/html; charset=utf-8" : *T0(t) == '{' || *T0(t) == '[' ? "application/json" : "text/plain; charset=utf-8"; if (S->conn < 0) { unlink(pl_cat(S->file, "t")); put_(pl_cat(S->file, "t"), pl_fmt("Status: %s\nContent-Type: %s\n\n%s", head, type, t), 0200); rename(pl_cat(S->file, "t"), pl_cat(S->file, "a")); S->conn = 0; return; } r = snprintf32(b, 160, "HTTP/1.0 %s\r\nContent-Type: %.60s\r\nContent-Length: %d\r\nConnection: close\r\n\r\n", head, type, n); write(S->conn - 1, b, r); while (i < n && (r = write(S->conn - 1, t + i, n - i)) > 0) i += r; close(S->conn - 1); S->conn = 0; }
void pl_reply(const char *t, const char *type) { answer("200 OK", t, type); }
static int among_(const char *want) { u32 h = 7; const char *p; int i; for (p = want; *p; p++) h = h * 31 + *p; for (i = 0; i < 8; i++) if (S->pages[i] == h) return 1; for (i = 0; i < 7 && S->pages[i]; i++) ; S->pages[i] = h; return 0; }	/* is there a file for this page already? */
int pl_request(const char *want) { int n = pl_len(want); if (!S->web) pl_serve(8080, 0); if (S->web < 0 && n && want[n - 1] != '*' && !among_(want)) page(want); if (!S->conn || S->taken) return 0; if (n && want[n - 1] == '*' ? strncmp(S->path, want, n - 1) : n && strcmp(S->path, want)) return 0; return S->taken = 1; }
char *pl_path(void) { return bring(T0(S->path), pl_len(S->path)); }
char *pl_query(const char *k) { const char *q = T0(S->query); int n = pl_len(k); char *p, *o; while (*q) { const char *e = q + strcspn(q, "&"); if (!strncmp(q, k, n) && q[n] == '=') { p = o = room_(e - q - n - 1); for (q += n + 1; q < e; q++) if (*q == '+') *o++ = ' '; else if (*q == '%' && isxdigit((u8)q[1]) && isxdigit((u8)q[2])) { char h[3] = { q[1], q[2], 0 }; *o++ = strtoul(h, NULL, 16); q += 2; } else *o++ = *q; *o = 0; return p; } q = *e ? e + 1 : e; } return room_(0); }
static void visitor(void)
{
	char *b, *p, *e, *q; u32 n = 0, max = 4096, len = 0; int fd, r, k = 0; if (S->conn) { if (S->taken) pl_reply("", ""); else answer("404 Not Found", "404: nothing is here\n", ""); } S->taken = 0; if (S->web < 0) { void *m = S->temps; waited(); pl_release(m); return; } if (!S->web || !waiting(S->web - 1) || (fd = syscall(285, S->web - 1, 0, 0, 0, 0, 0)) < 0) return;
	b = need(max + 1); b[0] = 0; for (;;) { struct { int fd; short want, got; } w = { fd, 1, 0 }; if ((e = strstr(b, "\r\n\r\n"))) { if (!len) { for (q = b; q < e; q = strstr(q, "\r\n") + 2) if (!strncmp(q, "Content-", 8) && (q[8] | 32) == 'l') len = atoi(strchr(q, ':') + 1); } if (n >= (u32)(e + 4 - b) + len) break; } if (n == max || poll(&w, 1, 1000) <= 0 || (r = read(fd, b + n, max - n)) <= 0) { k = !e; break; } b[n += r] = 0; }
	p = strchr(b, ' '); if (k || !p) { close(fd); free(b); return; } p++; q = p + strcspn(p, " \r"); if (*q) *q = 0; q = strchr(p, '?'); if (q) *q++ = 0; free(S->path); free(S->query); S->path = strdup(p); S->query = strdup(len && e ? e + 4 : q ? q : ""); free(b); S->conn = fd + 1;
}
/* ---- calls from and to other computers. A call has a number; for a caller that is the first field of a record in the
 * list 'clients', the second one is the address. Each round of the events takes one line of one of them. ---- */
#define LINE 512
struct call { struct call *next; int id, fd, n, old; u8 client, told; char b[LINE]; };		/* fd -1: it is over, but there may be lines left; old: how many rounds ago */
struct port { struct port *next; int port, fd; u32 last; };		/* fd -1: the board listens, and has to be asked */
static struct call *callof(int id) { struct call *c; for (c = S->calls; c && c->id != id; c = c->next) ; return c; }
static void over_(struct call *c) { if (c->fd >= 0) close(c->fd); c->fd = -1; }
static struct call *newcall(int fd, int client) { struct call *c = need(sizeof *c), **q; memset(c, 0, 24); c->fd = fd; c->client = client; c->id = ++S->ncalls; SYS(221, fd, 4, 04002); for (q = &S->calls; *q; q = &(*q)->next) ; return *q = c; }
static int whole_(struct call *c) { char *e = memchr(c->b, '\n', c->n); return e ? e - c->b + 1 : c->n >= LINE - 1 || c->fd < 0 ? c->n : 0; }	/* how much of what came is a line; one that never ends is cut */
static void hearken(struct call *c) { int r; if (c->fd < 0 || c->n >= LINE - 1 || !waiting(c->fd)) return; r = read(c->fd, c->b + c->n, LINE - 1 - c->n); if (r > 0) c->n += r; else if (r == 0 || S->err != 11) over_(c); }
static char *taken(struct call *c, int n) { char *p, *o; int k = n; if (k && c->b[k - 1] == '\n') k--; if (k && c->b[k - 1] == '\r') k--; p = bring(c->b, k); for (o = p; k--; o++) if ((u8)*o < 32 && *o != '\t') *o = ' '; memmove(c->b, c->b + n, c->n -= n); return p; }	/* nothing in it moves a cursor or ends the text too early */
static void soon(int ms) { if (!S->rest || ms < S->rest) S->rest = ms; }
static int *place(struct call *c) { struct list *l = S->clients; u32 i; for (i = 0; l && i < l->n; i++) { int *p = (int *)(l->p + i * ESIZE(l)); if (*p == c->id) return p; } return NULL; }
static int plug(u16 *a, u32 ip, int port) { a[0] = 2; a[1] = port >> 8 | port << 8; memcpy(a + 2, &ip, 4); return syscall(281, 2, 1, 0, 0, 0, 0); }
void *pl_client(struct list *l, int port, const void *zero, int line)	/* somebody calls: a new record, NULL: nobody */
{
	struct port *q; char who[32]; int fd = -1, *p; u16 a[8] = { 0 }; int n = 16; S->clients = l; for (q = S->ports; q && q->port != port; q = q->next) ;
	if (!q) { if (port < 1 || port > 65535) { stop_(line, "a port is a number from 1 to 65535"); return NULL; } q = need(sizeof *q); q->next = S->ports; S->ports = q; q->port = port; q->last = millis() - 100; q->fd = plug(a, 0, port); if (q->fd >= 0) { int one = 1; syscall(294, q->fd, 1, 2, (long)&one, 4, 0); if (syscall(282, q->fd, (long)a, 16, 0, 0, 0) < 0 || SYS(284, q->fd, 5, 0) < 0) goto bad; } }
	if (q->fd >= 0) { soon(1000); if (!waiting(q->fd) || (fd = syscall(285, q->fd, (long)a, (long)&n, 0, 0, 0)) < 0) return NULL; { u8 *b = (u8 *)(a + 2); snprintf32(who, 32, "%d.%d.%d.%d", b[0], b[1], b[2], b[3]); } }
	else { if ((int)(millis() - q->last) < 100) { soon(100); return NULL; } fd = net_accept(port, who, 32, 0); if (fd == -1) goto bad; if (fd < 0) { q->last = millis(); soon(100); return NULL; } who[strcspn(who, " ")] = 0; }
	soon(1); pl_addr(l, zero); p = (int *)(l->p + (l->n - 1) * ESIZE(l)); *p = newcall(fd, 1)->id; p[1] = (int)pl_own((char *)p[1], bring(who, strlen(who))); return p;
bad:	stop_(line, S->err == 13 ? "port %d is below 1024: only root may answer there" : S->err == 98 ? "port %d is taken by another program" : S->err == 24 ? "port %d: at most three ports can be open at a time" : "port %d cannot be opened", port); return NULL;
}
static struct call *next_(int id, int clients)	/* the next call with a line; whoever had his turn goes to the end */
{
	struct call *c, **q, **z; for (q = &S->calls; (c = *q); q = &c->next) { if (clients ? !c->client : c->id != id) continue; hearken(c); if (!whole_(c)) continue; if (clients) { *q = c->next; for (z = &S->calls; *z; z = &(*z)->next) ; *z = c; c->next = NULL; } return c; } return NULL;
}
void *pl_spoke(char **line)	/* one of the callers has sent a line */
{ struct call *c = next_(0, 1); void *p; soon(1000); if (!c) return NULL; if (!(p = place(c))) { over_(c); c->n = 0; return NULL; } *line = pl_own(*line, taken(c, whole_(c))); return p; }
int pl_said(int id, char **line) { struct call *c = next_(id, 0); soon(1000); if (!c) return 0; *line = pl_own(*line, taken(c, whole_(c))); return 1; }
void *pl_gone(void) { struct call *c; void *p; S->leaves = 1; for (c = S->calls; c; c = c->next) if (c->client && c->fd < 0 && !c->n && !c->told) { c->told = 1; if ((p = place(c))) return p; } return NULL; }
int pl_over(int id) { struct call *c = callof(id); if (!c || c->told) return 0; hearken(c); if (c->fd >= 0 || c->n) return 0; return c->told = 1; }
int pl_connect(const char *host, int port, int line)
{
	int fd, r; u16 a[8] = { 0 }; u8 ip[4] = { 127, 0, 0, 1 }; const char *s = T0(host); for (r = 0; r < 4 && isdigit((u8)*s); r++, s += *s == '.') ip[r] = strtol(s, (char **)&s, 10); { u32 w; memcpy(&w, ip, 4); fd = plug(a, w, port); }
	if (fd < 0) fd = net_connect(T0(host), port); else if (syscall(283, fd, (long)a, 16, 0, 0, 0) < 0) close(fd), fd = -1;
	if (fd < 0) { stop_(line, "nobody answers at %.40s, port %d", T0(host), port); return 0; } return newcall(fd, 0)->id;
}
static void tell(struct call *c, const char *t)	/* who does not listen for a second is not there any more */
{ int n = pl_len(t), r, k = 0; while (n && c->fd >= 0) { r = write(c->fd, t, n); if (r > 0) { t += r; n -= r; k = 0; continue; } if ((r < 0 && S->err != 11) || k++ == 50) { over_(c); c->n = 0; return; } { struct { int fd; short want, got; } w = { c->fd, 4, 0 }; usleep(1000); poll(&w, 1, 20); } } }
void pl_tell(int id, const char *t) { struct call *c = callof(id); if (c) tell(c, t); }
void pl_tellall(struct list *l, const char *t) { u32 i; for (i = 0; i < l->n; i++) pl_tell(*(int *)(l->p + i * ESIZE(l)), t); }
void pl_hangup(int id) { struct call *c = callof(id); if (c) over_(c), c->n = 0; }
int pl_there(int id) { struct call *c = callof(id); if (!c) return 0; hearken(c); return c->fd >= 0 || c->n; }
char *pl_hear(int id) { struct call *c = callof(id); int i, n; if (!c) return room_(0); fflush(NULL); for (i = 0; i < 200; i++) { hearken(c); if ((n = whole_(c))) return taken(c, n); if (c->fd < 0) break; { struct { int fd; short want, got; } w = { c->fd, 1, 0 }; poll(&w, 1, 50); } } return room_(0); }	/* the next line, "" after ten seconds or at the end */
static void tidy(void) { struct call *c, **q; for (q = &S->calls; (c = *q); ) { if (c->fd < 0 && !c->n && (c->told || (c->client ? !S->leaves : c->old++ > 1))) { int *p = c->client ? place(c) : NULL; if (p) pl_del(S->clients, ((char *)p - S->clients->p) / ESIZE(S->clients), 0); *q = c->next; free(c); } else q = &c->next; } }
/* ---- edges of pins: the chip remembers them, so none is missed while the program does something else ---- */
#define EDGE(p) (*(volatile u32 *)(0x40028230 + ((p) >> 3) * 4))
int pl_edge(int p, int kind, int line) { if (pl_pins(p, line) < 0) return 0; if (!(S->watch >> p & 1)) { S->watch |= 1u << p; if (pl_level(p, line)) S->high |= 1u << p; else S->high &= ~(1u << p); EDGE(p) = 12u << (p & 7) * 4; return 0; } return ((kind & 1 ? S->fell >> p : 0) | (kind & 2 ? S->rose >> p : 0)) & 1; }
static void edges(void) { int p; S->fell = S->rose = 0; if (S->watch) for (p = 0; p < 29; p++) if (S->watch >> p & 1) { u32 v = EDGE(p) >> (p & 7) * 4 & 12, was = S->high >> p & 1, now; if ((R(0x40038004 + p * 4) & 0x4c) == 0x44) { /* pull-down: see gpio_read; its fall shows only when it is read, and reading makes edges */ now = gpio_read(p); EDGE(p) = 12u << (p & 7) * 4; if (!was && (v & 8 || now)) S->rose |= 1u << p, was = 1; if (was && !now) S->fell |= 1u << p; S->high = (S->high & ~(1u << p)) | now << p; continue; } S->high = (S->high & ~(1u << p)) | (R(0xd0000004) >> p & 1) << p; if (v) { EDGE(p) = v << (p & 7) * 4; S->fell |= (v >> 2 & 1) << p; S->rose |= (v >> 3) << p; } } }
int pl_pulse(int p, int level, int limit, int line) { u32 a = micros(), b; if (pl_pins(p, line) < 0) return 0; pl_level(p, line); level = !!level; while ((R(0xd0000004) >> p & 1) != (u32)level) if (micros() - a > (u32)limit) return 0; b = micros(); while ((R(0xd0000004) >> p & 1) == (u32)level) if (micros() - b > (u32)limit) return 0; return micros() - b; }	/* how long the pin stays there, in microseconds; 0: too long */
/* ---- the serial port ---- */
static void route(int p, u32 f, u32 pad) { R(0x40038004 + p * 4) = pad; R(0x40028004 + p * 8) = f; }
#define UB (S->uart)
void pl_serial(int baud, int p, int line) { u32 d; if (p < 0 || p > 16 || p & 3) { pl_stop("the serial port sends on pin 0, 4, 8, 12 or 16 and hears on the next one", line); return; } if (baud < 300) { pl_stop("serial(BAUD, PIN)", line); return; } UB = (p >> 2 & 3) == 0 || (p >> 2 & 3) == 3 ? 0x40070000 : 0x40078000; route(p, 2, 0x52); route(p + 1, 2, 0x5a); d = 600000000u / baud; R(UB + 0x30) = 0; R(UB + 0x24) = d >> 6; R(UB + 0x28) = d & 63; R(UB + 0x2c) = 3 << 5 | 1 << 4; R(UB + 0x30) = 1 | 3 << 8; if (!S->heard) S->heard = need(256); S->nheard = 0; }
static int hear(void) { if (!UB) pl_serial(115200, 0, 0); while (!(R(UB + 0x18) & 1 << 4)) { int c = R(UB) & 255; if (S->nheard < 255) S->heard[S->nheard++] = c; } return memchr(S->heard, '\n', S->nheard) != NULL; }
int pl_heard(void) { return hear(); }
char *pl_receive(void) { char *e, *p; u32 n; hear(); e = memchr(S->heard, '\n', S->nheard); n = e ? e - S->heard : S->nheard; p = bring(S->heard, n && S->heard[n - 1] == '\r' ? n - 1 : n); if (e) n++; memmove(S->heard, S->heard + n, S->nheard - n); S->nheard -= n; return p; }
void pl_send(const char *t) { if (!UB) pl_serial(115200, 0, 0); for (t = T0(t); *t; t++) { u32 a = micros(); while (R(UB + 0x18) & 1 << 5) if (micros() - a > 100000) return; R(UB) = *t; } }
/* ---- I2C on GP4 and GP5 ---- */
#define IB 0x40090000
static int i2c1(u32 cmd) { u32 a = micros(); R(IB + 0x10) = cmd; while (!(R(IB + 0x34) & 1 << 6) && micros() - a < 20000) { if (cmd & 1 << 8) { if (R(IB + 0x78)) return R(IB + 0x10) & 255; } else if (R(IB + 0x34) & 1 << 4) { if (R(IB + 0x34) & 1 << 6) break; return 0; } } (void)R(IB + 0x54); return -1; }
static void i2cto(int a) { if ((R(0x40028024) & 31) != 3) { route(4, 3, 0x5a); route(5, 3, 0x5a); } R(IB + 0x6c) = 0; R(IB) = 1 | 2 << 1 | 1 << 5 | 1 << 6 | 1 << 8; R(IB + 0x3c) = R(IB + 0x38) = 0; R(IB + 0x1c) = 600; R(IB + 0x20) = 900; R(IB + 0xa0) = 56; R(IB + 0x7c) = 46; R(IB + 4) = a & 127; R(IB + 0x6c) = 1; }
struct list *pl_i2cr(int a, int reg, int n, int line) { struct list *l = pl_list(4 << 8 | L_INT, 0); int i, r; i2cto(a); r = i2c1(reg & 255); for (i = 0; i < n && r >= 0; i++) if ((r = i2c1(1 << 8 | (i ? 0 : 1 << 10) | (i + 1 == n ? 1 << 9 : 0))) >= 0) pl_add(l, r); if (r < 0) stop_(line, "nothing answers at I2C address 0x%02x", a); return l; }
void pl_i2cw(int a, struct list *l, int line) { u32 i; int r = 0; i2cto(a); for (i = 0; i < l->n && r >= 0; i++) r = i2c1((((int *)l->p)[i] & 255) | (i + 1 == l->n ? 1 << 9 : 0)); if (r < 0) stop_(line, "nothing answers at I2C address 0x%02x", a); }
static int own_(u32 a, int line) { if (a >> 28 != 2) return 1; pl_stop("peek and poke are for registers and flash; this address is in the memory", line); return 0; }
int pl_peek(u32 a, int line) { return own_(a, line) ? R(a & ~3) : 0; } void pl_poke(u32 a, int v, int line) { if (own_(a, line)) R(a & ~3) = v; }	/* registers of the chip; the kernel says which a program may reach */
/* ---- a chain of WS2812 lights, 0xRRGGBB each: a part of the first PIO makes the signal, 10 ticks of 125 ns for a
 * bit. The radio has the third PIO, so nothing is reset here; state machine 3 and the last 4 instructions are taken. */
#define PIO 0x50200000
#define SM (PIO + 0xc8 + 3 * 24)
void pl_pixels(int p, struct list *l, int line)
{
	static const u16 prog[] = { 0x6121, 0xe101, 0xa401, 0xe000 }; u32 i, a; if (pl_pins(p, line) < 0) return;	/* out x, 1 [1]; set pins, 1 [1]; mov pins, x [4]; set pins, 0 */
	if ((R(0x40028004 + p * 8) & 31) != 6 || !(R(PIO) & 8)) { R(0x40023000) = 1 << 11; for (a = 0; a < 100000 && !(R(0x40020008) >> 11 & 1); a++) ; R(PIO + 0x3000) = 8; for (i = 0; i < 4; i++) R(PIO + 0x48 + (28 + i) * 4) = prog[i]; R(SM) = 18 << 16 | 192 << 8; R(SM + 4) = 31 << 12 | 28 << 7; R(SM + 8) = 1 << 17 | 24 << 25 | 1 << 30; R(SM + 20) = p | p << 5 | 1 << 20 | 1 << 26; R(SM + 16) = 0xe081; R(SM + 16) = 28; route(p, 6, 0x52); R(PIO + 0x2000) = 8; }
	for (a = micros(), i = 0; i < l->n; i++) { u32 c = ((u32 *)l->p)[i]; while (R(PIO + 4) & 1 << 19) if (micros() - a > 1000000) return; R(PIO + 0x1c) = (c >> 8 & 255) << 24 | (c >> 16 & 255) << 16 | (c & 255) << 8; } while (!(R(PIO + 4) & 1 << 27)) if (micros() - a > 1000000) return; for (a = micros(); micros() - a < 300; ) ;
}
/* ---- JSON: the value at "main.temp" or "list.0.name" ---- */
static const char *js(const char *s) { while (isspace((u8)*s) || *s == ',' || *s == ':') s++; return s; }
static const char *js_over(const char *s) { int d = 0; for (;; s++) { if (!*s) return s; if (*s == '"') { for (s++; *s && *s != '"'; s++) if (*s == '\\' && s[1]) s++; if (!*s) return s; if (!d) return s + 1; } else if (*s == '{' || *s == '[') d++; else if (*s == '}' || *s == ']') { if (!--d) return s + 1; if (d < 0) return s; } else if (!d && (*s == ',' || isspace((u8)*s))) return s; } }
char *pl_pick(const char *t, const char *path, const char *other, int line)	/* other: what it is when it is not there, NULL: an error */
{
	const char *s = js(T0(t)), *w = T0(path), *e; char *o, *p;
	while (*w) { u32 n = strcspn(w, "."); int obj = *s == '{', i = 0; if (*s != '{' && *s != '[') goto none; for (s = js(s + 1); *s && *s != '}' && *s != ']'; s = js(js_over(s)), i++) { if (!obj) { if (i == atoi(w)) goto found; continue; } e = js_over(s); if ((u32)(e - s) == n + 2 && !strncmp(s + 1, w, n)) { s = js(e); goto found; } s = js(e); } none: if (other) return bring(other, strlen(other)); stop_(line, "no \"%.40s\" in this JSON", path); return room_(0); found: w += n; if (*w) w++; }
	e = js_over(s); if (*s != '"') return bring(s, e - s); o = p = room_(e - s); for (s++; s < e - 1; s++) { if (*s != '\\') { *o++ = *s; continue; } s++; if (*s == 'u') { char h[5]; u32 c; memcpy(h, s + 1, 4); h[4] = 0; c = strtoul(h, NULL, 16); if (c < 128) *o++ = c; else if (c < 2048) *o++ = 192 | c >> 6, *o++ = 128 | (c & 63); else *o++ = 224 | c >> 12, *o++ = 128 | (c >> 6 & 63), *o++ = 128 | (c & 63); s += 4; } else *o++ = *s == 'n' ? '\n' : *s == 't' ? '\t' : *s; } *o = 0; return p;
}
char *pl_json(const char *t, const char *path, int line) { return pl_pick(t, path, NULL, line); }
void pl_rest(int polls)	/* after each round of the events: waits, but not longer than to the next one */
{
	struct { int fd; short want, got; } p[20]; int n = S->rest, k = 0; struct call *c; struct port *o; if (polls && (!n || n > 10)) n = UB ? 2 : 10; S->rest = 0; fflush(NULL); if (S->web > 0) p[k].fd = S->web - 1, p[k++].want = 1; if (S->tty && !S->eof) p[k].fd = 0, p[k++].want = 1;
	tidy(); for (o = S->ports; o && k < 6; o = o->next) if (o->fd >= 0) p[k].fd = o->fd, p[k++].want = 1; for (c = S->calls; c; c = c->next) { if (whole_(c) || c->fd < 0) n = 1; else if (k < 20) p[k].fd = c->fd, p[k++].want = 1; }
	if (!S->conn) { if (k) poll(p, k, n); else usleep(n * 1000); } visitor(); edges();
}
int pl_pins(int p, int line) { if (p < 0 || p > 28 || (p > 22 && p < 26)) { pl_stop("the pin must be 0 to 22 or 26 to 28", line); return -1; } return p; }
void pl_pin(int p, int how, int line) { if (pl_pins(p, line) < 0) return; if (how == 3) { gpio_mode(p, 2); return; } if (how == 4) { gpio_mode(p, 3); return; } if (how == 2) gpio_toggle(p); else gpio_write(p, how); if (!(R(0xd0000030) >> p & 1) || (R(0x40028004 + p * 8) & 31) != 5) gpio_mode(p, 1); }
int pl_level(int p, int line) { if (pl_pins(p, line) < 0) return 0; if ((R(0x40028004 + p * 8) & 31) == 31) gpio_mode(p, 0); return gpio_read(p); }
void pl_led(int how) { pico(how == 2 ? "led t" : how ? "led 1" : "led 0", NULL, 0); } int pl_button(void) { char b[8]; b[0] = 0; pico("button", b, 8); return b[0] == '1'; }
float pl_analog(int p, int line) { int i, s = 0; if (p >= 26) p -= 26; if (p < 0 || p > 2) { pl_stop("analog needs pin 26, 27 or 28", line); return 0; } for (i = 0; i < 8; i++) s += adc_read(p); return s * (3.3f / 32760); }
float pl_temp(void) { int i, s = 0; adc_read(4); usleep(500); for (i = 0; i < 16; i++) s += adc_read(4); return 27 - (s * (3.3f / 65536) - 0.706f) * (1 / 0.001721f); }
static void pwm_(int p, u32 f, float duty, int servo, int line) { u32 s = 0x400a8000 + (p >> 1 & 7) * 20, div, top, lv; if (pl_pins(p, line) < 0) return; if (f < 9 || f > 37500000) { pl_stop("pwm goes from 9 Hz to 37 MHz", line); return; } div = (150000000u / 4096 + f - 1) / f; if (div < 16) div = 16; top = 2400000000u / div / f - 1; if (top > 65535) top = 65535; if (duty < 0) duty = 0; if (duty > (servo ? 180 : 100)) duty = servo ? 180 : 100; lv = (top + 1) * (servo ? 0.025f + duty * (0.1f / 180) : duty * 0.01f); R(s + 4) = div; R(s + 16) = top; R(s + 12) = p & 1 ? (R(s + 12) & 0xffff) | lv << 16 : (R(s + 12) & ~0xffffu) | lv; R(s) = 1; R(0x40038004 + p * 4) = 0x52; R(0x40028004 + p * 8) = 4; }
void pl_pwm(int p, int f, float d, int line) { R(0x40023000) = 1 << 16; pwm_(p, f, d, 0, line); } void pl_servo(int p, float d, int line) { R(0x40023000) = 1 << 16; pwm_(p, 50, d, 1, line); }
