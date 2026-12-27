/* What is known about whole numbers before the program runs, part of gen.c. Two things are found out for one function:
 *   ranges	a counter from 0 to 15 is never below 0 and never above 16; what comes out of x % 7 is never below 0.
 *		s->sure: every value that s ever gets lies between s->lo and s->hi, and lo is not below 0
 *   nonzero	inside `while b:` and after `if b == 0: return` b is not 0
 * With that the corrections that rounding down needs, questions about 0 and many comparisons are left out. */
#define TOP 0x7fffffffLL
typedef long long i64;
static void range(node *n, i64 *lo, i64 *hi)
{
	i64 a, b, c, d, k; *lo = -TOP - 1; *hi = TOP; if (!n->t || (n->t->k != T_INT && n->t->k != T_BOOL)) return; if (n->t->k == T_BOOL) *lo = 0, *hi = 1; if (n->t->uns && n->t->k == T_INT) return;
	switch (n->op) {
	case N_NUM: *lo = *hi = n->v; return; case N_VAR: if (!n->s->glob && n->s->sure && !n->v) *lo = n->s->lo, *hi = n->s->hi; return;
	case N_LT: case N_LE: case N_GT: case N_GE: case N_EQ: case N_NE: case N_LAND: case N_LOR: case N_NOT: *lo = 0; *hi = 1; return;
	case N_ASSIGN: case N_COMMA: range(n->b, lo, hi); return; case N_CHECK: case N_NOZERO: range(n->a, lo, hi); return;
	case N_CAST: if (n->a->t->k == T_BOOL || (n->a->t->k == T_INT && !n->a->t->uns)) range(n->a, lo, hi); return;
	case N_COND: { node *k = n->c; if (k->op == N_LAND) k = k->a; if (k->op == N_LT && k->a->t->k == T_INT && !k->a->t->uns && !k->b->t->uns) { range(k->a, &a, &b); range(k->b, &c, &d); if (a >= d) { range(n->b, lo, hi); return; } } }	/* the correction of a remainder that needs none */
		range(n->a, &a, &b); range(n->b, &c, &d); *lo = a < c ? a : c; *hi = b > d ? b : d; return;
	case N_ADD: case N_SUB: case N_MUL: case N_DIV: case N_MOD: case N_AND: case N_OR: case N_XOR: case N_SHL: case N_SHR: break; default: return;
	}
	range(n->a, &a, &b); range(n->b, &c, &d);
	switch (n->op) {
	case N_ADD: a += c; b += d; break; case N_SUB: a -= d; b -= c; break; case N_MUL: if (a < 0 || c < 0) return; a *= c; b *= d; break;
	case N_DIV: if (a < 0 || c < 0) return; a = 0; if (c) b /= c; break; case N_MOD: if (a < 0) return; a = 0; if (c > 0 && d - 1 < b) b = d - 1; break;
	case N_AND: if (a < 0 && c < 0) return; b = a < 0 ? d : c < 0 ? b : b < d ? b : d; a = 0; break;
	case N_OR: case N_XOR: if (a < 0 || c < 0) return; if (d > b) b = d; for (k = 1; k <= b; k += k) ; a = 0; b = k - 1; break;
	case N_SHL: if (a < 0 || c != d || c < 0 || c > 30) return; a <<= c; b <<= c; break; case N_SHR: if (c != d || c < 0 || c > 31) return; a >>= c; b >>= c; break; }
	if (a >= -TOP - 1 && b <= TOP) *lo = a, *hi = b;	/* else it can wrap round */
}
static int between(node *n, int lo, int hi) { i64 a, b; range(n, &a, &b); return a >= lo && b <= hi; }
static struct { node *n, *end; int by; } step_[24]; static int nstep_, news_, times_; static sym *who_;
static sym *plain(node *n) { return n->op == N_VAR && !n->s->glob && !n->s->taken && !n->v ? n->s : NULL; }
static void given_(node *n, int before) { if (before && n->op == N_ASSIGN && n->a->op == N_VAR && n->a->s == who_) times_++; }
static int gets(node *n, sym *s) { who_ = s; times_ = 0; each(n, given_); return times_; }
static void begin_(node *n, int before) { sym *s; if (before && n->op == N_ASSIGN && (s = plain(n->a)) && !s->par && s->t->k == T_INT && !s->t->uns) s->sure = 1, s->lo = 0, s->hi = TOP; }
static void steps(node *n, node *loop)	/* i = i + 1 at the level of a loop that goes on while i < end: nothing wraps round */
{
	for (; n; n = n->next) {
		if (n->op == S_EXPR && loop && nstep_ < 24 && n->a->op == N_ASSIGN) { node *c = loop->c, *a = n->a, *e = a->b; sym *s = plain(a->a);
			if (s && s->sure && e->op == N_ADD && plain(e->a) == s && e->b->op == N_NUM && e->b->v > 0 && c && c->op == N_LT && !c->v && plain(c->a) == s && !c->b->t->uns && (e->b->v == 1 || (c->b->op == N_NUM && c->b->v < 1 << 30 && e->b->v < 1 << 30)) && gets(loop, s) == 1) step_[nstep_].n = a, step_[nstep_].end = c->b, step_[nstep_++].by = e->b->v; }
		if (n->op == S_LOOP) steps(n->a, n), steps(n->b, n); else if (n->op == S_BLOCK) steps(n->a, loop); else if (n->op == S_IF || n->op == S_TRY) steps(n->a, loop), steps(n->b, loop); else if (n->op == S_DO) steps(n->a, NULL);
	}
}
static int stepped(node *n) { int i; for (i = 0; i < nstep_ && step_[i].n != n; i++) ; return i < nstep_ ? i : -1; }
static void doubt(node *n, int before) { i64 a, b; if (before && n->op == N_ASSIGN && n->a->op == N_VAR && n->a->s->sure && stepped(n) < 0) { range(n->b, &a, &b); if (a < 0) n->a->s->sure = 0, news_ = 1; } }
static i64 lo_, hi_; static void widest(node *n, int before)
{ i64 a, b; int i; if (!before || n->op != N_ASSIGN || n->a->op != N_VAR || n->a->s != who_) return; if ((i = stepped(n)) >= 0) { range(step_[i].end, &a, &b); a = TOP; b += step_[i].by - 1; } else range(n->b, &a, &b); if (a < lo_) lo_ = a; if (b > hi_) hi_ = b; }
static node *whole_f; static void narrow(node *n, int before)
{ sym *s; if (!before || n->op != N_ASSIGN || n->a->op != N_VAR || !(s = n->a->s)->sure || s->sure == times_) return; who_ = s; lo_ = TOP; hi_ = 0; all(whole_f, widest); if (lo_ >= 0 && hi_ <= TOP && lo_ <= hi_) s->lo = lo_, s->hi = hi_; s->sure = times_; }
static void turned(node *n, node *k) { node *nx = n->next; int l = n->line; *n = *k; n->next = nx; n->line = l; }
static void simpler(node *n, int before)	/* from the leaves to the root */
{
	i64 a, b, c, d; int r = -1; if (before || !n->t || n->op >= S_EXPR) return;
	switch (n->op) {
	case N_LT: case N_LE: case N_GT: case N_GE: case N_EQ: case N_NE:
		if (n->a->t->k != T_INT || n->b->t->k != T_INT || n->a->t->uns || n->b->t->uns || !still(n)) return; range(n->a, &a, &b); range(n->b, &c, &d);
		if (n->op == N_LT) r = b < c ? 1 : a >= d ? 0 : -1; else if (n->op == N_GE) r = b < c ? 0 : a >= d ? 1 : -1; else if (n->op == N_GT) r = a > d ? 1 : b <= c ? 0 : -1; else if (n->op == N_LE) r = a > d ? 0 : b <= c ? 1 : -1; else if (b < c || a > d) r = n->op == N_NE;
		if (r >= 0) turned(n, number(r, n->t)); return;
	case N_LAND: if (n->a->op == N_NUM && !n->a->v) turned(n, number(0, n->t)); return;
	case N_COND: if (n->c->op == N_NUM && !isfl(n->c)) { node *k = n->c->v ? n->a : n->b; if (k->t == n->t) turned(n, k); } return;
	case N_NOZERO: range(n->a, &a, &b); if (!isfl(n) && a > 0) turned(n, n->a); return;
	case N_SHR: range(n, &a, &b); if (a == b && still(n)) turned(n, number(a, n->t)); return;
	case N_VAR: return;
	case N_XOR: if (n->b->op == N_VAR && between(n->b, 0, 0)) n->b = number(0, n->t); if (n->b->op == N_NUM && !n->b->v && n->a->t == n->t) turned(n, n->a); return;
	}
}
/* ---- not 0 ---- */
static sym *nz_[6]; static int nnz_;
static void also(sym *s) { if (s && nnz_ < 6) nz_[nnz_++] = s; }
static void learn(node *c, int yes)	/* what follows when c is true, or false */
{
	if (!c) return; c = strip(c); if (c->op == N_NOT) { learn(c->a, !yes); return; } if (c->op == (yes ? N_LAND : N_LOR)) { learn(c->a, yes); learn(c->b, yes); return; } if (isfl(c)) return;
	if (c->op == N_VAR) { if (yes && c->t->k == T_INT) also(plain(c)); return; } if ((c->op == N_NE || c->op == N_EQ) && (c->op == N_NE) == yes && c->b->op == N_NUM && !c->b->v && !isfl(c->b)) also(plain(strip(c->a)));
	if (c->op == N_GT && yes && c->b->op == N_NUM && c->b->v >= 0 && !isfl(c->a) && !c->a->t->uns) also(plain(strip(c->a)));
}
static void forget(node *n, int before) { int i, k; if (before && n->op == N_ASSIGN && n->a->op == N_VAR) for (i = k = 0; i < nnz_; i++) { nz_[k] = nz_[i]; if (nz_[i] != n->a->s) k++; else if (i == nnz_ - 1) { nnz_ = k; return; } } else return; nnz_ = k; }
static void fine(node *n, int before) { int i; sym *s; if (!before || n->op != N_NOZERO || !(s = plain(strip(n->a))) || isfl(n)) return; for (i = 0; i < nnz_; i++) if (nz_[i] == s) { turned(n, n->a); return; } }
static void ask_(node *e) { if (!e) return; if (e->op == N_ASSIGN && e->a->op == N_VAR) { each(e->b, forget); each(e->b, fine); forget(e, 1); } else { each(e, forget); each(e, fine); } }
static int gone(node *n) { if (!n) return 0; while (n->next) n = n->next; return n->op == S_BLOCK ? gone(n->a) : n->op == S_BREAK || n->op == S_CONT || n->op == S_RET; }
static void nonzero(node *n)
{
	for (; n; n = n->next) {
		sym *kv[6]; int k, i;
		if (n->op == S_EXPR || n->op == S_RET) { ask_(n->a); continue; } if (n->op == S_BLOCK) { nonzero(n->a); continue; } if (n->op == S_BREAK || n->op == S_CONT) continue;
		if (n->op == S_IF) {
			ask_(n->c); k = nnz_; for (i = 0; i < k; i++) kv[i] = nz_[i]; learn(n->c, 1); nonzero(n->a); nnz_ = k; for (i = 0; i < k; i++) nz_[i] = kv[i]; learn(n->c, 0); nonzero(n->b);
			nnz_ = k; for (i = 0; i < k; i++) nz_[i] = kv[i]; all(n->a, forget); all(n->b, forget); if (!n->b && gone(n->a)) learn(n->c, 0); continue; }
		if (n->op == S_LOOP) { each(n, forget); k = nnz_; for (i = 0; i < k; i++) kv[i] = nz_[i]; ask_(n->c); learn(n->c, 1); nonzero(n->a); nnz_ = 0; nonzero(n->b); nnz_ = k; for (i = 0; i < k; i++) nz_[i] = kv[i]; continue; }
		nnz_ = 0; if (n->op == S_TRY || n->op == S_DO) { nonzero(n->a); nnz_ = 0; if (n->op == S_TRY) nonzero(n->b); nnz_ = 0; }
	}
}
/* ---- t = x, inside one calculation: x itself does as well ---- */
static int here_, copies_; static node *copy_[4]; static void mention(node *n, int before) { if (before && n->op == N_VAR && n->s == who_) here_++; }
static void copied(node *n, int before) { sym *t; if (before && n->op == N_ASSIGN && copies_ < 4 && (t = plain(n->a)) && !t->nm && plain(n->b) && n->b->s != t && n->b->t == n->a->t) copy_[copies_++] = n; }
static sym *in_place; static void swap_(node *n, int before) { if (before && n->op == N_VAR && n->s == who_) n->s = in_place; }
static void straight(node *e)
{
	int i; if (!e) return; copies_ = 0; if (e->op == N_ASSIGN) each(e->b, copied); else each(e, copied);
	for (i = 0; i < copies_; i++) { sym *t = copy_[i]->a->s, *x = copy_[i]->b->s; int k; node *z; if (gets(e->op == N_ASSIGN ? e->b : e, x)) continue; who_ = t; here_ = 0; each(e, mention); k = here_; here_ = 0; all(whole_f, mention); if (k != here_) continue; times_ = 0; all(whole_f, given_); if (times_ != 1) continue;
		z = var(x); z->line = copy_[i]->line; turned(copy_[i], z); who_ = t; in_place = x; each(e, swap_); }
}
static void direct(node *n, int before)	/* (r = x, r), and nobody else wants r: x */
{
	node *l, **p; if (before || n->op != N_COMMA || n->b->op != N_VAR || !plain(n->b)) return; for (p = &n->a; (*p)->op == N_COMMA; p = &(*p)->b) ; l = *p; if (l->op != N_ASSIGN || plain(l->a) != n->b->s || l->b->t != n->t) return;
	who_ = n->b->s; here_ = 0; all(whole_f, mention); if (here_ != 2) return; n->b = l->b; if (p == &n->a) turned(n, n->b); else for (p = &n->a; ; p = &(*p)->b) if ((*p)->b == l) { *p = (*p)->a; break; }
}
static void straighten(node *n, int before) { if (before && (n->op == S_EXPR || n->op == S_RET)) straight(n->a); if (before && (n->op == S_IF || n->op == S_LOOP)) straight(n->c); }
static void facts(node *body)
{
	int i; whole_f = body; nstep_ = 0; all(body, begin_); steps(body, NULL); do { news_ = 0; all(body, doubt); } while (news_);
	for (i = 2; i < 5; i++) times_ = i, all(body, narrow);
	all(body, simpler); all(body, simpler); nnz_ = 0; nonzero(body); all(body, straighten); all(body, direct);
}
