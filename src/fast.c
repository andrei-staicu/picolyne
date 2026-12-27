/* Loops made faster, part of gen.c. Everything here works on the trees of one function, before it is known which
 * variables get registers:
 *   lift_out	what comes out the same in every round is calculated once, before the loop
 *   echoes	b * b that is needed twice in a round, but changes only once, gets a variable of its own
 *   quick	a counting loop is made twice: in front of it one question tells whether every index in it will be right.
 *		If so, the first copy runs, without any checks and several rounds at a time; if not, the second, as it was written
 * A variable that these make and that finds no register is dissolved again (giveup), so they cost at most some thinking. */
static node *twin(node *n)	/* a copy of an expression, or of simple statements */
{
	node *r, *p, **q; if (!n) return NULL; r = tmp_(sizeof *r); *r = *n; r->next = NULL; r->need = 0;
	if (n->op == N_CALL || n->op == S_BLOCK || n->op == S_IF) { r->a = NULL; r->b = NULL; if (n->op == N_CALL) r->a = twin(n->a); else for (p = n->a, q = &r->a; p; p = p->next) *q = twin(p), q = &(*q)->next; for (p = n->b, q = &r->b; p; p = p->next) *q = twin(p), q = &(*q)->next; }
	else r->a = twin(n->a), r->b = twin(n->b); r->c = twin(n->c); return r;
}
static int alike(node *a, node *b) { return a == b || (a && b && a->op == b->op && a->v == b->v && a->s == b->s && a->t->k == b->t->k && a->t->uns == b->t->uns && a->op != N_CALL && a->op != N_ASSIGN && a->op != N_STM && alike(a->a, b->a) && alike(a->b, b->b) && alike(a->c, b->c)); }
static int same_value(node *n)	/* it comes out the same in every round (s->ix: how often the loop gives it a new value) and nothing can go wrong */
{
	switch (n->op) {
	case N_NUM: return 1; case N_VAR: return !n->s->ix && !n->s->taken && !n->v && scalar(n->t) && (!n->s->glob || !spoiled);
	case N_DIV: case N_MOD: if (!isfl(n) && !(n->b->op == N_NUM && n->b->v)) return 0; /* fall through */
	case N_ADD: case N_SUB: case N_MUL: case N_AND: case N_OR: case N_XOR: case N_SHL: case N_SHR: return same_value(n->a) && same_value(n->b);
	case N_NEG: case N_COM: return same_value(n->a); case N_CAST: return n->t->k != T_VOID && scalar(n->t) && scalar(n->a->t) && same_value(n->a);
	} return 0;
}
static node *line_of(node *n, int line) { n->line = line; if (n->a) n->a->line = line; return n; }
static node *set_(sym *s, node *e, int line) { node *a = mk(S_EXPR, NULL, mk(N_ASSIGN, s->t, var(s), e), NULL); return line_of(a, line); }
static void insert(node *a, node ***q, node *n) { a->next = n; **q = a; *q = &a->next; }	/* before the loop n */
static int lifted; static node *lift_[24]; static sym *liftv[24];
static void lift(node *n, int before)
{
	int i; node *nx, *f; if (!before || !n->t || n->op >= S_EXPR) return; if (n->op == N_NUM ? !isfl(n) || !(n->v << 1) || n->v == 0x40000000 : n->op == N_VAR || !same_value(n) || (n->op == N_CAST && !isfl(n) && !isfl(n->a))) return;
	for (i = 0; i < lifted && !alike(lift_[i], n); i++) ; if (i == 24) return;
	if (i == lifted) { f = tmp_(sizeof *f); *f = *n; f->next = NULL; lift_[i] = f; liftv[i] = local(NULL, n->t); liftv[i]->from = f; { i64 a, b; range(f, &a, &b); if (a >= 0 && f->t->k == T_INT) liftv[i]->sure = 1, liftv[i]->lo = a, liftv[i]->hi = b; } liftv[i]->par_next = hoists; hoists = liftv[i]; lifted++; }
	nx = n->next; f = var(liftv[i]); f->t = n->t; f->line = n->line; f->next = nx; *n = *f;
}
static void lift_out(node *n, node ***q)
{ int i; lifted = 0; each(n->a, lift); { node *p; for (p = n->a ? n->a->next : NULL; p; p = p->next) each(p, lift); for (p = n->b; p; p = p->next) each(p, lift); } if (n->c && n->c->b && n->c->b->op != N_NUM) each(n->c, lift); for (i = 0; i < lifted; i++) insert(set_(liftv[i], twin(lift_[i]), n->line), q, n); }
/* ---- squares and the like ---- */
static struct { node *e; sym *v, *h; int uses; } echo_[6]; static int necho, knots, inside, leaves;
static sym *only(node *n, sym *s)	/* the one variable in it */
{
	if (n->op == N_NUM) return s; if (n->op == N_VAR) return n->s->glob || n->s->taken || n->v || (s && s != n->s) ? (sym *)1 : n->s;
	if (n->op != N_MUL && n->op != N_ADD && n->op != N_SUB) return (sym *)1; s = only(n->a, s); return s == (sym *)1 ? s : only(n->b, s);
}
static void echo(node *n, int before)
{
	sym *s; int i; if (!before || !n->t || n->op != N_MUL || (n->a->op == N_NUM || n->b->op == N_NUM)) return; s = only(n, NULL); if (!s || s == (sym *)1 || s->ix != 1) return;
	for (i = 0; i < necho && !alike(echo_[i].e, n); i++) ; if (i == 6) return; if (i == necho) { echo_[i].e = n; echo_[i].v = s; echo_[i].uses = 0; necho++; } echo_[i].uses++;
}
static node *echo_e; static sym *echo_h;
static void echo2(node *n, int before) { if (before && n->t && n != echo_e && n->op == N_MUL && alike(n, echo_e)) { node *nx = n->next, *f = var(echo_h); f->next = nx; f->line = n->line; *n = *f; } }
static int follow_(node *n, int i, int put)	/* puts the calculation behind the statement that changes the variable; or only says whether there is one */
{
	for (; n; n = n->next) {
		if (n->op == S_EXPR && n->a->op == N_ASSIGN && n->a->a->op == N_VAR && n->a->a->s == echo_[i].v) { if (put) { node *a = set_(echo_[i].h, twin(echo_[i].h->from), n->line); a->next = n->next; n->next = a; } return 1; }
		if ((n->op == S_BLOCK || n->op == S_IF) && (follow_(n->a, i, put) || (n->op == S_IF && follow_(n->b, i, put)))) return 1;
	} return 0;
}
static int size_;
static void knot(node *n, int before)
{
	if (!before) return; size_++; if (n->op == S_GOTO || n->op == S_LABEL || n->op == S_TRY || n->op == S_SWITCH || n->op == S_CASE || n->op == N_STM || n->op == S_RET || (n->op == N_ASSIGN && n->t->k == T_STRUCT)) knots = 1;
	if (n->op == S_LOOP || n->op == S_DO) inside++; if (n->op == S_BREAK || n->op == S_CONT) leaves |= n->op == S_CONT ? 2 : 1;
}
static void all_in(node *n, void (*f)(node *, int)) { all(n->a, f); all(n->b, f); each(n->c, f); }
static void look_in(node *n) { knots = inside = leaves = size_ = 0; all_in(n, knot); }
static void echoes(node *n, node ***q)
{
	int i; look_in(n); if (knots || inside) return; necho = 0; all_in(n, echo);
	for (i = 0; i < necho; i++) {
		sym *h; if (echo_[i].uses < 2 || !follow_(n->a, i, 0)) continue; h = local(NULL, echo_[i].e->t); h->from = twin(echo_[i].e); echo_[i].h = h; h->par_next = hoists; hoists = h; h->ix = 1; h->up = marked; marked = h;
		echo_e = h->from; echo_h = h; all_in(n, echo2); follow_(n->a, i, 1); insert(set_(h, twin(h->from), n->line), q, n);
	}
}
/* ---- counting loops ---- */
struct lin { int a, c; node *b; };	/* a * counter + b + c, where b (or nothing) stays the same */
static sym *turn;	/* the counter */
static node *plus(node *a, node *b) { return !a ? b : !b ? a : binary(N_ADD, a, b); }
static int linear(node *n, struct lin *l)
{
	struct lin x, y; l->a = l->c = 0; l->b = NULL; if (n->op == N_NUM) { l->c = n->v; return !isfl(n); } if (isfl(n) || n->t->size != 4) return 0;
	if (n->op == N_VAR && n->s == turn) { l->a = 1; return !n->v; } if (same_value(n)) { if ((n->op == N_ADD) && n->b->op == N_NUM) l->b = n->a, l->c = n->b->v; else l->b = n; return 1; }
	if (n->op == N_ADD || n->op == N_SUB) { int g = n->op == N_ADD ? 1 : -1; if (!linear(n->a, &x) || !linear(n->b, &y) || (g < 0 && y.b)) return 0; l->a = x.a + g * y.a; l->c = x.c + g * y.c; l->b = plus(x.b, y.b); return 1; }
	if ((n->op == N_SHL && n->b->op == N_NUM && n->b->v < 11) || (n->op == N_MUL && n->b->op == N_NUM && n->b->v > 0 && n->b->v < 1025)) { int k = n->op == N_SHL ? 1 << n->b->v : n->b->v; if (!linear(n->a, &x) || x.a > 1024 || x.a < -1024 || x.c > 100000 || x.c < -100000) return 0; l->a = x.a * k; l->c = x.c * k; l->b = x.b ? binary(N_MUL, x.b, number(k, &t_int)) : NULL; return 1; }
	return 0;
}
static node *valued(struct lin *l, node *i)	/* what it comes to for a counter of i */
{ node *r = l->a ? binary(N_MUL, twin(i), number(l->a, &t_int)) : NULL; r = plus(r, twin(l->b)); return !r ? number(l->c, &t_int) : l->c ? binary(N_ADD, r, number(l->c, &t_int)) : r; }
static struct { struct lin l; node *len; } sure_[8]; static int nsure;
static struct { struct lin l; node *base; sym *p; type *t; } ptrs[6]; static int nptr, moved, rounds_;
static node *start_, *stop_;	/* first and last value of the counter */
static node *both(node *a, node *b) { return !a ? b : !b ? a : binary(N_LAND, a, b); }
static int same_lin(struct lin *a, struct lin *b) { return a->a == b->a && (a->b == b->b || alike(a->b, b->b)); }
static node *question(void)	/* are all of them right, whatever the counter does? */
{
	int i, k; node *c = NULL; for (i = 0; i < nsure; i++) {
		struct lin *l = &sure_[i].l; node *lo = l->a < 0 ? stop_ : start_, *hi = l->a < 0 ? start_ : stop_, *len = cast(twin(sure_[i].len), &t_uint), *x = binary(N_LT, cast(valued(l, hi), &t_uint), len);
		int low = 0, high = 0; for (k = 0; k < nsure; k++) if (k != i && same_lin(l, &sure_[k].l)) { if (sure_[k].l.c < l->c || (sure_[k].l.c == l->c && k < i)) low = 1; if (alike(sure_[k].len, sure_[i].len) && (sure_[k].l.c > l->c || (sure_[k].l.c == l->c && k < i))) high = 1; }	/* another one asks for more */
		if (l->a && !low && (l->a < 0 || l->c < 0)) c =	/* else it was asked already whether the parts are below 0 */
			 both(c, binary(N_GE, valued(l, lo), number(0, &t_int))); if (!high) c = both(c, x);
	} return c;
}
static void drop_checks(node *n, int before)	/* those that the question covers */
{
	struct lin l; int i; node *nx, *k; if (!before || n->op != N_CHECK || !same_value(n->b) || !linear(n->a, &l) || l.a > 1024 || l.a < -1024 || l.c > 1 << 20 || l.c < -(1 << 20)) return;
	for (i = 0; i < nsure && !(same_lin(&sure_[i].l, &l) && sure_[i].l.c == l.c && alike(sure_[i].len, n->b)); i++) ; if (i == 8) return; if (i == nsure) { sure_[i].l = l; sure_[i].len = n->b; nsure++; }
	nx = n->next; k = n->a; *n = *k; n->next = nx;
}
static void point(node *n, int before)	/* l[i + 2] becomes p[2], with a p that moves along */
{
	struct lin l; int i, k = 0; node *b, *x; if (!before || n->op != N_DEREF || n->a->op != N_ADD || !scalar(n->t)) return; b = n->a->a; x = n->a->b; if (b->t->k != T_PTR || !same_value(b)) return;
	if (x->op == N_SHL && x->b->op == N_NUM) k = x->b->v, x = x->a; if (!linear(x, &l) || !l.a || l.c > 200 || l.c < -50 || (l.c + l.a * moved * (rounds_ - 1)) << k > 1000 || (l.c + l.a * moved * (rounds_ - 1)) << k < -250) return;
	l.a <<= k; l.c <<= k; if (l.b && k) l.b = binary(N_SHL, l.b, number(k, &t_int));
	for (i = 0; i < nptr && !(alike(ptrs[i].base, b) && same_lin(&ptrs[i].l, &l)); i++) ; if (i == 6) return;
	if (i == nptr) { struct lin z = l; node *v; sym *p; z.c = 0; v = mk(N_ADD, b->t, twin(b), valued(&z, var(turn))); p = local(NULL, b->t); p->from = v; p->par_next = hoists; hoists = p; ptrs[i].l = l; ptrs[i].base = b; ptrs[i].p = p; nptr++; }
	n->a = var(ptrs[i].p); n->v += l.c; n->b = number(i, &t_int);	/* b: which one, for the copies */
}
static int ahead, fixed_, fixed_at;	/* fixed_: the counter is a plain number */
static void onward(node *n, int before)	/* a copy for `ahead` rounds later */
{
	node *nx; if (!before) return; if (n->op == N_DEREF && n->b) { n->v += ptrs[n->b->v].l.a * ahead; n->b = NULL; return; } if (fixed_ && n->t && n->op < N_SHL + 1 && n->op != N_DEREF) { node *k = n->op == N_VAR && n->s == turn ? number(fixed_at, &t_int) : n->op == N_ADD && n->a->op == N_VAR && n->a->s == turn && n->b->op == N_NUM ? number(fixed_at + n->b->v, n->t) : NULL; if (k) { nx = n->next; *n = *k; n->next = nx; } return; }
	if (n->op == N_VAR && n->need == 9) { n->need = 0; return; } if (n->op == N_VAR && n->s == turn && ahead) { nx = n->next; *n = *mk(N_ADD, n->t, var(turn), number(ahead, &t_int)); n->a->line = n->line; n->a->need = 9; n->next = nx; return; }
	if (n->op == N_ADD && n->a->op == N_VAR && n->a->s == turn && n->b->op == N_NUM) { n->b = number(n->b->v + ahead, &t_int); n->a->need = 9; }
}
static node *copies(node *body) { node *r = NULL, **q = &r; for (; body; body = body->next) *q = twin(body), q = &(*q)->next; return r; }
static node **end_of(node **q) { while (*q) q = &(*q)->next; return q; }
static node *advance(int by, int line)	/* the counter and the pointers move on */
{ node *r = NULL, **q = &r; int i; *q = set_(turn, binary(N_ADD, var(turn), number(by, &t_int)), line); q = &(*q)->next; for (i = 0; i < nptr; i++) *q = set_(ptrs[i].p, mk(N_ADD, ptrs[i].p->t, var(ptrs[i].p), number(ptrs[i].l.a * by, &t_int)), line), q = &(*q)->next; return r; }
/* ---- the same load twice: the first one is kept ---- */
static struct { node *at; sym *h; int when; } seen_[8]; static int nseen_, when_;	/* when: in which statement. The parts of one are not always calculated from left to right, so only later ones use it */
static node *made_[32]; static int nmade_; static void count_(node *n, int before) { int i; if (before && n->op == N_VAR) for (i = 0; i < nmade_; i++) if (made_[i]->a->s == n->s) made_[i]->need++; }
static int tally_; static node *what_; static void tally(node *n, int before) { if (before && n->op == N_DEREF && alike(n, what_)) tally_++; }
static void reload(node *n, node *whole_)	/* in the order in which it is calculated */
{
	int i; if (!n) return; if (n->op == N_ASSIGN) { reload(n->b, whole_); if (n->a->op == N_DEREF) { reload(n->a->a, whole_); nseen_ = 0; } else for (i = 0; i < nseen_; i++) if (seen_[i].at->a->op != N_VAR || seen_[i].at->a->s == n->a->s) nseen_ = 0; return; }
	if (n->op == N_CHECK || n->op == N_COND || n->op == N_LAND || n->op == N_LOR) { reload(n->op == N_COND ? n->c : n->a, whole_); return; }	/* the rest is not always calculated */
	if (n->op == N_DEREF && n->a->op == N_VAR && !n->a->s->glob && scalar(n->t) && n->t->size == 4) {
		node *nx = n->next; for (i = 0; i < nseen_ && !alike(seen_[i].at, n); i++) ; if (i < nseen_) { node *f; if (seen_[i].when == when_) return; f = var(seen_[i].h); f->t = n->t; f->line = n->line; f->next = nx; *n = *f; return; }
		if (nseen_ == 8 || nmade_ == 32) return; tally_ = 0; what_ = n; all(whole_, tally); if (tally_ < 2) return; { node *f = twin(n), *g; sym *h = local(NULL, n->t); seen_[nseen_].at = twin(n); seen_[nseen_].when = when_; seen_[nseen_++].h = h; g = mk(N_ASSIGN, n->t, var(h), f); g->line = n->line; g->next = nx; g->need = 0; *n = *g; made_[nmade_++] = n; } return;
	}
	reload(n->a, whole_); if (n->op == N_CALL) { nseen_ = 0; return; } reload(n->b, whole_);
}
static void reloads(node *n, node *whole_)
{
	for (; n; n = n->next) { int k = nseen_; when_++; if (n->op == S_EXPR) reload(n->a, whole_); else if (n->op == S_BLOCK) reloads(n->a, whole_); else if (n->op == S_IF) { reload(n->c, whole_); k = nseen_; reloads(n->a, whole_); if (nseen_ >= k) nseen_ = k; else nseen_ = 0, k = 0; if (n->b) reloads(n->b, whole_), nseen_ = 0; else nseen_ = nseen_ < k ? nseen_ : k; } else nseen_ = 0; }
}
static void tidy(node *body)
{ int i; nseen_ = nmade_ = 0; reloads(body, body); all(body, count_); for (i = 0; i < nmade_; i++) { node *n = made_[i], *nx = n->next; if (n->need < 2) *n = *n->b, n->next = nx; } }	/* kept for nobody: a plain load again */
#define DONE -7	/* a loop that was made here */
/* The loop n at *q, a counting one, becomes: if (question) { several rounds at a time; what is left } else n */
static void quick(node **q, node *n, node *prev)
{
	node *step, *body, **tail, *ask = NULL, *fast = NULL, **fq = &fast, *limit, *r, *old = n->next; int by = 0, i, known_ = 0, from = 0, rounds = -1, times = 1, line = n->line;
	if (talk_ || spoiled || (n->v == DONE && !n->s) || !n->c || n->c->op != N_LT || n->c->v || n->c->a->op != N_VAR || !(turn = n->c->a->s) || turn->glob || turn->taken || turn->ix != 1 || !same_value(n->c->b)) return;
	look_in(n); if (knots || inside || size_ > (long_ > 1 ? 28 : long_ ? 60 : 200)) return;
	body = n->a; while (body && !body->next && body->op == S_BLOCK) body = body->a; if (!body) return;
	step = n->b; if (!step) { if (leaves & 2) return; for (step = body; step->next; step = step->next) ; if (step == body) return; } else if (step->next) return;
	if (step->op != S_EXPR || step->a->op != N_ASSIGN || step->a->a->op != N_VAR || step->a->a->s != turn || step->a->b->op != N_ADD || step->a->b->a->op != N_VAR || step->a->b->a->s != turn || !same_value(step->a->b->b)) return;
	r = step->a->b->b; if (r->op == N_NUM) { by = r->v; if (by < 1 || by > 1024) return; }
	/* the last value but one; the first one may be known */
	if (n->s == turn) known_ = 1, from = n->v; else if (prev && prev->op == S_EXPR && prev->a->op == N_ASSIGN && prev->a->a->op == N_VAR && prev->a->a->s == turn && prev->a->b->op == N_NUM && prev->a->b->v >= 0) known_ = 1, from = prev->a->b->v; start_ = known_ ? number(from, &t_int) : var(turn); limit = n->c->b; stop_ = binary(N_ADD, twin(limit), number(-1, &t_int));
	if (known_ && by && limit->op == N_NUM) rounds = limit->v <= from ? 0 : (limit->v - from + by - 1) / by; if (!rounds) return;
	body = copies(body); if (!n->b) { for (tail = &body; (*tail)->next; tail = &(*tail)->next) ; *tail = NULL; }
	nsure = nptr = 0; for (r = body; r; r = r->next) each(r, drop_checks); if (!nsure && size_ > 60) return;
	if (!leaves) times = rounds > 0 && rounds <= 8 && size_ * rounds <= 300 ? rounds : by ? size_ <= 64 ? 4 : size_ <= 90 ? 2 : 1 : size_ <= 26 ? 4 : 1; if (rounds > 0 && rounds < times) times = 1;
	if (long_ && times > 2) times = 2;	/* a long program needs the memory for itself */
	/* small numbers only, so that nothing wraps round on the way */
	if (known_ ? from > 1 << 20 : !between(start_, 0, (1 << 20) - 1)) ask = both(ask, binary(N_LT, cast(twin(start_), &t_uint), number(1 << 20, &t_uint))); if (!between(limit, 0, 1 << 20)) ask = both(ask, binary(N_LT, cast(twin(limit), &t_uint), number(1 << 20, &t_uint)));
	if (!by) ask = both(ask, binary(N_LT, binary(N_ADD, cast(twin(step->a->b->b), &t_uint), number(-1, &t_uint)), number(1 << 20, &t_uint)));
	for (i = 0; i < nsure; i++) if (sure_[i].l.b) { int k; for (k = 0; k < i && !(sure_[k].l.b && alike(sure_[k].l.b, sure_[i].l.b)); k++) ; if (k == i && !between(sure_[i].l.b, 0, (1 << 28) - 1)) ask = both(ask, binary(N_LT, cast(twin(sure_[i].l.b), &t_uint), number(1 << 28, &t_uint))); }
	ask = both(ask, question()); if (ask && ask->op == N_NUM) { if (!ask->v) return; ask = NULL; }
	if (times == 1 && !nsure && !by) return;
	if (by) { moved = by; rounds_ = times; for (r = body; r; r = r->next) each(r, point); }
	if (times == 1 && !nsure && !nptr) return;
	for (i = 0; i < nptr; i++) { node *o = known_ ? plus(twin(ptrs[i].l.b), number(ptrs[i].l.a * from, &t_int)) : NULL; *fq = set_(ptrs[i].p, !known_ ? twin(ptrs[i].p->from) : o->op == N_NUM && !o->v ? twin(ptrs[i].base) : mk(N_ADD, ptrs[i].p->t, twin(ptrs[i].base), o), line); fq = &(*fq)->next; }
	if (times == rounds && !leaves) {	/* no loop is left at all */
		int k; for (k = 0; k < times; k++) { *fq = copies(body); ahead = k * by; fixed_ = 1; fixed_at = from + ahead; for (r = *fq; r; r = r->next) each(r, onward); fixed_ = 0; fq = end_of(fq); } if (times < 5) tidy(fast); *fq = set_(turn, number(from + times * by, &t_int), line); }
	else {
		node *many = NULL, **mq = &many, *c, *l; int k;
		for (k = 0; k < times; k++) { *mq = copies(body); ahead = by ? k * by : 0; for (r = *mq; r; r = r->next) each(r, onward); mq = end_of(mq); if (!by) *mq = twin(step), mq = &(*mq)->next; }
		tidy(many); mq = end_of(&many); if (by && !leaves) *mq = advance(by * times, line);
		c = twin(limit); if (times > 1) { if (by) c = binary(N_ADD, c, number(-(times - 1) * by, &t_int)); else c = mk(N_SUB, &t_int, c, binary(N_MUL, twin(step->a->b->b), number(times - 1, &t_int))); if (c->op != N_NUM) { sym *h = local(NULL, &t_int); h->from = twin(c); h->par_next = hoists; hoists = h; *fq = set_(h, c, line); fq = &(*fq)->next; c = var(h); } }
		l = mk(S_LOOP, NULL, mk(S_BLOCK, NULL, many, NULL), NULL); l->line = line; l->v = DONE; l->c = binary(N_LT, var(turn), c); if (leaves && by) l->b = advance(by, line); *fq = l; fq = &l->next;
		if (times > 1 && !(rounds > 0 && rounds % times == 0)) {
			node *rest = copies(body); ahead = 0; for (r = rest; r; r = r->next) each(r, onward); tidy(rest); *end_of(&rest) = by ? advance(by, line) : twin(step); l = mk(S_LOOP, NULL, mk(S_BLOCK, NULL, rest, NULL), NULL); l->line = line; l->v = DONE; l->c = binary(N_LT, var(turn), twin(limit)); *fq = l; fq = &l->next; }
	}
		if (!ask) { *fq = old; *q = fast; return; }
	n->next = NULL; r = mk(S_IF, NULL, mk(S_BLOCK, NULL, fast, NULL), mk(S_BLOCK, NULL, n, NULL)); r->v = 1; r->line = line; r->c = ask; r->next = old; *q = r;
}
