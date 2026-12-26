/* PicoLyne: reads like Python, becomes a native program. Types are found, not written: the program is looked at
 * again until nothing new is learned about its variables ("facts"), and a function is made once for each set of
 * types that it is called with. Memory needs no collector: see runtime.c. */
#include "cc.h"
enum { L_EOF, L_NL = 128, L_IN, L_OUT, L_INT, L_REAL, L_TEXT, L_NAME, L_EQ, L_NE, L_LE, L_GE, L_SHL, L_SHR, L_POW, L_IDIV, L_ARROW, L_SET };
struct lex { const char *p, *end; int line, ni, out, tok, v, op; short ind[20]; u8 paren, bol; float f; name *nm; const char *s; u32 n; };
static struct lex x; static const char *source, *source_end;
extern type t_text; type t_text = { T_PTR, 1, .size = 4, .align = 4, .of = &t_char }, t_mark = { T_PTR, 1, .size = 4, .align = 4, .of = &t_void };
static type t_cell = { T_BOOL, 1, .size = 4, .align = 4 };	/* true or false in a list takes four bytes like everything else */
static type lhead = { T_STRUCT, .size = 20, .align = 4 };
struct fact { struct fact *next; name *scope, *var; type *t; u8 shared, set; };
static struct fact *facts; static int changed, unsure, settled;
static type t_any = { T_INT, 0, .size = 4, .align = 4 };	/* not known yet: the next look will tell; settled: nobody knows, so it is a whole number */
struct var { struct var *next; name *nm; sym *s; type *t; struct fact *f; int alias, par; sym *own; };		/* alias: the address of a record */
struct def { struct def *next; name *nm; int np, line; name *par[8]; struct lex dflt[8], body; }; static struct def *defs;
struct inst { struct inst *next; name *nm; struct def *d; sym *f; type *ret; struct fact *rf; int done; }; static struct inst *insts;
struct rec { struct rec *next; name *nm; type *t; sym *zero; }; static struct rec *recs;
static struct var *globals, *vars; static struct inst *cur; static name *scope, *n_main, *n_ret; static int temps; static sym *ret;
struct every { struct every *next; node *n; }; static node *events, **eq; static int nwhen, nevent;
static void *again[5];
static void retry(void) { if (changed || unsure) __builtin_longjmp(again, 1); }
/* ---- types ---- */
static type *list_of(type *e) { type *t; if (e->list) return e->list; t = mem(sizeof *t); t->k = T_PTR; t->uns = 1; t->size = t->align = 4; t->of = &lhead; t->elem = e; return e->list = t; }
static int istext(type *t) { return t == &t_text; } static int islist(type *t) { return t->elem != NULL; } static int isrec(type *t) { return t->k == T_STRUCT; } static int owned(type *t) { return istext(t) || islist(t); }
static const char *called(type *t) { if (t->k == T_FLOAT) return "a number with a fraction"; if (t->k == T_BOOL) return "true or false"; if (isint(t)) return "a whole number"; if (istext(t)) return "a text"; if (islist(t)) return t->elem->k == T_VOID ? "an empty list" : istext(t->elem) ? "a list of texts" : isrec(t->elem) ? "a list of records" : t->elem->k == T_FLOAT ? "a list of numbers with fractions" : "a list of whole numbers"; if (isrec(t)) return "a record"; return "nothing"; }
static int any(type *t) { return t == &t_any || (t->elem && t->elem == &t_any); } static type *norm(type *t) { return isint(t) && t->k != T_BOOL && t != &t_any ? &t_int : t; }
static type *merge(type *a, type *b, const char *what)
{
	char *m, *p; const char *q; if (!a || a == b || any(a)) return b; if (any(b)) return a; if (num_(a) && num_(b)) return a->k == T_FLOAT || b->k == T_FLOAT ? &t_float : &t_int;
	if (islist(a) && islist(b)) { if (a->elem->k == T_VOID) return b; if (b->elem->k == T_VOID) return a; if (num_(a->elem) && num_(b->elem)) return list_of(merge(a->elem, b->elem, what)); }
	retry(); p = m = mem(200); for (q = what; *q && p < m + 60; ) *p++ = *q++; for (q = " is "; *q; ) *p++ = *q++; for (q = called(a); *q; ) *p++ = *q++; for (q = " and cannot also be "; *q; ) *p++ = *q++; for (q = called(b); *q; ) *p++ = *q++; die(m, NULL);
}
static struct fact *fact(name *sc, name *v) { struct fact *f; for (f = facts; f; f = f->next) if (f->scope == sc && f->var == v) return f; f = mem(sizeof *f); f->scope = sc; f->var = v; f->next = facts; return facts = f; }
static type *learn(struct fact *f, type *t) { type *n; if (any(t)) return f->t; n = merge(f->t, t, f->var->s_); if (n != f->t) f->t = n, changed = 1; return n; }
static type *known(type *t) { if (!islist(t) || t->elem->k != T_VOID) return t; if (settled) return list_of(&t_int); unsure = 1; return list_of(&t_any); }
/* ---- words ---- */
static int letter(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (c & 128); } static int digit(int c) { return c >= '0' && c <= '9'; }
static void next(void)
{
	const char *p; int c;
	if (x.out > 0) { x.out--; x.ni--; x.tok = L_OUT; line_ = x.line; return; }
again:	p = x.p;
	if (x.bol && !x.paren) {
		int w = 0; for (; p < x.end && (*p == ' ' || *p == '\t'); p++) w = *p == '\t' ? (w | 7) + 1 : w + 1;
		if (p < x.end && (*p == '\n' || *p == '#' || *p == '\r')) { while (p < x.end && *p != '\n') p++; x.p = p < x.end ? p + 1 : p; x.line++; if (x.p < x.end) goto again; w = 0; p = x.end; }
		if (p >= x.end) w = 0;
		x.p = p; x.bol = 0; line_ = x.line;
		if (w > x.ind[x.ni]) { if (x.ni == 19) die("too many blocks inside each other", NULL); x.ind[++x.ni] = w; x.tok = L_IN; return; }
		if (w < x.ind[x.ni]) { int k = x.ni; while (w < x.ind[k]) k--; if (w != x.ind[k]) die("this line does not stand under any line above", NULL); x.out = x.ni - k - 1; x.ni--; x.tok = L_OUT; return; }
		goto again;
	}
	while (p < x.end && (*p == ' ' || *p == '\t' || *p == '\r' || (*p == '\n' && x.paren) || (*p == '\\' && p + 1 < x.end && p[1] == '\n'))) { if (*p == '\\') p++; if (*p == '\n') x.line++; p++; }
	if (p < x.end && *p == '#') { while (p < x.end && *p != '\n') p++; if (x.paren) { x.p = p; goto again; } }
	line_ = x.line;
	if (p >= x.end) { x.p = p; if (x.tok != L_NL && x.tok != L_OUT && x.tok != L_EOF) { x.tok = L_NL; return; } if (x.ni) { x.ni--; x.tok = L_OUT; return; } x.tok = L_EOF; return; }
	c = *p;
	if (c == '\n') { x.p = p + 1; x.line++; x.bol = 1; x.tok = L_NL; return; }
	if (digit(c) || (c == '.' && digit(p[1]))) {
		const char *s = p; u32 v = 0, b = 10; int d; x.tok = L_INT; if (c == '0' && ((p[1] | 32) == 'x' || (p[1] | 32) == 'b')) { b = (p[1] | 32) == 'x' ? 16 : 2; for (p += 2; ; p++) { if (*p == '_') continue; d = digit(*p) ? *p - '0' : (*p | 32) >= 'a' && (*p | 32) <= 'f' ? (*p | 32) - 'a' + 10 : 99; if (d >= (int)b) break; v = v * b + d; } }
		else { while (p < x.end && (digit(*p) || *p == '_')) { if (*p != '_') { if (v > 214748364 || (v == 214748364 && *p > '8')) x.tok = L_REAL; v = v * 10 + *p - '0'; } p++; } if (p < x.end && *p == '.' && digit(p[1])) { x.tok = L_REAL; for (p++; p < x.end && digit(*p); p++) ; } if (p < x.end && (*p | 32) == 'e' && (digit(p[1]) || (p[1] == '-' && digit(p[2])))) { x.tok = L_REAL; for (p += 2; p < x.end && digit(*p); p++) ; } if (x.tok == L_REAL) x.f = number_text(s, p); }
		x.v = v; x.p = p; return;
	}
	if (letter(c)) { const char *s = p; while (p < x.end && (letter(*p) || digit(*p))) p++; x.nm = intern(s, p - s); x.p = p; x.tok = L_NAME; return; }
	if (c == '"' || c == '\'') {
		const char *s; if (p[1] == c && p[2] == c) { s = p += 3; while (p + 2 < x.end && !(p[0] == c && p[1] == c && p[2] == c)) { if (*p == '\n') x.line++; if (*p == '\\') p++; p++; } x.s = s; x.n = p - s; x.p = p + 3; x.tok = L_TEXT; return; }
		{ int br = 0; for (s = ++p; p < x.end && (*p != c || br) && *p != '\n'; p++) { if (*p == '\\') p++; else if (*p == '{') { if (p[1] == '{') p++; else br++; } else if (*p == '}' && br) br--; } } if (p >= x.end || *p != c) die("this text has no closing quote", NULL); x.s = s; x.n = p - s; x.p = p + 1; x.tok = L_TEXT; return;
	}
	{ int d = p + 1 < x.end ? p[1] : 0, t = p + 2 < x.end ? p[2] : 0, n = 1; static const char ops[] = "+-*/%&|^"; static const u8 on[] = { N_ADD, N_SUB, N_MUL, N_DIV, N_MOD, N_AND, N_OR, N_XOR }; x.tok = c;
	  if (c == '(' || c == '[' || c == '{') x.paren++; if (c == ')' || c == ']' || c == '}') { if (x.paren) x.paren--; }
	  if (c == '=' && d == '=') x.tok = L_EQ, n = 2; else if (c == '!' && d == '=') x.tok = L_NE, n = 2; else if (c == '<' && d == '=') x.tok = L_LE, n = 2; else if (c == '>' && d == '=') x.tok = L_GE, n = 2; else if (c == '-' && d == '>') x.tok = L_ARROW, n = 2;
	  else if (c == '<' && d == '<') { x.tok = L_SHL; n = 2; if (t == '=') x.tok = L_SET, x.op = N_SHL, n = 3; } else if (c == '>' && d == '>') { x.tok = L_SHR; n = 2; if (t == '=') x.tok = L_SET, x.op = N_SHR, n = 3; } else if (c == '*' && d == '*') x.tok = L_POW, n = 2; else if (c == '/' && d == '/') { x.tok = L_IDIV; n = 2; if (t == '=') x.tok = L_SET, x.op = 0, n = 3; }
	  else if (d == '=' && strchr(ops, c)) x.tok = L_SET, x.op = on[strchr(ops, c) - ops], n = 2; else if (!strchr("+-*/%&|^~()[]{},:.<>=", c)) { char *b = mem(2); b[0] = c; die("'@' has no meaning here", b); }
	  x.p = p + n; }
}
static int among(const char *list, const char *s) { u32 l = strlen(s); const char *p; for (p = list; (p = strstr(p, s)); p++) if (p[-1] == ' ' && p[l] == ' ') return 1; return 0; }	/* the list begins and ends with a blank */
static int skip(int t) { if (x.tok != t) return 0; next(); return 1; }
static void want(int t) { char b[2] = { t, 0 }; if (x.tok != t) die(t == ':' && x.tok == '=' ? "'==' compares, '=' gives a value" : "'@' is missing here", b); next(); }
static int isword(const char *s) { return x.tok == L_NAME && !strcmp(x.nm->s_, s); } static int word(const char *s) { if (!isword(s)) return 0; next(); return 1; }
static int follows(void) { const char *p = x.p; while (p < x.end && *p == ' ') p++; return p < x.end ? (u8)*p : '\n'; }	/* the first character of the next word */
static void newline(void) { if (x.tok == L_EOF) return; if (x.tok == '=') die("this cannot be given a value", NULL); if (x.tok != L_NL) die("the line should end here", NULL); next(); }
/* ---- calls into the library ---- */
static node *lib(const char *s, type *r, node *a, node *b, node *c, node *d)
{ type *f = func_of(r); node *l = NULL, **q = &l, *v[4]; int i; f->open = 1; v[0] = a; v[1] = b; v[2] = c; v[3] = d; for (i = 0; i < 4 && v[i]; i++) { node *w = v[i]; if (w->op == N_NUM || w->next) { w = tmp_(sizeof *w); *w = *v[i]; w->next = NULL; } *q = w; q = &w->next; } if (owned(r)) temps = 1; return call(var(library(s, f)), l, i); }
static node *num1(int v) { return number(v, &t_int); } static node *here(void) { return num1(line_); }
static node *field(node *l, int off, type *t) { node *n = mk(N_DEREF, t, l, NULL); n->v = off; return n; }	/* 8: length, 16: elements */
static node *seq(node *a, node *b) { return mk(N_COMMA, b->t, a, b); }
static sym *hidden(type *t) { sym *s = local(NULL, t); return s; }
static node *expr(void); static node *ternary(void);
static node *number_(node *n) { if (n->t == &t_any) return n; if (!num_(n->t)) { retry(); die(istext(n->t) ? "a number is needed here, not a text: int(..) or float(..) make one" : "a number is needed here", NULL); } return n; }
static node *text_(node *n) { if (n->t == &t_any) return cast(n, &t_text); if (!istext(n->t)) { retry(); die("a text is needed here: str(..) makes one", NULL); } return n; }
static node *whole_(node *n) { number_(n); if (n->t->k == T_FLOAT) { retry(); die("a whole number is needed here: int(..) makes one", NULL); } return cast(n, &t_int); }
static node *yes(node *n) { if (istext(n->t)) return truth(lib("pl_len", &t_int, n, NULL, NULL, NULL)); if (islist(n->t)) return truth(field(n, 8, &t_int)); if (isrec(n->t) || n->t->k == T_VOID) die("this is neither true nor false", NULL); return truth(n); }
static int kind(type *e) { return isrec(e) ? 5 | e->size << 8 : 4 << 8 | (istext(e) ? 3 : e->k == T_FLOAT ? 2 : e->k == T_BOOL ? 4 : 1); }
static node *raw(node *n) { if (n->t->k == T_FLOAT) { if (n->op == N_NUM) return num1(n->v); n = mk(N_CAST, &t_int, n, NULL); n->v = 1; } return n; }
static node *fit(node *n, type *t, const char *what)	/* a value for a place of type t */
{
	if (n->t == t) return n; if (any(n->t) || any(t)) return isrec(t) || isrec(n->t) ? n : cast(n, t); if (num_(n->t) && num_(t)) { if (n->t->k == T_FLOAT && t->k != T_FLOAT) { retry(); die("this is a place for whole numbers: int(..) makes one", NULL); } return cast(n, t); }
	if (islist(n->t) && islist(t) && n->t->elem->k == T_VOID) return n; merge(t, n->t, what); retry(); die("these do not go together", NULL);
}
static node *append(node *l, type *e, node *v) { v = fit(v, e, "an element"); return istext(e) ? lib("pl_addt", list_of(e), l, v, NULL, NULL) : isrec(e) ? lib("pl_addr", list_of(e), l, addr_of(v), NULL, NULL) : lib("pl_add", list_of(e), l, raw(v), NULL, NULL); }
static node *mine(node *n) { return n->op == N_CALL || n->op == N_COMMA ? n : lib("pl_lcopy", n->t, n, NULL, NULL, NULL); }	/* a list that nobody else has */
/* ---- variables ---- */
static struct var *look(struct var *v, name *n) { for (; v; v = v->next) if (v->nm == n) return v; return NULL; }
static struct var *bind(name *n)	/* a function works with a variable of the main program from here on */
{ struct fact *f = fact(n_main, n); struct var *v, *w; if (!f->t) return NULL; if (!f->shared) f->shared = 1, changed = 1; for (v = globals; v && v->nm != n; v = v->next) ; if (!v) { brief_ = 0; v = mem(sizeof *v); v->nm = n; v->f = f; v->t = known(f->t); v->s = global(NULL, v->t); reserve(v->s, 1); v->next = globals; globals = v; brief_ = 1; } w = tmp_(sizeof *w); *w = *v; w->next = vars; vars = w; return w; }
static struct var *var_(name *n, type *t)	/* t: gets a value of this type; without: is read */
{
	struct var *v = look(vars, n), **list = &vars; struct fact *f; name *sc = scope;
	if (!v && scope == n_main) v = look(globals, n);
	if (!v && scope != n_main && !t && (v = bind(n))) return v;	/* read before it is written: it belongs to the main program */
	if (!v) {
		f = fact(sc, n); if (!t && !f->t) return NULL;
		if (sc == n_main) brief_ = 0; v = sc == n_main ? mem(sizeof *v) : tmp_(sizeof *v); v->nm = n; v->f = f; if (t) learn(f, t); v->t = f->t ? known(f->t) : known(t); if (sc == n_main && f->shared) list = &globals; v->next = *list; *list = v;
		if (sc == n_main && (f->shared || scope != n_main)) { v->s = global(NULL, v->t); reserve(v->s, 1); } else v->s = hidden(v->t);
		brief_ = 1;
	} else if (t && !v->alias) learn(v->f, t);
	return v;
}
static node *value(struct var *v) { return v->alias ? deref(var(v->s)) : var(v->s); }
static node *put_in(struct var *v, node *n)
{
	if (v->par && islist(v->t)) { node *o; n = fit(n, v->t, v->nm->s_); if (!v->own) { v->f->set = 1; unsure = 1; return n; } o = cond(var(v->own), var(v->s), number(0, v->t)); return seq(assign(var(v->s), lib("pl_lown", v->t, o, mine(n), NULL, NULL)), assign(var(v->own), num1(1))); }	/* the list from outside stays as it is */
	if (v->alias) return assign(value(v), fit(n, v->t, v->nm->s_));
	n = fit(n, v->t, v->nm->s_); if (istext(v->t)) return assign(var(v->s), lib("pl_own", &t_text, var(v->s), n, NULL, NULL)); if (islist(v->t)) return assign(var(v->s), lib("pl_lown", v->t, var(v->s), mine(n), NULL, NULL));
	return assign(var(v->s), n);
}
/* ---- texts with {values} inside ---- */
struct fm { char *b; u32 n, room; node *first, **q; };
static void put(struct fm *f, const char *s, u32 n) { if (f->n + n + 1 > f->room) { u32 r = f->room ? f->room * 2 : 48; char *b; while (r < f->n + n + 1) r *= 2; b = tmp_(r); memcpy(b, f->b, f->n); f->b = b; f->room = r; } memcpy(f->b + f->n, s, n); f->n += n; }
static void show(struct fm *f, node *n, const char *spec, u32 sn)	/* spec: 5  05  .2f  <8  >8  x */
{
	int last = sn ? spec[sn - 1] : 0, has = letter(last); type *t = n->t; if (t->k == T_VOID) die("this gives nothing to print", NULL); if (isrec(t)) die("a record cannot be printed whole: print its fields", NULL);
	if (t->k == T_BOOL) n = cond(n, text("true", 4), text("false", 5)); else if (islist(t)) n = lib("pl_ltext", &t_text, n, NULL, NULL, NULL);
	put(f, "%", 1); if (sn && (*spec == '<' || *spec == '>')) { if (*spec == '<') put(f, "-", 1); spec++; sn--; } if (has && t->k != T_FLOAT && isint(t) && strchr("feg", last)) n = cast(n, &t_float), t = &t_float; if (has && t->k == T_FLOAT && !strchr("feg", last)) n = cast(n, &t_int), t = &t_int;
	put(f, spec, sn); if (!has) put(f, t->k == T_FLOAT ? "g" : isint(t) && t->k != T_BOOL ? "d" : "s", 1); else if (istext(t)) die("this form is not for texts", NULL);
	{ node *w = n; if (w->next || w->op == N_NUM) { w = tmp_(sizeof *w); *w = *n; w->next = NULL; } if (istext(w->t) && w->op != N_NUM && w->op != N_ADDR) { } *f->q = w; f->q = &w->next; }
}
static int escaped(const char **p) { int c = (u8)*(*p)++, v, i, d; if (c != '\\') return c; c = (u8)*(*p)++; switch (c) { case 'n': return 10; case 't': return 9; case 'r': return 13; case 'e': return 27; case '0': return 0; case 'a': return 7; case 'x': for (v = i = 0; i < 2; i++, (*p)++) { d = digit(**p) ? **p - '0' : (**p | 32) - 'a' + 10; if (d < 0 || d > 15) break; v = v * 16 + d; } return v; } return c; }
static int pieces(struct fm *f, const char *s, u32 n, int always)	/* 1 when there are values inside */
{
	const char *e = s + n; int any = 0; char c; while (s < e) {
		if (*s == '{' && s[1] == '{') { put(f, "{", 1); s += 2; continue; } if (*s == '}' && s[1] == '}') { put(f, "}", 1); s += 2; continue; }
		if (*s == '{') { struct lex keep = x; node *v; const char *sp; any = 1; x.p = s + 1; x.end = e; x.paren = 1; x.bol = 0; x.out = 0; x.tok = 0; next(); if (x.tok == '}') die("{} has nothing inside: {{ prints a bracket", NULL); v = expr(); sp = x.p; if (x.tok == ':') { s = sp; while (sp < e && *sp != '}') sp++; show(f, v, s, sp - s); s = sp + 1; } else if (x.tok == '}') show(f, v, "", 0), s = sp; else die("'}' is missing in this text", NULL); if (s > e) die("'}' is missing in this text", NULL); x = keep; line_ = x.line; continue; }
		c = escaped(&s); if (c == '%' && always >= 0) put(f, "%%", 2); else put(f, &c, 1);
	}
	return any;
}
static int plain(const char *s, u32 n) { const char *e = s + n; for (; s < e; s++) { if (*s == '\\') s++; else if (*s == '{') { if (s[1] != '{') return 0; s++; } } return 1; }
static node *formatted(struct fm *f, const char *fn, type *r)
{ node *a = text(f->b ? f->b : "", f->n); type *t = func_of(r); int i = 1; node *k; a = cast(a, &t_text); t->open = 1; if (a->op == N_NUM || a->next) a = mk(N_CAST, &t_text, a, NULL); a->next = f->first; for (k = f->first; k; k = k->next) i++; if (r != &t_void) temps = 1; return call(var(library(fn, t)), a, i); }
static node *words(void) { struct fm f = { 0 }; f.q = &f.first; for (;;) { if (plain(x.s, x.n) && !f.first) { struct lex k = x; next(); if (x.tok != L_TEXT) { pieces(&f, k.s, k.n, f.n && 0 ? 0 : -1); return cast(text(f.b ? f.b : "", f.n), &t_text); } x = k; } pieces(&f, x.s, x.n, 0); next(); if (x.tok != L_TEXT) break; } return formatted(&f, "pl_fmt", &t_text); }
/* ---- expressions ---- */
static void block(node ***q); static struct lex skip_block(void);
static node *once(node *n, node **first) { sym *s; if (n->op == N_NUM || (n->op == N_VAR && !n->s->glob)) return n; s = hidden(n->t); s->weight += 8; *first = *first ? seq(*first, assign(var(s), n)) : assign(var(s), n); return var(s); }
static node *element(node *l, node *i)	/* l[i], with the check */
{
	type *e = known(l->t)->elem, *c = e->k == T_BOOL ? &t_cell : e; node *first = NULL, *a, *ok; i = whole_(i); l = once(l, &first);
	/* below 0 it counts from the end; the check is two instructions while the index is right */
	if (i->op == N_NUM && i->v < 0) { node *k = binary(N_ADD, field(l, 8, &t_int), i); ok = mk(N_CHECK, &t_int, k, field(l, 8, &t_int)); } else ok = mk(N_CHECK, &t_int, i, field(l, 8, &t_int));
	ok->v = line_; a = binary(N_ADD, field(l, 16, ptr_to(c)), ok);
	if (first) a = seq(first, a); a = deref(a); a->t = e; return a;
}
static node *arguments(node **v, int max, const char *f) { int n = 0; while (x.tok != ')') { if (n == max) die("too many arguments for '@'", f); v[n++] = expr(); if (!skip(',')) break; } want(')'); return num1(n); }
/* name, function, result, arguments: i whole, f number, t text, l list, e element, n line; methods begin with the thing itself */
static const char builtin[] =
	"upper\0pl_upper\0tt\0lower\0pl_lower\0tt\0strip\0pl_strip\0tt\0find\0pl_find\0itt\0startswith\0pl_starts\0btt\0endswith\0pl_ends\0btt\0count\0pl_count\0itt\0replace\0pl_replace\0tttt\0isnumber\0pl_isnum\0bt\0join\0pl_join\0ttT\0\1\0"
	"chr\0pl_chr\0ti\0ord\0pl_ord\0it\0input\0pl_input\0tt?\0read\0pl_read\0tt\0write\0pl_write\0vtt\0append\0pl_append\0vtt\0exists\0pl_exists\0bt\0run\0pl_run\0it\0output\0pl_output\0tt\0fetch\0pl_fetch\0tt\0time\0pl_time\0tt\0arg\0pl_arg\0ti\0args\0pl_args\0i\0eof\0pl_eof\0b\0random\0pl_random\0iii\0"
	"button\0pl_button\0b\0temperature\0pl_temp\0f\0analog\0pl_analog\0fin\0pwm\0pl_pwm\0viifn\0servo\0pl_servo\0vifn\0millis\0millis\0i\0micros\0micros\0i\0"
	"sin\0sinf\0ff\0cos\0cosf\0ff\0tan\0tanf\0ff\0asin\0asinf\0ff\0acos\0acosf\0ff\0atan\0atanf\0ff\0atan2\0atan2f\0fff\0sqrt\0sqrtf\0ff\0exp\0expf\0ff\0log\0logf\0ff\0log10\0log10f\0ff\0log2\0log2f\0ff\0hypot\0hypotf\0fff\0\1\0";
static const char *entry(const char *n, int method) { const char *p = builtin; int part = 1; for (;;) { if (*p == 1) { if (!part || method) return NULL; part = 0; p += 2; continue; } if (part == method && !strcmp(p, n)) return p + strlen(p) + 1; p += strlen(p) + 1; p += strlen(p) + 1; p += strlen(p) + 1; } }
static type *sigtype(int c) { return c == 't' ? &t_text : c == 'i' ? &t_int : c == 'f' ? &t_float : c == 'b' ? &t_bool : &t_void; }
static node *builtin_call(const char *e, const char *nm, node *self)	/* after '(' */
{
	const char *sig = e + strlen(e) + 1, *s = sig + 1; node *v[5] = { 0 }; int n = 0, k; if (self) v[n++] = self;
	while (x.tok != ')') { if (n == 4) die("too many arguments for '@'", nm); v[n++] = expr(); if (!skip(',')) break; } want(')');
	for (k = 0; *s && *s != 'n'; s++) { if (*s == '?') continue; if (k >= n) { if (s[1] == '?') { v[k++] = cast(text("", 0), &t_text); n++; continue; } die("too few arguments for '@'", nm); } v[k] = *s == 'i' ? whole_(v[k]) : *s == 'f' ? cast(number_(v[k]), &t_float) : *s == 't' ? text_(v[k]) : v[k]; if (*s == 'T' && !(islist(v[k]->t) && istext(known(v[k]->t)->elem))) { retry(); die("this needs a list of texts", NULL); } k++; }
	if (k < n) die("too many arguments for '@'", nm); if (*s == 'n') v[k] = here(); { node *r = lib(e, sigtype(*sig), v[0], v[1], v[2], v[3]); if (*sig == 't') temps = 1; return r; }
}
static node *instance(struct def *d, node **v, int n)	/* calls a function of the program; makes it when these types are new */
{
	char key[200]; u32 k = 0; int i; struct inst *t; const char *s; name *nm; node *a = NULL, **q = &a; type *types[8];
	if (n > d->np) die("too many arguments for '@'", d->nm->s_);
	for (i = n; i < d->np; i++) { struct lex keep = x; if (!d->dflt[i].p) die("too few arguments for '@'", d->nm->s_); x = d->dflt[i]; v[i] = expr(); x = keep; line_ = x.line; }
	for (s = d->nm->s_; *s && k < 60; ) key[k++] = *s++; for (i = 0; i < d->np; i++) { type *y = known(v[i]->t); struct fact *f; if (y->k == T_VOID) die("this gives no value", NULL); if (any(y)) { unsure = 1; return number(0, &t_any); } if (isint(y)) y = y->k == T_BOOL ? &t_bool : &t_int; (void)f; types[i] = y; key[k++] = '.'; for (; islist(y); y = y->elem) key[k++] = 'l'; if (isrec(y)) { struct rec *r; for (r = recs; r->t != y; r = r->next) ; for (s = r->nm->s_; *s && k < 180; ) key[k++] = *s++; } else key[k++] = istext(y) ? 't' : y->k == T_FLOAT ? 'f' : y->k == T_BOOL ? 'b' : 'i'; }
	nm = intern(key, k); for (t = insts; t; t = t->next) if (t->nm == nm) break;
	if (!t) {
		struct lex keep = x; struct var *kv = vars, *p; struct inst *kc = cur; name *ks = scope; sym *kr = ret, *kl = swap_locals(NULL), *par = NULL, **pq = &par; void *since[2]; int kt = temps, kd = depth_, ku = nuser, out; node *body = NULL, **b = &body, *init = NULL, **iq = &init; type *ft;
		brief_ = 0; t = mem(sizeof *t); t->nm = nm; t->d = d; t->next = insts; insts = t; t->rf = fact(nm, n_ret); t->ret = t->rf->t ? known(t->rf->t) : NULL; vars = NULL; cur = t; scope = nm; temps = 0; depth_ = 0; nuser = 0;
		ft = func_of(t->ret ? t->ret : t->rf->set ? &t_int : &t_void); ft->open = 1; brief_ = 1; t->f = mem(sizeof *t->f); t->f->kind = K_FUNC; t->f->glob = 1; t->f->nm = d->nm; t->f->t = ft; trees_since(since, 0); out = nuser++; ret = t->ret ? hidden(t->ret) : NULL;
		for (i = 0; i < d->np; i++) {
			type *y = types[i]; int al = isrec(y); struct fact *f = fact(nm, d->par[i]); p = tmp_(sizeof *p); p->nm = d->par[i]; p->f = f; learn(f, y); p->t = al ? y : known(f->t); p->alias = al; p->par = 1; p->next = vars; vars = p;
			p->s = hidden(al ? ptr_to(y) : y); p->s->par = 1; *pq = p->s; pq = &p->s->par_next;
			if (p->t != y && !al) { sym *w = p->s; p->s = hidden(p->t); *iq = mk(S_EXPR, NULL, assign(var(p->s), cast(var(w), p->t)), NULL); iq = &(*iq)->next; }
			else if (islist(y) && f->set) { p->own = hidden(&t_int); *iq = mk(S_EXPR, NULL, assign(var(p->own), num1(0)), NULL); iq = &(*iq)->next; }
			else if (istext(y)) { *iq = mk(S_EXPR, NULL, assign(var(p->s), lib("pl_own", &t_text, num1(0), var(p->s), NULL, NULL)), NULL); iq = &(*iq)->next; }
		}
		x = d->body; block(&b);
		{ node *z = NULL, **zq = &z, *l = mk(S_LABEL, NULL, NULL, NULL); int np = d->np; struct var *w; (void)np; l->v = out; *b = l; b = &l->next;
		  for (w = vars; w; w = w->next) { int isp = 0; if (w->s->glob) continue; for (i = 0; i < d->np; i++) if (d->par[i] == w->nm) isp = 1; if (owned(w->t)) { if (!isp) { *zq = mk(S_EXPR, NULL, assign(var(w->s), number(0, w->t)), NULL); zq = &(*zq)->next; } if (!isp || istext(w->t) || w->own) { *b = mk(S_EXPR, NULL, lib(istext(w->t) ? "pl_own" : "pl_lown", &t_void, w->own ? cond(var(w->own), var(w->s), number(0, w->t)) : var(w->s), num1(0), NULL, NULL), NULL); b = &(*b)->next; } } else if (isrec(w->t) && !w->alias) { } else if (!isp) { *zq = mk(S_EXPR, NULL, assign(var(w->s), number(0, w->t)), NULL); zq = &(*zq)->next; } }
		  if (ret) { *zq = mk(S_EXPR, NULL, assign(var(ret), owned(ret->t) ? istext(ret->t) ? number(0, &t_text) : number(0, ret->t) : number(0, ret->t)), NULL); zq = &(*zq)->next; *b = mk(S_RET, NULL, var(ret), NULL); b = &(*b)->next; }
		  *iq = body; *zq = init ? init : body; t->f->t = func_of(t->ret ? t->ret : &t_void); function(t->f, par, z ? z : init ? init : body); }
		t->f->t = ft; t->done = 1; trees_since(since, 1); x = keep; line_ = x.line; vars = kv; cur = kc; scope = ks; ret = kr; swap_locals(kl); temps = kt; depth_ = kd; nuser = ku;
	}
	for (i = 0; i < d->np; i++) { node *w = isrec(types[i]) ? addr_of(v[i]) : istext(types[i]) ? v[i] : islist(types[i]) ? v[i] : cast(v[i], types[i]); if (w->next || w->op == N_NUM || w == *q) { node *c = tmp_(sizeof *c); *c = *w; c->next = NULL; w = c; } *q = w; q = &w->next; }
	{ type *ft; node *r; if (!t->rf->t && (t->rf->set || !t->done) && !settled) { unsure = 1; return number(0, &t_any); } ft = func_of(t->rf->t ? known(t->rf->t) : t->rf->set ? &t_int : &t_void); ft->open = 1; { type *k2 = t->f->t; t->f->t = ft; r = call(var(t->f), a, d->np); t->f->t = k2; } if (owned(ft->of)) temps = 1; return r; }
}
static node *guess(void);
static node *method(node *n)	/* after '.' */
{
	name *m = x.nm; const char *e; node *v[4]; type *t = n->t; int k; if (x.tok != L_NAME) die("a name is missing after the point", NULL); next();
	if (t == &t_any) { if (skip('(')) arguments(v, 4, m->s_); n = tmp_(sizeof *n); n->op = N_VAR; n->t = &t_any; n->s = hidden(&t_any); return n; }
	if (isrec(t)) return member(n, m);
	if (x.tok != '(') { retry(); die("'@' needs ( )", m->s_); } next();
	if (istext(t)) {
		if (!strcmp(m->s_, "split")) { node *s = x.tok == ')' ? cast(text("", 0), &t_text) : text_(expr()); want(')'); return lib("pl_split", list_of(&t_text), n, s, NULL, NULL); }
		if (!(e = entry(m->s_, 1))) die("texts have no '@'", m->s_); return builtin_call(e, m->s_, n);
	}
	if (islist(t)) {
		type *l = known(t), *el = l->elem; const char *s = m->s_;
		if (!strcmp(s, "append") || !strcmp(s, "add") || !strcmp(s, "insert")) { int ins = *s == 'i'; k = whole_(arguments(v, 1 + ins, s))->v; if (k != 1 + ins) die("too few arguments for '@'", s); { type *nt = list_of(v[ins]->t->k == T_BOOL || !isint(v[ins]->t) ? v[ins]->t : norm(v[ins]->t)); if (n->op == N_VAR || n->op == N_DEREF) { struct var *w; for (w = vars; w; w = w->next) if (w->s == n->s && n->op == N_VAR) learn(w->f, nt); for (w = globals; w; w = w->next) if (w->s == n->s && n->op == N_VAR) learn(w->f, nt); } if (t->elem->k == T_VOID || changed || any(t)) return num1(0); } if (!ins) { node *r = append(n, el, v[0]); return mk(N_CAST, &t_void, r, NULL); } if (isrec(el)) die("records can only be appended", NULL); return lib("pl_insert", &t_void, n, whole_(v[0]), raw(fit(v[1], el, "an element")), NULL); }
		k = arguments(v, 1, s)->v;
		if (!strcmp(s, "pop")) { node *r; if (isrec(el)) die("records: use l[-1] and remove(-1)", NULL); r = lib("pl_pop", el->k == T_FLOAT || el->k == T_BOOL ? &t_int : el, n, k ? whole_(v[0]) : num1(-1), here(), NULL); if (istext(el)) temps = 1; if (el->k == T_FLOAT) { r = mk(N_CAST, &t_float, r, NULL); r->v = 1; } if (el->k == T_BOOL) r = cast(r, &t_bool); return r; }
		if (!strcmp(s, "remove") && k) return lib("pl_del", &t_void, n, whole_(v[0]), here(), NULL); if (!strcmp(s, "clear") && !k) return lib("pl_clear", &t_void, n, NULL, NULL, NULL);
		if (!strcmp(s, "sort") && !k) { if (isrec(el)) die("records cannot be sorted", NULL); return lib("pl_sort", &t_void, n, NULL, NULL, NULL); } if (!strcmp(s, "reverse") && !k) { if (isrec(el)) die("records cannot be reversed", NULL); return lib("pl_reverse", &t_void, n, NULL, NULL, NULL); } if (!strcmp(s, "index") && k) return lib("pl_index", &t_int, n, raw(fit(v[0], el, "an element")), NULL, NULL);
		die("lists have no '@'", s);
	}
	retry(); die("numbers have no '@'", m->s_);
}
static node *common(node **v, int n, int max, node *(*f)(node *, node *, int)) { int i; node *r = v[0]; for (i = 1; i < n; i++) r = f(r, v[i], max); return r; }
static node *larger(node *a, node *b, int max) { node *first = NULL; a = once(number_(a), &first); b = once(number_(b), &first); a = cond(binary(max ? N_GT : N_LT, a, b), a, b); return first ? seq(first, a) : a; }
static node *special(name *nm)	/* functions that look at the type; NULL: another one */
{
	const char *s = nm->s_; node *v[6], *a; int n; static const char list[] = " len int float str bool abs min max sum round floor ceil sorted list ";
	if (!among(list, s)) return NULL;
	next(); n = arguments(v, 6, s)->v; if (!n) die("too few arguments for '@'", s); a = v[0]; if (n > 1 && strcmp(s, "min") && strcmp(s, "max") && strcmp(s, "list") && strcmp(s, "round")) die("too many arguments for '@'", s);
	if (!strcmp(s, "len")) { if (istext(a->t)) return lib("pl_len", &t_int, a, NULL, NULL, NULL); if (!islist(a->t)) { retry(); die("len needs a text or a list", NULL); } return field(a, 8, &t_int); }
	if (!strcmp(s, "int")) return istext(a->t) ? lib("pl_int", &t_int, a, here(), NULL, NULL) : cast(number_(a), &t_int); if (!strcmp(s, "float")) return istext(a->t) ? lib("pl_float", &t_float, a, here(), NULL, NULL) : cast(number_(a), &t_float); if (!strcmp(s, "bool")) return cast(yes(a), &t_bool);
	if (!strcmp(s, "str")) { struct fm f = { 0 }; if (istext(a->t)) return a; f.q = &f.first; show(&f, a, "", 0); return formatted(&f, "pl_fmt", &t_text); }
	if (!strcmp(s, "abs")) { node *f = NULL; number_(a); if (a->t->k == T_FLOAT) return lib("fabsf", &t_float, a, NULL, NULL, NULL); a = once(whole_(a), &f); a = cond(binary(N_LT, a, num1(0)), mk(N_NEG, &t_int, a, NULL), a); return f ? seq(f, a) : a; }
	if (!strcmp(s, "min") || !strcmp(s, "max")) { int mx = s[1] == 'a'; if (n == 1) { type *e = known(a->t)->elem; node *r; if (!e || isrec(e)) { retry(); die("this needs numbers or a list", NULL); } r = lib("pl_best", e->k == T_FLOAT ? &t_int : e, a, num1(mx), here(), NULL); if (e->k == T_FLOAT) r = mk(N_CAST, &t_float, r, NULL), r->v = 1; return r; } return common(v, n, mx, larger); }
	if (!strcmp(s, "sum")) { type *e = known(a->t)->elem; if (!e || !num_(e)) { retry(); die("sum needs a list of numbers", NULL); } return lib(e->k == T_FLOAT ? "pl_fsum" : "pl_sum", e->k == T_FLOAT ? &t_float : &t_int, a, NULL, NULL, NULL); }
	if (!strcmp(s, "round") && n == 2) { node *p = lib("powf", &t_float, real(10), cast(whole_(v[1]), &t_float), NULL, NULL), *f = NULL; p = once(p, &f); p = binary(N_DIV, lib("roundf", &t_float, binary(N_MUL, cast(number_(a), &t_float), p), NULL, NULL, NULL), p); return f ? seq(f, p) : p; }
	if (!strcmp(s, "round") || !strcmp(s, "floor") || !strcmp(s, "ceil")) { number_(a); if (a->t->k != T_FLOAT) return a; return cast(lib(*s == 'r' ? "roundf" : *s == 'f' ? "floorf" : "ceilf", &t_float, a, NULL, NULL, NULL), &t_int); }
	if (!strcmp(s, "sorted")) { sym *h; type *l = known(a->t); if (!islist(l) || isrec(l->elem)) { retry(); die("sorted needs a list", NULL); } h = hidden(l); temps = 1; return seq(seq(assign(var(h), lib("pl_lkeep", l, mine(a), NULL, NULL, NULL)), lib("pl_sort", &t_void, var(h), NULL, NULL, NULL)), var(h)); }
	if (n != 2) die("list(count, value) makes a list", NULL); { type *e = v[1]->t; if (!num_(e)) { retry(); die("list(count, value) is for numbers", NULL); } if (e->k != T_FLOAT && e->k != T_BOOL) e = &t_int; return lib("pl_fill", list_of(e), num1(kind(e)), raw(v[1]), whole_(a), NULL); }
}
static type *hint;	/* what the list that is being written is for */
static node *literal(void)	/* after '[' */
{
	node *v[128], *l; int n = 0, i; type *e = hint && islist(hint) ? hint->elem : NULL; hint = NULL; if (e && e->k == T_VOID) e = NULL;
	while (x.tok != ']') { if (n == 128) die("at most 128 elements here: append the others", NULL); v[n] = expr(); if (v[n]->t->k == T_VOID) die("this gives no value", NULL); e = merge(e, norm(v[n]->t), "a list element"); n++; if (!skip(',')) break; } want(']');
	if (!e) e = &t_void; l = lib("pl_list", list_of(e), num1(kind(e->k == T_VOID ? &t_int : e)), NULL, NULL, NULL); for (i = 0; i < n; i++) l = append(l, e, v[i]); return l;
}
static node *primary(void)
{
	node *n; int k;
	switch (x.tok) {
	case L_INT: n = num1(x.v); next(); return n; case L_REAL: n = real(x.f); next(); return n; case L_TEXT: return words();
	case '(': { type *h = hint; hint = NULL; next(); n = expr(); want(')'); hint = h; return n; } case '[': next(); return literal();
	}
	if (x.tok != L_NAME) die(x.tok == L_NL ? "something is missing at the end of this line" : x.tok == L_IN ? "this line stands too far to the right" : "this is not expected here", NULL);
	{
		name *nm = x.nm; struct var *v = var_(nm, NULL); struct def *d; struct rec *r; const char *s = nm->s_, *e; if (v) { next(); if (x.tok == '(') die("'@' is a variable, not a function", s); return value(v); }
		if (!strcmp(s, "true") || !strcmp(s, "True") || !strcmp(s, "false") || !strcmp(s, "False")) { next(); return number((*s | 32) == 't', &t_bool); }
		if (!strcmp(s, "pi")) { next(); return real(3.14159265f); }
		if (!strcmp(s, "pin")) { next(); n = primary(); return cast(lib("pl_level", &t_int, whole_(n), here(), NULL, NULL), &t_int); }
		next();
		if (x.tok != '(') { if ((e = entry(s, 0)) && !e[strlen(e) + 2]) { node *q = lib(e, sigtype(e[strlen(e) + 1]), NULL, NULL, NULL, NULL); return q; } retry(); if (e || !strcmp(s, "len")) die("'@' needs ( )", s); die("'@' is not known here", s); }
		for (r = recs; r; r = r->next) if (r->nm == nm) { next(); want(')'); return var(r->zero); }
		for (d = defs; d; d = d->next) if (d->nm == nm) { node *a[8]; next(); k = arguments(a, 8, s)->v; return instance(d, a, k); }
		if ((n = special(nm))) return n; if ((e = entry(s, 0))) { next(); return builtin_call(e, s, NULL); }
		die("there is no function '@'", s);
	}
}
static node *postfix(void)
{
	node *n = primary();
	for (;;) {
		if (skip('.')) n = method(n);
		else if (x.tok == '[') {
			node *a = NULL, *b = NULL; next(); if (x.tok != ':') a = expr();
			if (skip(':')) { if (x.tok != ']') b = expr(); want(']'); if (n->t == &t_any) continue; if (!istext(n->t)) { retry(); die("only texts can be cut with [a:b]", NULL); } n = lib("pl_sub", &t_text, n, a ? whole_(a) : num1(0), b ? whole_(b) : num1(0x7fffffff), NULL); continue; }
			want(']'); if (n->t == &t_any) n = var(hidden(&t_any)); else if (istext(n->t)) n = lib("pl_char", &t_text, n, whole_(a), here(), NULL); else if (islist(n->t)) n = element(n, a); else { retry(); die("only texts and lists have elements", NULL); }
		} else return n;
	}
}
static node *unary(void)
{
	node *n, *p; if (skip('-')) { n = number_(unary()); if (n->t->k == T_BOOL) n = cast(n, &t_int); return n->op == N_NUM ? number(n->t->k == T_FLOAT ? n->v ^ (int)0x80000000 : -(u32)n->v, n->t) : mk(N_NEG, n->t, n, NULL); } if (skip('+')) return number_(unary()); if (skip('~')) { n = whole_(unary()); return n->op == N_NUM ? num1(~n->v) : mk(N_COM, &t_int, n, NULL); }
	n = postfix(); if (skip(L_POW)) { p = number_(unary()); number_(n); if (isint(n->t) && isint(p->t)) return lib("pl_ipow", &t_int, whole_(n), whole_(p), NULL, NULL); return lib("powf", &t_float, cast(n, &t_float), cast(p, &t_float), NULL, NULL); } return n;
}
static node *guess(void) { return number(0, &t_any); }
static node *nozero(node *n) { node *c; if (n->op == N_NUM && n->v << 1) return n; c = mk(N_NOZERO, n->t, n, NULL); c->v = line_; return c; }
static node *operate(int op, node *a, node *b)
{
	if (a->t == &t_any || b->t == &t_any) return guess();
	if (op == N_ADD && istext(a->t) && istext(b->t)) return lib("pl_cat", &t_text, a, b, NULL, NULL); if (op == N_ADD && (istext(a->t) || istext(b->t))) { retry(); die("a text and a number: use \"{x}\" or str(x)", NULL); } if (op == N_MUL && istext(a->t)) return lib("pl_times", &t_text, a, whole_(b), NULL, NULL);
	number_(a); number_(b); if (op == N_DIV) { if (b->op == N_NUM && b->v) return binary(N_DIV, cast(a, &t_float), cast(b, &t_float)); return binary(N_DIV, cast(a, &t_float), nozero(cast(b, &t_float))); }
	if (op == N_MOD || !op) { int fl = a->t->k == T_FLOAT || b->t->k == T_FLOAT; if (fl) { node *r; if (op) return lib("pl_fmod", &t_float, cast(a, &t_float), cast(b, &t_float), here(), NULL); r = binary(N_DIV, cast(a, &t_float), nozero(cast(b, &t_float))); return lib("floorf", &t_float, r, NULL, NULL, NULL); }
		a = whole_(a); b = whole_(b); if (b->op == N_NUM && b->v > 0 && !(b->v & (b->v - 1))) { int k = 0; while (1 << k < b->v) k++; return op ? binary(N_AND, a, num1(b->v - 1)) : binary(N_SHR, a, num1(k)); }
		if (b->op == N_NUM && b->v > 0) {	/* rounding down: the bits of a number below 0 are turned before and after */
			node *f = NULL, *q, *g; a = once(a, &f); g = once(binary(N_SHR, a, num1(31)), &f); q = binary(N_XOR, binary(N_DIV, binary(N_XOR, a, g), b), g); if (op) q = binary(N_SUB, a, binary(N_MUL, q, b)); return f ? seq(f, q) : q; }
		return lib(op ? "pl_imod" : "pl_idiv", &t_int, a, b, here(), NULL); }
	return binary(op, a, b);
}
static int rank(int *op) { switch (x.tok) { case '*': *op = N_MUL; return 6; case '/': *op = N_DIV; return 6; case L_IDIV: *op = 0; return 6; case '%': *op = N_MOD; return 6; case '+': *op = N_ADD; return 5; case '-': *op = N_SUB; return 5; case L_SHL: *op = N_SHL; return 4; case L_SHR: *op = N_SHR; return 4; case '&': *op = N_AND; return 3; case '^': *op = N_XOR; return 2; case '|': *op = N_OR; return 1; } return 0; }
static node *climb(int min) { node *a = unary(), *b; int op, r; while ((r = rank(&op)) >= min && r) { next(); b = climb(r + 1); a = operate(op, a, b); } return a; }
static node *relation(node *a, int op, node *b) { if (any(a->t) || any(b->t)) return num1(1); if (istext(a->t) != istext(b->t) || islist(a->t) || islist(b->t) || isrec(a->t) || isrec(b->t)) { retry(); die("these two cannot be compared", NULL); } if (istext(a->t)) return binary(op, lib("pl_cmp", &t_int, a, b, NULL, NULL), num1(0)); return binary(op, a, b); }
static node *compared(void)
{
	node *a = climb(1), *b, *r = NULL, *q; int op, not = 0;
	for (;;) {
		op = x.tok == L_EQ ? N_EQ : x.tok == L_NE ? N_NE : x.tok == '<' ? N_LT : x.tok == '>' ? N_GT : x.tok == L_LE ? N_LE : x.tok == L_GE ? N_GE : 0;
		if (!op && !r) { if (isword("not")) { struct lex k = x; next(); if (!isword("in")) { x = k; return a; } not = 1; } if (word("in")) { b = climb(1); if (istext(b->t)) q = lib("pl_has", &t_int, b, text_(a), NULL, NULL); else if (islist(b->t)) q = lib("pl_in", &t_int, b, raw(fit(a, known(b->t)->elem, "an element")), NULL, NULL); else { retry(); die("'in' needs a text or a list", NULL); } q = truth(q); return cast(not ? mk(N_NOT, &t_int, q, NULL) : q, &t_bool); } }
		if (!op) return r ? cast(r, &t_bool) : a;
		next(); b = climb(1); { node *f = NULL; if ((x.tok == '<' || x.tok == '>' || x.tok == L_LE || x.tok == L_GE) && !istext(b->t)) b = once(b, &f); q = relation(a, op, b); if (f) q = seq(f, q); } r = r ? binary(N_LAND, r, q) : q; a = b;
	}
}
static node *negation(void) { node *n; if (word("not")) { n = yes(negation()); return cast(n->op == N_NUM ? num1(!n->v) : mk(N_NOT, &t_int, n, NULL), &t_bool); } return compared(); }
static node *both(void) { node *n = negation(); while (word("and")) n = cast(binary(N_LAND, yes(n), yes(negation())), &t_bool); return n; }
static node *either(void) { node *n = both(); while (word("or")) n = cast(binary(N_LOR, yes(n), yes(both())), &t_bool); return n; }
static node *ternary(void) { node *n = either(), *c, *b; if (!isword("if")) return n; next(); c = yes(either()); if (!word("else")) die("'else' is missing here", NULL); b = expr(); if (any(n->t) || any(b->t)) return any(n->t) ? b : n; if (num_(n->t) != num_(b->t) || (!num_(n->t) && n->t != b->t)) { retry(); die("both sides of 'if .. else' have to be of the same kind", NULL); } { node *r = cond(c, n, b); if (!num_(n->t)) r = cast(r, n->t); else if (n->t->k == T_BOOL && b->t->k == T_BOOL) r = cast(r, &t_bool); return r; } }
static int nest; static node *expr(void) { node *n; if (++nest > 40) die("this is too deep", NULL); n = ternary(); nest--; return n; }
/* ---- statements ---- */
static node *stm(node *e) { return mk(S_EXPR, NULL, e, NULL); }
static node *clean(node *c)	/* a condition whose texts go away at once */
{ sym *m, *v; if (!temps) return c; temps = 0; m = hidden(&t_mark); v = hidden(&t_int); return seq(assign(var(m), lib("pl_mark", &t_mark, NULL, NULL, NULL, NULL)), seq(assign(var(v), c), seq(lib("pl_release", &t_void, var(m), NULL, NULL, NULL), var(v)))); }
static node *condition(void) { node *c; int k = temps; temps = 0; c = clean(yes(expr())); temps = k; return c; }
static node *duration(void) { node *n = number_(expr()); int m = 1000; if (isword("ms")) m = 1, next(); else if (isword("s") || isword("seconds") || isword("second")) next(); else if (isword("min") || isword("minutes")) m = 60000, next(); else if (isword("h") || isword("hours")) m = 3600000, next(); return m == 1 ? cast(n, &t_int) : cast(binary(N_MUL, n, n->t->k == T_FLOAT ? real(m) : num1(m)), &t_int); }
static node *body(void) { node *n = NULL, **q = &n; want(':'); block(&q); return mk(S_BLOCK, NULL, n, NULL); }
static void block(node ***q);
static void line(node ***q);
static void block(node ***q) { if (x.tok != L_NL) { line(q); return; } next(); if (x.tok != L_IN) die("the lines of this block have to stand further to the right", NULL); next(); while (x.tok != L_OUT && x.tok != L_EOF) line(q); if (x.tok == L_OUT) next(); }
static struct lex skip_block(void) { struct lex b = x; int d = 0; if (x.tok != L_NL) { while (x.tok != L_NL && x.tok != L_EOF) next(); next(); return b; } next(); if (x.tok != L_IN) die("the lines of this block have to stand further to the right", NULL); do { if (x.tok == L_IN) d++; if (x.tok == L_OUT) d--; if (x.tok == L_EOF) break; next(); } while (d); return b; }
static void emit(node ***q, node *n) { if (!n) return; **q = n; while (n->next) n = n->next; *q = &n->next; }
static void hardware(node ***q, node *p) { int how = word("on") ? 1 : word("off") ? 0 : word("toggle") ? 2 : word("pullup") ? 3 : word("pulldown") ? 4 : -1; node *v; if (how < 0) { if (!skip('=')) die("on, off, toggle or = is missing here", NULL); v = yes(expr()); } else v = num1(how); emit(q, stm(p ? lib("pl_pin", &t_void, p, v, here(), NULL) : lib("pl_led", &t_void, v, NULL, NULL, NULL))); }
static void print_(node ***q)
{
	struct fm f = { 0 }; int br = x.tok == '(', first = 1; f.q = &f.first;
	if (br) { struct lex k = x; int d = 0; do { if (x.tok == '(') d++; if (x.tok == ')') d--; next(); } while (d && x.tok != L_EOF && x.tok != L_NL); br = x.tok == L_NL || x.tok == L_EOF; x = k; if (br) next(); }
	while (x.tok != L_NL && x.tok != L_EOF && !(br && x.tok == ')')) {
		if (isword("end") && follows() == '=') { next(); next(); if (x.tok != L_TEXT) die("end needs a text", NULL); pieces(&f, x.s, x.n, 1); next(); first = -1; break; }
		if (!first) put(&f, " ", 1); first = 0;
		if (x.tok == L_TEXT) { struct lex k = x; struct fm g = f; int kt = temps; node **kq = f.q; next(); if (x.tok == ',' || x.tok == L_NL || x.tok == L_EOF || x.tok == ')') { struct lex after = x; x = k; pieces(&f, k.s, k.n, 1); x = after; if (!skip(',')) break; continue; } x = k; f = g; f.q = kq == &g.first ? &f.first : kq; temps = kt; }
		show(&f, expr(), "", 0); if (!skip(',')) break;
	}
	if (br) want(')'); if (first >= 0) put(&f, "\n", 1); emit(q, stm(formatted(&f, "printf", &t_int)));
}
static void give(node ***q, name *nm, node *v)	/* nm = v */
{ struct var *w; type *t = v->t; if (t->k == T_VOID) die("this gives no value", NULL); t = norm(t); w = var_(nm, t); emit(q, stm(put_in(w, v))); }
static node *place(void) { node *n = postfix(); if (n->op != N_VAR && n->op != N_DEREF) die("this cannot be given a value", NULL); return n; }
static void into(node ***q, node *l, node *v)	/* l is an element or a field */
{ if (istext(l->t)) { node *f = NULL, *a = once(addr_of(l), &f); if (f) emit(q, stm(f)); l = deref(a); l->t = &t_text; emit(q, stm(assign(l, lib("pl_own", &t_text, l, fit(v, &t_text, "this"), NULL, NULL)))); } else emit(q, stm(assign(l, fit(v, l->t, "this")))); }
static void loop(node ***q)	/* for */
{
	name *nm = x.nm; node *c, *b, *step, *n; if (x.tok != L_NAME) die("a name is missing after for", NULL); next(); if (!word("in")) die("'in' is missing here", NULL);
	if (isword("range") && follows() == '(') {
		node *v[3], *from, *to, *by; int k; sym *e, *i; struct var *w; next(); next(); k = arguments(v, 3, "range")->v; if (!k) die("range needs a number", NULL); from = k > 1 ? whole_(v[0]) : num1(0); to = whole_(v[k > 1]); by = k > 2 ? whole_(v[2]) : num1(1); if (by->op != N_NUM || !by->v) die("the step has to be a plain number, not 0", NULL);
		w = var_(nm, &t_int); e = hidden(&t_int); i = w->t->k == T_FLOAT ? hidden(&t_int) : w->s; if (w->alias) die("'@' is a record", nm->s_); emit(q, stm(assign(var(i), from))); if (to->op != N_NUM) emit(q, stm(assign(var(e), to)));
		depth_++; c = binary(by->v > 0 ? N_LT : N_GT, var(i), to->op == N_NUM ? to : var(e)); b = body(); if (i != w->s) { n = stm(assign(var(w->s), cast(var(i), &t_float))); n->next = b; b = mk(S_BLOCK, NULL, n, NULL); } step = stm(assign(var(i), binary(N_ADD, var(i), by))); depth_--; n = mk(S_LOOP, NULL, b, step); n->c = c; emit(q, n); return;
	}
	{ node *l = expr(); sym *h, *k = hidden(&t_int), *m = NULL; type *t = known(l->t); struct var *w; node *first = NULL, **fq = &first, *g; if (!istext(t) && !islist(t)) { retry(); die("for needs range(..), a list or a text", NULL); }
	  if (temps) { m = hidden(&t_mark); emit(q, stm(assign(var(m), lib("pl_mark", &t_mark, NULL, NULL, NULL, NULL)))); } temps = 0; h = hidden(t); emit(q, stm(assign(var(h), l))); emit(q, stm(assign(var(k), num1(0))));
	  if (islist(t) && isrec(t->elem)) { w = look(vars, nm); if (!w || !w->alias) { w = tmp_(sizeof *w); w->nm = nm; w->t = t->elem; w->alias = 1; w->s = hidden(ptr_to(t->elem)); w->f = fact(scope, nm); learn(w->f, w->t); w->next = vars; vars = w; } } else w = var_(nm, istext(t) ? &t_text : t->elem);
	  depth_++; c = binary(N_LT, var(k), istext(t) ? lib("pl_len", &t_int, var(h), NULL, NULL, NULL) : field(var(h), 8, &t_int)); g = binary(N_ADD, field(var(h), 16, ptr_to(istext(t) ? &t_int : t->elem->k == T_BOOL ? &t_cell : t->elem)), var(k));
	  if (w->alias) emit(&fq, stm(assign(var(w->s), g))); else if (istext(t)) { emit(&fq, stm(put_in(w, lib("pl_char", &t_text, var(h), var(k), num1(0), NULL)))); temps = 0; } else { node *e = deref(g); e->t = t->elem; emit(&fq, stm(put_in(w, e))); temps = 0; }
	  emit(&fq, body()); step = stm(assign(var(k), binary(N_ADD, var(k), num1(1)))); depth_--; n = mk(S_LOOP, NULL, mk(S_BLOCK, NULL, first, NULL), step); n->c = c; emit(q, n); if (m) emit(q, stm(lib("pl_release", &t_void, var(m), NULL, NULL, NULL))); }
}
static void simple(node ***q)
{
	int nx = follows();
	if (x.tok == L_NAME && nx != '=' && nx != '.' && nx != '[' && nx != ',') {
		if (isword("print")) { next(); print_(q); return; } if (isword("led") && nx != '(') { next(); hardware(q, NULL); return; }
		if (isword("wait")) { next(); emit(q, stm(lib("pl_wait", &t_void, duration(), NULL, NULL, NULL))); return; }
		if (isword("stop")) { next(); emit(q, stm(lib("exit", &t_void, x.tok == L_NL ? num1(0) : whole_(expr()), NULL, NULL, NULL))); return; }
		if (isword("pin")) { node *p; next(); p = whole_(climb(1)); hardware(q, p); return; }
	}
	if (word("led") && x.tok == '=') { hardware(q, NULL); return; }
	if (word("global")) { do { name *n = x.nm; if (x.tok != L_NAME) die("a name is missing here", NULL); next(); if (!cur) continue; if (!look(vars, n) && !bind(n)) { retry(); die("the main program has no '@'", n->s_); } } while (skip(',')); return; }
	if (word("pass")) return; if (word("break")) { emit(q, mk(S_BREAK, NULL, NULL, NULL)); return; } if (word("continue")) { emit(q, mk(S_CONT, NULL, NULL, NULL)); return; }
	if (word("return")) {
		node *g = mk(S_GOTO, NULL, NULL, NULL), *v; if (!cur) die("return outside of a function", NULL); if (x.tok != L_NL && x.tok != L_EOF) { v = expr(); if (v->t->k == T_VOID) die("this gives no value", NULL); if (isrec(v->t)) die("a record cannot be a result: put it in a list", NULL); if (!cur->rf->set) cur->rf->set = 1, changed = 1; learn(cur->rf, norm(v->t)); if (ret && !changed) { v = fit(v, ret->t, "the result"); emit(q, stm(assign(var(ret), istext(ret->t) ? lib("pl_keep", &t_text, v, NULL, NULL, NULL) : islist(ret->t) ? lib("pl_lkeep", ret->t, mine(v), NULL, NULL, NULL) : v))); } }
		temps = 0; g->v = 0; emit(q, g); return;
	}
	if (x.tok == L_NAME && (nx == '=' || nx == ',')) {	/* a = .., a, b = .. */
		struct lex k = x; name *nm = x.nm; next(); if (x.tok == '=') { struct fact *f; next(); f = fact(scope, nm); hint = f->t; { node *v = expr(); hint = NULL; if (x.tok == ',') die("one value for one name", NULL); give(q, nm, v); } return; } x = k;
	}
	{
		struct lex start = x; int n = 1; while (x.tok != L_NL && x.tok != L_EOF && x.tok != '=') { if (x.tok == ',' && !x.paren) n++; next(); }
		if (n > 1 && x.tok == '=') {	/* all values first */
			node *v[8]; sym *h[8]; int i; if (n > 8) die("at most 8 at once", NULL); next(); for (i = 0; i < n; i++) { v[i] = expr(); if (v[i]->t->k == T_VOID || isrec(v[i]->t)) die("this gives no value", NULL); h[i] = hidden(known(norm(v[i]->t))); emit(q, stm(assign(var(h[i]), istext(h[i]->t) ? lib("pl_keep", &t_text, v[i], NULL, NULL, NULL) : islist(h[i]->t) ? lib("pl_lkeep", h[i]->t, mine(v[i]), NULL, NULL, NULL) : cast(v[i], h[i]->t)))); if (i < n - 1) want(','); }
			{ struct lex end = x; x = start; for (i = 0; i < n; i++) { int f = follows(); if (x.tok == L_NAME && (f == ',' || f == '=')) { name *nm = x.nm; next(); give(q, nm, var(h[i])); } else into(q, place(), var(h[i])); if (i < n - 1) want(','); } x = end; line_ = x.line; } return;
		}
		x = start; line_ = x.line;
	}
	{
		name *nm = x.nm; int simple_ = 0; node *l, *v; if (x.tok == L_NAME) { struct lex k = x; next(); simple_ = x.tok == L_SET; x = k; }
		if (simple_) { struct var *w; int op; node *a; if (!(w = var_(nm, NULL))) { retry(); die("'@' has no value yet", nm->s_); } next(); op = x.op; next(); a = value(w); if (op == N_ADD && islist(w->t)) { v = expr(); if (!islist(v->t)) die("a list is needed here", NULL); die("use append for lists", NULL); } v = operate(op, a, expr()); learn(w->f, norm(v->t)); emit(q, stm(put_in(w, v))); return; }
		l = expr(); if (skip('=')) { if (l->op != N_VAR && l->op != N_DEREF) die("this cannot be given a value", NULL); hint = l->t; v = expr(); hint = NULL; if (islist(l->t)) die("a list inside a list cannot be replaced", NULL); into(q, l, v); if (n_main && isint(l->t) && v->t->k == T_FLOAT) { } return; }
		if (x.tok == L_SET) { int op = x.op; node *f = NULL, *a; next(); if (l->op != N_VAR && l->op != N_DEREF) die("this cannot be given a value", NULL); a = once(addr_of(l), &f); if (f) emit(q, stm(f)); { type *lt = l->t; l = deref(a); l->t = lt; } into(q, l, operate(op, l, expr())); return; }
		if (l->op != N_CALL && !(l->op == N_CAST && l->t->k == T_VOID) && l->op != N_NUM && l->op != N_COMMA && l->op != N_CAST) die("this line does nothing", NULL); emit(q, stm(l));
	}
}
static void event(node *n) { emit(&eq, n); nevent++; }
static void compound(node ***q)
{
	node *c, *n; if (word("if")) { node **t; c = condition(); n = mk(S_IF, NULL, body(), NULL); n->c = c; emit(q, n); t = &n->b; while (word("elif")) { node *m; c = condition(); m = mk(S_IF, NULL, body(), NULL); m->c = c; *t = m; t = &m->b; } if (word("else")) *t = body(); return; }
	if (word("while")) { depth_++; c = condition(); n = mk(S_LOOP, NULL, body(), NULL); depth_--; n->c = c; emit(q, n); return; } if (word("forever")) { depth_++; n = mk(S_LOOP, NULL, body(), NULL); depth_--; emit(q, n); return; }
	if (word("for")) { loop(q); return; }
	if (word("repeat")) { sym *k = hidden(&t_int); node *s; emit(q, stm(assign(var(k), whole_(expr())))); depth_++; c = binary(N_GT, var(k), num1(0)); s = stm(assign(var(k), binary(N_ADD, var(k), num1(-1)))); n = mk(S_LOOP, NULL, body(), s); depth_--; n->c = c; emit(q, n); return; }
}
static void line(node ***q)
{
	int nx = follows(), at = x.line; node *n = NULL, **p = &n; temps = 0; nest = 0; hint = NULL;
	if (x.tok == L_IN) die("this line stands too far to the right", NULL);
	if (x.tok == L_NAME && nx != '=' && nx != '.') {
		static const char kw[] = " if while forever for repeat elif else def record every when "; const char *s = x.nm->s_;
		if (among(kw, s) && !look(vars, x.nm)) {
			if (!strcmp(s, "elif") || !strcmp(s, "else")) die("'@' has no if above it", s); if (!strcmp(s, "def") || !strcmp(s, "record")) die("'@' is only possible at the left edge", s);
			if (!strcmp(s, "every") || !strcmp(s, "when")) {
				sym *g; node *c, *b; int ev = *s == 'e'; if (scope != n_main || q != (void *)eq + 0) if (scope != n_main) die("'@' is only possible outside of functions", s); next();
				if (ev) { g = global(NULL, array_of(&t_int, 2)); reserve(g, 1); c = truth(lib("pl_due", &t_int, addr_of(var(g)), duration(), NULL, NULL)); } else { g = global(NULL, &t_int); reserve(g, 1); c = condition(); { sym *v = hidden(&t_int); c = seq(assign(var(v), c), seq(assign(var(v), binary(N_ADD, binary(N_SHL, var(g), num1(1)), var(v))), seq(assign(var(g), binary(N_AND, var(v), num1(1))), binary(N_EQ, var(v), num1(1))))); } nwhen++; }
				depth_++; b = body(); depth_--; n = mk(S_IF, NULL, b, NULL); n->c = c; event(n); return;
			}
			compound(&p); emit(q, n); return;
		}
	}
	simple(&p); newline();
	if (n && temps) { sym *m = hidden(&t_mark); node *a = stm(assign(var(m), lib("pl_mark", &t_mark, NULL, NULL, NULL, NULL))), *z = stm(lib("pl_release", &t_void, var(m), NULL, NULL, NULL)); a->line = z->line = at; emit(q, a); emit(q, n); emit(q, z); } else emit(q, n);
	temps = 0;
}
static void definition(void)
{
	struct def *d = tmp_(sizeof *d), *o; next(); if (x.tok != L_NAME) die("a function needs a name", NULL); d->nm = x.nm; d->line = x.line; for (o = defs; o; o = o->next) if (o->nm == d->nm) die("there are two functions '@'", d->nm->s_); next(); want('(');
	while (x.tok != ')') { if (d->np == 8) die("at most 8 parameters", NULL); if (x.tok != L_NAME) die("a name is missing here", NULL); d->par[d->np] = x.nm; next(); if (skip('=')) { d->dflt[d->np] = x; { int k = 0; while (!((x.tok == ',' || x.tok == ')') && !k)) { if (x.tok == '(' || x.tok == '[') k++; if (x.tok == ')' || x.tok == ']') k--; if (x.tok == L_EOF) die("')' is missing here", NULL); next(); } } } d->np++; if (!skip(',')) break; }
	want(')'); want(':'); d->body = skip_block(); d->next = defs; defs = d;
}
static void record(void)
{
	struct rec *r = tmp_(sizeof *r); type *t; sym **q; u32 o = 0; u8 init[128]; memset(init, 0, sizeof init); next(); if (x.tok != L_NAME) die("a record needs a name", NULL); r->nm = x.nm; next(); want(':'); if (x.tok != L_NL) die("the fields follow on the next lines", NULL); next(); if (x.tok != L_IN) die("the fields have to stand further to the right", NULL); next();
	{ struct fact *f = fact(r->nm, n_ret); if (!f->t) { f->t = mem(sizeof *t); f->t->k = T_STRUCT; f->t->align = 4; } t = f->t; } t->m = NULL; q = &t->m;
	while (x.tok != L_OUT && x.tok != L_EOF) { sym *m = tmp_(MEMBER); node *v; if (x.tok != L_NAME) die("a field looks like: name = value", NULL); m->nm = x.nm; next(); want('='); v = unary(); if (v->op != N_NUM || !num_(v->t)) die("fields begin with a plain number, true or false", NULL); m->t = v->t->k == T_FLOAT ? &t_float : v->t->k == T_BOOL ? &t_bool : &t_int; if (o == 128) die("at most 32 fields", NULL); m->off = o; *(int *)(init + o) = v->v; o += 4; *q = m; q = &m->next; newline(); }
	if (x.tok == L_OUT) next(); t->size = o; r->t = t; r->zero = global(NULL, t); reserve(r->zero, 0); memcpy(data_ + r->zero->off, init, o); r->next = recs; recs = r;
}
void pico_file(const char *path)
{
	u32 n; char *b = whole(path, &n, NULL); int pass; node *first, **q; sym *m; if (!b) { file_ = NULL; die("cannot open @", path); } source = b; source_end = b + n;
	facts = NULL; settled = changed = 0; brief_ = 1; n_main = scope = intern("main", 4); n_ret = intern("result", 6); { static sym lm[2]; lm[0].off = 8; lhead.m = lm; }
	for (pass = 0; pass < 30; pass++) {
		on_error = NULL; start_again(); if (pass && !changed) settled = 1; if (__builtin_setjmp(again)) continue; changed = unsure = 0; on_error = retry;
		memset(&x, 0, sizeof x); x.p = source; x.end = source_end; x.line = 1; x.bol = 1; if (n > 2 && b[0] == '#' && b[1] == '!') { } defs = NULL; insts = NULL; recs = NULL; globals = vars = NULL; cur = NULL; scope = n_main; ret = NULL; events = NULL; eq = &events; nwhen = nevent = 0; nuser = 0; depth_ = 0; begin_function(); first = NULL; q = &first;
		next(); while (x.tok != L_EOF) { if (isword("def")) definition(); else if (isword("record") && follows() != '=') record(); else { struct lex k = x; (void)k; if (x.tok == L_NL) { next(); continue; } while (x.tok != L_NL && x.tok != L_EOF) next(); next(); if (x.tok == L_IN) { int d = 0; do { if (x.tok == L_IN) d++; if (x.tok == L_OUT) d--; if (x.tok == L_EOF) break; next(); } while (d); } } }
		memset(&x, 0, sizeof x); x.p = source; x.end = source_end; x.line = 1; x.bol = 1; next();
		while (x.tok != L_EOF) { if (isword("def") || (isword("record") && follows() != '=')) { while (x.tok != L_NL && x.tok != L_EOF) next(); next(); if (x.tok == L_IN) { int d = 0; do { if (x.tok == L_IN) d++; if (x.tok == L_OUT) d--; if (x.tok == L_EOF) break; next(); } while (d); } } else if (x.tok == L_NL) next(); else line(&q); }
		if (nevent) { node *l; emit(&eq, stm(lib("pl_rest", &t_void, num1(nwhen), NULL, NULL, NULL))); depth_ = 1; l = mk(S_LOOP, NULL, mk(S_BLOCK, NULL, events, NULL), NULL); emit(&q, l); }
		if (changed || unsure) continue;
		{ node *z = mk(S_RET, NULL, num1(0), NULL), *i = NULL, **iq = &i; struct var *v; z->v = 1; emit(&q, z); for (v = vars; v; v = v->next) if (!v->s->glob && !isrec(v->t) && !v->alias) emit(&iq, stm(assign(var(v->s), number(0, v->t)))); *iq = first; if (!i) i = first;
		  brief_ = 0; m = declare(n_main, func_of(&t_int), K_FUNC); m->glob = 1; m->def = 0; function(m, NULL, i); }
		on_error = NULL; return;
	}
	on_error = NULL; die("the types of this program cannot be found out", NULL);
}
