/* Trees to Thumb-2. Values are computed in r0..r3, the busiest local variables live in r4 to r8 (fractions in s16
 * and up), several in one register when they are not needed at the same time; the others are found from sp. r12 and
 * lr are for passing results. r10: data, r9: the library's state, r11: its table. */
#include "cc.h"
type t_void = { T_VOID, .size = 1, .align = 1 }, t_bool = { T_BOOL, 1, .size = 1, .align = 1 }, t_char = { T_CHAR, 1, .size = 1, .align = 1 }, t_uchar = { T_CHAR, 1, .size = 1, .align = 1 }, t_schar = { T_CHAR, 0, .size = 1, .align = 1 }, t_short = { T_SHORT, 0, .size = 2, .align = 2 }, t_ushort = { T_SHORT, 1, .size = 2, .align = 2 },
	t_int = { T_INT, 0, .size = 4, .align = 4 }, t_uint = { T_INT, 1, .size = 4, .align = 4 }, t_float = { T_FLOAT, .size = 4, .align = 4 };
int talk_; u32 keep_ = 4; void (*on_die)(void);
const char *file_, *spot_, *from_; int line_, depth_, nlabel;
/* ---- memory: never given back, the program ends soon ---- */
static char *at_, *end_;
static char *more_(u32 n) { long r = sys(NR_mmap2, 0, n, talk_ ? 7 : 3, 0x22, -1, 0); if (BADPTR(r)) die("out of memory", NULL); return (char *)r; }
void *mem(u32 n) { char *p; n = (n + 3) & ~3u; if (n > 1024) return more_((n + 4095) & ~4095); if (at_ + n > end_) at_ = more_(4096), end_ = at_ + 4096; p = at_; at_ += n; return p; }
/* trees live until the function is written */
struct pool { struct pool *next; char b[4092]; }; static struct pool *pool_, *full; static u32 used = 4092;
static struct pool *look_; static u32 lused = 4092;	/* and this until the next look at the program */
static void *from_pool(struct pool **l, u32 *used_, u32 n) { void *p; n = (n + 3) & ~3u; if (n > 4092) return more_(n); if (*used_ + n > 4092) { struct pool *q = full; if (q) full = q->next; else q = (struct pool *)more_(4096); q->next = *l; *l = q; *used_ = 0; } p = (*l)->b + *used_; memset(p, 0, n); *used_ += n; return p; }
void *tmp_(u32 n) { return from_pool(&pool_, &used, n); } void *lasting(u32 n) { return from_pool(&look_, &lused, n); }
int brief_; static void *some(u32 n) { return brief_ == 2 ? lasting(n) : brief_ ? tmp_(n) : mem(n); }	/* PicoLyne looks several times: what one look makes goes away with its trees */
static void give(struct pool **l) { while (*l) { struct pool *q = *l; *l = q->next; q->next = full; full = q; } }
void drop_trees(void) { give(&pool_); used = 4092; }
u32 trees(void) { u32 n = 0; struct pool *q; for (q = pool_; q; q = q->next) n++; return n; }	/* how many pages they take */
void (*on_error)(void);
void trees_since(void **m, int back) { if (!back) { m[0] = pool_; m[1] = (void *)used; return; } while (pool_ != m[0]) { struct pool *q = pool_; pool_ = q->next; q->next = full; full = q; } used = (u32)m[1]; }	/* remembers, or gives back what came after */
void die(const char *m, const char *nm)
{ if (on_error) on_error(); flush(); ofd = 2; if (file_ && !talk_) pf("%s:%d: ", file_, line_); ps("error: "); if (nm) { for (; *m; m++) if (*m == '@') ps(nm); else pc(*m); } else ps(m); pc('\n');
  if (file_ && spot_) { const char *a = spot_, *q; while (a > from_ && a[-1] != '\n') a--; while (*a == ' ' || *a == '\t') a++; ps("    "); for (q = a; *q && *q != '\n' && *q != '\r' && q < a + 120; q++) pc(*q == '\t' ? ' ' : *q); ps("\n    "); for (q = a; q < spot_ && q < a + 120; q++) pc(' '); ps("^\n"); }
  else if (file_ && !talk_ && strcmp(m, "out of memory")) { u32 n; int l = line_; const char *f = file_; char *t; file_ = NULL; if ((t = whole(f, &n, NULL))) { while (--l > 0 && (t = strchr(t, '\n'))) t++; if (t) { while (*t == ' ' || *t == '\t') t++; if (*t) { ps("    "); for (l = 0; *t && *t != '\n' && l < 100; l++) pc(*t++); pc('\n'); } } } }
  flush(); if (on_die) ofd = 1, on_die(); sys(NR_exit, 1); for (;;) ; }
static name *names_[128];
name *intern(const char *s, u32 n) { u32 h = n, i; name *p; for (i = 0; i < n; i++) h = h * 31 + s[i]; for (p = names_[h & 127]; p; p = p->next) if (p->h == h && !strncmp(p->s_, s, n) && !p->s_[n]) return p; p = mem(sizeof *p + n + 1); p->h = h; memcpy(p->s_, s, n); p->next = names_[h & 127]; return names_[h & 127] = p; }
char *whole(const char *path, u32 *n, u32 *room) { int fd = sys(NR_open, path, 0, 0); char *b; if (fd < 0) return NULL; b = readall(fd, n, room); sys(NR_close, fd); if (!b) die("out of memory", NULL); return b; }
struct grow { u8 *p; u32 n, room; };
static void grow(struct grow *g, u32 n) { if (g->n + n > g->room) { u32 r = (g->room + g->room / 4 + 4096) & ~4095u; u8 *q; while (r < g->n + n) r += 4096; q = (u8 *)more_(r); memcpy(q, g->p, g->n); if (g->p) sys(NR_munmap, g->p, g->room); g->p = q; g->room = r; } }
static struct grow T, D, R, F, L;		/* text, data, relocations, places to fill in, labels of a function */
static int long_;
void expect(u32 n)	/* a program text of n bytes: room for its code in one piece, now that there still are large pieces. Without it, it grows as it can */
{ long_ = (n > 5000) + (n > 12000); u32 r = (n + n / 4 + 4095) & ~4095u; long q; if (r <= T.room || BADPTR(q = sys(NR_mmap2, 0, r, talk_ ? 7 : 3, 0x22, -1, 0))) return; memcpy((void *)q, T.p, T.n); if (T.p) sys(NR_munmap, T.p, T.room); T.p = (u8 *)q; T.room = r; }
u32 nbss = 640; u8 *data_; u32 ndata;
/* ---- types ---- */
type *ptr_to(type *t) { type *p; if (t->ptr) return t->ptr; p = mem(sizeof *p); p->k = T_PTR; p->uns = 1; p->size = p->align = 4; p->of = t; return t->ptr = p; }
type *array_of(type *t, int n) { type *p = some(sizeof *p); p->k = T_ARRAY; p->of = t; p->n = n; p->size = n * t->size; p->align = t->align; return p; }
type *func_of(type *r) { type *p = some(sizeof *p); p->k = T_FUNC; p->of = r; p->size = p->align = 1; return p; }
int isint(type *t) { return t->k >= T_BOOL && t->k <= T_INT; } int num_(type *t) { return isint(t) || t->k == T_FLOAT; } int scalar(type *t) { return num_(t) || t->k == T_PTR; }
/* ---- symbols ---- */
static sym *scope_, *locals; static int level;
void enter(void) { level++; } void leave_(void) { for (; scope_ && scope_->lev == level; scope_ = scope_->up) if (scope_->kind == K_TAG) scope_->nm->tag = scope_->hide; else scope_->nm->s = scope_->hide; level--; }
sym *declare(name *nm, type *t, int kind) { sym *s = some(sizeof *s); s->nm = nm; s->t = t; s->kind = kind; s->lev = level; if (nm) { if (kind == K_TAG) s->hide = nm->tag, nm->tag = s; else s->hide = nm->s, nm->s = s; s->up = scope_; scope_ = s; } return s; }
sym *local(name *nm, type *t) { sym *s = declare(nm, t, K_VAR); s->next = locals; locals = s; return s; }
sym *global(name *nm, type *t) { sym *s = declare(nm, t, K_VAR); s->glob = 1; return s; }
void begin_function(void) { locals = NULL; }
u32 data_room(u32 n, u32 al) { u32 o; if (al < 4) al = al < 1 ? 1 : al; o = (D.n + al - 1) & ~(al - 1); grow(&D, n + 8); memset(D.p + D.n, 0, o + n - D.n); D.n = o + n; data_ = D.p; ndata = D.n; return o; }
void reserve(sym *s, int zero) { u32 a = s->t->align; if (s->def) return; s->def = 1; if (zero && s->t->size > 64 && !talk_) { nbss = (nbss + 3) & ~3u; s->bss = 1; s->off = nbss; nbss += s->t->size; } else s->off = data_room(s->t->size, a); }
/* ---- trees ---- */
node *mk(int op, type *t, node *a, node *b) { node *n = tmp_(sizeof *n); n->op = op; n->t = t; n->a = a; n->b = b; n->line = line_; return n; }
node *number(int v, type *t) { node *n = mk(N_NUM, t, NULL, NULL); n->v = v; return n; }
node *real(float f) { union { float f; int i; } u; u.f = f; return number(u.i, &t_float); }
static float fl(int v) { union { float f; int i; } u; u.i = v; return u.f; }
static u32 weight(void) { static const u16 w[] = { 1, 8, 64, 512 }; return w[depth_ > 3 ? 3 : depth_]; }
static sym *far_;	/* large things in memory that this function uses; busy ones get their address into a register */
node *var(sym *s) { node *n = mk(s->kind == K_FUNC ? N_FUNC : N_VAR, s->t, NULL, NULL); n->s = s; s->weight += weight(); if (s->glob && s->kind == K_VAR && s->t->size > 64) { if (!s->seen) s->seen = 1, s->next = far_, far_ = s; } return n; }
node *decay(node *n)
{
	if (n->t->k == T_ARRAY) { node *r; if (n->op == N_VAR) { n->s->taken = 1; return mk(N_ADDR, ptr_to(n->t->of), n, NULL); } r = addr_of(n); r->t = ptr_to(n->t->of); return r; }
	if (n->t->k == T_FUNC) { node *r = mk(N_ADDR, ptr_to(n->t), n, NULL); if (n->op == N_DEREF) return n->a; return r; }
	return n;
}
node *addr_of(node *n)
{
	node *r; if (n->op == N_DEREF) { r = n->v ? binary(N_ADD, cast(n->a, &t_int), number(n->v, &t_int)) : n->a; r = cast(r, ptr_to(n->t)); return r; }
	if (n->op == N_FUNC) return decay(n);
	if (n->op == N_COMMA || n->op == N_COND) die("this has no address", NULL);
	if (n->op != N_VAR) die("this has no address", NULL);
	n->s->taken = 1; r = mk(N_ADDR, ptr_to(n->t), n, NULL); return r;
}
node *deref(node *n)
{
	node *r; n = decay(n); if (n->t->k != T_PTR) die("this is not a pointer", NULL);
	if (n->t->of->k == T_VOID) die("a void pointer has to be cast first", NULL);
	if (n->op == N_ADDR) { if (n->a->op == N_FUNC) return n->a; r = mk(N_VAR, n->t->of, NULL, NULL); r->s = n->a->s; r->v = n->a->v; return r; }
	r = mk(N_DEREF, n->t->of, n, NULL);
	while (n->op == N_ADD && n->b->op == N_NUM) r->v += n->b->v, r->a = n = n->a;
	return r;
}
node *member(node *n, name *m) { sym *s; node *r; if (n->t->k != T_STRUCT) die("'.@' needs a structure", m->s_); for (s = n->t->m; s && s->nm != m; s = s->next) ; if (!s) die("there is no member '@'", m->s_); r = mk(n->op, s->t, n->a, n->b); r->s = n->s; r->v = n->v + s->off; r->c = n->c; if (n->op != N_VAR && n->op != N_DEREF) die("'.@' needs a variable", m->s_); return r; }
static int ext_(int v, type *t) { return t->k == T_BOOL ? !!v : t->k == T_CHAR ? t->uns ? (u8)v : (signed char)v : t->k == T_SHORT ? t->uns ? (u16)v : (short)v : v; }
node *cast(node *n, type *t)
{
	node *r; if (t->k == T_VOID) { r = mk(N_CAST, t, n, NULL); return r; }
	n = decay(n); if (n->t == t) return n;
	if (!scalar(t) || !scalar(n->t)) { if (t->k == T_STRUCT && n->t->k == T_STRUCT && n->t->m == t->m) return n; die(n->t->k == T_VOID ? "this gives no value" : "these types do not go together", NULL); }
	if (n->op == N_NUM) {
		if (n->t->k == T_FLOAT) { if (t->k == T_FLOAT) return number(n->v, t); return number(t->k == T_BOOL ? fl(n->v) != 0 : ext_(t->uns && t->size == 4 && fl(n->v) >= 0 ? (int)(u32)fl(n->v) : (int)fl(n->v), t), t); }
		if (t->k == T_FLOAT) { r = real(n->t->uns ? (float)(u32)n->v : (float)n->v); return r; }
		return number(ext_(n->v, t), t);
	}
	if (t->k == T_BOOL) { r = truth(n); if (r->op != N_NUM) { node *q = mk(r->op, t, r->a, r->b); q->v = r->v; q->s = r->s; q->c = r->c; return q; } return number(r->v, t); }
	if (n->t->k != T_FLOAT && t->k != T_FLOAT && t->size == 4) {	/* the same bits */
		if (n->t->size == 4 && !(n->op == N_CAST && n->v) && n->op != N_DIV && n->op != N_MOD && n->op != N_SHR && !(n->op == N_CAST && n->a->t->k == T_FLOAT)) { r = tmp_(sizeof *r); *r = *n; r->t = t; return r; }
	}
	return mk(N_CAST, t, n, NULL);
}
node *truth(node *n)	/* 0 or 1 as an int */
{ n = decay(n); if (!scalar(n->t)) die("this cannot be true or false", NULL); if (n->op == N_NUM) return number(n->t->k == T_FLOAT ? fl(n->v) != 0 : n->v != 0, &t_int); if ((n->op >= N_LT && n->op <= N_NE) || n->op == N_LAND || n->op == N_LOR || n->op == N_NOT) return n; return binary(N_NE, n, n->t->k == T_FLOAT ? real(0) : number(0, n->t->k == T_PTR ? n->t : &t_int)); }
static node *promote(node *n) { n = decay(n); return isint(n->t) && n->t->size < 4 ? cast(n, &t_int) : n; }
static int log2_(u32 v) { int i; for (i = 0; i < 31; i++) if (v == 1u << i) return i; return -1; }
node *binary(int op, node *a, node *b)
{
	type *t; node *n; int rel = op >= N_LT;
	if (op == N_LAND || op == N_LOR) { a = truth(a); b = truth(b); if (a->op == N_NUM) return (op == N_LAND) == !a->v ? number(op == N_LOR, &t_int) : b; return mk(op, &t_int, a, b); }
	a = promote(a); b = promote(b); if (!scalar(a->t) || !scalar(b->t)) die("this cannot be calculated", NULL);
	if (a->t->k == T_PTR || b->t->k == T_PTR) {
		if (op == N_ADD || (op == N_SUB && b->t->k != T_PTR)) {
			int size; if (b->t->k == T_PTR) n = a, a = b, b = n;
			if (!isint(b->t)) die("a pointer and this cannot be added", NULL);
			size = a->t->of->k == T_VOID || a->t->of->k == T_FUNC ? 1 : a->t->of->size; if (!size) die("the size of this type is not known", NULL);
			b = cast(b, &t_int); if (size != 1) b = binary(N_MUL, b, number(size, &t_int));
			if (op == N_SUB) { if (b->op != N_NUM) { n = mk(N_SUB, a->t, a, b); return n; } b = number(-b->v, &t_int); }
			if (b->op == N_NUM && a->op == N_ADDR && a->a->op == N_VAR) { n = mk(N_VAR, a->a->t, NULL, NULL); n->s = a->a->s; n->v = a->a->v + b->v; n = mk(N_ADDR, a->t, n, NULL); return n; }
			if (b->op == N_NUM && a->op == N_ADD && a->b->op == N_NUM) return mk(N_ADD, a->t, a->a, number(a->b->v + b->v, &t_int));
			if (b->op == N_NUM && a->op == N_NUM) return number(a->v + b->v, a->t);
			if (b->op == N_NUM && !b->v) return a;
			return mk(N_ADD, a->t, a, b);
		}
		if (op == N_SUB) { u32 size = a->t->of->k == T_VOID ? 1 : a->t->of->size; n = mk(N_SUB, &t_int, a, b); return size > 1 ? binary(N_DIV, n, number(size, &t_int)) : n; }
		if (!rel) die("this cannot be done with pointers", NULL);
		a = cast(a, &t_uint); b = cast(b, &t_uint);
	}
	t = a->t->k == T_FLOAT || b->t->k == T_FLOAT ? &t_float : a->t->uns || b->t->uns ? &t_uint : &t_int;
	if (op == N_SHL || op == N_SHR) { t = a->t; if (t->k == T_PTR || b->t->k == T_FLOAT) die("this needs whole numbers", NULL); } else { a = cast(a, t); b = cast(b, t); }
	if (t->k == T_FLOAT && (op == N_MOD || (op >= N_AND && op <= N_SHR))) die("this needs whole numbers", NULL);
	if ((op == N_SHL || op == N_SHR) && b->op == N_NUM && (u32)b->v > 31) { a = binary(op, a, number(31, &t_int)); if (op == N_SHR && !t->uns) return a; b = number(1, &t_int); }	/* nothing stays, as with an amount that is only known later */
	if (a->op == N_NUM && b->op == N_NUM) {
		int x = a->v, y = b->v, r = 0; u32 ux = x, uy = y; float fx = fl(x), fy = fl(y);
		if (t->k == T_FLOAT) switch (op) { case N_ADD: return real(fx + fy); case N_SUB: return real(fx - fy); case N_MUL: return real(fx * fy); case N_DIV: return real(fx / fy); case N_LT: r = fx < fy; break; case N_LE: r = fx <= fy; break; case N_GT: r = fx > fy; break; case N_GE: r = fx >= fy; break; case N_EQ: r = fx == fy; break; case N_NE: r = fx != fy; break; }
		else switch (op) {
		case N_ADD: r = ux + uy; break; case N_SUB: r = ux - uy; break; case N_MUL: r = ux * uy; break; case N_AND: r = x & y; break; case N_OR: r = x | y; break; case N_XOR: r = x ^ y; break; case N_SHL: r = ux << (uy & 31); break; case N_SHR: r = t->uns ? (int)(ux >> (uy & 31)) : x >> (uy & 31); break;
		case N_DIV: case N_MOD: if (!y) die("division by zero", NULL); r = t->uns ? op == N_DIV ? ux / uy : ux % uy : y == -1 ? op == N_DIV ? (int)-ux : 0 : op == N_DIV ? x / y : x % y; break;
		case N_LT: r = t->uns ? ux < uy : x < y; break; case N_LE: r = t->uns ? ux <= uy : x <= y; break; case N_GT: r = t->uns ? ux > uy : x > y; break; case N_GE: r = t->uns ? ux >= uy : x >= y; break; case N_EQ: r = x == y; break; case N_NE: r = x != y; break; }
		return number(r, rel ? &t_int : t);
	}
	if (t->k == T_FLOAT && op == N_DIV && b->op == N_NUM && !(b->v & 0x7fffff) && (b->v >> 23 & 255) > 1 && (b->v >> 23 & 255) < 253) op = N_MUL, b = real(1 / fl(b->v));	/* by a power of two: the same result in a fourteenth of the time */
	if (t->k != T_FLOAT) {
		if (a->op == N_NUM && (op == N_ADD || op == N_MUL || op == N_AND || op == N_OR || op == N_XOR || op == N_EQ || op == N_NE)) n = a, a = b, b = n;
		if (b->op == N_NUM) {
			int k = log2_(b->v);
			if (!b->v && (op == N_ADD || op == N_SUB || op == N_OR || op == N_XOR || op == N_SHL || op == N_SHR)) return a;
			if (op == N_MUL && k == 0) return a;
			if (op == N_MUL && k > 0) op = N_SHL, b = number(k, &t_int); else if (op == N_DIV && t->uns && k >= 0) op = N_SHR, b = number(k, &t_int); else if (op == N_MOD && t->uns && k >= 0) op = N_AND, b = number(b->v - 1, t);
			if (op == N_SUB) op = N_ADD, b = number(-b->v, t);
			if (op == N_ADD && a->op == N_ADD && a->b->op == N_NUM) b = number(a->b->v + b->v, t), a = a->a;
		}
	}
	n = mk(op, rel ? &t_int : t, a, b); n->v = rel ? t->k == T_FLOAT ? 2 : t->uns : 0; return n;
}
static node *copy_type(node *r, type *t) { return cast(r, t); }
node *assign(node *l, node *r)
{
	if (l->op != N_VAR && l->op != N_DEREF) die("this cannot be assigned to", NULL);
	if (l->t->k == T_ARRAY) die("an array cannot be assigned to", NULL);
	if (l->t->k == T_STRUCT) { if (r->t->k != T_STRUCT || r->t->m != l->t->m || (r->op != N_VAR && r->op != N_DEREF)) die("these types do not go together", NULL); if (l->op == N_VAR) l->s->taken = 1; if (r->op == N_VAR) r->s->taken = 1; return mk(N_ASSIGN, l->t, l, r); }
	return mk(N_ASSIGN, l->t, l, copy_type(r, l->t));
}
static int pure(node *n) { return !n || (n->op != N_ASSIGN && n->op != N_CALL && n->op != N_COMMA && pure(n->a) && pure(n->b) && pure(n->c)); }
static node *comma(node *a, node *b) { return mk(N_COMMA, b->t, a, b); }
/* l = l op r; with post the value from before is the result */
node *update(int op, node *l, node *r, int post)
{
	node *first = NULL, *n;
	if (l->op != N_VAR && l->op != N_DEREF) die("this cannot be assigned to", NULL);
	if (!pure(l)) { sym *s = local(NULL, ptr_to(l->t)); s->weight += 2 * weight(); first = assign(var(s), addr_of(l)); l = deref(var(s)); }
	n = assign(l, binary(op, l, r));
	if (post) n = cast(binary(op == N_ADD ? N_SUB : N_ADD, n, r), l->t);
	return first ? comma(first, n) : n;
}
node *cond(node *c, node *a, node *b)
{
	node *n; type *t; c = truth(c); a = decay(a); b = decay(b);
	if (a->t->k == T_VOID || b->t->k == T_VOID) t = &t_void; else if (a->t->k == T_PTR || b->t->k == T_PTR) t = a->t->k == T_PTR && a->t->of->k != T_VOID ? a->t : b->t->k == T_PTR ? b->t : a->t; else if (a->t->k == T_STRUCT) die("structures cannot be chosen like this", NULL); else t = a->t->k == T_FLOAT || b->t->k == T_FLOAT ? &t_float : a->t->uns && a->t->size == 4 ? &t_uint : b->t->uns && b->t->size == 4 ? &t_uint : &t_int;
	if (t != &t_void) a = cast(a, t), b = cast(b, t);
	if (c->op == N_NUM) return c->v ? a : b;
	n = mk(N_COND, t, a, b); n->c = c; return n;
}
node *call(node *f, node *args, int nargs)	/* args in order, linked by next; they are converted here */
{
	type *t; sym *p; node *a, *n, **q, *list = NULL; int i = 0;
	if (f->op == N_ADDR && f->a->op == N_FUNC) f = f->a; if (f->op == N_DEREF && f->t->k == T_FUNC) f = f->a;
	if (f->t->k == T_PTR && f->t->of->k == T_FUNC) t = f->t->of; else t = f->t;
	if (t->k != T_FUNC) die("this is not a function", NULL);
	for (q = &list, a = args, p = t->m; a; a = n) {
		n = a->next; if (p) a = cast(a, p->t), p = p->next; else if (!t->vararg && !t->open) die("too many arguments for '@'", f->op == N_FUNC ? f->s->nm->s_ : "the function"); else a = promote(a);
		if (a->t->k == T_STRUCT) die("structures are passed by address here: use &", NULL);
		a->next = NULL; *q = a; q = &a->next; i++;
	}
	if (p && !t->open) die("too few arguments for '@'", f->op == N_FUNC ? f->s->nm->s_ : "the function");
	if (f->op == N_FUNC && i == 1 && f->s->off == -1 && !f->s->def && t->of->k == T_FLOAT && list->t->k == T_FLOAT && (!strcmp(f->s->nm->s_, "sqrtf") || !strcmp(f->s->nm->s_, "fabsf"))) { n = mk(N_NEG, &t_float, list, NULL); n->v = f->s->nm->s_[0] == 's' ? 1 : 2; return n; }	/* one instruction */
	n = mk(N_CALL, t->of, f, list); n->v = i; (void)nargs; return n;
}
static struct grow S;
node *text(const char *s, u32 n)
{
 u32 i; node *r; sym *v;	/* the same text is kept once */
	for (i = 0; i < S.n; i += 8) { u32 *e = (u32 *)(S.p + i); if (e[1] == n && !memcmp(D.p + e[0], s, n)) break; }
	if (i >= S.n) { u32 o = data_room(n + 1, 1); memcpy(D.p + o, s, n); D.p[o + n] = 0; grow(&S, 8); ((u32 *)(S.p + S.n))[0] = o; ((u32 *)(S.p + S.n))[1] = n; S.n += 8; i = S.n - 8; }
	v = some(sizeof *v); v->t = array_of(&t_char, n + 1); v->kind = K_VAR; v->glob = v->def = 1; v->off = *(u32 *)(S.p + i); r = mk(N_VAR, v->t, NULL, NULL); r->s = v; return r;
}
void start_again(void) { T.n = 4; D.n = keep_; F.n = R.n = L.n = S.n = 0; nbss = 640; locals = far_ = NULL; drop_trees(); give(&look_); lused = 4092; }	/* the second look at a program knows its types */
sym *swap_locals(sym *s) { sym *o = locals; locals = s; return o; }
/* ---- library ---- */
static char *libnames;
int libindex(const char *s) { u32 n; char *p, *e; int i = 0; if (!libnames) { const char *f = env("CC_LIB"); libnames = whole(f ? f : "/usr/lib/libc.names", &n, NULL); if (!libnames) die("/usr/lib/libc.names is missing", NULL); } for (p = libnames; *p; p = e + 1, i++) { if (!(e = strchr(p, '\n'))) break; if ((u32)(e - p) == strlen(s) && !strncmp(p, s, e - p)) return i; } return -1; }
sym *library(const char *s, type *t) { name *n = intern(s, strlen(s)); sym *f = some(sizeof *f); f->nm = n; f->t = t; f->kind = K_FUNC; f->off = -1; if ((f->v = libindex(s)) < 0) die("the library has no '@'", s); return f; }
/* ---- instructions ---- */
static void h(u32 x) { grow(&T, 4); T.p[T.n++] = x; T.p[T.n++] = x >> 8; } static void w(u32 a, u32 b) { h(a); h(b); }
static void fill(int kind, u32 at, int v, void *s) { u32 *p; grow(&F, 16); p = (u32 *)(F.p + F.n); p[0] = kind; p[1] = at; p[2] = v; p[3] = (u32)s; F.n += 16; }
static void movw(int d, u32 v) { w(0xf240 | (v >> 11 & 1) << 10 | (v >> 12 & 15), (v >> 8 & 7) << 12 | d << 8 | (v & 255)); } static void movt(int d, u32 v) { w(0xf2c0 | (v >> 11 & 1) << 10 | (v >> 12 & 15), (v >> 8 & 7) << 12 | d << 8 | (v & 255)); }
static u32 mat_;	/* the end of the last mov */
static void mov(int d, int s) { if (d != s) h(0x4600 | (d & 8) << 4 | s << 3 | (d & 7)), mat_ = T.n; }
static int modimm(u32 v)	/* the 12 bits of a constant that fits into an instruction, or -1 */
{ int i; if (v < 256) return v; if ((v & 0xffff) == v >> 16 && !(v & 0xff00)) return 0x100 | (v & 255); if ((v & 0xffff) == v >> 16 && !(v & 0xff)) return 0x200 | (v >> 8 & 255); if (v == (v & 255) * 0x01010101u) return 0x300 | (v & 255); for (i = 8; i < 32; i++) { u32 r = v << i | v >> (32 - i); if (r >= 128 && r < 256) return i << 7 | (r & 127); } return -1; }
static void imm(u32 op, int s, int n, int d, int m) { w(0xf000 | (m >> 11 & 1) << 10 | op << 5 | s << 4 | n, (m >> 8 & 7) << 12 | d << 8 | (m & 255)); }
static void con(int d, u32 v) { int m; if (v < 256 && d < 8) h(0x2000 | d << 8 | v); else if ((m = modimm(v)) >= 0) imm(2, 0, 15, d, m); else if ((m = modimm(~v)) >= 0) imm(3, 0, 15, d, m); else { movw(d, v & 0xffff); if (v >> 16) movt(d, v >> 16); } }
static void rrr(u32 op, int s, int d, int n, int m, int sh, int ty) { w(0xea00 | op << 5 | s << 4 | n, (sh >> 2) << 12 | d << 8 | (sh & 3) << 6 | ty << 4 | m); }
static void addi(int d, int n, int v)
{
	int m; if (!v) { mov(d, n); return; }
	if (d == n && d < 8 && v > 0 && v < 256) { h(0x3000 | d << 8 | v); return; } if (d == n && d < 8 && v < 0 && v > -256) { h(0x3800 | d << 8 | -v); return; } if (d < 8 && n < 8 && v > 0 && v < 8) { h(0x1c00 | v << 6 | n << 3 | d); return; } if (d < 8 && n < 8 && v < 0 && v > -8) { h(0x1e00 | -v << 6 | n << 3 | d); return; }
	if (v > 0 && v < 4096) { w(0xf200 | (v >> 11) << 10 | n, (v >> 8 & 7) << 12 | d << 8 | (v & 255)); return; } if (v < 0 && v > -4096) { v = -v; w(0xf2a0 | (v >> 11) << 10 | n, (v >> 8 & 7) << 12 | d << 8 | (v & 255)); return; }
	if ((m = modimm(v)) >= 0) { imm(8, 0, n, d, m); return; }
	{ int t = d == n ? n == 12 ? 14 : 12 : d; con(t, v); rrr(8, 0, d, n, t, 0, 0); }
}
struct cold { struct cold *next; int in, back, line, sunk, to; type *t; int base, idx; u8 m, y, how, r, sh; }; static struct cold *cold;	/* what is rarely needed stands behind the function; how: 1 store, 2 load once more with the right index, +2 a fraction */
struct ad { int base, idx, sh, off; struct cold *c; };
static int width_(type *t) { return t->k == T_BOOL || t->k == T_CHAR ? 0 : t->k == T_SHORT ? 1 : 2; }
static void access_(int load, type *t, int r, struct ad *a)
{
	int z = width_(t), sg = load && !t->uns && z < 2; u32 op = 0xf800 | (sg ? 0x100 : 0) | z << 5 | load << 4;
	if (a->idx >= 0) { if (!a->sh && !sg && r < 8 && a->base < 8 && a->idx < 8) { h((load ? z == 2 ? 0x5800 : z ? 0x5a00 : 0x5c00 : z == 2 ? 0x5000 : z ? 0x5200 : 0x5400) | a->idx << 6 | a->base << 3 | r); return; } w(op | a->base, r << 12 | a->sh << 4 | a->idx); return; }
	if (a->base == 13 && z == 2 && r < 8 && a->off >= 0 && a->off < 1024 && !(a->off & 3)) { h(0x9000 | load << 11 | r << 8 | a->off >> 2); return; }
	if (!sg && r < 8 && a->base < 8 && a->off >= 0 && a->off < 32 << z && !(a->off & ((1 << z) - 1))) { h((z == 2 ? 0x6000 : z ? 0x8000 : 0x7000) | load << 11 | (a->off >> z) << 6 | a->base << 3 | r); return; }
	if (a->off < 0) w(op | a->base, r << 12 | 0xc00 | -a->off); else w(op | 0x80 | a->base, r << 12 | a->off);
}
static void here(int l), jump(int l, int c); static int label(void), fail_; static void done_(struct ad *a, int how, type *t, int r) { struct cold *c = a->c; if (!c) return; c->how = how; c->t = t; c->r = r; a->c = NULL; here(c->back); }
static void access(int load, type *t, int r, struct ad *a) { access_(load, t, r, a); done_(a, 1 + load, t, r); }
static void extend(int d, int s, type *t) { static const u16 c[] = { 0xb2c0, 0xb280, 0xb240, 0xb200 }; int z = width_(t); if (z == 2) { mov(d, s); return; } if (d < 8 && s < 8) h(c[z + !t->uns * 2] | s << 3 | d); else w((t->uns ? z ? 0xfa1f : 0xfa5f : z ? 0xfa0f : 0xfa4f), 0xf080 | d << 8 | s); }
static int sunk;	/* how far sp is below the frame at this moment */
static void push(int r) { h(0xb400 | 1 << r); sunk += 4; } static void pop(int r) { if (r < 8) h(0xbc00 | 1 << r); else w(0xf85d, r << 12 | 0xb04); sunk -= 4; }
static u32 first_;	/* where the places of this function begin */
/* branches: always the long form, filled in when the function is done */
static int label(void) { grow(&L, 4); *(int *)(L.p + L.n) = -1; L.n += 4; return nlabel++; }
static u32 vat_;
static void here(int l)	/* a jump right before its own label is not needed */
{ u32 *p = (u32 *)(F.p + F.n - 16), i; int *q = (int *)L.p; vat_ = 0; if (F.n > first_ && p[0] == 1 && p[1] == T.n - 4 && (int)p[2] == l && T.p[T.n - 1] == 0x90) { for (i = 0; i < (u32)nlabel; i++) if (q[i] == (int)T.n) q[i] -= 4; T.n -= 4; F.n -= 16; mat_ = 0; } q[l] = T.n; }
static void jump(int l, int c) { fill(1, T.n, l, NULL); if (c == 14) w(0xf000, 0x9000); else w(0xf000 | c << 6, 0x8000); }
/* ---- how many of r0..r3 a tree needs; 4 when it needs them all or calls something ---- */
static int inreg(node *n) { return n->op == N_VAR && !n->s->glob && n->s->reg; }
static int wider(node *n) { return n->t->size == 4 || (n->t->size > n->a->t->size && (n->a->t->uns || !n->t->uns)); }
static node *strip(node *n) { while (n->op == N_CAST && n->t->k != T_VOID && n->t->k != T_FLOAT && n->a->t->k != T_FLOAT && wider(n)) n = n->a; return n; }	/* casts that change nothing in a register */
static int isfl(node *n) { return n->t->k == T_FLOAT; }
static int small(node *n, int op)	/* a constant that fits into this operation */
{ if (n->op != N_NUM || isfl(n)) return 0; if (op == N_SHL || op == N_SHR) return 1; if (op == N_ADD) return n->v > -4096 && n->v < 4096 ? 1 : modimm(n->v) >= 0; if (op == N_MUL || op == N_DIV || op == N_MOD || op == N_SUB) return 0; if (op >= N_LT) return modimm(n->v) >= 0 || modimm(-n->v) >= 0; if (op == N_AND) return modimm(n->v) >= 0 || modimm(~n->v) >= 0; return modimm(n->v) >= 0; }
static int isvf(node *n) { return n->op == N_VAR && n->s->freg; }	/* a variable that lives in the floating-point unit */
static int need(node *n)
{
	int a, b, r; if (!n) return 0; if (n->need & 7) return (n->need & 7) - 1;
	switch (n->op) {
	case N_NUM: case N_FUNC: r = 1; break; case N_VAR: r = inreg(n) ? 0 : 1; break; case N_ADDR: r = 1; break; case N_CALL: r = 4; break;
	case N_ASSIGN: if (n->t->k == T_STRUCT) { r = 4; break; } a = need(n->b); if (n->a->op == N_VAR) r = a > 1 ? a : 1, r = inreg(n->a) || r > 1 ? r : 2; else { b = need(n->a->a); if (b < 1) b = 1; r = b == 4 ? 4 : a > b + 1 ? a : b + 1; } break;
	case N_CAST: if (inreg(strip(n))) { r = 0; break; } r = need(n->a); if (n->t->k != T_VOID && (n->t->k == T_FLOAT) != isfl(n->a) && !n->v && !r) r = 1; else if (!r) r = 1; break;
	case N_COND: a = need(n->a); b = need(n->b); r = need(n->c); if (a > r) r = a; if (b > r) r = b; if (!r) r = 1; break;
	case N_COMMA: a = need(n->a); r = need(n->b); if (a > r) r = a; if (!r) r = 1; break;
	case N_STM: r = 4; break;
	case N_DEREF: case N_HEAD: case N_PEEK: case N_NOT: case N_NEG: case N_COM: r = need(n->a); if (n->op == N_DEREF && n->a->op == N_ADD && r < 2) r = 2; if (!r) r = 1; break;
	case N_CHECK: a = need(n->a); b = need(n->b); r = a == b ? a + 1 : a > b ? a : b; if (r < 2) r = 2; break; case N_NOZERO: r = need(n->a); if (!r) r = 1; break;
	default: a = need(n->a); b = small(n->b, n->op) ? 0 : need(n->b); if (n->op == N_LAND || n->op == N_LOR) r = a > b ? a : b; else r = a == b ? a + 1 : a > b ? a : b;
	}
	if (r > 4) r = 4;
	n->need = (n->need & 128) | (r + 1); return r;
}
static int idle_;	/* nobody wants the result of this assignment */
static void gen(node *n, int d, int out); static void branch(node *n, int l, int yes, int d);
static int opnd(node *n, int d) { n = strip(n); if (n->op == N_ASSIGN && heads_ && inreg(n->a) && !isfl(n)) { idle_ = 1; gen(n, d, d); idle_ = 0; return n->a->s->reg; } if (inreg(n)) return n->s->reg; if (n->op == N_ADDR && n->a->op == N_VAR && n->a->s->glob && n->a->s->reg && !n->a->v) return n->a->s->reg; gen(n, d, d); return d; }
static void lib(const char *s) { int i = libindex(s); if (i < 0) die("the library has no '@'", s); w(0xf8db, 0xc000 | i * 4); h(0x47e0); }	/* ldr r12, [r11, #]; blx r12 */
static void where(sym *s, int v, int d)	/* the address of a variable */
{ if (s->glob && s->reg) addi(d, s->reg, v); else if (s->glob) { if (s->kind == K_VAR && !s->def && !s->bss) reserve(s, 1); if (s->bss) { fill(2, T.n, s->off + v, NULL); movw(d, 0); movt(d, 0); rrr(8, 0, d, d, 10, 0, 0); } else addi(d, 10, s->off + v); } else { v += s->off + sunk; if (d < 8 && v >= 0 && v < 1024 && !(v & 3)) h(0xa800 | d << 8 | v >> 2); else addi(d, 13, v); } }
static void address(node *n, int d, struct ad *a)	/* n is N_VAR or N_DEREF; uses d and maybe d + 1 */
{
	a->idx = -1; a->sh = 0; a->c = NULL;
	if (n->op == N_VAR) { sym *s = n->s; if (s->glob && !s->def) reserve(s, 1); if (s->glob && s->reg) { a->base = s->reg; a->off = n->v; if (a->off < 0 || a->off > 4095) { addi(d, a->base, a->off); a->base = d; a->off = 0; } return; } a->off = s->off + n->v + (s->glob ? 0 : sunk); a->base = s->glob ? 10 : 13; if (s->bss || a->off < 0 || a->off > 4095) { where(s, n->v, d); a->base = d; a->off = 0; } return; }
	if (n->a->op == N_ADD && !n->v && n->a->b->op != N_NUM && need(n->a->b) < 4 - d - 0 && need(n->a->a) < 4 && !isfl(n->a->b)) {
		node *i = n->a->b; if (i->op == N_SHL && i->b->op == N_NUM && i->b->v < 4) a->sh = i->b->v, i = i->a;
		if (need(i) + 1 <= 4 - d && need(n->a->a) <= 4 - d) { a->base = opnd(n->a->a, d); if (i->op == N_CHECK && inreg(strip(i->a)) && inreg(i->b)) { struct cold *c = tmp_(sizeof *c); int k = strip(i->a)->s->reg, y = i->b->s->reg; if (k < 8 && y < 8) h(0x4280 | y << 3 | k); else h(0x4500 | (k & 8) << 4 | y << 3 | (k & 7)); c->in = label(); c->back = label(); c->m = a->base == d ? d + 1 : d; c->y = y; c->line = i->v; c->sunk = sunk; c->to = fail_; c->base = a->base; c->sh = a->sh; c->idx = k; c->next = cold; a->c = cold = c; jump(c->in, 2); a->idx = k; a->off = 0; return; } a->idx = opnd(i, a->base == d ? d + 1 : d); a->off = 0; return; }
		a->sh = 0;
	}
	a->base = opnd(n->a, d); a->off = n->v; if (a->off < -255 || a->off > 4095) { addi(d, a->base, a->off); a->base = d; a->off = 0; }
}
/* ---- the floating-point unit: trees with fractions are calculated in s0.., from fs up; busy variables live in s16.. ---- */
static int fs;
#define VM(s) (((s) & 1) << 5 | (s) >> 1)
#define VN(s) (((s) & 1) << 7)
static int vd_, vn_, vm_;	/* where the last calculation ends, and its registers */
static void vop(u32 a, u32 b, int d, int n, int m) { w(a | (d & 1) << 6 | n >> 1, 0xa00 | (d >> 1) << 12 | b | VN(n) | VM(m)); vat_ = T.n; vd_ = d; vn_ = n; vm_ = m; }	/* vop(0xee30, 0, ..): d = n + m */
static void vone(u32 a, u32 b, int d, int m) { w(a | (d & 1) << 6, 0xa00 | (d >> 1) << 12 | b | VM(m)); }
static void vin(int s, int r) { w(0xee00 | s >> 1, r << 12 | 0xa10 | VN(s)); } static void vout(int r, int s) { w(0xee10 | s >> 1, r << 12 | 0xa10 | VN(s)); }
static void vmem(int load, int s, struct ad *a, int d) { if (a->idx >= 0) { rrr(8, 0, 12, a->base, a->idx, a->sh, 0); a->base = 12; a->off = 0; } else if (a->off < -1020 || a->off > 1020 || a->off & 3) { addi(12, a->base, a->off); a->base = 12; a->off = 0; } (void)d; w((a->off < 0 ? 0xed00 : 0xed80) | load << 4 | (s & 1) << 6 | a->base, (s >> 1) << 12 | 0xa00 | (a->off < 0 ? -a->off : a->off) >> 2);
	if (load && vat_ == T.n - 4 && vat_ && s != vd_ && s != vn_ && s != vm_) { u16 *p = (u16 *)(T.p + T.n - 8), k = p[0], l = p[1]; p[0] = p[2]; p[1] = p[3]; p[2] = k; p[3] = l; vat_ = T.n; }	/* a calculation mostly waits for the one before it: a load that it does not need fits in there */
	done_(a, 3 + load, NULL, s); }
static void fgen(node *n, int s, int d, int out);
static int fopnd(node *n, int s, int d) { if (n->op == N_ASSIGN && heads_ && isvf(n->a)) { fgen(n, s, d, n->a->s->freg); return n->a->s->freg; } if (isvf(n)) return n->s->freg; fgen(n, s, d, s); return s; }
static int weigh(node *n) { int a, b; if (!isfl(n) || n->op < N_ADD || n->op > N_DIV) return isfl(n) && (n->op == N_NEG) ? weigh(n->a) : 1; a = weigh(n->a); b = weigh(n->b); return a == b ? a + 1 : a > b ? a : b; }
static int apart_(node *n, int s) { if (n->op == N_DEREF && vat_ == T.n && s < 12) while (s == vd_ || s == vn_ || s == vm_) s++; return s; }	/* a register that the last calculation does not use */
static void fpair(node *a, node *b, int s, int d, int *x, int *y)	/* both sides of an operation; what calls something goes first */
{
	if (need(b) < 4 || d) { if (need(a) < 4 && weigh(b) > weigh(a)) *y = fopnd(b, s, d), *x = fopnd(a, apart_(a, *y == s ? s + 1 : s), d); else *x = fopnd(a, s, d), *y = fopnd(b, apart_(b, *x == s ? s + 1 : s), d); }
	else if (need(a) < 4) *y = fopnd(b, s, d), *x = fopnd(a, *y == s ? s + 1 : s, d);
	else { gen(a, 0, 0); push(0); *y = fopnd(b, s, 0); pop(12); *x = *y == s ? s + 1 : s; vin(*x, 12); }
}
static void fgen(node *n, int s, int d, int out)	/* a fraction into register out; s.. and r(d).. may be used on the way */
{
	int x, y, keep_ = fs; struct ad a; if (n->line) line_ = n->line;
	fs = s; if (s > 13) die("this calculation is too deep", NULL);
	switch (n->op) {
	case N_NUM: { u32 v = n->v, e = v >> 25 & 63; if (!(v & 0x7ffff) && (e == 32 || e == 31)) { v = (v >> 24 & 0x80) | (v >> 19 & 0x7f); w(0xeeb0 | (out & 1) << 6 | v >> 4, (out >> 1) << 12 | 0xa00 | (v & 15)); } else { con(12, v); vin(out, 12); } break; }
	case N_VAR: if (n->s->freg) { if (n->s->freg != out) vone(0xeeb0, 0x40, out, n->s->freg); break; } if (inreg(n)) { vin(out, n->s->reg); break; } /* fall through */
	case N_DEREF: address(n, d, &a); vmem(1, out, &a, d); break;
	case N_ADD: case N_SUB: case N_MUL: case N_DIV: if (n->op == N_MUL && (n->a->op == N_NUM ? n->a : n->b)->op == N_NUM && (n->a->op == N_NUM ? n->a : n->b)->v == 0x40000000) { x = fopnd(n->a->op == N_NUM ? n->b : n->a, s, d); vop(0xee30, 0, out, x, x); break; } fpair(n->a, n->b, s, d, &x, &y); vop(n->op == N_MUL ? 0xee20 : n->op == N_DIV ? 0xee80 : 0xee30, n->op == N_SUB ? 0x40 : 0, out, x, y); break;
	case N_NEG: x = fopnd(n->a, s, d); vone(n->v == 2 ? 0xeeb0 : 0xeeb1, n->v ? 0xc0 : 0x40, out, x); break;
	case N_CAST: if (isfl(n->a)) { fgen(n->a, s, d, out); break; } if (n->v) { x = opnd(n->a, d); vin(out, x); break; } x = opnd(n->a, d); vin(s, x); vone(0xeeb8, n->a->t->uns && n->a->t->size == 4 ? 0x40 : 0xc0, out, s); break;
	case N_COMMA: gen(n->a, d, d); fgen(n->b, s, d, out); break;
	case N_ASSIGN: if (n->a->op == N_VAR && n->a->s->freg) { fgen(n->b, s, d, n->a->s->freg); if (out != n->a->s->freg) vone(0xeeb0, 0x40, out, n->a->s->freg); break; } /* fall through */
	default: x = d < 4 ? d : 12; gen(n, x == 12 ? 3 : d, x); vin(out, x);
	}
	fs = keep_;
}
static const u8 inv_[] = { 1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12 };
static int compare(node *n, int d)	/* sets the flags; returns the condition */
{
	static const u8 sc[] = { 11, 13, 12, 10, 0, 1 }, uc[] = { 3, 9, 8, 2, 0, 1 }; int op = n->op, a, b, m; node *x = n->a, *y = n->b;
	if (n->v == 2) {
		static const u8 fc[] = { 4, 9, 12, 10, 0, 1 };
		if (y->op == N_NUM && !(y->v << 1)) { a = fopnd(x, fs, d); w(0xeeb5 | (a & 1) << 6, (a >> 1) << 12 | 0xa40); } else { fpair(x, y, fs, d, &a, &b); vone(0xeeb4, 0x40, a, b); }
		w(0xeef1, 0xfa10); return fc[op - N_LT];
	}
	if (small(y, op)) { a = opnd(x, d); if (y->v >= 0 && y->v < 256 && a < 8) h(0x2800 | a << 8 | y->v); else if ((m = modimm(y->v)) >= 0) imm(13, 1, a, 15, m); else imm(8, 1, a, 15, modimm(-y->v)); }
	else {
		if (need(y) > 3 - d && need(x) <= 3 - d) { b = opnd(y, d); a = opnd(x, b == d ? d + 1 : d); }
		else if (need(y) > 3 - d) { gen(x, d, d); push(d); gen(y, d, d); a = 12; b = d; pop(12); } else { a = opnd(x, d); b = opnd(y, a == d ? d + 1 : d); }
		if (a < 8 && b < 8) h(0x4280 | b << 3 | a); else h(0x4500 | (a & 8) << 4 | b << 3 | (a & 7));
	}
	return n->v ? uc[op - N_LT] : sc[op - N_LT];
}
static int bits_(node *n, int d)	/* x & constant: only the flags are wanted */
{ int x, m; n = strip(n); if (n->op != N_AND || n->b->op != N_NUM || (m = modimm(n->b->v)) < 0) return 0; x = opnd(n->a, d); imm(0, 1, x, 15, m); return 1; }
static void branch(node *n, int l, int yes, int d)	/* goes to l when n is true (yes) or false */
{
	int c, m; if ((n->op == N_EQ || n->op == N_NE) && n->b->op == N_NUM && !n->b->v && !isfl(n->a) && bits_(n->a, d)) { jump(l, (n->op == N_EQ) == yes ? 0 : 1); return; } if (!isfl(n) && bits_(n, d)) { jump(l, yes ? 1 : 0); return; }
	switch (n->op) {
	case N_NUM: if (!!n->v == yes) jump(l, 14); return;
	case N_NOT: branch(n->a, l, !yes, d); return;
	case N_LAND: case N_LOR: if ((n->op == N_LOR) == yes) branch(n->a, l, yes, d), branch(n->b, l, yes, d); else { m = label(); branch(n->a, m, !yes, d); branch(n->b, l, yes, d); here(m); } return;
	case N_LT: case N_LE: case N_GT: case N_GE: case N_EQ: case N_NE: c = compare(n, d); jump(l, yes ? c : inv_[c]); return;
	}
	if (isfl(n)) { c = fopnd(n, fs, d); w(0xeeb5 | (c & 1) << 6, (c >> 1) << 12 | 0xa40); w(0xeef1, 0xfa10); jump(l, yes); return; }
	c = opnd(n, d); if (c < 8) h(0x2800 | c << 8); else imm(13, 1, c, 15, 0); jump(l, yes ? 1 : 0);
}
static void divide(int op, int uns, int out, int a, int b) { int q = op == N_MOD ? 14 : out; w((uns ? 0xfbb0 : 0xfb90) | a, 0xf0f0 | q << 8 | b); if (op == N_MOD) w(0xfb00 | q, a << 12 | out << 8 | 0x10 | b); }
static int head_[16], nhead_;	/* the labels at which loops begin */
static void statement(node *n);	/* fail_: where it goes on when something fails */
#define FAILED 484	/* in the state of the library */
static void failed(void) { w(0xf8d9, 0xc000 | FAILED); imm(13, 1, 12, 15, 0); }	/* ldr r12, [r9, #]; cmp r12, #0 */
static void bail(void) { struct cold *c; if (!sunk) { jump(fail_, 1); return; } c = tmp_(sizeof *c); c->in = label(); c->back = -1; c->sunk = sunk; c->to = fail_; c->next = cold; cold = c; jump(c->in, 1); }
static void given(void) { if (trying_) { if (sunk) addi(13, 13, sunk); jump(fail_, 14); } }
static void gen(node *n, int d, int out)	/* the value of n in register out; r0..r(d-1) are kept */
{
	struct ad a; int x, y, m, l, idle = idle_; idle_ = 0; if (n->line) line_ = n->line;
	if (isfl(n) && ((n->op >= N_ADD && n->op <= N_DIV) || n->op == N_NEG || (n->op == N_CAST && !n->v && !isfl(n->a)) || isvf(n))) { x = fopnd(n, fs, d); vout(out, x); return; }
	switch (n->op) {
	case N_NUM: con(out, n->v); return;
	case N_FUNC: case N_ADDR: { node *v = n->op == N_ADDR ? n->a : n; if (v->op == N_FUNC) { if (v->s->off == -1 && !v->s->def && v->s->v >= 0 && !v->s->glob) w(0xf8db, out << 12 | v->s->v * 4); else { fill(3, T.n, out, v->s); movw(out, 0); movt(out, 0); h(0x4478 | (out & 8) << 4 | (out & 7)); } return; } if (v->op != N_VAR) { gen(v->a, d, out); if (v->v) addi(out, out, v->v); return; } where(v->s, v->v, out); return; }
	case N_VAR: if (inreg(n)) { mov(out, n->s->reg); return; } /* fall through */
	case N_HEAD: case N_DEREF: if (n->t->k == T_STRUCT) die("a structure cannot be used like this", NULL); address(n, d, &a); access(1, n->t, out, &a); return;
	case N_ASSIGN:
		if (n->t->k == T_STRUCT) { node *f = n->a, *t = n->b; if (f->op == N_VAR && t->op == N_VAR) where(t->s, t->v, 1), where(f->s, f->v, 0); else { if (t->op == N_VAR) where(t->s, t->v, 0); else { gen(t->a, 0, 0); if (t->v) addi(0, 0, t->v); } push(0); if (f->op == N_VAR) where(f->s, f->v, 0); else { gen(f->a, 0, 0); if (f->v) addi(0, 0, f->v); } pop(1); } con(2, n->t->size); lib("memcpy"); return; }
		if (isvf(n->a)) { fgen(n->b, fs, d, n->a->s->freg); if (!idle) vout(out, n->a->s->freg); return; }
		if (isfl(n) && need(n->b) < 4 && (n->a->op == N_VAR || need(n->a->a) < 4) && !(n->b->op == N_NUM && idle) && !inreg(n->a)) { int k = fs; x = fopnd(n->b, fs, d); if (x == fs) fs++; address(n->a, d, &a); vmem(0, x, &a, d); fs = k; if (!idle) vout(out, x); return; }
		if (inreg(n->a)) { x = n->a->s->reg; gen(n->b, d, x); if (n->b->t->size > n->t->size) extend(x, x, n->t); if (!idle) mov(out, x); return; }
		if (n->a->op == N_VAR) { int o = out < 4 ? out : d; gen(n->b, d, o); address(n->a, o == d ? d + 1 : d, &a); access(0, n->t, o, &a); if (!idle) mov(out, o); return; }
		if (need(n->a->a) > 3 - d) { gen(n->a->a, 0, 0); if (n->b->op == N_NUM) { con(1, n->b->v); mov(12, 0); } else { push(0); gen(n->b, 0, 1); pop(12); } if (n->a->v < -255 || n->a->v > 4095) addi(12, 12, n->a->v), a.off = 0; else a.off = n->a->v; a.base = 12; a.idx = -1; a.c = NULL; access(0, n->t, 1, &a); if (!idle) mov(out, 1); return; }
		x = opnd(n->b, d); address(n->a, x == d ? d + 1 : d, &a); access(0, n->t, x, &a); if (!idle) mov(out, x); return;
	case N_CAST:
		if (n->t->k == T_VOID) { gen(n->a, d, d); return; } if (n->v) { gen(n->a, d, out); return; }	/* v: the bits as they are */
				if (n->t->k != T_FLOAT && isfl(n->a)) { x = fopnd(n->a, fs, d); vone(n->t->uns && n->t->size == 4 ? 0xeebc : 0xeebd, 0xc0, fs, x); vout(out, fs); extend(out, out, n->t); return; }
		if (wider(n)) { gen(n->a, d, out); return; }
		x = opnd(n->a, d); extend(out, x, n->t); return;
	case N_COMMA: if (n->a->op != N_VAR && n->a->op != N_NUM) idle_ = 1, gen(n->a, d, d); idle_ = idle; gen(n->b, d, out); idle_ = 0; return;
	case N_NEG: x = opnd(n->a, d); imm(14, 0, x, out, 0); return;
	case N_CHECK:	/* a, which has to be below b; the helper keeps all registers, so this is no call for the others */
		if (need(n->b) > 3 - d) { y = opnd(n->b, d); x = opnd(n->a, y == d ? d + 1 : d); } else { x = opnd(n->a, d); y = opnd(n->b, x == d ? d + 1 : d); }
		m = x == out ? out : d; if (m == y) m = d + 1; mov(m, x);
		if (m < 8 && y < 8) h(0x4280 | y << 3 | m); else h(0x4500 | (m & 8) << 4 | y << 3 | (m & 7));
		{ struct cold *c = tmp_(sizeof *c); c->in = label(); c->back = label(); c->m = m; c->y = y; c->line = n->v; c->sunk = sunk; c->to = fail_; c->next = cold; cold = c; jump(c->in, 2); here(c->back); } mov(out, m); return;
	case N_PEEK: x = opnd(n->a, d); a.base = x; a.idx = -1; a.c = NULL; a.off = n->v; if (x < 8) h(0x2800 | x << 8); else imm(13, 1, x, 15, 0); h(0xbf14); access(1, n->t, out, &a); if (out < 8) h(0x2000 | out << 8); else imm(2, 0, 15, out, 0); return;
	case N_STM: statement(n->a); gen(n->b, d, out); return;
	case N_NOZERO: l = label(); if (isfl(n->a)) { x = fopnd(n->a, fs, d); w(0xeeb5 | (x & 1) << 6, (x >> 1) << 12 | 0xa40); w(0xeef1, 0xfa10); jump(l, 1); con(0, n->v); lib("pl_zero"); given(); here(l); vout(out, x); return; }
		x = opnd(n->a, d); if (x < 8) h(0x2800 | x << 8); else imm(13, 1, x, 15, 0); jump(l, 1); con(0, n->v); lib("pl_zero"); given(); here(l); mov(out, x); return;
	case N_COM: x = opnd(n->a, d); rrr(3, 0, out, 15, x, 0, 0); return;
	case N_COND: { int e = label(), f = label(); branch(n->c, e, 0, d); gen(n->a, d, n->t->k == T_VOID ? d : out); jump(f, 14); here(e); gen(n->b, d, n->t->k == T_VOID ? d : out); here(f); return; }
	case N_LT: case N_LE: case N_GT: case N_GE: case N_EQ: case N_NE: x = compare(n, d); h(0xbf00 | x << 4 | (!(x & 1)) << 3 | 4); if (out < 8) h(0x2001 | out << 8), h(0x2000 | out << 8); else imm(2, 0, 15, out, 1), imm(2, 0, 15, out, 0); return;
	case N_NOT: case N_LAND: case N_LOR: l = label(); m = label(); branch(n, l, 1, d); con(out, 0); jump(m, 14); here(l); con(out, 1); here(m); return;
	case N_CALL: {
		node *p; int i, na = n->v & 255, simple = 1, onstack = na > 4 ? na - 4 : 0, rest, odd = onstack & 1; node *v[4];
		if (na > 30) die("at most 30 arguments", NULL);
		for (i = 0, p = n->b; p; p = p->next, i++) if (i < 4) { v[i] = p; if (need(p) > 4 - i) simple = 0; } else simple = 0;
		if (simple) for (i = 0; i < na; i++) gen(v[i], i, i);
		else {	/* from left to right into the stack; then r0..r3 are taken off it */
			node *all[32]; for (i = 0, p = n->b; p; p = p->next) all[i++] = p;
			h(0xb080 | (na + odd)); sunk += 4 * (na + odd);
			for (i = 0; i < na; i++) { gen(all[i], 0, 0); h(0x9000 | i); }
			rest = na < 4 ? na : 4; h(0xbc00 | ((1 << rest) - 1)); sunk -= 4 * rest;
		}
		if (n->a->op == N_FUNC) { sym *s = n->a->s; if (s->off == -1 && !s->def && !s->glob) { w(0xf8db, 0xc000 | s->v * 4); h(0x47e0); } else { fill(4, T.n, 0, s); w(0xf000, 0xf800); } }
		else { x = na < 4 ? na : 4; if (inreg(strip(n->a))) mov(12, strip(n->a)->s->reg); else if (need(n->a) > 4 - x) { if (x) h(0xb400 | ((1 << x) - 1)); sunk += 4 * x; gen(n->a, 0, 12); if (x) h(0xbc00 | ((1 << x) - 1)); sunk -= 4 * x; } else gen(n->a, x, 12); h(0x47e0); }
		if (onstack) addi(13, 13, 4 * (onstack + odd)), sunk -= 4 * (onstack + odd);
		if (n->v & 256) failed(), bail(); if (n->t->k != T_VOID) mov(out, 0);
		return; }
	}
	/* the calculations */
	if (n->op == N_MUL && n->b->op == N_NUM && !isfl(n)) { int v = n->b->v, k; if ((k = log2_(v - 1)) > 0 || (k = log2_(v + 1)) > 1) { x = opnd(n->a, d); rrr(log2_(v - 1) > 0 ? 8 : 14, 0, out, x, x, k, 0); return; } }	/* x + (x << k), (x << k) - x */
	if (n->op == N_ADD && n->b->op != N_NUM && !isfl(n)) {	/* two things in one instruction, when one side is there already */
		node *p = n->a, *q = strip(n->b); if (!inreg(strip(p))) p = strip(n->a), q = n->b;
		if (inreg(strip(q))) { node *z = p; p = q; q = z; } p = strip(p);
		if (inreg(p) && q->op == N_SHL && q->b->op == N_NUM && need(q->a) < 4 - d) { x = opnd(q->a, d); rrr(8, 0, out, p->s->reg, x, q->b->v & 31, 0); return; }
		if (inreg(p) && q->op == N_MUL && q->b->op != N_NUM && need(q->a) <= 3 - d && need(q->b) <= 2 - d) { x = opnd(q->a, d); y = opnd(q->b, x == d ? d + 1 : d); w(0xfb00 | x, p->s->reg << 12 | out << 8 | y); return; }
	}
	if (small(n->b, n->op)) {
		int v = n->b->v; x = opnd(n->a, d);
		switch (n->op) {
		case N_ADD: addi(out, x, v); return; case N_AND: if (v == 255 && out < 8 && x < 8) h(0xb2c0 | x << 3 | out); else if ((m = modimm(v)) >= 0) imm(0, 0, x, out, m); else imm(1, 0, x, out, modimm(~v)); return; case N_OR: imm(2, 0, x, out, modimm(v)); return; case N_XOR: imm(4, 0, x, out, modimm(v)); return;
		case N_SHL: case N_SHR: v &= 31; if (!v) { mov(out, x); return; } l = n->op == N_SHL ? 0 : n->t->uns ? 1 : 2; if (out < 8 && x < 8) h(l << 11 | v << 6 | x << 3 | out); else rrr(2, 0, out, 15, x, v, l); return;
		}
	}
	if (need(n->b) > 3 - d && need(n->a) <= 3 - d) { y = opnd(n->b, d); x = opnd(n->a, y == d ? d + 1 : d); }	/* the harder one first */
	else if (need(n->b) > 3 - d) { gen(n->a, d, d); push(d); gen(n->b, d, d); y = d; x = d < 3 ? d + 1 : 12; pop(x); }
	else { x = opnd(n->a, d); y = opnd(n->b, x == d ? d + 1 : d); }
	switch (n->op) {
	case N_ADD: if (out < 8 && x < 8 && y < 8) h(0x1800 | y << 6 | x << 3 | out); else rrr(8, 0, out, x, y, 0, 0); return; case N_SUB: if (out < 8 && x < 8 && y < 8) h(0x1a00 | y << 6 | x << 3 | out); else rrr(13, 0, out, x, y, 0, 0); return;
	case N_MUL: w(0xfb00 | x, 0xf000 | out << 8 | y); return; case N_DIV: case N_MOD: divide(n->op, n->t->uns, out, x, y); return;
	case N_AND: rrr(0, 0, out, x, y, 0, 0); return; case N_OR: rrr(2, 0, out, x, y, 0, 0); return; case N_XOR: rrr(4, 0, out, x, y, 0, 0); return;
	case N_SHL: w(0xfa00 | x, 0xf000 | out << 8 | y); return; case N_SHR: w((n->t->uns ? 0xfa20 : 0xfa40) | x, 0xf000 | out << 8 | y); return;
	}
	die("this is not possible here", NULL);
}
/* ---- statements ---- */
static node *unused(node *n) { while (n && (n->op == N_ADD || n->op == N_SUB || n->op == N_CAST) && (!n->b || n->b->op == N_NUM)) n = n->a; return n; }	/* i++ as a statement does not need the old i */
int nuser; static int brk_, cont_, ret_, quick_; static u32 saved_;	/* quick_: leaving is one short instruction */
static void ending(void);
static void home_(node *a, int last)	/* return a */
{ if (a && a->op == N_COND) { int l = label(); branch(a->c, l, 0, 0); home_(a->a, 0); here(l); home_(a->b, last); return; } if (a) gen(a, 0, 0); if (last) return; if (quick_) ending(); else jump(ret_, 14); }
static int counts(node *n)	/* the register of x in 'while x' */
{ if (!n || isfl(n)) return 0; if (n->op == N_NE && n->b->op == N_NUM && !n->b->v && !isfl(n->a)) n = n->a; n = strip(n); return inreg(n) && n->s->reg < 8 && !isfl(n) ? n->s->reg : 0; }
static int reached(void)	/* does something jump to this place? */
{ u32 i; for (i = first_; i < F.n; i += 16) { u32 *p = (u32 *)(F.p + i); if (p[0] == 1 && ((int *)L.p)[p[2]] == (int)T.n) return 1; } return 0; }
static int lone(node *n) { while (n && !n->next && n->op == S_BLOCK) n = n->a; return n && !n->next ? n->op : 0; }	/* the only statement in there */
static void statement(node *n)
{
	for (; n; n = n->next) {
		int b = brk_, c = cont_, l, m; line_ = n->line;
		switch (n->op) {
		case S_BLOCK: statement(n->a); break;
		case S_EXPR: { static int other; node *e = unused(n->a); if (e && e->op == N_ASSIGN && isfl(e) && need(e->b) < 4) fs = other ^= 4; idle_ = 1; if (e) gen(e, 0, inreg(e) ? e->s->reg : e->op == N_ASSIGN && inreg(e->a) ? e->a->s->reg : 0); idle_ = 0; fs = 0; break; }
		case S_IF: if (!n->b && lone(n->a) == S_BREAK && brk_ >= 0) { branch(n->c, brk_, 1, 0); break; } if (!n->b && lone(n->a) == S_CONT && cont_ >= 0) { branch(n->c, cont_, 1, 0); break; } l = label(); branch(n->c, l, 0, 0); statement(n->a); if (n->b) { m = label(); jump(m, 14); here(l); statement(n->b); here(m); } else here(l); break;
		case S_LOOP: brk_ = label(); cont_ = label(); l = label(); m = label(); { int z = counts(n->c); if (z) h(0x2800 | z << 8), jump(brk_, 0); else if (n->c && !(n->c->op == N_NUM && n->c->v)) jump(m, 14); here(l); if (nhead_ < 16) head_[nhead_++] = l; if (talk_) failed(), jump(fail_, 1); statement(n->a); here(cont_); statement(n->b); here(m);
			if (z && mat_ == T.n && T.p[T.n - 1] == 0x46 && (T.p[T.n - 2] & 0xc7) == z && !reached()) T.p[T.n - 1] = 0, jump(l, 1);	/* movs: the flags are there already */
			else if (n->c) branch(n->c, l, 1, 0); else jump(l, 14); here(brk_); break; }	/* a body, b step, c condition */
		case S_DO: brk_ = label(); cont_ = label(); l = label(); here(l); statement(n->a); here(cont_); branch(n->c, l, 1, 0); here(brk_); break;
		case S_RET: home_(n->a, n->v); if (!n->v) while (n->next && (n->next->op == S_RET || n->next->op == S_EXPR)) n = n->next; break;	/* what follows is never reached */
		case S_BREAK: if (brk_ < 0) die("break outside of a loop", NULL); jump(brk_, 14); break; case S_CONT: if (cont_ < 0) die("continue outside of a loop", NULL); jump(cont_, 14); break;
		case S_GOTO: jump(n->v, 14); break; case S_LABEL: here(n->v); break;
		case S_SWITCH: { node *k; int other = -1; brk_ = label(); gen(n->c, 0, 0); for (k = n->b; k; k = k->b) if (k->c) { int m_ = modimm(k->c->v); if (k->c->v >= 0 && k->c->v < 256) h(0x2800 | k->c->v); else if (m_ >= 0) imm(13, 1, 0, 15, m_); else con(1, k->c->v), h(0x4288); jump(k->v, 0); } else other = k->v; jump(other >= 0 ? other : brk_, 14); statement(n->a); here(brk_); break; }
		case S_CASE: here(n->v); break;
		case S_TRY: { int k = fail_; fail_ = l = label(); m = label(); statement(n->a); jump(m, 14); fail_ = k; here(l); statement(n->b); here(m); break; }
		}
		brk_ = b; cont_ = c;
	}
}
/* ---- which variables can share a register: the function is looked at from its end to its beginning ---- */
#define NC 128
struct set { u32 w[NC / 32]; };
static sym **cand; static int ncand, rec_, wild, deep; static struct set *cross, around, *lab_, brks, conts, fails_; int heads_, trying_; static sym *hoists;
static int in_(struct set *s, int i) { return s->w[i >> 5] >> (i & 31) & 1; } static void put_(struct set *s, int i) { s->w[i >> 5] |= 1u << (i & 31); }
static void join(struct set *a, struct set *b) { int i; for (i = 0; i < NC / 32; i++) a->w[i] |= b->w[i]; }
static int ix(node *n) { return n->op == N_VAR && !n->s->glob ? n->s->ix : 0; }	/* 1.. */
void each(node *n, void (*f)(node *n, int before)); static void all(node *n, void (*f)(node *, int)) { for (; n; n = n->next) each(n, f); }
void each(node *n, void (*f)(node *, int))	/* the trees below n and n itself */
{ if (!n) return; f(n, 1); if (n->op == N_STM || n->op >= S_EXPR) { all(n->a, f); if (n->op == S_IF || n->op == S_LOOP || n->op == S_TRY) all(n->b, f); else if (n->op == N_STM) each(n->b, f); each(n->c, f); } else { each(n->a, f); if (n->op == N_CALL) all(n->b, f); else each(n->b, f), each(n->c, f); } f(n, 0); }
static void note(node *n, int before)	/* bit 7 of need: something is assigned in here; jumps back to a label */
{
	if (before) { n->need = 0; if (n->op == S_LABEL || n->op == S_CASE) lab_[n->v].w[0] = 1; if (n->op == S_GOTO && lab_[n->v].w[0]) wild = 1; return; }
	if ((n->op == N_ASSIGN && ix(n->a)) || n->op == N_STM || (n->a && n->a->need) || (n->c && n->c->need)) n->need = 128; if (n->b && n->op != N_CALL && n->b->need) n->need = 128; if (n->op == N_CALL) { node *p; for (p = n->b; p; p = p->next) if (p->need) n->need = 128; }
}
static int still(node *n) { return !n || (n->op != N_ASSIGN && n->op != N_CALL && n->op != N_COMMA && n->op != N_CHECK && n->op != N_NOZERO && n->op != N_STM && still(n->a) && still(n->b) && still(n->c)); }
static void lives(node *n, struct set *l); static void live(node *n, struct set *l);
static void uses(node *n, struct set *s) { struct set t; int r = rec_; memset(&t, 0, sizeof t); rec_ = 0; live(n, &t); rec_ = r; join(s, &t); }	/* what has to be there before n; not what it makes for itself */
static void waits(node *n, struct set *s)	/* (h = x) as one side of a calculation is read from the register of h later, even when nobody else reads h */
{ if (!n) return; if (n->op == N_ASSIGN) { int i = ix(n->a); if (i) put_(s, i - 1); } else if (n->op == N_DEREF || n->op == N_ADD || n->op == N_SUB || n->op == N_SHL || n->op == N_CAST || n->op == N_CHECK || n->op == N_NOZERO) waits(n->a, s), waits(n->b, s); else if (n->op == N_COMMA) waits(n->b, s); }
static void live(node *n, struct set *l)	/* l: what is needed after n; becomes what is needed before */
{
	static const u16 wt[] = { 1, 8, 64, 512 }; int i; struct set t; if (!n) return;
	switch (n->op) {
	case N_NUM: case N_FUNC: return;
	case N_VAR: if ((i = ix(n))) { put_(l, i - 1); if (rec_) n->s->weight += wt[deep > 3 ? 3 : deep]; } return;
	case N_ASSIGN: if ((i = ix(n->a))) { i--; if (rec_) { join(&cross[i], l); join(&cross[i], &around); n->a->s->weight += wt[deep > 3 ? 3 : deep]; } l->w[i >> 5] &= ~(1u << (i & 31)); live(n->b, l); return; } if (n->a->op == N_VAR) { live(n->b, l); return; } break;
	case N_COND: t = *l; live(n->a, &t); live(n->b, l); join(l, &t); live(n->c, l); return;
	case N_LAND: case N_LOR: t = *l; live(n->b, l); join(l, &t); live(n->a, l); return;
	case N_COMMA: live(n->b, l); live(n->a, l); return;
	case N_STM: live(n->b, l); lives(n->a, l); return;
	case N_CHECK: case N_NOZERO: if (trying_) join(l, &fails_); break;
	case N_CALL: if (n->v & 256) join(l, &fails_);
		if (n->need & 128 && rec_) { node *p, *q; struct set k = around; for (p = n->b; p; p = p->next) { around = k; for (q = n->b; q; q = q->next) if (q != p) uses(q, &around), waits(q, &around); uses(n->a, &around); live(p, l); } around = k; }
		else { node *p; for (p = n->b; p; p = p->next) live(p, l); } live(n->a, l); return;
	}
	if (n->a && n->b && (n->need & 128) && rec_) { struct set k = around; uses(n->a, &around); waits(n->a, &around); live(n->b, l); around = k; uses(n->b, &around); waits(n->b, &around); live(n->a, l); around = k; }	/* one side waits in its register while the other one is calculated */
	else { live(n->b, l); live(n->a, l); }
}
static void live1(node *n, struct set *l)
{
	struct set t, b = brks, c = conts; int i, r = rec_; node *e;
	switch (n->op) {
	case S_BLOCK: lives(n->a, l); return;
	case S_EXPR: e = n->a; if (rec_ && !wild && e->op == N_ASSIGN && (i = ix(e->a)) && !in_(l, i - 1) && still(e->b)) { n->op = S_BLOCK; n->a = NULL; return; } live(e, l); return;	/* nobody reads it any more */
	case S_IF: t = *l; lives(n->a, &t); i = deep; if (n->v && deep) deep--; lives(n->b, l); deep = i; join(l, &t); live(n->c, l); return;	/* v: the slow copy of a loop */
	case S_LOOP: case S_DO: {
		struct set after = *l, in, top; memset(&in, 0, sizeof in); deep++; brks = after;
		for (i = 0; i < 2; i++) { rec_ = r && i; if (n->c && !(n->c->op == N_NUM && n->c->v)) { top = after; join(&top, &in); live(n->c, &top); } else top = in; *l = top; if (n->op == S_LOOP) lives(n->b, &top); conts = top; lives(n->a, &top); if (talk_) join(&top, &fails_); in = top; }
		if (n->op == S_DO) *l = in; deep--; rec_ = r; brks = b; conts = c; return; }
	case S_RET: memset(l, 0, sizeof *l); live(n->a, l); return;
	case S_BREAK: *l = brks; return; case S_CONT: *l = conts; return;
	case S_TRY: { struct set f = fails_; t = *l; lives(n->b, &t); fails_ = t; lives(n->a, l); fails_ = f; return; }
	case S_GOTO: *l = lab_[n->v]; return; case S_LABEL: if (!n->v) fails_ = *l; /* fall through */ case S_CASE: lab_[n->v] = *l; return;
	case S_SWITCH: brks = t = *l; lives(n->a, &t); { node *k; int other = 0; memset(&t, 0, sizeof t); for (k = n->b; k; k = k->b) { join(&t, &lab_[k->v]); if (!k->c) other = 1; } if (other) *l = t; else join(l, &t); } brks = b; live(n->c, l); return;
	}
}
static void lives(node *n, struct set *l) { node *p = NULL, *q; for (; n; n = q) q = n->next, n->next = p, p = n; for (n = p, p = NULL; n; n = q) q = n->next, n->next = p, p = n, live1(n, l); }	/* the list is turned around and back */
static int roomy(sym *s) { return !s->taken && !s->glob && scalar(s->t); }
/* gives the busiest variables registers; returns the ones that have to be saved, *nf: how many of s16.. */
static u32 share(sym *params, node *body, int va, int *nf)
{
	sym *s; int i, j, r, k; u32 save = 0, full = 0; struct set l, regs[32]; *nf = 0; ncand = 0; wild = va; memset(&fails_, 0, sizeof fails_); deep = 0; memset(&around, 0, sizeof around); memset(&brks, 0, sizeof brks); conts = brks; memset(regs, 0, sizeof regs);
	for (s = locals; s; s = s->next) s->reg = s->freg = 0, ncand += s->ix = roomy(s) && !(va && s->par);
	while (ncand > NC) { sym *low = NULL; for (s = locals; s; s = s->next) if (s->ix && (!low || s->weight < low->weight)) low = s; low->ix = 0; ncand--; }
	cand = tmp_(4 * ncand + 4); cross = tmp_(sizeof(struct set) * ncand); lab_ = tmp_(sizeof(struct set) * (nuser + 1)); for (i = 0, s = locals; s; s = s->next) if (s->ix) cand[i++] = s, s->ix = i, s->weight = 0;
	all(body, note); memset(lab_, 0, sizeof(struct set) * (nuser + 1)); memset(&l, 0, sizeof l); rec_ = 1; lives(body, &l);
	for (s = params; s; s = s->par_next) if (s->ix) { join(&cross[s->ix - 1], &l); { sym *q; for (q = params; q; q = q->par_next) if (q->ix) put_(&cross[s->ix - 1], q->ix - 1); } s->weight++; }
	for (i = 0; i < ncand; i++) if (in_(&l, i)) join(&cross[i], &l);
	if (wild) memset(cross, 255, sizeof(struct set) * ncand);
	for (i = 0; i < ncand; i++) for (j = 0; j < i; j++) if (in_(&cross[i], j) || in_(&cross[j], i)) put_(&cross[i], j), put_(&cross[j], i);
	for (;;) {
		sym *best = NULL; for (i = 0; i < ncand; i++) if (cand[i] && cand[i]->weight > (best ? best->weight : 0)) best = cand[i];
		for (s = far_; s; s = s->next) if (!s->reg && !s->ix && s->weight > 7 && (s->bss || !s->def || s->off > 4000) && s->weight > (best ? best->weight : 1)) best = s;
		if (!best) break; s = best; k = s->t->k == T_FLOAT && !s->glob;
		if (s->glob) { for (r = 4; r < 9 && ((full >> r & 1) || (save >> r & 1)); r++) ; if (r < 9) s->reg = r, full |= 1 << r, save |= 1 << r; else s->ix = 1; continue; }
		i = s->ix - 1; cand[i] = NULL; for (r = k ? 16 : 4; r < (k ? 32 : 9); r++) { if (full >> r & 1) continue; if (!(save >> r & 1) && s->weight < 2) continue; for (j = 0; j < NC / 32; j++) if (regs[r].w[j] & cross[i].w[j]) break; if (j == NC / 32) break; }
		if (r == (k ? 32 : 9)) continue; put_(&regs[r], i); save |= 1u << r; if (k) { s->freg = r; if (r - 15 > *nf) *nf = r - 15; } else s->reg = r;
	}
	return save & 0x1f0;
}
/* ---- lists in loops: address and length are read once when nothing in the loop can change them ---- */
static int spoiled; static sym *marked;
static void find(node *n, int before) { if (!before) return; if (n->op == N_CALL && !n->s) spoiled = 1; if (n->op == N_ASSIGN && n->a->op == N_VAR && n->a->s->ix < 200) { sym *s = n->a->s; if (!s->ix++) s->up = marked, marked = s; } }
static struct { sym *s; int from, plus; sym *len; int any; } up_; static struct { sym *base, *h; int off; node *e; } held[24]; static int nheld;
static sym *lengthof(node *n) { return n->op == N_HEAD && n->v == 0 && n->a->op == N_VAR ? n->a->s : n->op == N_VAR && !n->s->glob && n->s->from && !n->s->nm ? n->s : NULL; }
static void sure(node *n, int before)	/* l[i + k] with i from range(.., len(l) + c) */
{
	node *i, *nx; int k = 0; sym *l; if (!before || n->op != N_CHECK || !(l = lengthof(n->b)) || l != up_.len || (l->ix && !(l->from && !l->glob))) return;
	i = n->a; if (i->op == N_ADD && i->b->op == N_NUM) k = i->b->v, i = i->a; if (i->op != N_VAR || i->s != up_.s || up_.from + k < 0 || up_.plus + k > 0 || k > 1000 || k < -1000) return;
	nx = n->next; i = n->a; *n = *i; n->next = nx;
}
static void hold(node *n, int before)
{
	int i; sym *s; node *f, *nx; if (!before || n->op != N_HEAD || n->a->op != N_VAR || n->a->v) return; s = n->a->s; if (s->ix || (!s->glob && s->taken)) return;
	for (i = 0; i < nheld; i++) if (held[i].base == s && !held[i].e && held[i].off == n->v) break;
	if (i == nheld) { if (nheld == 24) return; held[i].e = NULL; nheld++; held[i].base = s; held[i].off = n->v; held[i].h = local(NULL, n->t); f = tmp_(sizeof *f); *f = *n; f->next = NULL; held[i].h->from = f; held[i].h->par_next = hoists; hoists = held[i].h; }
	nx = n->next; f = var(held[i].h); f->t = n->t; f->line = n->line; f->next = nx; *n = *f;
}
#include "facts.c"
#include "fast.c"
static void better(node **q); static void nested(node *n, int before) { if (before && n->op == N_STM) better(&n->a); }
static void better(node **q)
{
	node *n, *prev = NULL; int i;
	for (; (n = *q); prev = n, q = &n->next) {
		if (n->op == S_LOOP) {
			spoiled = 0; marked = NULL; each(n, find); up_.s = NULL;
			if (!spoiled) {
				if (n->s && n->s->ix == 1 && n->c && n->c->op == N_LT && n->c->b->op == N_VAR && prev && prev->op == S_EXPR && prev->a->op == N_ASSIGN && prev->a->a->op == N_VAR && prev->a->a->s == n->c->b->s) { node *e = prev->a->b; up_.plus = 0; if (e->op == N_ADD && e->b->op == N_NUM && e->b->v > -1000 && e->b->v < 1000) up_.plus = e->b->v, e = e->a; if ((up_.len = lengthof(e))) { up_.s = n->s; up_.from = n->v; all(n->a, sure); } }
				nheld = 0; each(n, hold); for (i = 0; i < nheld; i++) { node *a = mk(S_EXPR, NULL, NULL, NULL), *f = held[i].h->from, *p = tmp_(sizeof *p); *p = *f; p->op = N_PEEK; a->a = mk(N_ASSIGN, p->t, var(held[i].h), p); a->line = a->a->line = n->line; a->next = n; *q = a; q = &a->next; }
			}
			lift_out(n, &q); echoes(n, &q); quick(q, n, prev);
			while (marked) { sym *s = marked; marked = s->up; s->up = NULL; s->ix = 0; }
			if ((n = *q)->op != S_LOOP) continue;	/* its parts are done already */
		}
		if (n->op == S_BLOCK || n->op == S_IF || n->op == S_LOOP || n->op == S_DO || n->op == S_TRY) { better(&n->a); if (n->op == S_IF || n->op == S_LOOP || n->op == S_TRY) better(&n->b); each(n->c, nested); } else if (n->op == S_EXPR || n->op == S_RET) each(n->a, nested);
	}
}
/* ---- a few instructions on a condition: no jump over them, but a word in front that says for whom they are ---- */
static int movable(const u8 *q)	/* 1 or 2 halfwords when this may stand behind IT and leaves the flags alone; else 0 */
{
	u32 a = q[0] | q[1] << 8, b = q[2] | q[3] << 8, k = a >> 12, rd = b >> 8 & 15;
	if (a < 0xe800) return k < 2 ? a >> 11 || a >> 6 & 31 : k == 2 ? !(a & 0x800) : k == 3 ? 1 : k == 4 ? (a < 0x4400 ? (a & 0xff00) != 0x4200 && (a & 0xffc0) != 0x4280 && (a & 0xffc0) != 0x42c0 : ((a & 0xff00) == 0x4400 || (a & 0xff00) == 0x4600) && (a & 0x87) != 0x87) : k > 4 && k < 10 ? 1 : a >> 8 == 0xb2;
	if ((a & 0xff00) == 0xf800) return (a & 15) != 15 && b >> 12 != 15 && (a & 0x80 || b & 0x800 || !(b & 0xfc0)) ? 2 : 0;	/* loads and stores of whole words and bytes, not from beside pc */
	if ((a & 0xfe10) == 0xea00 || ((a & 0xfa10) == 0xf000 && !(b & 0x8000))) return rd != 15 ? 2 : 0;
	if ((a & 0xff80) == 0xfb00 && !(a & 0x40)) return 2;	/* mul, mla */
	return 0;
}
static int several(u32 from, u32 to) { int n = 0, k; for (; from < to; from += 2 * k, n++) if (!(k = movable(T.p + from)) || from + 2 * k > to) return 9; return n; }
static void either(u32 f0, u32 at_f)	/* the short jump there: if it only leaves out one or two instructions, or chooses between two such pairs */
{
	u32 *p = (u32 *)(F.p + at_f), at = p[1], op = T.p[at] | T.p[at + 1] << 8, c, i, *j = NULL; int *lab = (int *)L.p, l = lab[p[2]], m, x, y = 0, k; if ((op & 0xf000) != 0xd000 || l < (int)at + 4 || l > (int)at + 12) return;
	c = (op >> 8 & 15) ^ 1; if (c > 13) return; for (i = f0; i < F.n; i += 16) { u32 *q = (u32 *)(F.p + i); if (q[0] && q != p && q[1] >= at && (int)q[1] < l) { if (q[0] == 6 && (int)q[1] == l - 2 && T.p[l - 1] == 0xe0) j = q; else return; } }
	m = j ? lab[j[2]] : l; if (j && (m <= l || m > l + 8)) return; for (k = 0; k < nlabel; k++) if (lab[k] > (int)at && lab[k] < m && lab[k] != (j ? l : -1)) return;
	if (j) for (i = f0; i < F.n; i += 16) { u32 *q = (u32 *)(F.p + i); if (!q[0] || q == p) continue; if ((int)q[1] >= l && (int)q[1] < m) return; if ((q[0] == 1 || q[0] == 6) && lab[q[2]] == l) return; }	/* somebody else comes to the second part */
	x = several(at + 2, j ? l - 2 : l); if (j) y = several(l, m); if (x < 1 || x > 2 || (j && (y < 1 || y > 2))) return;
	{ u32 mask = 0, n = x + y; for (k = 1; k < (int)n; k++) mask = mask << 1 | (k < x ? c & 1 : ~c & 1); mask = (mask << 1 | 1) << (4 - n); op = 0xbf00 | c << 4 | mask; T.p[at] = op; T.p[at + 1] = op >> 8; }
	p[0] = 0; if (j) { memmove(T.p + l - 2, T.p + l, m - l); T.p[m - 2] = 0; T.p[m - 1] = 0xbf; for (k = 0; k < nlabel; k++) if (lab[k] == l) lab[k] = m; j[0] = 0; }
}
static int lost(sym *s) { return !s->glob && s->from && !s->nm && !s->reg && !s->freg; }
static void giveup(node *n, int before) { if (before && n->op == S_EXPR && n->a->op == N_ASSIGN && n->a->a->op == N_VAR && lost(n->a->a->s)) n->op = S_BLOCK, n->a = NULL; if (before && n->op == N_VAR && lost(n->s)) { node *nx = n->next, *f = twin(n->s->from); int l = n->line; *n = *f; n->next = nx; n->line = l; n->need = 0; } }
static int uses_lr; static void ending(void) { if (!uses_lr) h(0x4770); else if (saved_ & 0x100) w(0xe8bd, saved_ | 0x8000); else h(0xbd00 | saved_); } static void called_(node *n, int before) { if (before && (n->op == N_CALL || n->op == N_CHECK || n->op == N_NOZERO || n->op == N_MOD || n->op == N_STM || (n->op == N_ASSIGN && n->t->k == T_STRUCT))) uses_lr = 1; }
void function(sym *f, sym *params, node *body)
{
	sym *s; u32 save, frame = 0, i, nsave; int line = line_, va = f->t->vararg;
	u32 f0 = first_ = F.n; int big, nf = 0; mat_ = 0; fs = 0; sunk = 0; f->def = 1; f->off = T.n; L.n = 0; nlabel = 0; brk_ = cont_ = -1; cold = NULL; hoists = NULL; spot_ = NULL; nhead_ = 0;
	if (heads_) facts(body), better(&body);
	for (;;) { int again = 0; save = share(params, body, va, &nf); for (s = hoists; s; s = s->par_next) if (!s->reg && !s->freg && s->weight) again = 1; if (!again) break; all(body, giveup); for (s = hoists; s; s = s->par_next) if (!s->reg && !s->freg) s->weight = 0; }
	uses_lr = va; if (!uses_lr) all(body, called_); for (i = 0, s = params; s; s = s->par_next) i++;
	if (!va) for (i = 0, s = params; s; s = s->par_next, i++) if (!s->reg && !s->freg && i < 4) s->off = frame, frame += 4;
	for (big = 0; big < 2; big++) for (s = locals; s; s = s->next) if (!s->reg && !s->freg && !s->glob && !s->par && (s->weight || s->taken) && (s->t->size > 16) == big) { u32 a = s->t->align < 4 && s->t->size >= 4 ? 4 : s->t->align; frame = (frame + a - 1) & ~(a - 1); s->off = frame; frame += s->t->size; }
	frame = (frame + 3) & ~3u; uses_lr |= save || nf || frame;
	for (nsave = uses_lr, i = 0; i < 16; i++) nsave += save >> i & 1;
	nsave += nf; if ((frame / 4 + nsave + (va ? 4 : 0)) & 1 && uses_lr) frame += 4;
	/* labels of goto were made before: they keep their numbers */
	for (i = 0; i < (u32)nuser; i++) label();
	saved_ = save; quick_ = !va && !frame && !nf && !(save & 0x100); ret_ = label(); fail_ = heads_ && nuser ? 0 : ret_;
	if (va) h(0xb40f);
	if (!uses_lr) ; else if (save & 0x100) w(0xe92d, save | 0x4000); else h(0xb500 | save);
	if (nf) w(0xed2d, 0x8a00 | nf);
	if (frame) { if (frame < 512) h(0xb080 | frame / 4); else addi(13, 13, -(int)frame); }
	for (s = far_; s; s = s->next) if (s->reg) { int k = s->reg; s->reg = 0; where(s, 0, k == 8 ? 8 : k); s->reg = k; }
	for (i = 0, s = params; s; s = s->par_next, i++) {
		struct ad a = { 13, -1, 0, 0 }; int above = frame + 4 * nsave;
		if (va) s->off = above + 4 * i;
		else if (i < 4) { if (!s->weight) ; else if (s->reg) mov(s->reg, i); else if (s->freg) vin(s->freg, i); else a.off = s->off, access(0, &t_int, i, &a); }
		else { s->off = above + 4 * (i - 4); if (s->reg) a.off = s->off, access(1, &t_int, s->reg, &a); else if (s->freg) a.off = s->off, vmem(1, s->freg, &a, 0); }
	}
	{ node *l = body; while (l) if (l->next) l = l->next; else if (l->op == S_BLOCK) l = l->a; else { if (l->op == S_RET) l->v = 1; break; } }
	statement(body); here(ret_);
	if (frame) { if (frame < 512) h(0xb000 | frame / 4); else addi(13, 13, frame); }
	if (nf) w(0xecbd, 0x8a00 | nf);
	if (va) { if (save & 0x100) w(0xe8bd, save | 0x4000); else { h(0xbc00 | (save & 255)); w(0xf85d, 0xeb04); } h(0xb004); h(0x4770); }
	else ending();
	for (; cold; cold = cold->next) {	/* what is rarely needed */
		struct cold *c = cold; here(c->in); if (c->back >= 0) {
			struct ad a = { c->base, c->m, c->sh, 0, NULL }; int l; if (c->how) mov(c->m, c->idx); w(0xf84d, c->m << 12 | 0xd04); w(0xf84d, c->y << 12 | 0xd04); con(12, c->line); w(0xf8db, 0xe000 | libindex("pl_index_") * 4); h(0x47f0); pop(c->m); sunk += 4;
			if (trying_) { failed(); jump(l = label(), 0); if (c->sunk) addi(13, 13, c->sunk); jump(c->to, 14); here(l); }
			if (c->how > 2) vmem(c->how - 3, c->r, &a, 0); else if (c->how) access(c->how - 1, c->t, c->r, &a); jump(c->back, 14); continue; }
		if (c->sunk) addi(13, 13, c->sunk); jump(c->to, 14);
	}
	for (;;) {	/* branches that reach far enough in two bytes; every one that shrinks brings others closer */
		u32 cut = 0, a, k; int *lab = (int *)L.p;
		for (i = f0; i < F.n; i += 16) { u32 *p = (u32 *)(F.p + i); int o; if (p[0] != 1) continue; o = lab[p[2]] - (int)p[1] - 4; if (T.p[p[1] + 3] & 0x10 ? o >= -2000 && o < 2000 : o >= -256 + 2 * nhead_ && o < 254 - 2 * nhead_) p[0] = 7, cut++; }
		if (!cut) break;
		for (k = 0; k < (u32)nlabel; k++) { int less = 0; for (i = f0; i < F.n; i += 16) { u32 *p = (u32 *)(F.p + i); if (p[0] == 7 && (int)p[1] < lab[k]) less += 2; } lab[k] -= less; }
		for (a = 0, i = f0; i < F.n; i += 16) {	/* they are in the order of the text */
			u32 *p = (u32 *)(F.p + i); u32 at = p[1], to = i + 16 < F.n ? 0 : T.n, j; p[1] -= a; if (p[0] != 7) continue;
			for (j = i + 16; j < F.n; j += 16) if (((u32 *)(F.p + j))[0] == 7) { to = ((u32 *)(F.p + j))[1] + 2; break; } if (!to) to = T.n;
			{ u32 lo = T.p[at + 1], c = (T.p[at] >> 6) | (lo & 3) << 2, b = T.p[at + 3] & 0x10 ? 0xe000 : 0xd000 | c << 8; T.p[p[1]] = b; T.p[p[1] + 1] = b >> 8; }
			memmove(T.p + p[1] + 2, T.p + at + 4, to - at - 4); a += 2; p[0] = 6;
		}
		T.n -= a;
	}
	for (i = f0; i < F.n; i += 16) if (*(u32 *)(F.p + i) == 6) either(f0, i);
	while (nhead_) {	/* a jump to four bytes that lie across two words costs one more, in every round */
		int *lab = (int *)L.p, p = lab[head_[--nhead_]]; if (!(p & 2) || p + 2 >= (int)T.n || T.p[p + 1] < 0xe8) continue; h(0); memmove(T.p + p + 2, T.p + p, T.n - p - 2); T.p[p] = 0; T.p[p + 1] = 0xbf;
		for (i = 0; i < (u32)nlabel; i++) if (lab[i] >= p) lab[i] += 2; for (i = f0; i < F.n; i += 16) if (*(int *)(F.p + i + 4) >= p) *(int *)(F.p + i + 4) += 2;
	}
	for (i = f0; i < F.n; i += 16) {	/* now they are filled in; the rest waits for the end */
		u32 *p = (u32 *)(F.p + i); int o; u8 *q = T.p + p[1]; u32 a, b; if (p[0] != 1 && p[0] != 6) continue;
		o = ((int *)L.p)[p[2]] - (int)p[1] - 4; a = q[0] | q[1] << 8;
		if (p[0] == 6) { p[0] = 0; a |= (a & 0xf000) == 0xe000 ? o >> 1 & 0x7ff : o >> 1 & 255; q[0] = a; q[1] = a >> 8; continue; }
		b = q[2] | q[3] << 8; p[0] = 0;
		if (b & 0x1000) { u32 sg = o < 0, j1 = !((o >> 23 & 1) ^ sg), j2 = !((o >> 22 & 1) ^ sg); a = 0xf000 | sg << 10 | (o >> 12 & 0x3ff); b = 0x9000 | j1 << 13 | j2 << 11 | (o >> 1 & 0x7ff); }
		else a = (a & 0xffc0) | (o < 0) << 10 | (o >> 12 & 63), b = 0x8000 | (o >> 18 & 1) << 13 | (o >> 19 & 1) << 11 | (o >> 1 & 0x7ff);
		q[0] = a; q[1] = a >> 8; q[2] = b; q[3] = b >> 8;
	}
	{ u32 j; for (i = j = f0; i < F.n; i += 16) if (*(u32 *)(F.p + i)) { memmove(F.p + j, F.p + i, 16); j += 16; } F.n = j; }
	while (far_) { s = far_; far_ = s->next; s->next = NULL; s->seen = 0; s->weight = 0; s->reg = 0; }
	line_ = line; nuser = 0;
}
void data_ref(u32 at, node *n)	/* a pointer in the data: the address of n */
{
	u32 *p; if (n->op == N_ADDR) n = n->a;
	if (n->op != N_VAR && n->op != N_FUNC) die("this has to be known when the program is made", NULL);
	if (n->op == N_VAR && !n->s->glob) die("this has to be known when the program is made", NULL);
	grow(&R, 16); p = (u32 *)(R.p + R.n); p[0] = at; p[1] = (u32)n->s; p[2] = n->v; R.n += 16;
}
/* ---- the program ---- */
static void be(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static u32 place(sym *s, int v, u32 nt, u32 nd) { if (s->kind == K_FUNC) { if (!s->def) die("'@' is declared, but where is it?", s->nm->s_); return s->off + 1; } if (!s->def) reserve(s, 1); return nt + (s->bss ? nd : 0) + s->off + v; }
static void putmov(u8 *q, u32 v) { u32 save = T.n; T.n = q - T.p; { int d = q[3] & 15; movw(d, v & 0xffff); movt(d, v >> 16); } T.n = save; }
static void reach(u8 *q, int o) { u32 sg = o < 0, j1 = !((o >> 23 & 1) ^ sg), j2 = !((o >> 22 & 1) ^ sg), a = 0xf000 | sg << 10 | (o >> 12 & 0x3ff), b = 0xd000 | j1 << 13 | j2 << 11 | (o >> 1 & 0x7ff); q[0] = a; q[1] = a >> 8; q[2] = b; q[3] = b >> 8; }	/* bl */
static u32 start(sym *m)
{
	u32 s = T.n; fill(5, T.n, 0, NULL); movw(9, 0); movt(9, 0); rrr(8, 0, 9, 9, 10, 0, 0); movw(11, 0x8008); movt(11, 0x1014); h(0x4669);
	fill(3, T.n, 0, m); movw(0, 0); movt(0, 0); h(0x4478); w(0xf8db, 0xc000); h(0x4760); return s;
}
/* What was typed is called where it is. The program's part of the registers is set and put back here; Ctrl-C makes
 * the library remember an error, and every loop looks for one. */
__asm__(".text\n.syntax unified\n.thumb\n.thumb_func\nenter_: push {r4-r11, lr}\n mov r9, r1\n mov r10, r2\n mov r11, r3\n mov r12, r0\n ldr r0, [sp, #36]\n isb\n blx r12\n pop {r4-r11, pc}");
int enter_(u32 code, void *state, void *data, void *table, u32 arg);
int perform(sym *m)	/* 1: something went wrong */
{
	static u32 *state; u32 i, *lib_ = (void *)0x10148008, sa[5] = { 0 }; int r;
	if (!state) {
#ifdef ONPC	/* the tests on a computer have no flash with the library in it */
		int fd = sys(NR_open, "/lib/libc.bin", 0, 0); sys(NR_mmap2, 0x10148000, 0x20000, 7, 0x32, -1, 0); sys(NR_read, fd, 0x10148000, 0x20000); sys(NR_close, fd);
#endif
		state = (u32 *)more_(4096); enter_(lib_[libindex("pl_begin")], state, D.p, lib_, (u32)environ); }
	for (i = 0; i < F.n; i += 16) { u32 *p = (u32 *)(F.p + i); u8 *q = T.p + p[1]; sym *f = (sym *)p[3]; if (p[0] == 2) putmov(q, p[2]); else if (p[0] == 3) putmov(q, f->off + 1 - (p[1] + 12)); else if (p[0] == 4) reach(q, f->off - (int)p[1] - 4); }
	for (i = 0; i < R.n; i += 16) { u32 *p = (u32 *)(R.p + i); *(u32 *)(D.p + p[0]) = (u32)D.p + ((sym *)p[1])->off + p[2]; }
	state[FAILED / 4 + 1] = 1; sa[0] = lib_[libindex("pl_break")]; sys(NR_sigaction, 2, sa, 0, 8); enter_((u32)T.p + m->off + 1, state, D.p, lib_, 0); sa[0] = 1; sys(NR_sigaction, 2, sa, 0, 8);
	r = enter_(lib_[libindex("pl_after")], state, D.p, lib_, 0); return r;
}
static int write_all(int fd, const void *b, u32 n) { const char *p = b; while (n) { long r = sys(NR_write, fd, p, n); if (r <= 0) return -1; p += r; n -= r; } return 0; }
static void output(const char *path, u32 stack)
{
	drop_trees(); while (full) { struct pool *q = full; full = q->next; sys(NR_munmap, q, 4096); }	/* room for the file, which may be in memory too */
	sym *m = intern("main", 4)->s; u32 s, i, nt, nd; u8 hd[64] = "bFLT"; int fd; file_ = NULL;
	if (!m || m->kind != K_FUNC || !m->def) die("there is no main", NULL);
	if (T.n & 2) h(0xbf00);
	s = start(m); while (T.n & 31) h(0xbf00);
	for (i = 0; i < F.n; i += 16) { u32 *p = (u32 *)(F.p + i); if ((p[0] == 3 || p[0] == 4) && !((sym *)p[3])->def) { sym *f = (sym *)p[3]; die("'@' is declared, but where is it?", f->nm->s_); } }
	for (i = 0; i < R.n; i += 16) { u32 *p = (u32 *)(R.p + i); place((sym *)p[1], 0, 0, 0); }
	data_room(0, 4); nt = T.n; nd = D.n;
	for (i = 0; i < F.n; i += 16) {
		u32 *p = (u32 *)(F.p + i); u8 *q = T.p + p[1]; sym *f = (sym *)p[3];
		if (p[0] == 2) putmov(q, p[2] + nd); else if (p[0] == 5) putmov(q, nd); else if (p[0] == 3) putmov(q, f->off + 1 - (p[1] + 12));
		else if (p[0] == 4) reach(q, f->off - (int)p[1] - 4);
	}
	for (i = 0; i < R.n; i += 16) { u32 *p = (u32 *)(R.p + i); be(D.p + p[0], place((sym *)p[1], p[2], nt, nd)); be(R.p + i / 4, nt + p[0]); }
	be(hd + 4, 4); be(hd + 8, 64 + s); hd[11] |= 1; be(hd + 12, 64 + nt); be(hd + 16, 64 + nt + nd); be(hd + 20, 64 + nt + nd + ((nbss + 3) & ~3u)); be(hd + 24, stack); be(hd + 28, 64 + nt + nd); be(hd + 32, R.n / 16); be(hd + 36, 1);
	sys(NR_unlink, path); if ((fd = sys(NR_open, path, 01101, 0755)) < 0) { fail(path, fd); sys(NR_exit, 1); }
	if (write_all(fd, hd, 64) || write_all(fd, T.p, nt) || write_all(fd, D.p, nd) || write_all(fd, R.p, R.n / 4)) { sys(NR_unlink, path); fail(path, 28); sys(NR_exit, 1); }
	sys(NR_close, fd); sys(NR_chmod, path, 0755);
}
int cc_main(int c, char **v)
{
	const char *out = NULL, *in[16]; int i, n = 0, go = 0, pico = me[0] == 'p'; u32 stack = 8192, l; char tmp[32] = "/tmp/";
	if (pico) go = 1;
	for (i = 1; i < c; i++) {
		char *a = v[i]; if (a[0] != '-') { if (n < 16) in[n++] = a; if (go) { i++; break; } continue; }
		if (a[1] == 'o') { out = a[2] ? a + 2 : v[++i]; if (pico) go = 0; } else if (a[1] == 'r') go = 1; else if (a[1] == 's') stack = num(a[2] ? a + 2 : v[++i], NULL) * 1024; else if (a[1] == 'D') c_define(a[2] ? a + 2 : v[++i]);
		else if (!strchr("OWlgfms", a[1])) { fail(a, 22); return usage(); }
	}
	if (!n && pico && !out) { talk_ = 1; data_room(4, 4); w(0, 0); talk(); return 0; }
	if (!n) return usage();
	if (!go && pico && !out) return usage();
	data_room(4, 4); w(0, 0);	/* address 0 is never meant */
	for (int k = 0; k < n; k++) { l = strlen(in[k]); file_ = in[k]; line_ = 1; if (l > 5 && !strcmp(in[k] + l - 5, ".lyne")) pico_file(in[k]); else if (pico) pico_file(in[k]); else c_file(in[k]); }
	if (go && !out) { u32 p = sys(NR_getpid), k = 5; memcpy(tmp + k, "run", 3); k += 3; do tmp[k++] = '0' + p % 10; while (p /= 10); tmp[k] = 0; sys(NR_unlink, tmp); if ((int)(p = sys(NR_open, tmp, 0301, 0700)) < 0) return fail(tmp, p); sys(NR_close, p);	/* a new one: somebody else may have put his there */ output(tmp, stack); {	/* the file is gone before the program begins, and so is the compiler */
		char **q = v + i - 1, *n = "/proc/self/fd/\0\0\0"; long r, fd = sys(NR_open, tmp, 0, 0); char p[24]; memcpy(p, n, 17); q[0] = (char *)in[0]; k = 14; if (fd > 9) p[k++] = '0' + fd / 10; p[k++] = '0' + fd % 10; p[k] = 0;
		sys(NR_unlink, tmp); r = sys(NR_execve, p, q, environ); return fail(in[0], r); } }
	output(out ? out : "a.out", stack); return 0;
}
