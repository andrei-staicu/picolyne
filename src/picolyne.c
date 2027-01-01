/* PicoLyne: reads like Python, becomes a native program. Types are found, not written: the program is looked at
 * again until nothing new is learned about its variables ("facts"), and a function is made once for each set of
 * types that it is called with. Memory needs no collector: see runtime.c. */
#include "cc.h"
enum { L_EOF, L_NL = 128, L_IN, L_OUT, L_INT, L_REAL, L_TEXT, L_NAME, L_EQ, L_NE, L_LE, L_GE, L_SHL, L_SHR, L_POW, L_IDIV, L_ARROW, L_SET };
struct lex { const char *p, *end, *at, *src, *file, *br; int line, bline, ni, out, tok, v, op; u8 paren, bol; float f; name *nm; const char *s; u32 n; short ind[20]; };	/* at: where the word begins; br, bline: where the first open bracket is */
static struct lex x;
static struct lex *place_(const struct lex *l) { u32 n = (u32)((struct lex *)0)->ind + 2 * (l->ni + 1); struct lex *k = tmp_(n); memcpy(k, l, n); return k; } static void go_to(const struct lex *k) { memcpy(&x, k, (u32)((struct lex *)0)->ind + 2 * (k->ni + 1)); }	/* a place in the text, without the part of ind that is not in use */
static int trying;	/* there is a 'try' somewhere */
extern type t_text; type t_text = { T_PTR, 1, .size = 4, .align = 4, .of = &t_char }, t_mark = { T_PTR, 1, .size = 4, .align = 4, .of = &t_void };
static type t_cell = { T_BOOL, 1, .size = 4, .align = 4 };	/* true or false in a list takes four bytes like everything else */
static type lhead = { T_STRUCT, .size = 16, .align = 4 };
struct fact { struct fact *next; name *scope, *var; type *t; u8 shared, set, left, used, moves, n; };	/* set: gets a new value inside, so it has to be a copy; left, used: a loop did not keep its last text, but somebody reads it; n: how many results */
static struct fact *facts; static int changed, unsure, settled, before;
static type t_any = { T_INT, 0, .size = 4, .align = 4 };	/* not known yet: the next look will tell; settled: nobody knows, so it is a whole number */
struct var { struct var *next; name *nm, *mod; sym *s; type *t; struct fact *f; u8 alias, par, lent, shade, add; sym *own, *in, *nth; type *box; node *is; };	/* alias: s is the address of an element; lent: a text that somebody else keeps; is: a plain number; shade: only known in its loop; in, nth, box: the element is looked up each time, because the list may move */
struct def { struct def *next; name *nm, *mod; int np, line; name *par[8]; struct lex *dflt[8], *body, *value; u8 simple, busy, self, deep; }; static struct def *defs;	/* simple: only 'return value'; deep: how many times one that calls itself is put into itself */
struct inst { struct inst *next; name *nm; struct def *d; sym *f, *more[7]; int line; type *ret, *types[8]; struct fact *rf; int done, begun, nres; u8 pokes, fails, swaps, drops; }; static struct inst *insts;	/* more: the second result and so on */
struct rec { struct rec *next; name *nm, *mod; type *t; sym *zero; }; static struct rec *recs;
struct mod { struct mod *next; name *nm; const char *file, *src, *end; int ran, done; }; static struct mod *mods; struct use { struct use *next; name *mod, *nm, *what; struct mod *m; }; static struct use *uses_;	/* nm in mod is what in m, or all of m */
static struct var *globals, *vars; static struct inst *cur, *multi; static node *multin; static int needout; static name *scope, *home, *n_main, *n_ret; static int temps, tries, looptries, walks, early;	/* walks: loops over a list around this line; early: a return out of one */
 static sym *ret;
static node *events, **eq; static int nwhen, nevent, callers; static sym *caller, *nobody; static struct rec *client_;	/* callers: there is a 'when client on'; caller: which record is 'client', outside of its events it is one of nobody */
static struct site { struct site *next; node *n; } *sites;	/* the places where a function returns */
static int swaps, drops;	/* a list of the main program is replaced; elements go away */
static int pokes, fails;	/* lists, or texts of others, are changed in the function that is being read; something in it can go wrong */
static struct { struct fact *f; int deep; } owner;	/* whose variable the last expression was, and how many [ ] below it */
static void *again[5];
static void retry(void) { if (changed || unsure || before) __builtin_longjmp(again, 1); }
static const char *spot;	/* what an error is about, when it is not the word that was read last */
static void __attribute__((noreturn)) fault(const char *p, const char *m, const char *n) { if (on_error) on_error(); spot_ = p; from_ = x.src; file_ = x.file; die(m, n); }
static char *phrase(const char *a, const char *b, const char *c, const char *d);
static void __attribute__((noreturn)) oops(const char *m, const char *n) { fault(x.at, m, n); } static void __attribute__((noreturn)) wrong(const char *m, const char *n) { if (on_error) on_error(); if (cur && cur->line) { char d[12], *p = d + 11; int k = cur->line; *p = 0; do *--p = '0' + k % 10; while (k /= 10); if (n) { const char *a = strchr(m, '@'); char *h = mem(strlen(m) + 1); memcpy(h, m, strlen(m)); if (a) h[a - m] = 0, m = phrase(h, n, a + 1, NULL); n = NULL; } m = phrase(m, " (called in line ", p, ")"); } fault(spot && spot >= x.src && spot < x.end ? spot : x.at, m, n); }
/* ---- types ---- */
static type *dicts;
static type *list_of(type *e) { type *t; if (e->list) return e->list; t = mem(sizeof *t); t->k = T_PTR; t->uns = 1; t->size = t->align = 4; t->of = &lhead; t->elem = e; return e->list = t; }
static type *dict_of(type *e, int key) { type *t; for (t = dicts; t; t = (type *)t->m) if (t->elem == e && t->n == key) return t; t = mem(sizeof *t); *t = *list_of(e); t->list = NULL; t->n = key; t->ptr = NULL; t->m = (sym *)dicts; return dicts = t; }	/* n: 1 texts as keys, 2 whole numbers, 3 nobody knows */
static type *like(type *t, type *e) { return t->n ? dict_of(e, t->n) : list_of(e); }
static int istext(type *t) { return t == &t_text; } static int isbox(type *t) { return t->elem != NULL; } static int islist(type *t) { return t->elem && !t->n; } static int isdict(type *t) { return t->elem && t->n; } static int isrec(type *t) { return t->k == T_STRUCT; } static int owned(type *t) { return istext(t) || isbox(t); }
static const char *called(type *t)
{
	if (t->k == T_FLOAT) return "a number with a fraction"; if (t->k == T_BOOL) return "true or false"; if (isint(t)) return "a whole number"; if (istext(t)) return "a text"; if (isdict(t)) return "a dictionary";
	if (islist(t)) return t->elem->k == T_VOID ? "an empty list" : istext(t->elem) ? "a list of texts" : isrec(t->elem) ? "a list of records" : isbox(t->elem) ? "a list of lists" : t->elem->k == T_FLOAT ? "a list of numbers with fractions" : t->elem->k == T_BOOL ? "a list of true and false" : "a list of whole numbers"; if (isrec(t)) return "a record"; return "nothing";
}
static char *phrase(const char *a, const char *b, const char *c, const char *d) { const char *v[] = { a, b, c, d }; char *m = mem(240), *p = m; int i; for (i = 0; i < 4; i++) { const char *q = v[i]; while (q && *q && p < m + 230) *p++ = *q++; } return m; }
static int any(type *t) { return t == &t_any || (t->elem && any(t->elem)); } static type *norm(type *t) { return isint(t) && t->k != T_BOOL && t != &t_any ? &t_int : t; }
static const char *upto(const char *s) { const char *e = strchr(s, '@'); char *b; if (!e) return s; b = mem(e - s + 1); memcpy(b, s, e - s); return b; }	/* the name of a loop's own variable */
static int blank(type *t) { return t == &t_any || t->k == T_VOID; }
static type *merge(type *a, type *b, const char *what)
{
	if (!a || a == b || a == &t_any) return b; if (b == &t_any) return a; if (num_(a) && num_(b)) return a->k == T_FLOAT || b->k == T_FLOAT ? &t_float : a->k == T_BOOL && b->k == T_BOOL ? a : &t_int;
	if (isbox(a) && isbox(b) && !a->n == !b->n && (a->n == b->n || a->n == 3 || b->n == 3)) { type *e = blank(a->elem) ? b->elem : blank(b->elem) ? a->elem : (num_(a->elem) && num_(b->elem)) || (isbox(a->elem) && isbox(b->elem)) ? merge(a->elem, b->elem, what) : a->elem == b->elem ? a->elem : NULL; if (e) return a->n ? dict_of(e, a->n < b->n ? a->n : b->n) : list_of(e); }
	retry(); wrong(phrase(strchr(what, ' ') || !strcmp(what, "this") ? what : phrase("'", upto(what), "'", NULL), " is ", called(a), phrase(" and cannot also be ", called(b), NULL, NULL)), NULL);
}
static struct fact *fact(name *sc, name *v) { struct fact *f; for (f = facts; f; f = f->next) if (f->scope == sc && f->var == v) return f; f = mem(sizeof *f); f->scope = sc; f->var = v; f->next = facts; return facts = f; }
static type *learn(struct fact *f, type *t) { type *n; if (t == &t_any || (any(t) && f->t)) return f->t; n = merge(f->t, t, f->var->s_); if (n != f->t) f->t = n, changed = 1; return n; }
static type *known(type *t) { type *e; if (!isbox(t)) return t; e = t->elem; if (e->k == T_VOID) { if (settled) e = &t_int; else unsure = 1, e = &t_any; } else e = known(e); return t->n ? dict_of(e, t->n == 3 && settled ? 1 : t->n) : e == t->elem ? t : list_of(e); }
static type *wrap(type *t, int deep, type *in) { return !deep ? in : t && isbox(t) ? like(t, wrap(t->elem, deep - 1, in)) : list_of(wrap(NULL, deep - 1, in)); }
/* ---- words ---- */
static int letter(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (c & 128); } static int digit(int c) { return c >= '0' && c <= '9'; }
static void next(void)
{
	const char *p; int c;
	if (x.out > 0) { x.out--; x.ni--; x.tok = L_OUT; line_ = x.line; return; }
again:	p = x.at = x.p;
	if (x.bol && !x.paren) {
		int w = 0; for (; p < x.end && (*p == ' ' || *p == '\t'); p++) w = *p == '\t' ? (w | 7) + 1 : w + 1;
		if (p < x.end && (*p == '\n' || *p == '#' || *p == '\r')) { while (p < x.end && *p != '\n') p++; x.p = p < x.end ? p + 1 : p; x.line++; if (x.p < x.end) goto again; w = 0; p = x.end; }
		if (p >= x.end) w = 0;
		x.at = x.p = p; x.bol = 0; line_ = x.line;
		if (w > x.ind[x.ni]) { if (x.ni == 19) oops("too many blocks inside each other", NULL); x.ind[++x.ni] = w; x.tok = L_IN; return; }
		if (w < x.ind[x.ni]) { int k = x.ni; while (w < x.ind[k]) k--; if (w != x.ind[k]) oops("this line does not begin under any line above: check the blanks on the left", NULL); x.out = x.ni - k - 1; x.ni--; x.tok = L_OUT; return; }
		goto again;
	}
	while (p < x.end && (*p == ' ' || *p == '\t' || *p == '\r' || (*p == '\n' && x.paren) || (*p == '\\' && p + 1 < x.end && p[1] == '\n'))) { if (*p == '\\') p++; if (*p == '\n') x.line++; p++; }
	if (p < x.end && *p == '#') { while (p < x.end && *p != '\n') p++; if (x.paren) { x.p = p; goto again; } }
	line_ = x.line; x.at = p;
	if (p >= x.end) { x.p = p; if (x.tok != L_NL && x.tok != L_OUT && x.tok != L_EOF) { x.tok = L_NL; return; } if (x.ni) { x.ni--; x.tok = L_OUT; return; } x.tok = L_EOF; return; }
	c = *p;
	if (c == '\n') { x.p = p + 1; x.line++; x.bol = 1; x.tok = L_NL; return; }
	if (digit(c) || (c == '.' && digit(p[1]))) {
		const char *s = p; u32 v = 0, b = 10; int d; x.tok = L_INT; if (c == '0' && ((p[1] | 32) == 'x' || (p[1] | 32) == 'b')) { b = (p[1] | 32) == 'x' ? 16 : 2; for (p += 2; ; p++) { if (*p == '_') continue; d = digit(*p) ? *p - '0' : (*p | 32) >= 'a' && (*p | 32) <= 'f' ? (*p | 32) - 'a' + 10 : 99; if (d >= (int)b) break; v = v * b + d; } }
		else { while (p < x.end && (digit(*p) || *p == '_')) { if (*p != '_') { if (v > 214748364 || (v == 214748364 && *p > (s > x.src && s[-1] == '-' ? '8' : '7'))) x.tok = L_REAL; v = v * 10 + *p - '0'; } p++; } if (p < x.end && *p == '.' && digit(p[1])) { x.tok = L_REAL; for (p++; p < x.end && digit(*p); p++) ; } if (p < x.end && (*p | 32) == 'e' && (digit(p[1]) || (p[1] == '-' && digit(p[2])))) { x.tok = L_REAL; for (p += 2; p < x.end && digit(*p); p++) ; } if (x.tok == L_REAL) x.f = number_text(s, p); }
		x.v = v; x.p = p; return;
	}
	if ((c == 'f' || c == 'F') && p + 1 < x.end && (p[1] == '"' || p[1] == '\'')) c = *++p;	/* f".." as in Python: all texts are like that */
	if (letter(c)) { const char *s = p; while (p < x.end && (letter(*p) || digit(*p))) p++; x.nm = intern(s, p - s); x.p = p; x.tok = L_NAME; if (p < x.end && *p == ':' && p - s == 3 && !strcmp(x.nm->s_, "try")) trying = 1; return; }
	if (c == '"' || c == '\'') {
		const char *s; if (p[1] == c && p[2] == c) { s = p += 3; while (p + 2 < x.end && !(p[0] == c && p[1] == c && p[2] == c)) { if (*p == '\n') x.line++; if (*p == '\\') p++; p++; } x.s = s; x.n = p - s; x.p = p + 3; x.tok = L_TEXT; return; }
		{ int br = 0; const char *q = NULL; for (s = ++p; p < x.end && (*p != c || br) && *p != '\n'; p++) { if (*p == c && !q) q = p; if (*p == '\\') p++; else if (*p == '{') { if (p[1] == '{') p++; else if (p[1] != c) br++; } else if (*p == '}' && br) br--; } if ((p >= x.end || *p != c) && q) p = q; } if (p >= x.end || *p != c) oops("this text has no closing quote", NULL); x.s = s; x.n = p - s; x.p = p + 1; x.tok = L_TEXT; return;
	}
	{ int d = p + 1 < x.end ? p[1] : 0, t = p + 2 < x.end ? p[2] : 0, n = 1; static const char ops[] = "+-*/%&|^"; static const u8 on[] = { N_ADD, N_SUB, N_MUL, N_DIV, N_MOD, N_AND, N_OR, N_XOR }; x.tok = c;
	  if (c == '(' || c == '[' || c == '{') { if (!x.paren++) x.br = p, x.bline = x.line; } if (c == ')' || c == ']' || c == '}') { if (x.paren) x.paren--; }
	  if ((c == '&' && d == '&') || (c == '|' && d == '|')) oops(c == '&' ? "write 'and'" : "write 'or'", NULL); if ((c == '+' && d == '+') || (c == '-' && d == '-')) { const char *q = p + 2; while (q < x.end && *q == ' ') q++; if (q >= x.end || *q == '\n' || *q == '#') oops(c == '+' ? "write: += 1" : "write: -= 1", NULL); }
	  if (c == '=' && d == '=') x.tok = L_EQ, n = 2; else if (c == '!' && d == '=') x.tok = L_NE, n = 2; else if (c == '<' && d == '=') x.tok = L_LE, n = 2; else if (c == '>' && d == '=') x.tok = L_GE, n = 2; else if (c == '-' && d == '>') x.tok = L_ARROW, n = 2;
	  else if (c == '<' && d == '<') { x.tok = L_SHL; n = 2; if (t == '=') x.tok = L_SET, x.op = N_SHL, n = 3; } else if (c == '>' && d == '>') { x.tok = L_SHR; n = 2; if (t == '=') x.tok = L_SET, x.op = N_SHR, n = 3; } else if (c == '*' && d == '*') x.tok = L_POW, n = 2; else if (c == '/' && d == '/') { x.tok = L_IDIV; n = 2; if (t == '=') x.tok = L_SET, x.op = 0, n = 3; }
	  else if (d == '=' && strchr(ops, c)) x.tok = L_SET, x.op = on[strchr(ops, c) - ops], n = 2; else if (!strchr("+-*/%&|^~()[]{},:.<>=", c)) { char *b = mem(2); b[0] = c; oops(c == '!' ? "write 'not'" : c == ';' ? "one statement for each line, without ';'" : "'@' has no meaning here", b); }
	  x.p = p + n; }
}
static int among(const char *list, const char *s) { u32 l = strlen(s); const char *p; for (p = list; (p = strstr(p, s)); p++) if (p[-1] == ' ' && p[l] == ' ') return 1; return 0; }	/* the list begins and ends with a blank */
static int skip(int t) { if (x.tok != t) return 0; next(); return 1; }
static const char *opened;	/* the word that a block belongs to */
static void want(int t)
{
	char *b; if (x.tok == t) { next(); return; } b = mem(2); b[0] = t;
	if ((t == ')' || t == ']' || t == '}') && x.br && (x.tok == L_EOF || (x.at > x.br && x.line > x.bline))) { line_ = x.bline; fault(x.br, "this bracket is never closed", NULL); }
	if (t == ':' && x.tok == '=') oops("'==' compares, '=' gives a value", NULL); if (t == ':' && x.tok == '{') oops("a block begins with ':', its lines stand further to the right", NULL);
	if (t == ':' && opened) oops(x.tok == L_NL ? phrase("a ':' is missing at the end of '", opened, " ..'", NULL) : "a ':' is missing here, or something is wrong before it", NULL); oops("'@' is missing here", b);
}
static int isword(const char *s) { return x.tok == L_NAME && !strcmp(x.nm->s_, s); } static int word(const char *s) { if (!isword(s)) return 0; next(); return 1; }
static int follows(void) { const char *p = x.p; while (p < x.end && *p == ' ') p++; return p >= x.end ? '\n' : *p == '=' && p + 1 < x.end && p[1] == '=' ? 1 : (u8)*p; }	/* the first character of the next word; 1: == */
static void newline(void) { if (x.tok == L_EOF) return; if (x.tok == '=') oops("this cannot be given a value", NULL); if (x.tok != L_NL) oops("the line should end here", NULL); next(); }
static node *stm(node *e) { return mk(S_EXPR, NULL, e, NULL); }
static void emit(node ***q, node *n) { if (!n) return; **q = n; while (n->next) n = n->next; *q = &n->next; }
static node *nothing(void) { return mk(S_BLOCK, NULL, NULL, NULL); }	/* a place for a statement that may be needed */
/* ---- a name that nobody knows: perhaps another one was meant ---- */
static const char *best_; static int best_n; static const char *wanted;
static void maybe(const char *s)
{
	u8 row[26]; int i, j, n = strlen(wanted), m = strlen(s), lim = n < 3 ? 1 : n < 6 ? 2 : 3; if (n > 24 || m > n + 2 || n > m + 2 || !strcmp(s, wanted) || *s == '-') return;
	for (j = 0; j <= n; j++) row[j] = j;	/* how many letters are different */
	for (i = 1; i <= m; i++) { int d = row[0]; row[0] = i; for (j = 1; j <= n; j++) { int k = row[j], c = d + ((s[i - 1] | 32) != (wanted[j - 1] | 32)); if (k + 1 < c) c = k + 1; if (row[j - 1] + 1 < c) c = row[j - 1] + 1; if (i > 1 && j > 1 && s[i - 1] == wanted[j - 2] && s[i - 2] == wanted[j - 1] && d <= c && c > 1) c--; d = k; row[j] = c; } }
	if (row[n] < lim && row[n] < best_n) best_n = row[n], best_ = s;
}
static void maybe_all(const char *list) { char *b; const char *p = list, *e; while (*p == ' ') p++; for (; *p; p = e + 1) { if (!(e = strchr(p, ' '))) break; b = mem(e - p + 1); memcpy(b, p, e - p); b[e - p] = 0; maybe(b); } }
static const char *entry(const char *n, int method); static const char *instead(const char *n);
static const char kw_[] = " if elif else while forever for repeat def record every when print wait stop return break continue pass global import from try except raise and or not in true false led pin button ", special_[] = " len int float str bool abs min max sum round floor ceil sorted list range enumerate zip any all reversed hex bin ";
static void __attribute__((noreturn)) unknown(const char *what, const char *n, const char *list, int method, const char *at)	/* what: "there is no function '" */
{
	struct var *v; struct def *d; struct fact *f; struct rec *r; const char *t; if (on_error) on_error(); best_ = NULL; best_n = 9; wanted = n;
	if (!method) { for (v = vars; v; v = v->next) maybe(v->nm->s_); for (v = globals; v; v = v->next) if (v->nm) maybe(v->nm->s_); for (d = defs; d; d = d->next) maybe(d->nm->s_); for (r = recs; r; r = r->next) maybe(r->nm->s_); for (f = facts; f; f = f->next) if (f->scope == scope || f->scope == home) maybe(f->var->s_); }
	if (list) maybe_all(list); if (!method) maybe_all(kw_); if (method < 2) entry(NULL, method); if (method < 2 && (t = instead(n))) fault(at, phrase(what, n, "': ", t), NULL);
	fault(at, best_ ? phrase(phrase(what, n, "'", NULL), ". Is it '", best_, "'?") : phrase(what, n, "'", NULL), NULL);
}
/* ---- calls into the library ---- */
static sym *libfn(const char *s, type *r)	/* every one is made once */
{ static struct libf { struct libf *next; const char *s; type *r; sym *f; } *all[32]; u32 h = 0, i; struct libf *l; for (i = 0; s[i]; i++) h = h * 5 + s[i]; h &= 31; for (l = all[h]; l; l = l->next) if (l->r == r && !strcmp(l->s, s)) return l->f; { int k = brief_; type *f; brief_ = 0; l = mem(sizeof *l); l->s = s; l->r = r; f = func_of(r); f->open = 1; l->f = library(s, f); l->next = all[h]; all[h] = l; brief_ = k; } return l->f; }
static node *lib(const char *s, type *r, node *a, node *b, node *c, node *d)
{
	static const char grows[] = " pl_more pl_add pl_addt pl_addl pl_addr pl_del pl_pop pl_rpop pl_insert pl_open pl_clear pl_extend pl_put pl_unkey pl_sort pl_sortby pl_reverse pl_rset pl_remove pl_client pl_rest ", trap[] = " pl_char pl_int pl_float pl_at pl_del pl_pop pl_rpop pl_best pl_get pl_unkey pl_idiv pl_imod pl_fdiv pl_fmod pl_read pl_write pl_append pl_output pl_fetch pl_pin pl_level pl_analog pl_pwm pl_servo pl_peek pl_poke pl_raise pl_i2cw pl_i2cr pl_pixels pl_pick pl_base pl_pos pl_serve pl_pulse pl_serial pl_remove pl_connect pl_draw pl_colour ";
	node *l = NULL, **q = &l, *v[4]; int i, g = among(grows, s); v[0] = a; v[1] = b; v[2] = c; v[3] = d;
	for (i = 0; i < 4 && v[i]; i++) { node *w = v[i]; if (w->op == N_NUM || w->next) { w = tmp_(sizeof *w); *w = *v[i]; w->next = NULL; } *q = w; q = &w->next; }
	if (owned(r) && r != &t_void) temps = 1; if (g) pokes++; if (g && among(" pl_del pl_pop pl_rpop pl_clear pl_unkey pl_remove pl_rset ", s)) drops++; l = call(var(libfn(s, r)), l, i); if (l->op != N_CALL) return l; if (!g) l->s = (sym *)4; if (trying && among(trap, s)) l->v |= 256; if (among(trap, s)) fails = 1; return l;
}
static node *num1(int v) { return number(v, &t_int); } static node *here(void) { return num1(line_); }
static node *field(node *l, int off, type *t) { node *n; if (l->op == N_VAR && islist(l->t)) { n = mk(N_HEAD, t, l, NULL); } else n = mk(N_DEREF, t, l, NULL); n->v = off; return n; }	/* 0: length, 8: elements */
static node *seq(node *a, node *b) { return mk(N_COMMA, b->t, a, b); } static node *both_(node *a, node *b) { return a ? seq(a, b) : b; }
static sym *hidden(type *t) { sym *s = local(NULL, t); return s; }
static node *stms(node *list, node *v) { return mk(N_STM, v->t, list, v); }
static node *expr(void), *whom(int many);
static node *number_(node *n) { if (n->t == &t_any) return n; if (!num_(n->t)) { retry(); wrong(istext(n->t) ? "a number is needed here, not a text: int(..) or float(..) make one" : phrase("a number is needed here, not ", called(n->t), NULL, NULL), NULL); } return n; }
static node *text_(node *n) { if (n->t == &t_any) return cast(n, &t_text); if (!istext(n->t)) { retry(); wrong(phrase("a text is needed here, not ", called(n->t), num_(n->t) ? ": str(..) makes one" : NULL, NULL), NULL); } return n; }
static node *whole_(node *n) { number_(n); if (n->t->k == T_FLOAT) { retry(); wrong("a whole number is needed here: int(..) makes one", NULL); } return cast(n, &t_int); }
static node *yes(node *n) { if (istext(n->t)) return truth(lib("pl_len", &t_int, n, NULL, NULL, NULL)); if (isbox(n->t)) return truth(field(n, 0, &t_int)); if (isrec(n->t) || n->t->k == T_VOID) wrong("this is neither true nor false", NULL); return truth(n); }
enum { K_INT = 1, K_FLOAT, K_TEXT, K_BOOL, K_REC, K_LIST };
static int cellkind(type *e) { return isrec(e) ? K_REC : istext(e) ? K_TEXT : isbox(e) ? K_LIST : e->k == T_FLOAT ? K_FLOAT : e->k == T_BOOL ? K_BOOL : K_INT; }
static int esize(type *t) { type *e = t->elem; return (isrec(e) ? (int)e->size : 4) + (t->n ? 4 : 0); }
static int what(type *t) { return esize(t) << 8 | cellkind(t->elem) | (t->n ? 128 : 0); }	/* of a list or dictionary */
static int owns(type *t) { int o; if (isrec(t)) return t->n; if (!isbox(t)) return owned(t); o = owns(t->elem); if (isbox(t->elem)) o = 1; return t->n ? o << 1 | (t->n == 1) : o; }	/* a record: which fields are texts and lists; a list: which words of its elements */
static node *raw(node *n) { if (n->t->k == T_FLOAT) { if (n->op == N_NUM) return num1(n->v); n = mk(N_CAST, &t_int, n, NULL); n->v = 1; } return n; }
static node *cooked(node *n, type *e) { if (e->k == T_FLOAT) { n = mk(N_CAST, &t_float, n, NULL); n->v = 1; } else if (e->k == T_BOOL) n = cast(n, &t_bool); return n; }	/* a word from the library */
static node *fit(node *n, type *t, const char *what)	/* a value for a place of type t */
{
	if (n->t == t) return n; if (any(n->t) || any(t)) return isrec(t) || isrec(n->t) ? n : cast(n, t); if (num_(n->t) && num_(t)) { if (n->t->k == T_FLOAT && t->k != T_FLOAT) { retry(); wrong("this is a place for whole numbers: int(..) makes one", NULL); } return cast(n, t); }
	if (isbox(n->t) && isbox(t) && !n->t->n == !t->n && n->t->elem->k == T_VOID) return n; if (isdict(n->t) && isdict(t) && n->t->elem == t->elem) return n; merge(t, n->t, what); retry(); wrong(islist(t) && islist(n->t) && num_(t->elem) && num_(n->t->elem) ? "one list has whole numbers, the other one fractions: they need two names" : "these do not go together", NULL);
}
static node *at(node *n), *mine(node *n);
static node *append(node *l, type *e, node *v)
{
	v = fit(v, e, "an element"); if (isrec(e)) return lib("pl_addr", list_of(e), l, at(v), NULL, NULL);
	{ node *n = raw(mine(v)); int k = temps; n = lib(istext(e) ? "pl_addt" : isbox(e) ? "pl_addl" : "pl_add", list_of(e), l, n, NULL, NULL); if (num_(e)) temps = k; return n; }
}
static node *mine(node *n)	/* a text or list that nobody else has; v of a hidden variable: 2 is on the chain, 1 belongs to somebody else */
{
	node *r; if ((n->op == N_VAR && n->s->v == 2 && !n->s->glob) || n->op == N_CALL || !owned(n->t)) return n;
	if (n->op == N_COMMA || n->op == N_STM || (n->op == N_CAST && owned(n->a->t)) || n->op == N_COND) { r = tmp_(sizeof *r); *r = *n; r->next = NULL; if (n->op != N_COMMA && n->op != N_STM) r->a = mine(n->a); if (n->op != N_CAST) r->b = mine(n->b); return r; }
	return lib(istext(n->t) ? "pl_new" : "pl_lcopy", n->t, n, NULL, NULL, NULL);
}
static node *newlist(type *t) { return lib("pl_list", t, num1(what(t)), num1(owns(t)), NULL, NULL); }
static node *kept(node *v) { return isbox(v->t) ? lib("pl_lkeep", v->t, mine(v), NULL, NULL, NULL) : mine(v); }
static node *once(node *n, node **first) { sym *s; if (n->op == N_NUM || (n->op == N_VAR && !n->s->glob)) return n; s = hidden(n->t); s->weight += 8; *first = both_(*first, assign(var(s), n)); return var(s); }
/* ---- records ---- */
static node *at(node *n)	/* where a record is */
{ type *p = ptr_to(n->t); if (n->op == N_COMMA) return seq(n->a, at(n->b)); if (n->op == N_STM) return stms(n->a, at(n->b)); if (n->op == N_COND) { node *r = mk(N_COND, p, at(n->a), at(n->b)); r->c = n->c; return r; } n = addr_of(n); return n->t == p ? n : cast(n, p); }
static node *plain_(node *n) { return n->op == N_VAR || n->op == N_DEREF ? n : deref(at(n)); }
static node *fieldof(node *n, name *m)
{
	sym *s; struct rec *r; node *f; type *t = n->t; n = plain_(n); for (s = t->m; s && s->nm != m; s = s->next) ;
	if (!s) { char *b = mem(400), *p = b; const char *q; retry(); *p++ = ' '; for (s = t->m; s; s = s->next) { for (q = s->nm->s_; *q && p < b + 390; ) *p++ = *q++; *p++ = ' '; } *p = 0; if (client_ && client_->t == t) unknown("fields of a client stand under 'record Client:', there is no '", m->s_, b, 2, spot); unknown("this record has no field '", m->s_, b, 2, spot); }
	for (r = recs; r && r->t != t; r = r->next) ; f = member(n, m); f->t = s->t; owner.f = r ? fact(r->nm, m) : NULL; owner.deep = 0; return f;
}
static node *into(node *l, node *v)	/* l is an element, a field or a record: gets the value v */
{
	node *f = NULL, *a; type *t = l->t; if (isrec(t)) { if (!any(v->t) && v->t != t) { retry(); wrong("this is another kind of record", NULL); } if (!t->n) return assign(l, plain_(v)); return lib("pl_rset", &t_void, addr_of(l), at(v), num1(t->size), num1(t->n)); }
	v = fit(v, t, "this"); if (!owned(t)) return assign(l, v);
	pokes++; drops += isbox(t); a = once(addr_of(l), &f); l = deref(a); l->t = t; return both_(f, assign(l, lib(istext(t) ? "pl_own" : "pl_lown", t, l, mine(v), NULL, NULL)));
}
/* ---- variables ---- */
static int split;
static struct kept { struct kept *next; name *mod, *nm; type *t, *want; int off; } *kepts; static int krest = 4;	/* when one types at it: the variables that are there, and how much of their room is used */
static sym *settle(name *m, name *n, type *t)	/* the place of a variable of the main part */
{
	struct kept *k; sym *s = global(NULL, t); if (!talk_) { reserve(s, 1); return s; }
	for (k = kepts; k && (k->mod != m || k->nm != n); k = k->next) ; if (!k) { k = mem(sizeof *k); k->mod = m; k->nm = n; k->next = kepts; kepts = k; if (krest + (t->size + 3 & ~3u) > keep_) wrong("there is no room for more variables", NULL); k->off = krest; krest += t->size + 3 & ~3u; }
	k->want = t; s->def = 1; s->off = k->off; return s;
}
static struct var *look(struct var *v, name *n) { for (; v; v = v->next) if (v->nm == n) return v; return NULL; } static struct var *lookin(name *m, name *n) { struct var *v; for (v = globals; v; v = v->next) if (v->nm == n && v->mod == m) return v; return NULL; }
static struct var *shared_(name *m, name *n)	/* a variable of the main part of a file, for its functions and for others */
{ struct fact *f = fact(m, n); struct var *v; if (!f->t) return NULL; if (!f->shared) f->shared = 1, changed = 1; if (!(v = lookin(m, n))) { brief_ = 2; v = lasting(sizeof *v); v->nm = n; v->mod = m; v->f = f; v->t = known(f->t); v->s = settle(v->mod, n, v->t); v->next = globals; globals = v; brief_ = 1; } return v; }
static struct var *bind(name *n) { struct var *v = shared_(home, n), *w; if (!v) return NULL; w = tmp_(sizeof *w); *w = *v; w->next = vars; vars = w; return w; }	/* a function works with a variable of the main program from here on */
static struct use *used(name *n);
static struct var *var_(name *n, type *t)	/* t: gets a value of this type; without: is read */
{
	struct var *v = look(vars, n), **list = &vars; struct fact *f; name *sc = scope;
	if (!v && scope == home) v = lookin(home, n);
	if (!v && scope != home && !t && (v = bind(n))) return v;	/* read before it is written: it belongs to the main program */
	if (v && !t && !v->lent && v->f->left && !v->f->used) v->f->used = 1, changed = 1;
	if (v && t && (v->lent || v->is)) { if (!v->f->set) v->f->set = 1, changed = 1; unsure = 1; return v; }
	if (!v) {
		struct use *u; if (t && sc == home && (u = used(n))) wrong(u->what ? "'@' belongs to another file: change it as file.name" : "'@' is an imported file here", n->s_);
		f = fact(sc, n); if (!t && !f->t) return NULL;
		if ((talk_ || split) && sc == home && !f->shared) f->shared = 1; if (sc == home) brief_ = 2; v = sc == home ? lasting(sizeof *v) : tmp_(sizeof *v); v->nm = n; v->mod = home; v->f = f; if (t) learn(f, t); v->t = f->t ? known(f->t) : known(t); if (sc == home && f->shared) list = &globals; v->next = *list; *list = v;
		if (sc == home && f->shared) { v->s = settle(v->mod, n, v->t); } else v->s = hidden(v->t);
		brief_ = 1;
	} else if (t && !v->alias) learn(v->f, t);
	return v;
}
static node *value(struct var *v) { owner.f = v->f; owner.deep = 0; if (v->is) return number(v->is->v, v->is->t); if (v->in) { node *p = binary(N_ADD, field(var(v->in), 8, ptr_to(&t_int)), binary(N_MUL, var(v->nth), num1(esize(v->box) / 4))); p = deref(cast(v->add ? binary(N_ADD, p, num1(1)) : p, ptr_to(v->t))); p->t = v->t; return p; } return v->alias ? deref(var(v->s)) : var(v->s); }
static node *put_in(struct var *v, node *n)
{
	if (v->lent || v->is) return n; if (isrec(v->t) || v->alias) { if (v->alias && v->f->set) pokes++; return into(value(v), n); } n = fit(n, v->t, v->nm->s_); if (!owned(v->t)) return assign(var(v->s), n);
	if (v->par && isbox(v->t)) { node *o; if (!v->own) { v->f->set = 1; unsure = 1; return n; } o = cond(var(v->own), var(v->s), number(0, v->t)); return seq(assign(var(v->s), lib("pl_lown", v->t, o, mine(n), NULL, NULL)), assign(var(v->own), num1(1))); }	/* the list from outside stays as it is */
	if (v->s->glob) pokes++, swaps += isbox(v->t); return assign(var(v->s), lib(istext(v->t) ? "pl_own" : v->s->glob && scope != home ? "pl_swap" : "pl_lown", v->t, var(v->s), mine(n), NULL, NULL));
}
/* ---- texts with {values} inside ---- */
struct fm { char *b; u32 n, room; node *first, **q; };
static void put(struct fm *f, const char *s, u32 n) { if (f->n + n + 1 > f->room) { u32 r = f->room ? f->room * 2 : 48; char *b; while (r < f->n + n + 1) r *= 2; b = tmp_(r); memcpy(b, f->b, f->n); f->b = b; f->room = r; } memcpy(f->b + f->n, s, n); f->n += n; }
static node *formatted(struct fm *f, const char *fn, type *r)
{ node *a = text(f->b ? f->b : "", f->n); int i = 1; node *k; a = cast(a, &t_text); if (a->op == N_NUM || a->next) a = mk(N_CAST, &t_text, a, NULL); a->next = f->first; for (k = f->first; k; k = k->next) i++; if (r == &t_text) temps = 1; a = call(var(libfn(fn, r)), a, i); a->s = (sym *)4; return a; }
static void show(struct fm *f, node *n, const char *spec, u32 sn)	/* spec: 5  05  .2f  <8  >8  ^8  *>8  x */
{
	struct fm g = { 0 }; const char *e = spec + sn; int al = 0, fill = ' ', w = 0, prec = -1, zero = 0, ty = 0, i; char b[24], *p = b; type *t = n->t; sym *s; struct rec *r; if (t->k == T_VOID) wrong("this gives nothing to print", NULL); if (n->t == &t_any) n = num1(0), t = n->t;
	if (isrec(t)) { node *a, *q = NULL; if (n->op != N_VAR) n = deref(once(at(n), &q)); for (r = recs; r && r->t != t; r = r->next) ; if (r) put(f, r->nm->s_, strlen(r->nm->s_)); put(f, "(", 1); for (s = t->m; s; s = s->next) { put(f, s->nm->s_, strlen(s->nm->s_)); put(f, "=", 1); a = member(n, s->nm); a->t = s->t; if (q) a = seq(q, a), q = NULL; show(f, a, "", 0); if (s->next) put(f, ", ", 2); } put(f, ")", 1); return; }
	if (sn > 1 && strchr("<>^", spec[1])) fill = *spec, al = spec[1], spec += 2; else if (sn && strchr("<>^", *spec)) al = *spec++;
	if (spec < e && *spec == '+') *p++ = *spec++; if (spec < e && *spec == '0') zero = 1, spec++; while (spec < e && digit(*spec)) w = w * 10 + *spec++ - '0'; if (spec < e && *spec == '.') for (prec = 0, spec++; spec < e && digit(*spec); spec++) prec = prec * 10 + *spec - '0';
	if (spec < e && letter(*spec)) ty = *spec++; if (spec < e) wrong("after ':' come a sign < > ^, a width, .digits and one letter, as in {x:>8.2f}", NULL);
	if (t->k == T_BOOL) n = cond(n, text("true", 4), text("false", 5)), t = &t_text; else if (isbox(t)) n = lib("pl_ltext", t = &t_text, n, NULL, NULL, NULL);
	if (ty && !strchr("dxXofFeEgGcsb", ty)) wrong("this letter is not known: d x f e g c", NULL); if (istext(t)) { if (ty && ty != 's') wrong("this form is not for texts", NULL); ty = 's'; if (!al) al = '<'; }
	else if (ty && strchr("feg", ty | 32)) n = cast(n, t = &t_float); else if (t->k == T_FLOAT && ty) wrong("a whole number is needed for this form: int(..) makes one", NULL); if (!ty) ty = t->k == T_FLOAT ? 'k' : 'd';
	if (ty == 'b') wrong("binary is not possible here: bin(x)", NULL); { int pad = al == '^' || fill != ' '; g.q = &g.first; if (pad) g.b = NULL; { char d[12]; struct fm *o = pad ? &g : f; put(o, "%", 1); put(o, b, p - b); if (al == '<' && !pad) put(o, "-", 1); if (zero && !pad) put(o, "0", 1); if (w && !pad) { for (i = 12; w; w /= 10) d[--i] = '0' + w % 10; put(o, d + i, 12 - i); } if (prec >= 0) { put(o, ".", 1); d[11] = '0' + prec % 10; d[10] = '0' + prec / 10 % 10; put(o, d + 10, 2); } d[0] = ty; put(o, d, 1); }
	if (n->next || n->op == N_NUM) { node *k = tmp_(sizeof *k); *k = *n; k->next = NULL; n = k; }
	if (pad) { g.first = n; n = lib("pl_pad", &t_text, formatted(&g, "pl_fmt", &t_text), num1(w), num1(al ? al : '>'), num1(fill)); put(f, "%s", 2); } }
	*f->q = n; f->q = &n->next;
}
static int escaped(const char **p) { int c = (u8)*(*p)++, v, i, d; if (c != '\\') return c; c = (u8)*(*p)++; switch (c) { case 'n': return 10; case 't': return 9; case 'r': return 13; case 'e': return 27; case '0': return 0; case 'a': return 7; case 'x': for (v = i = 0; i < 2; i++, (*p)++) { d = digit(**p) ? **p - '0' : (**p | 32) - 'a' + 10; if (d < 0 || d > 15) break; v = v * 16 + d; } return v; } return c; }
static int isvalue(const char *s, const char *e) { return *s == '{' && s + 1 < e && !strchr("{}\"\\\n :", s[1]); }	/* {"a": 1} and {} are left alone */
static int pieces(struct fm *f, const char *s, u32 n, int always)	/* 1 when there are values inside */
{
	const char *e = s + n; int any = 0, lit = 0; char c; while (s < e) {
		if (*s == '{' && s + 1 < e && s[1] == '{') { put(f, "{", 1); s += 2; continue; } if (*s == '}' && lit) { put(f, "}", 1); lit--; s++; continue; } if (*s == '}' && s + 1 < e && s[1] == '}') { put(f, "}", 1); s += 2; continue; }
		if (*s == '{' && !isvalue(s, e)) { put(f, "{", 1); lit++; s++; continue; }
		if (*s == '{') {
			struct lex keep = x; node *v; const char *sp, *k = spot, *from = s + 1; any = 1; x.p = s + 1; x.end = e; x.paren = 1; x.bol = 0; x.out = 0; x.tok = 0; next(); v = expr(); sp = x.p; spot = from;
			if (x.tok == '=') { put(f, from, x.p - from); next(); sp = x.p; }
			if (x.tok == ':') { s = sp; while (sp < e && *sp != '}') sp++; show(f, v, s, sp - s); s = sp + 1; } else if (x.tok == '}') show(f, v, "", 0), s = sp; else oops("'}' is missing in this text; {{ is a bracket", NULL); if (s > e) oops("'}' is missing in this text; {{ is a bracket", NULL); x = keep; line_ = x.line; spot = k; continue; }
		c = escaped(&s); if (c == '%' && always >= 0) put(f, "%%", 2); else put(f, &c, 1);
	}
	return any;
}
static int plain(const char *s, u32 n) { const char *e = s + n; for (; s < e; s++) { if (*s == '\\') s++; else if (*s == '{') { if (s + 1 < e && s[1] == '{') s++; else if (isvalue(s, e)) return 0; } } return 1; }
static node *words(void)
{
	struct fm f = { 0 }; f.q = &f.first; if (plain(x.s, x.n)) { struct lex k = x; next(); if (x.tok != L_TEXT) { pieces(&f, k.s, k.n, -1); return cast(text(f.b ? f.b : "", f.n), &t_text); } x = k; }
	do pieces(&f, x.s, x.n, 0), next(); while (x.tok == L_TEXT); return formatted(&f, "pl_fmt", &t_text);
}
/* ---- expressions ---- */
static void block(node ***q); static struct lex skip_block(void); static node *condition(void);
static node *element(node *l, node *i)	/* l[i], with the check */
{
	type *t = known(l->t), *e = t->elem, *c = e->k == T_BOOL ? &t_cell : e; node *first = NULL, *a, *ok; i = whole_(i); l = once(l, &first); l = l->t == t ? l : cast(l, t);
	/* below 0 it counts from the end; the check is two instructions while the index is right */
	if (i->op == N_NUM && i->v < 0) { node *k = binary(N_ADD, field(l, 0, &t_int), i); ok = mk(N_CHECK, &t_int, k, field(l, 0, &t_int)); } else ok = mk(N_CHECK, &t_int, i, field(l, 0, &t_int));
	ok->v = line_; fails = 1; a = binary(N_ADD, field(l, 8, ptr_to(c)), ok); if (first) a = seq(first, a); a = deref(a); a->t = e; return a;
}
static node *entry_of(node *d, node *k)	/* d[k] */
{
	type *t = known(d->t), *e = t->elem, *c = e->k == T_BOOL ? &t_cell : e; node *n; if (any(k->t)) return n = var(hidden(&t_any)); if (t->n != 3 && istext(k->t) != (t->n == 1)) { retry(); wrong(t->n == 1 ? "the keys of this dictionary are texts" : "the keys of this dictionary are whole numbers", NULL); }
	k = istext(k->t) ? k : whole_(k); n = deref(lib("pl_get", ptr_to(c), d, k, here(), NULL)); n->t = e; return n;
}
static void teach(type *t)	/* the variable whose value was just used holds elements like this */
{ if (owner.f && !any(t)) learn(owner.f, wrap(owner.f->t, owner.deep, t)); }
static int ahead(void)	/* is there a 'for' before the bracket closes? */
{ struct lex k = x; int d = 0, r = 0; while (x.tok != L_EOF && x.tok != L_NL) { if (x.tok == '(' || x.tok == '[' || x.tok == '{') d++; else if (x.tok == ')' || x.tok == ']' || x.tok == '}') { if (!d) break; d--; } else if (!d && isword("for")) { r = 1; break; } next(); } x = k; line_ = x.line; return r; }
static node *made(int close);	/* [a for b in c if d]: x stands at a, afterwards behind the bracket */
static int arguments(node **v, int max, const char *f)
{ int n = 0; while (x.tok != ')') { if (n == max) wrong("too many arguments for '@'", f); if (x.tok == L_NAME && follows() == '=') oops("'@' has no names for its arguments", f); if (!n && ahead()) { v[n++] = made(')'); return n; } v[n++] = expr(); if (!skip(',')) break; } want(')'); return n; }
/* name, function, result, arguments: i whole, f number, t text, l list, n line, ? may be missing; methods begin with the thing itself */
static const char builtin[] =
	"upper\0pl_upper\0tt\0lower\0pl_lower\0tt\0strip\0pl_strip\0tt\0lstrip\0pl_lstrip\0tt\0rstrip\0pl_rstrip\0tt\0find\0pl_find\0itt\0startswith\0pl_starts\0btt\0endswith\0pl_ends\0btt\0count\0pl_count\0itt\0replace\0pl_replace\0tttt\0isnumber\0pl_isnum\0bt\0isdigit\0pl_isdigit\0bt\0join\0pl_join\0ttT\0ljust\0pl_ljust\0tti\0rjust\0pl_rjust\0tti\0center\0pl_center\0tti\0index\0pl_pos\0ittn\0\1\0"
	"chr\0pl_chr\0ti\0ord\0pl_ord\0it\0input\0pl_input\0tt?\0read\0pl_read\0tt\0write\0pl_write\0vtt\0append\0pl_append\0vtt\0exists\0pl_exists\0bt\0run\0pl_run\0it\0output\0pl_output\0tt\0fetch\0pl_fetch\0ttt?\0start_fetch\0pl_ask\0vtt?\0fetched\0pl_fetched\0t\0time\0pl_time\0tt?\0arg\0pl_arg\0ti\0args\0pl_args\0i\0eof\0pl_eof\0b\0random\0pl_random\0iii\0seed\0pl_seed\0vi\0"
	"peek\0pl_peek\0iin\0poke\0pl_poke\0viin\0button\0pl_button\0b\0temperature\0pl_temp\0f\0temp\0pl_temp\0f\0analog\0pl_analog\0fin\0pwm\0pl_pwm\0viifn\0servo\0pl_servo\0vifn\0millis\0millis\0i\0micros\0micros\0i\0"
	"draw\0pl_draw\0viitt?\0box\0pl_box\0viiii\0colour\0pl_colour\0vt?\0color\0pl_colour\0vt?\0clear\0pl_clear_\0v\0leave\0pl_leave\0v\0key\0pl_key\0ti?\0width\0pl_width\0i\0height\0pl_height\0i\0"
	"json\0pl_pick\0tttt?n\0serve\0pl_serve\0vin\0path\0pl_path\0t\0query\0pl_query\0tt\0reply\0pl_reply\0vtt?\0serial\0pl_serial\0vii?n\0send\0pl_send\0vt\0receive\0pl_receive\0t\0connect\0pl_connect\0itin\0connected\0pl_there\0bi\0pulse\0pl_pulse\0iiiin\0i2c_read\0pl_i2cr\0liiin\0i2c_write\0pl_i2cw\0viLn\0pixels\0pl_pixels\0viLn\0"
	"sin\0sinf\0ff\0cos\0cosf\0ff\0tan\0tanf\0ff\0asin\0asinf\0ff\0acos\0acosf\0ff\0atan\0atanf\0ff\0atan2\0atan2f\0fff\0sqrt\0sqrtf\0ff\0exp\0expf\0ff\0log\0logf\0ff\0log10\0log10f\0ff\0log2\0log2f\0ff\0hypot\0hypotf\0fff\0\1\0";
static const char *entry(const char *n, int method) { const char *p = builtin; int part = 1; for (;;) { if (*p == 1) { if (!part || method) return NULL; part = 0; p += 2; continue; } if (part == method) { if (!n) maybe(p); else if (!strcmp(p, n)) return p + strlen(p) + 1; } p += strlen(p) + 1; p += strlen(p) + 1; p += strlen(p) + 1; } }
static type *sigtype(int c) { return c == 't' ? &t_text : c == 'i' ? &t_int : c == 'f' ? &t_float : c == 'b' ? &t_bool : c == 'l' ? list_of(&t_int) : &t_void; }
static node *builtin_call(const char *e, const char *nm, node *self)	/* after '(' */
{
	const char *sig = e + strlen(e) + 1, *s = sig + 1; node *v[5] = { 0 }; int n = 0, k; if (self) v[n++] = self; n += arguments(v + n, 4 - n, nm);
	for (k = 0; *s && *s != 'n'; s++) { if (*s == '?') continue; if (k >= n) { if (s[1] == '?') { v[k++] = *s == 'i' ? num1(0) : *nm == 'j' ? number(0, &t_text) : cast(text("", 0), &t_text); n++; continue; } wrong("too few arguments for '@'", nm); } v[k] = *s == 'i' ? whole_(v[k]) : *s == 'f' ? cast(number_(v[k]), &t_float) : *s == 't' ? text_(v[k]) : v[k]; if (*s == 'T' && !(islist(v[k]->t) && istext(known(v[k]->t)->elem))) { retry(); wrong("this needs a list of texts", NULL); } if (*s == 'L' && !(islist(v[k]->t) && isint(known(v[k]->t)->elem))) { retry(); wrong("this needs a list of whole numbers", NULL); } k++; }
	if (k < n) wrong("too many arguments for '@'", nm); if (*s == 'n') v[k] = here(); { node *r = lib(e, sigtype(*sig), v[0], v[1], v[2], v[3]); if (*sig == 't') temps = 1; return r; }
}
/* ---- functions of the program ---- */
static struct use *used(name *n) { struct use *u; for (u = uses_; u; u = u->next) if (u->nm == n && u->mod == home) return u; return NULL; }
static struct def *findef(name *n, name *m) { struct def *d; struct use *u; for (d = defs; d; d = d->next) if (d->nm == n && d->mod == m) return d; return m == home && (u = used(n)) && u->what ? findef(u->what, u->m->nm) : NULL; }
static struct rec *findrec(name *n, name *m) { struct rec *d; struct use *u; for (d = recs; d; d = d->next) if (d->nm == n && d->mod == m) return d; return m == home && (u = used(n)) && u->what ? findrec(u->what, u->m->nm) : NULL; }
static u32 typename(char *key, u32 k, type *y) { const char *s; for (; isbox(y); y = y->elem) if (k < 180) key[k++] = y->n ? '0' + y->n : 'l'; if (isrec(y)) { struct rec *r; for (r = recs; r->t != y; r = r->next) ; for (s = r->nm->s_; *s && k < 180; ) key[k++] = *s++; } else key[k++] = istext(y) ? 't' : y->k == T_FLOAT ? 'f' : y->k == T_BOOL ? 'b' : 'i'; return k; }
static node *arg_(node *v, type *y, int poked)	/* as it is given to a function */
{ if (isrec(y)) return at(v); if (istext(y) && poked && v->op != N_CALL && !(v->op == N_VAR && !v->s->glob && !v->s->v)) return lib("pl_keep", &t_text, v, NULL, NULL, NULL); return owned(y) ? cast(v, y) : cast(v, y); }
static node *here_in(struct def *d, node **v, type **types, name *nm)	/* the call is replaced by the value of 'return value' */
{
	struct lex keep = x; struct var *kv = vars, *p, *list = NULL; name *ks = scope, *kh = home; struct inst *kc = cur; const char *sp = spot; node *first = NULL, *r, *patch[8]; int i, np = 0, po = pokes; static struct inst none; none.line = line_; sym *kr = ret;
	for (i = 0; i < d->np; i++) {
		type *y = types[i]; node *a = v[i]; struct fact *f = fact(nm, d->par[i]); p = tmp_(sizeof *p); p->nm = d->par[i]; p->f = f; learn(f, y); p->t = y; p->next = list; list = p;
		if (a->op == N_NUM && num_(y)) p->is = cast(a, y); else if (a->op == N_VAR && !a->s->glob && !a->v && a->t == y && !isrec(y)) p->s = a->s;
		else { node *s; p->alias = isrec(y); p->s = hidden(isrec(y) ? ptr_to(y) : y); s = assign(var(p->s), arg_(a, y, 0)); if (istext(y) && a->op != N_CALL) patch[np++] = s; first = both_(first, s); }
	}
	vars = list; scope = nm; home = d->mod; cur = &none; ret = NULL; d->busy++; go_to(d->value); spot = NULL; r = expr(); d->busy--; vars = kv; scope = ks; home = kh; cur = kc; ret = kr; x = keep; line_ = x.line; spot = sp;
	if (po != pokes) while (np--) patch[np]->b = lib("pl_keep", &t_text, patch[np]->b, NULL, NULL, NULL); owner.f = NULL; return both_(first, r);
}
static void leave_function(void)	/* return goes straight home when nothing has to be cleaned up */
{ for (; sites; sites = sites->next) { node *a = sites->n, *g = a->next; if (a->op == S_GOTO) { a->op = S_RET; a->v = 0; continue; } a->op = S_RET; a->a = a->a->b; g->op = S_BLOCK; } }
static u32 bottom; static int late;	/* where the stack begins; some functions wait until it is shorter */
static u32 stack_used(void) { return bottom - (u32)__builtin_frame_address(0); }
static void make(struct inst *t)	/* the code of a function for these types */
{
	struct def *d = t->d; name *nm = t->nm; type **types = t->types; int i, kb = d->busy, kself = d->self; t->begun = 1; d->busy = 0; d->self = 1;
	struct lex keep = x; struct var *kv = vars, *p; struct inst *kc = cur; name *ks = scope, *kh = home; sym *kr = ret, *kl = swap_locals(NULL), *par = NULL, **pq = &par; struct site *kst = sites; const char *sp = spot; void *since[2]; int kt = temps, kd = depth_, ku = nuser, out, kp = pokes, kf = fails, ks_ = swaps, kd_ = drops, ktr = tries, klt = looptries, kwa = walks, kea = early, clean, kn = needout; void *ka[5]; node *body = NULL, **b = &body, *init = NULL, **iq = &init; type *ft;
	t->ret = t->rf->t ? known(t->rf->t) : NULL; vars = NULL; cur = t; scope = nm; home = d->mod; temps = 0; depth_ = 0; nuser = 0; pokes = fails = swaps = drops = tries = looptries = walks = early = 0; sites = NULL; spot = NULL; t->pokes = t->fails = t->swaps = t->drops = 1; needout = clean = 0;
	ft = func_of(t->ret ? isrec(t->ret) ? list_of(t->ret) : t->ret : t->rf->set ? &t_int : &t_void); ft->open = 1; t->f->t = ft; trees_since(since, 0); memcpy(ka, again, sizeof ka); if (__builtin_setjmp(again)) { unsure = 1; brief_ = 1; goto home_; }	/* something in it is not known yet: the others may tell more in the same look */
	out = nuser++; ret = t->ret ? hidden(isrec(t->ret) ? list_of(t->ret) : t->ret) : NULL;
	for (i = 0; i < d->np; i++) {
		type *y = types[i]; int al = isrec(y); struct fact *f = fact(nm, d->par[i]); p = tmp_(sizeof *p); p->nm = d->par[i]; p->f = f; learn(f, y); p->t = al ? y : known(f->t); p->alias = al; p->par = 1; p->next = vars; vars = p;
		p->s = hidden(al ? ptr_to(y) : y); p->s->par = 1; *pq = p->s; pq = &p->s->par_next;
		if (p->t != y && isbox(y)) { retry(); wrong(phrase("'", d->par[i]->s_, "' is given ", phrase(called(y), ", but the function puts something else into it", NULL, NULL)), NULL); }
		if (p->t != y && !al) { sym *w = p->s; p->s = hidden(p->t); *iq = stm(assign(var(p->s), cast(var(w), p->t))); iq = &(*iq)->next; }
		else if (isbox(y) && f->set) { p->own = hidden(&t_int); clean = 1; *iq = stm(assign(var(p->own), num1(0))); iq = &(*iq)->next; }
		else if (istext(y)) { if (!f->set) p->lent = 1; else clean = 1, *iq = stm(assign(var(p->s), lib("pl_own", &t_text, num1(0), mine(var(p->s)), NULL, NULL))), iq = &(*iq)->next; }
	}
	go_to(d->body); opened = "def"; block(&b);
	{ node *z = NULL, **zq = &z, *l = mk(S_LABEL, NULL, NULL, NULL), *tail = NULL, **tq = &tail; struct var *w; l->v = out;
	  for (w = vars; w; w = w->next) {
		int isp = 0; if (w->is || (w->alias && !w->par) || w->s->glob) continue; for (i = 0; i < d->np; i++) if (d->par[i] == w->nm && w->par) isp = 1; if (w->lent) { continue; }
		if (isrec(w->t)) { if (w->alias || !w->t->n) continue; clean = 1; for (i = 0; i < 32; i++) if (w->t->n >> i & 1) { node *m = var(w->s); m->t = &t_int; m->v = 4 * i; m->s->taken = 1; emit(&zq, stm(assign(m, num1(0)))); } emit(&tq, stm(lib("pl_rdrop", &t_void, addr_of(var(w->s)), num1(w->t->n), NULL, NULL))); continue; }
		if (owned(w->t)) { if (!isp) emit(&zq, stm(assign(var(w->s), number(0, w->t)))); if (!isp || istext(w->t) || w->own) clean = 1, emit(&tq, stm(lib(istext(w->t) ? "pl_own" : "pl_lown", &t_void, w->own ? cond(var(w->own), var(w->s), number(0, w->t)) : var(w->s), num1(0), NULL, NULL))); }
		else if (!isp) emit(&zq, stm(assign(var(w->s), number(0, w->t)))); }
	  if (early && (!ret || num_(ret->t))) { sym *m = hidden(&t_mark); needout = 1; *iq = stm(assign(var(m), lib("pl_mark", &t_mark, NULL, NULL, NULL, NULL))); iq = &(*iq)->next; emit(&tq, stm(lib("pl_release", &t_void, var(m), NULL, NULL, NULL))); }	/* what such a loop held */
	  if (ret) emit(&zq, stm(assign(var(ret), number(0, ret->t)))); if (!clean && !needout && !(trying && fails)) leave_function(); else emit(&b, l); emit(&b, tail); if (ret) { node *r = mk(S_RET, NULL, var(ret), NULL); emit(&b, r); }
	  *iq = body; *zq = init ? init : body; t->f->t = func_of(ft->of); function(t->f, par, z ? z : init ? init : body); }
	t->f->t = ft; t->done = 1; t->pokes = !!pokes; t->fails = !!fails; t->swaps = !!swaps; t->drops = !!drops;
home_:	memcpy(again, ka, sizeof ka); trees_since(since, 1); x = keep; line_ = x.line; vars = kv; cur = kc; scope = ks; home = kh; ret = kr; swap_locals(kl); temps = kt; depth_ = kd; nuser = ku; pokes = kp; fails = kf; swaps = ks_; drops = kd_; tries = ktr; looptries = klt; walks = kwa; early = kea; sites = kst; spot = sp; needout = kn; d->busy = kb; d->self = kself;
}
static node *instance(struct def *d, node **v, int n)	/* calls a function of the program; makes it when these types are new. An argument may be missing: NULL */
{
	char key[260]; u32 k = 0; int i; struct inst *t; const char *s; name *nm; node *a = NULL, **q = &a; type *types[8];
	if (n > d->np) wrong(phrase("'", d->nm->s_, "' takes fewer arguments: ", d->np ? "see its definition" : "none"), NULL);
	for (i = 0; i < d->np; i++) if (i >= n || !v[i]) { struct lex keep = x; name *ks = scope, *kh = home; struct var *kv = vars; if (!d->dflt[i]) wrong(phrase(phrase("'", d->nm->s_, "' also needs a value for '", NULL), d->par[i]->s_, "'", NULL), NULL); go_to(d->dflt[i]); scope = n_ret; home = d->mod; vars = NULL; v[i] = expr(); scope = ks; home = kh; vars = kv; x = keep; line_ = x.line; }
	if (d->mod != n_main) { for (s = d->mod->s_; *s && k < 24; ) key[k++] = *s++; key[k++] = ':'; } for (s = d->nm->s_; *s && k < 70; ) key[k++] = *s++; for (i = 0; i < d->np; i++) { type *y = known(v[i]->t); if (y->k == T_VOID) wrong("this gives no value", NULL); if (any(y)) { unsure = 1; return number(0, &t_any); } if (isint(y)) y = y->k == T_BOOL ? &t_bool : &t_int; types[i] = y; key[k++] = '.'; k = typename(key, k, y); }
	nm = intern(key, k); if (d->simple && d->busy < (d->self ? d->deep : 1)) return here_in(d, v, types, nm);
	for (t = insts; t; t = t->next) if (t->nm == nm) break;
	if (!t) { brief_ = 2; t = lasting(sizeof *t); brief_ = 1; t->nm = nm; t->d = d; t->line = line_; t->next = insts; insts = t; memcpy(t->types, types, sizeof types); t->pokes = t->fails = t->swaps = t->drops = 1; t->rf = fact(nm, n_ret); t->nres = t->rf->n; t->f = lasting(sizeof *t->f); t->f->kind = K_FUNC; t->f->glob = 1; t->f->nm = d->nm; if (stack_used() < 6000) make(t); else late = 1; }
	for (i = 0; i < d->np; i++) { node *w = arg_(v[i], types[i], t->pokes); if (w->next || w->op == N_NUM || w == *q) { node *c = tmp_(sizeof *c); *c = *w; c->next = NULL; w = c; } *q = w; q = &w->next; }
	if (t->pokes) pokes++; swaps += t->swaps; drops += t->drops; if (t->fails) fails = 1; owner.f = NULL;
	{ type *ft, *rt; node *r; if (!t->rf->t && (t->rf->set || !t->done) && !settled) { unsure = 1; return number(0, &t_any); } rt = t->rf->t ? known(t->rf->t) : t->rf->set ? &t_int : &t_void; ft = func_of(isrec(rt) ? list_of(rt) : rt); ft->open = 1; { type *k2 = t->f->t; t->f->t = ft; r = call(var(t->f), a, d->np); t->f->t = k2; } if (!t->pokes) r->s = (sym *)4; if (trying && t->fails) r->v |= 256; if (owned(ft->of)) temps = 1; if (isrec(rt)) r = deref(field(r, 8, ptr_to(rt))); if ((t->nres = t->rf->n) > 1) multi = t, multin = r; return r; }
}
/* ---- methods and functions that look at the type ---- */
static node *pickfield(type *e, node **which)	/* after "key =": a field of a record */
{ sym *s; if (x.tok != L_NAME && x.tok != L_TEXT) oops("sort(key=FIELD) needs the name of a field", NULL); { name *m = x.tok == L_TEXT ? intern(x.s, x.n) : x.nm; for (s = e->m; s && s->nm != m; s = s->next) ; if (!s) { retry(); oops("this record has no field '@'", m->s_); } } next(); *which = num1(cellkind(s->t)); return num1(s->off); }
static node *sort_(node *n, type *l)	/* after '(' */
{
	node *at = num1(0), *k = num1(cellkind(l->elem)), *down = num1(0); int got = !isrec(l->elem);
	while (x.tok != ')') { name *m = x.nm; if (x.tok != L_NAME || follows() != '=') oops("sort knows key=FIELD and reverse=true", NULL); next(); next(); if (!strcmp(m->s_, "key") && isrec(l->elem)) at = pickfield(l->elem, &k), got = 1; else if (!strcmp(m->s_, "reverse")) down = cast(yes(expr()), &t_int); else oops("sort knows key=FIELD and reverse=true", NULL); if (!skip(',')) break; } want(')');
	if (!got) { retry(); wrong("records need sort(key=FIELD)", NULL); } if (isbox(l->elem) && isrec(l->elem->elem)) wrong("lists of records cannot be compared", NULL); return down->op == N_NUM && !down->v && !isrec(l->elem) ? lib("pl_sort", &t_void, n, NULL, NULL, NULL) : lib("pl_sortby", &t_void, n, at, k, down);
}
static node *dictmethod(node *n, name *m)	/* after '(' */
{
	const char *s = m->s_; node *v[2], *d = NULL; type *t = known(n->t), *e = t->elem; struct fact *own = owner.f; int deep = owner.deep, k;
	k = arguments(v, 2, s); if (k) { if (any(v[0]->t)) return var(hidden(&t_any)); if (t->n == 3) { owner.f = own; owner.deep = deep; teach(dict_of(e == &t_any ? &t_void : e, istext(v[0]->t) ? 1 : 2)); return var(hidden(&t_any)); } if (istext(v[0]->t) != (t->n == 1)) { retry(); wrong("this is not the kind of key that the dictionary has", NULL); } if (t->n == 2) v[0] = whole_(v[0]); }
	if (!strcmp(s, "get") && k) {
		type *c = e->k == T_BOOL ? &t_cell : e; node *p; if (blank(e)) { if (k == 2) { owner.f = own; owner.deep = deep; teach(like(t, norm(v[1]->t))); } return var(hidden(&t_any)); } if (isrec(e) || isbox(e)) wrong("get gives numbers and texts: ask with 'in' first", NULL); if (k == 1) { if (!istext(e)) { retry(); wrong("get needs a second value here, for a key that is missing", NULL); } v[1] = cast(text("", 0), &t_text); }
		if (e->k != T_FLOAT && v[1]->t->k == T_FLOAT) { owner.f = own; owner.deep = deep; teach(like(t, &t_float)); return var(hidden(&t_any)); } v[1] = fit(v[1], e, "this"); { sym *h = hidden(c); h->taken = 1; p = lib("pl_getor", ptr_to(c), n, v[0], addr_of(var(h)), NULL); d = deref(seq(assign(var(h), cast(v[1], c)), p)); d->t = e; } return d; }
	if (!strcmp(s, "keys") && !k) return lib("pl_column", list_of(t->n == 1 ? &t_text : &t_int), n, num1(0), NULL, NULL); if (!strcmp(s, "values") && !k) { if (isrec(e)) wrong("records: for key, value in d.items()", NULL); return lib("pl_column", list_of(e), n, num1(1), NULL, NULL); }
	if (!strcmp(s, "clear") && !k) return lib("pl_clear", &t_void, n, NULL, NULL, NULL); if ((!strcmp(s, "remove") || !strcmp(s, "pop")) && k == 1) return lib("pl_unkey", &t_void, n, v[0], here(), NULL); if (!strcmp(s, "items")) wrong("items() is for: for key, value in d.items()", NULL);
	unknown("dictionaries have no '", s, " get keys values items clear remove ", 2, spot);
}
static node *listmethod(node *n, name *m)	/* after '(' */
{
	type *l = known(n->t), *el = l->elem; const char *s = m->s_; node *v[2]; int k, blank_ = any(n->t); struct fact *own = owner.f; int deep = owner.deep;
	if (!strcmp(s, "sort")) return sort_(n, l);
	if (!strcmp(s, "append") || !strcmp(s, "add") || !strcmp(s, "insert") || !strcmp(s, "extend")) {
		int ins = *s == 'i', ex = *s == 'e'; type *nt; k = arguments(v, 1 + ins, s); if (k != 1 + ins) wrong("too few arguments for '@'", s); nt = norm(v[ins]->t); if (nt->k == T_VOID) wrong("this gives no value", NULL);
		if (ex) { if (!any(nt) && !islist(nt)) { retry(); wrong("extend needs a list", NULL); } } else nt = list_of(nt); if (nt->elem != &t_any && nt->elem->k != T_VOID) { owner.f = own; owner.deep = deep; teach(nt); } if (n->t->elem->k == T_VOID || changed || blank_ || any(v[ins]->t)) return num1(0);
		if (ex) return mk(N_CAST, &t_void, lib("pl_extend", l, n, fit(v[0], l, "the list"), NULL, NULL), NULL); if (!ins) return mk(N_CAST, &t_void, append(n, el, v[0]), NULL); if (isrec(el)) { node *d = deref(lib("pl_open", ptr_to(el), n, whole_(v[0]), NULL, NULL)); return into(d, v[1]); } return lib("pl_insert", &t_void, n, whole_(v[0]), raw(mine(fit(v[1], el, "an element"))), NULL); }
	k = arguments(v, 1, s);
	if (!strcmp(s, "pop")) { node *a = k ? whole_(v[0]) : num1(-1); if (isrec(el)) { node *r = lib("pl_rpop", l, n, a, here(), NULL); return deref(field(r, 8, ptr_to(el))); } return cooked(lib("pl_pop", el->k == T_FLOAT || el->k == T_BOOL ? &t_int : el, n, a, here(), NULL), el); }
	if (!strcmp(s, "remove") && k) { if (isrec(el)) wrong("records: pop(position) takes one away", NULL); if (num_(v[0]->t) && !num_(el)) { retry(); wrong("remove takes a value away: pop(position)", NULL); } return lib("pl_remove", &t_void, n, raw(fit(v[0], el, "an element")), here(), NULL); } if (!strcmp(s, "clear") && !k) return lib("pl_clear", &t_void, n, NULL, NULL, NULL); if (!strcmp(s, "reverse") && !k) return lib("pl_reverse", &t_void, n, NULL, NULL, NULL); if (!strcmp(s, "copy") && !k) return mine(n);
	if ((!strcmp(s, "index") || !strcmp(s, "count")) && k) { if (isrec(el)) wrong("records cannot be compared", NULL); return lib(*s == 'i' ? "pl_index" : "pl_lcount", &t_int, n, raw(fit(v[0], el, "an element")), NULL, NULL); }
	unknown("lists have no '", s, " append insert extend pop remove clear sort reverse index count copy ", 2, spot);
}
static node *method(node *n)	/* after '.' */
{
	name *m = x.nm; const char *e; node *v[4]; type *t = n->t; if (x.tok != L_NAME) oops("a name is missing after the point", NULL); spot = x.at; next();
	if (t == &t_any) { if (skip('(')) { int d = 1; while (d && x.tok != L_EOF && x.tok != L_NL) { if (x.tok == '(') d++; if (x.tok == ')') d--; next(); } } return var(hidden(&t_any)); }
	if (isrec(t)) return fieldof(n, m); if (x.tok != '(') { retry(); wrong("'@' needs ( )", m->s_); } next(); if (isdict(t)) return dictmethod(n, m); if (islist(t)) return listmethod(n, m);
	if (istext(t)) { if (!strcmp(m->s_, "split")) { node *s = x.tok == ')' ? cast(text("", 0), &t_text) : text_(expr()), *k = skip(',') ? whole_(expr()) : NULL; want(')'); return k ? lib("pl_cut", list_of(&t_text), n, s, k, NULL) : lib("pl_split", list_of(&t_text), n, s, NULL, NULL); } if (!strcmp(m->s_, "splitlines") && skip(')')) return lib("pl_cut", list_of(&t_text), n, cast(text("\n", 1), &t_text), num1(-2), NULL); if (!(e = entry(m->s_, 1))) unknown("texts have no '", m->s_, " split splitlines ", 1, spot); return builtin_call(e, m->s_, n); }
	(void)v; retry(); wrong("numbers have no '@'", m->s_);
}
static node *common(node **v, int n, int max, node *(*f)(node *, node *, int)) { int i; node *r = v[0]; for (i = 1; i < n; i++) r = f(r, v[i], max); return r; }
static node *larger(node *a, node *b, int max) { node *first = NULL; if (istext(a->t) && istext(b->t)) { a = once(a, &first); b = once(b, &first); return both_(first, cast(cond(binary(max ? N_GE : N_LE, lib("pl_cmp", &t_int, a, b, NULL, NULL), num1(0)), a, b), &t_text)); } a = once(number_(a), &first); b = once(number_(b), &first); a = cond(binary(max ? N_GE : N_LE, a, b), a, b); return both_(first, a); }
static node *special(name *nm)	/* functions that look at the type; NULL: another one */
{
	const char *s = nm->s_; node *v[6], *a; int n; if (!among(special_, s) || !strcmp(s, "range") || !strcmp(s, "enumerate") || !strcmp(s, "zip")) return NULL;
	next(); if (!strcmp(s, "sorted")) {
		sym *h; type *l; int b_made = 0; const char *sp = spot; if (x.tok == ')') wrong("too few arguments for '@'", s); if (ahead()) a = made(')'), b_made = 1; else { a = expr(); if (!skip(',') && x.tok != ')') want(')'); } if (any(a->t) && a->t != &t_any) { while (x.tok != ')' && x.tok != L_NL && x.tok != L_EOF) next(); want(')'); return var(hidden(&t_any)); }
		l = known(a->t); spot = sp; if (isdict(l)) a = lib("pl_column", l = list_of(l->n == 1 ? &t_text : &t_int), a, num1(0), NULL, NULL); if (!islist(l)) { retry(); wrong("sorted needs a list", NULL); }
		h = hidden(l); h->v = 2; temps = 1; { node *k = assign(var(h), lib("pl_lkeep", l, mine(a), NULL, NULL, NULL)); return b_made ? seq(seq(k, lib("pl_sort", &t_void, var(h), NULL, NULL, NULL)), var(h)) : seq(seq(k, sort_(var(h), l)), var(h)); }
	}
	n = arguments(v, 6, s); if (!n) { if (!strcmp(s, "list")) return newlist(list_of(&t_void)); wrong("too few arguments for '@'", s); } a = v[0]; if (n > 1 && strcmp(s, "min") && strcmp(s, "max") && strcmp(s, "list") && strcmp(s, "round") && !(n == 2 && *s == 'i' && istext(a->t))) wrong("too many arguments for '@'", s); if (any(a->t) && a->t != &t_any && strcmp(s, "len")) return var(hidden(&t_any));
	if (!strcmp(s, "len")) { if (istext(a->t)) return lib("pl_len", &t_int, a, NULL, NULL, NULL); if (!isbox(a->t)) { retry(); wrong(phrase("len needs a text, a list or a dictionary, not ", called(a->t), NULL, NULL), NULL); } return field(a, 0, &t_int); }
	if (!strcmp(s, "int")) return n == 2 ? lib("pl_base", &t_int, a, whole_(v[1]), here(), NULL) : istext(a->t) ? lib("pl_int", &t_int, a, here(), NULL, NULL) : cast(number_(a), &t_int); if (!strcmp(s, "float")) return istext(a->t) ? lib("pl_float", &t_float, a, here(), NULL, NULL) : cast(number_(a), &t_float); if (!strcmp(s, "bool")) return cast(yes(a), &t_bool);
	if (!strcmp(s, "str") || !strcmp(s, "hex")) { struct fm f = { 0 }; if (istext(a->t)) return a; f.q = &f.first; if (*s == 'h') put(&f, "0x", 2); show(&f, a, "x", *s == 'h'); return formatted(&f, "pl_fmt", &t_text); } if (!strcmp(s, "bin")) return lib("pl_bin", &t_text, whole_(a), NULL, NULL, NULL);
	if (!strcmp(s, "abs")) { node *f = NULL; number_(a); if (a->t->k == T_FLOAT) return lib("fabsf", &t_float, a, NULL, NULL, NULL); a = once(whole_(a), &f); return both_(f, cond(binary(N_LT, a, num1(0)), mk(N_NEG, &t_int, a, NULL), a)); }
	if (!strcmp(s, "min") || !strcmp(s, "max")) { int mx = s[1] == 'a'; if (n == 1) { type *e = known(a->t)->elem; if (!e || isrec(e) || isbox(e) || isdict(a->t)) { retry(); wrong("this needs numbers or a list", NULL); } return cooked(lib("pl_best", e->k == T_FLOAT || e->k == T_BOOL ? &t_int : e, a, num1(mx), here(), NULL), e); } return common(v, n, mx, larger); }
	if (!strcmp(s, "sum") || !strcmp(s, "any") || !strcmp(s, "all")) { type *e = known(a->t)->elem; if (!e || !num_(e) || isdict(a->t)) { retry(); wrong("'@' needs a list of numbers", s); } if (*s == 's') return lib(e->k == T_FLOAT ? "pl_fsum" : "pl_sum", e->k == T_FLOAT ? &t_float : &t_int, a, NULL, NULL, NULL); { node *f = NULL; if (*s == 'a' && s[1] == 'n') return cast(lib("pl_anyof", &t_int, a, NULL, NULL, NULL), &t_bool); a = once(a, &f); return both_(f, cast(binary(N_EQ, lib("pl_lcount", &t_int, a, num1(0), NULL, NULL), num1(0)), &t_bool)); } }
	if (!strcmp(s, "round") && n == 2) { node *p = lib("powf", &t_float, real(10), cast(whole_(v[1]), &t_float), NULL, NULL), *f = NULL; p = once(p, &f); return both_(f, binary(N_DIV, lib("roundf", &t_float, binary(N_MUL, cast(number_(a), &t_float), p), NULL, NULL, NULL), p)); }
	if (!strcmp(s, "round") || !strcmp(s, "floor") || !strcmp(s, "ceil")) { number_(a); if (a->t->k != T_FLOAT) return a; return cast(lib(*s == 'r' ? "roundf" : *s == 'f' ? "floorf" : "ceilf", &t_float, a, NULL, NULL, NULL), &t_int); }
	if (!strcmp(s, "reversed")) { if (istext(a->t)) return lib("pl_step", &t_text, a, num1(1 << 31), num1(1 << 31), num1(-1)); if (!islist(a->t)) { retry(); wrong("reversed needs a list or a text", NULL); } return lib("pl_lsub", known(a->t), a, num1(1 << 31), num1(1 << 31), num1(-1)); }
	if (n == 1) { if (islist(a->t)) return mine(a); if (isdict(a->t)) return lib("pl_column", list_of(a->t->n == 1 ? &t_text : &t_int), a, num1(0), NULL, NULL); } if (n != 2) wrong("list(count, value) makes a list", NULL);
	{ type *e = v[1]->t; if (any(e)) return newlist(list_of(&t_any)); if (!num_(e)) { retry(); wrong("list(count, value) is for numbers: [value for i in range(count)]", NULL); } if (e->k != T_FLOAT && e->k != T_BOOL) e = &t_int; return lib("pl_fill", list_of(e), num1(what(list_of(e))), raw(v[1]), whole_(a), NULL); }
}
/* ---- loops over ranges, lists, texts and dictionaries: as a statement and inside of [ ] ---- */
struct inside { node *value, *key; int dict, close; struct lex start, end; sym *h; type *t; };	/* [value for ..] */
static struct var *counter(name *nm, type *t, struct inside *in)	/* the variable of a loop; one inside of [ ] is only known there */
{ struct var *v; char b[80]; u32 k = 0, n; const char *s; if (!in) return var_(nm, t); for (s = nm->s_; *s && k < 60; ) b[k++] = *s++; b[k++] = '@'; for (n = in->start.p - in->start.src; n; n /= 10) b[k++] = '0' + n % 10; v = tmp_(sizeof *v); v->nm = nm; v->f = fact(scope, intern(b, k)); learn(v->f, t); v->t = known(v->f->t ? v->f->t : t); v->s = hidden(v->t); v->shade = 1; v->next = vars; return vars = v; }
static struct inside *apart(name *nm, type *t, struct inside *in, struct inside *own)	/* a loop may use a name again for something of another kind: that one is only known there */
{ type *o; if (in) return in; o = fact(scope, nm)->t; if (!o || blank(o) || blank(t) || o == t || (num_(o) && num_(t)) || (isbox(o) && isbox(t) && !o->n == !t->n)) return NULL; own->start = x; return own; }
struct side { sym *h; type *t, *box; node *open, *first, *last; u8 add; };	/* what a loop goes over */
static void enter_(node ***q, struct side *s, node *e)
{
	type *t = known(e->t); if (!istext(t) && !isbox(t)) { retry(); wrong(phrase("for needs range(..), a list, a dictionary or a text, not ", called(e->t), num_(e->t) ? ": range(..) counts" : NULL, NULL), NULL); }
	s->t = s->box = t; s->h = hidden(t); emit(q, s->open = nothing()); if (temps) { sym *m = hidden(&t_mark); s->open->op = S_EXPR; s->open->a = assign(var(m), lib("pl_mark", &t_mark, NULL, NULL, NULL, NULL)); s->last = stm(lib("pl_release", &t_void, var(m), NULL, NULL, NULL)); } else s->last = nothing(); temps = 0; emit(q, s->first = stm(assign(var(s->h), e)));
}
static sym *moved; static int changes_; static void watch(node *n, int before) { if (before && n->op == N_ASSIGN && n->a->op == N_VAR && n->a->s == moved) changes_ = 1; }
static void careful(struct side *s, node *body, int swapped, int dropped)	/* the variable gets another value inside of the loop: the loop keeps the old one */
{
	node *e = s->first->a->b; if (e->op != N_VAR && e->op != N_DEREF) return; changes_ = e->op == N_DEREF ? swapped || dropped : swapped && e->s->glob; moved = e->op == N_VAR ? e->s : NULL; if (!changes_) each(body, watch); if (!changes_) return;
	s->first->a->b = lib(istext(s->t) ? "pl_new" : "pl_lcopy", s->t, e, NULL, NULL, NULL); if (s->last->op == S_BLOCK) { sym *m = hidden(&t_mark); s->open->op = S_EXPR; s->open->a = assign(var(m), lib("pl_mark", &t_mark, NULL, NULL, NULL, NULL)); s->last->op = S_EXPR; s->last->a = lib("pl_release", &t_void, var(m), NULL, NULL, NULL); }
}
static struct var *lend(name *nm, struct side *s, node ***q, node *from, sym *k, struct inside *in, node **after)	/* element k as nm; from: its address */
{
	type *e = istext(s->t) ? &t_text : s->t->elem; struct var *w; struct fact *f; struct inside mine_; in = apart(nm, e, in, &mine_);
	if (isrec(e) || isbox(e)) { w = split && scope == home ? lasting(sizeof *w) : tmp_(sizeof *w); w->nm = nm; w->t = e; w->alias = 1; w->shade = in != NULL; if (split && scope == home && !in) brief_ = 2, w->s = global(NULL, ptr_to(e)), reserve(w->s, 1), brief_ = 1; else w->s = hidden(ptr_to(e)); w->f = fact(scope, nm); if (!in) learn(w->f, e); if (w->f->moves && !istext(s->t)) w->in = s->h, w->nth = k, w->box = s->box, w->add = s->add; w->next = vars; vars = w; if (!w->in) emit(q, stm(assign(var(w->s), from))); else w->shade = 1; return w; }
	if (!istext(e)) { node *v = deref(from); v->t = e; w = counter(nm, e, in); emit(q, stm(put_in(w, v))); return w; }
	f = in ? NULL : fact(scope, nm); if (istext(s->t)) { sym *c = hidden(&t_int); node *p; c->taken = 1; p = mk(N_DEREF, &t_uchar, binary(N_ADD, cast(var(s->h), ptr_to(&t_uchar)), var(k)), NULL); emit(q, stm(assign(var(c), p))); from = cast(addr_of(var(c)), &t_text); } else { from = deref(from); from->t = e; }
	if (!in && (f->set || f->shared)) { w = var_(nm, e); emit(q, stm(put_in(w, from))); temps = 0; return w; }	/* a copy of its own */
	if (!in) { struct var *own = var_(nm, e); sym *b = hidden(&t_text); node *z = stm(assign(var(b), number(0, &t_text))); w = tmp_(sizeof *w); w->nm = nm; w->t = e; w->f = own->f; w->lent = 1; w->s = b; b->v = 1; w->next = vars; vars = w; emit(q, stm(assign(var(b), from))); if (own->lent) return w; if (!f->used) { f->left = 1; return w; } { node *c = mk(S_IF, NULL, stm(put_in(own, var(b))), NULL); c->c = truth(var(b)); z->next = c; *after = z; } temps = 0; return w; }
	w = counter(nm, e, in); w->lent = 1; w->s->v = 1; w->f = fact(n_ret, nm); emit(q, stm(assign(var(w->s), from))); return w;
}
static void inner(node ***q, struct inside *in);
static void unshade(struct var *old) { struct var **p; for (p = &vars; *p && *p != old; ) if ((*p)->shade || ((*p)->lent && !(*p)->par)) *p = (*p)->next; else p = &(*p)->next; }
static node *body(void); static node *either(void);
static sym *turner; static int turned_; static void turning(node *n, int before) { if (before && n->op == N_ASSIGN && n->a->op == N_VAR && n->a->s == turner) turned_ = 1; }
static void loop(node ***q, struct inside *in)	/* after 'for' */
{
	name *nm = x.nm, *nm2 = NULL; node *c, *b, *step, *n, *first = NULL, **fq = &first, *after = NULL, *after2 = NULL, **bq; struct var *kv = vars; int po = pokes, so = swaps, dr = drops, kt; if (x.tok != L_NAME) oops("a name is missing after 'for'", NULL); spot = NULL; next(); if (skip(',')) { nm2 = x.nm; if (x.tok != L_NAME) oops("a second name is missing here", NULL); next(); } if (!word("in")) oops("'in' is missing here: for x in ..", NULL);
	if (isword("range") && follows() == '(') {
		node *v[3], *from, *to, *by; int k; sym *e, *i; struct var *w; struct inside own; if (nm2) oops("range gives one number at a time", NULL); next(); next(); for (k = 0; x.tok != ')'; ) { if (k == 3) oops("range takes at most three numbers", NULL); v[k++] = expr(); if (!skip(',')) break; } want(')'); if (!k) wrong("range needs a number", NULL); from = k > 1 ? whole_(v[0]) : num1(0); to = whole_(v[k > 1]); by = k > 2 ? whole_(v[2]) : num1(1); if (by->op != N_NUM || !by->v) wrong("the step has to be a plain number, not 0", NULL);
		w = counter(nm, &t_int, apart(nm, &t_int, in, &own)); e = hidden(&t_int); if (w->alias) wrong("'@' is a record", nm->s_); i = w->t->k == T_FLOAT || w->s->glob ? hidden(&t_int) : w->s; v[0] = stm(assign(var(i), from)); emit(q, v[0]); if (to->op != N_NUM) emit(q, stm(assign(var(e), to)));
		depth_++; c = binary(by->v > 0 ? N_LT : N_GT, var(i), to->op == N_NUM ? to : var(e)); if (i != w->s) emit(&fq, stm(assign(var(w->s), cast(var(i), w->t)))); if (in) inner(&fq, in); else emit(&fq, body()); turner = i; turned_ = 0; for (n = first; n; n = n->next) each(n, turning); if (turned_ && i == w->s) { node *g; i = hidden(&t_int); g = stm(assign(var(w->s), var(i))); g->next = first; first = g; v[0]->a->a->s = i; c->a->s = i; }	/* a loop counts on, whatever its body does to the number */
		step = stm(assign(var(i), binary(N_ADD, var(i), by))); depth_--; n = mk(S_LOOP, NULL, mk(S_BLOCK, NULL, first, NULL), step); n->c = c; if (by->v > 0 && from->op == N_NUM && from->v >= 0) n->s = i, n->v = from->v; emit(q, n); if (in) vars = kv; else unshade(kv); return;
	}
	{
		struct side s = { 0 }, z = { 0 }; int en = isword("enumerate") && follows() == '(', zi = isword("zip") && follows() == '(', items = 0; node *e, *i0 = num1(0); sym *k = hidden(&t_int), *pt = NULL; type *y; kt = temps; temps = 0;
		if (en || zi) { next(); next(); e = expr(); if (!nm2) oops(en ? "for i, x in enumerate(..) needs two names" : "for a, b in zip(..) needs two names", NULL); enter_(q, &s, e); if (en && skip(',')) i0 = whole_(expr()); if (zi) { want(','); enter_(q, &z, expr()); if (isdict(z.t)) wrong("zip is for lists and texts", NULL); } want(')'); if (isdict(s.t)) wrong("this is for lists and texts", NULL); }
		else { e = in ? either() : expr(); if (x.tok == '.') { next(); if (!isword("items")) oops("the ':' is missing here", NULL); next(); want('('); want(')'); items = 1; } if (nm2 && !items) oops("two names need enumerate(..), zip(.., ..) or d.items(); else: for row in l: a, b = row", NULL); if (items && !nm2) oops("items() gives two: for key, value in ..", NULL); enter_(q, &s, e); if (items && !isdict(s.t)) { retry(); wrong("only dictionaries have items()", NULL); } }
		emit(q, stm(assign(var(k), num1(0)))); y = s.t; depth_++; walks++; c = istext(y) ? truth(mk(N_DEREF, &t_uchar, binary(N_ADD, cast(var(s.h), ptr_to(&t_uchar)), var(k)), NULL)) : binary(N_LT, var(k), field(var(s.h), 0, &t_int)); if (zi) c = binary(N_LAND, c, istext(z.t) ? truth(mk(N_DEREF, &t_uchar, binary(N_ADD, cast(var(z.h), ptr_to(&t_uchar)), var(k)), NULL)) : binary(N_LT, var(k), field(var(z.h), 0, &t_int)));
		if (isdict(y)) {
			type *ke = y->n == 1 ? &t_text : y->n == 3 && !settled ? (unsure = 1, &t_any) : &t_int; struct side a = s; int kn = y->n; pt = hidden(ptr_to(&t_int)); emit(&fq, stm(assign(var(pt), binary(N_ADD, field(var(s.h), 8, ptr_to(&t_int)), binary(N_MUL, var(k), num1(esize(y) / 4)))))); a.t = list_of(ke); (void)kn; lend(nm, &a, &fq, cast(var(pt), ptr_to(ke)), k, in, &after);
			if (nm2) { a.t = list_of(y->elem); a.add = 1; lend(nm2, &a, &fq, cast(binary(N_ADD, var(pt), num1(1)), ptr_to(y->elem->k == T_BOOL ? &t_cell : y->elem)), k, in, &after2); }
		} else {
#define ELEMENT(s) (istext(s.t) ? NULL : binary(N_ADD, field(var(s.h), 8, ptr_to(s.t->elem->k == T_BOOL ? &t_cell : s.t->elem)), var(k)))
			if (en) { struct inside own; struct var *w = counter(nm, &t_int, apart(nm, &t_int, in, &own)); emit(&fq, stm(put_in(w, binary(N_ADD, var(k), i0)))); } lend(en ? nm2 : nm, &s, &fq, ELEMENT(s), k, in, &after); if (zi) lend(nm2, &z, &fq, ELEMENT(z), k, in, &after2); }
		bq = fq; if (in) inner(&fq, in); else emit(&fq, body()); step = stm(assign(var(k), binary(N_ADD, var(k), num1(1)))); depth_--; walks--; n = mk(S_LOOP, NULL, mk(S_BLOCK, NULL, first, NULL), step); n->c = c;
		if (pokes != po) { struct var *w; for (w = vars; w && w != kv; w = w->next) if (w->alias && !w->par && !w->in && !w->f->moves) w->f->moves = changed = 1; else if (w->lent && !in && !w->f->set) { w->f->set = 1; changed = 1; } }	/* its text could be gone: with a copy of its own from now on */
		careful(&s, *bq, swaps != so, drops != dr); if (zi) careful(&z, *bq, swaps != so, drops != dr); if (after) { node *t = after; after = t->next; t->next = NULL; emit(q, t); } if (after2) { node *t = after2; after2 = t->next; t->next = NULL; emit(q, t); }
		emit(q, n); emit(q, after); emit(q, after2); if (z.last) emit(q, z.last); emit(q, s.last); temps = kt; if (in) vars = kv; else unshade(kv);
	}
}
static void inner(node ***q, struct inside *in)	/* the rest of [value for .. if ..] */
{
	if (word("for")) { node *b = NULL, **bq = &b; loop(&bq, in); emit(q, mk(S_BLOCK, NULL, b, NULL)); return; }
	if (word("if")) { node *n = mk(S_IF, NULL, NULL, NULL), *b = NULL, **bq = &b; int k = temps; temps = 0; n->c = condition(); temps = k; inner(&bq, in); n->a = b; emit(q, n); return; }
	if (x.tok != in->close) oops("'for', 'if' or the closing bracket is missing here", NULL); in->end = x; x = in->start; line_ = x.line;
	{
		int kt = temps; node *v, *k = NULL, *s; sym *m; type *t; temps = 0; v = expr(); if (in->dict) { want(':'); k = v; v = expr(); } if (v->t->k == T_VOID) wrong("this gives no value", NULL);
		t = in->dict ? dict_of(norm(v->t), any(k->t) ? 3 : istext(k->t) ? 1 : 2) : list_of(norm(v->t)); in->t = t = known(t); if (any(v->t) || (k && any(k->t))) { unsure = 1; } else {
		in->h->t = t; if (k) { node *p = deref(lib("pl_put", ptr_to(t->elem->k == T_BOOL ? &t_cell : t->elem), var(in->h), istext(k->t) ? k : whole_(k), NULL, NULL)); p->t = t->elem; s = stm(into(p, v)); } else s = stm(append(var(in->h), t->elem, v));
		if (temps) { m = hidden(&t_mark); emit(q, stm(assign(var(m), lib("pl_mark", &t_mark, NULL, NULL, NULL, NULL)))); emit(q, s); emit(q, stm(lib("pl_release", &t_void, var(m), NULL, NULL, NULL))); } else emit(q, s); } temps = kt; }
	x = in->end;
}
static node *made(int close)	/* x stands at the value */
{
	struct inside in = { 0 }; node *list = NULL, **q = &list; int d = 0; in.start = x; in.close = close; in.dict = close == '}'; in.h = hidden(list_of(&t_any)); in.t = NULL;
	for (;; next()) { if (x.tok == '(' || x.tok == '[' || x.tok == '{') d++; else if (x.tok == ')' || x.tok == ']' || x.tok == '}') d--; else if (!d && isword("for")) break; } next();
	emit(&q, nothing()); loop(&q, &in); next(); if (!in.t || any(in.t)) { unsure = 1; return var(hidden(&t_any)); } list->op = S_EXPR; list->a = assign(var(in.h), newlist(in.t)); in.h->v = 2; temps = 1; owner.f = NULL; return stms(list, var(in.h));
}
/* ---- values ---- */
static type *hint;	/* what the list that is being written is for */
static node *literal(int close)	/* after '[' or '{', or behind the first element of ( , ) */
{
	node *list = NULL, **q = &list, *v[8], *k; int n = 0, i, dict = close == '}', same = 1; type *h = hint, *e = h && isbox(h) && !h->n == !dict ? h->elem : NULL; int kd = 3; sym *s = hidden(list_of(&t_any)); node *vals = NULL, **vq = &vals, *p; (void)v; hint = NULL; if (e && e->k == T_VOID) e = NULL; if (x.tok != close && ahead()) return made(close);
	emit(&q, nothing()); while (x.tok != close) {
		node *a; hint = e; a = expr(); if (dict) { if (any(a->t)) unsure = 1; else { int w = istext(a->t) ? 1 : 2; if (kd != 3 && kd != w) wrong("the keys have to be all texts or all whole numbers", NULL); kd = w; if (w == 2) a = whole_(a); } want(':'); k = stm(a); *vq = k; vq = &k->next; a = expr(); } if (a->t->k == T_VOID) wrong("this gives no value", NULL);
		if (isrec(a->t) && e && isrec(e) && e != a->t) wrong("these are different kinds of records", NULL); e = merge(e, norm(a->t), dict ? "a value" : "a list element"); if (a->op != N_NUM) same = 0; k = stm(a); *vq = k; vq = &k->next; n++; if (!skip(',')) break; } want(close); hint = NULL; if (dict && kd == 3 && h && isdict(h)) kd = h->n;
	if (!e) e = &t_void; { type *t = dict ? dict_of(e, kd) : list_of(e), *u = known(t); if (any(u) && n) return var(hidden(&t_any)); if (!n) { type *z = any(u) ? t : u; owner.f = NULL; { node *l = newlist(blank(e) ? dict ? dict_of(&t_int, kd) : list_of(&t_int) : t); node *c = tmp_(sizeof *c); *c = *l; c->t = z; return c; } }
	  if (same && n > 2 && !dict && num_(e)) { int *b = tmp_(4 * n); for (i = 0, p = vals; p; p = p->next) b[i++] = cast(p->a, e)->v; return lib("pl_from", t, num1(what(t)), cast(text((char *)b, 4 * n), &t_text), num1(n), NULL); }
	  s->t = t; list->op = S_EXPR; list->a = assign(var(s), newlist(t)); for (p = vals; p; p = p->next) { if (dict) { node *d = deref(lib("pl_put", ptr_to(e->k == T_BOOL ? &t_cell : e), var(s), p->a, NULL, NULL)); d->t = e; p = p->next; emit(&q, stm(into(d, p->a))); } else emit(&q, stm(append(var(s), e, p->a))); } }
	s->v = 2; temps = 1; owner.f = NULL; return stms(list, var(s));
}
static struct mod *modnamed(name *n) { struct use *u = used(n); return u && !u->what ? u->m : NULL; }
static node *callargs(struct def *d)	/* after '(' of a function of the program */
{
	node *a[8] = { 0 }; int n = 0, named = 0, i; const char *sp = spot, *s = d->nm->s_;
	while (x.tok != ')') { i = n; if (x.tok == L_NAME && follows() == '=') { for (i = 0; i < d->np && d->par[i] != x.nm; i++) ; if (i == d->np) { char *b = mem(200), *p = b; const char *q; int j; *p++ = ' '; for (j = 0; j < d->np; j++) { for (q = d->par[j]->s_; *q && p < b + 190; ) *p++ = *q++; *p++ = ' '; } *p = 0; unknown(phrase("'", s, "' has no parameter '", NULL), x.nm->s_, b, 2, x.at); } next(); next(); named = 1; } else if (named) oops("a value without a name comes before the ones with names", NULL); if (i >= 8 || i >= d->np) { spot = sp; wrong(phrase("'", s, d->np ? "' takes fewer arguments" : "' takes no arguments", NULL), NULL); } if (a[i]) oops("this parameter has its value already", NULL); if (!n && ahead()) { a[i] = made(')'); spot = sp; return instance(d, a, i + 1); } a[i] = expr(); if (i >= n) n = i + 1; if (!skip(',')) break; }
	want(')'); spot = sp; return instance(d, a, n);
}
static node *construct(struct rec *r)	/* after '(' of a record */
{
	sym *s = r->t->m, *h; node *first = NULL, *b; int named = 0; if (skip(')')) return var(r->zero); h = hidden(ptr_to(r->t)); first = assign(var(h), field(lib("pl_rec", list_of(r->t), num1(what(list_of(r->t))), num1(r->t->n), addr_of(var(r->zero)), NULL), 8, ptr_to(r->t)));
	while (x.tok != ')') { sym *f = s; node *p; struct fact *k; if (x.tok == L_NAME && follows() == '=') { for (f = r->t->m; f && f->nm != x.nm; f = f->next) ; if (!f) fieldof(var(r->zero), x.nm); next(); next(); named = 1; } else { if (named) oops("a value without a name comes before the ones with names", NULL); if (!f) wrong("this record has fewer fields", NULL); s = f->next; }
		b = expr(); k = fact(r->nm, f->nm); learn(k, norm(b->t)); if (changed) { if (!skip(',')) break; continue; } p = deref(var(h)); p = member(p, f->nm); p->t = f->t; first = seq(first, into(p, b)); if (!skip(',')) break; } want(')'); owner.f = NULL; return seq(first, deref(var(h)));
}
static node *primary(void)
{
	node *n; name *nm; struct var *v; struct def *d; struct rec *r; const char *s, *e;
	switch (x.tok) {
	case L_INT: n = num1(x.v); owner.f = NULL; next(); return n; case L_REAL: n = real(x.f); owner.f = NULL; next(); return n; case L_TEXT: n = words(); owner.f = NULL; return n; case '[': next(); return literal(']'); case '{': next(); return literal('}');
	case '(': { type *h = hint; struct lex k = x; hint = NULL; next(); n = expr(); if (x.tok == ',') { x = k; next(); return literal(')'); } want(')'); hint = h; return n; }
	}
	if (x.tok != L_NAME) oops(x.tok == L_NL ? "something is missing at the end of this line" : x.tok == L_IN ? "this line stands too far to the right" : "this is not expected here", NULL);
	nm = x.nm; s = nm->s_; spot = x.at; v = var_(nm, NULL); if (v) { next(); if (x.tok == '(') { retry(); wrong("'@' is a variable, not a function", s); } return value(v); } owner.f = NULL;
	if (!strcmp(s, "true") || !strcmp(s, "True") || !strcmp(s, "false") || !strcmp(s, "False")) { next(); return number((*s | 32) == 't', &t_bool); }
	if (!strcmp(s, "pi") && follows() != '(') { next(); return real(3.14159265f); } if (!strcmp(s, "pin") && follows() != '=') { next(); n = primary(); return cast(lib("pl_level", &t_int, whole_(n), here(), NULL, NULL), &t_int); }
	if (follows() == '.') { struct mod *m = modnamed(nm); if (m) { next(); next(); if (x.tok != L_NAME) oops("a name is missing after the point", NULL); nm = x.nm; s = nm->s_; spot = x.at; next(); if (x.tok == '(') { next(); if ((d = findef(nm, m->nm))) return callargs(d); if ((r = findrec(nm, m->nm))) return construct(r); } else if ((v = shared_(m->nm, nm))) return value(v); retry(); wrong(phrase("the file ", m->nm->s_, ".lyne has no '", phrase(s, "'", NULL, NULL)), NULL); } }
	next(); if (x.tok != '(') { struct use *u = used(nm); if (u && u->what && (v = shared_(u->m->nm, u->what))) return value(v); if (!strcmp(s, "input")) return cast(lib("pl_ready", &t_int, NULL, NULL, NULL, NULL), &t_bool); if ((e = entry(s, 0)) && !e[strlen(e) + 2]) return lib(e, sigtype(e[strlen(e) + 1]), NULL, NULL, NULL, NULL); retry(); if (e || among(special_, s) || findef(nm, home)) wrong("'@' needs ( )", s); unknown("there is no '", s, " true false pi pin ", 0, spot); }
	if ((r = findrec(nm, home))) { next(); return construct(r); } if ((d = findef(nm, home))) { next(); return callargs(d); }
	if (!strcmp(s, "receive") && x.tok == '(') { next(); if (skip(')')) return lib("pl_receive", &t_text, NULL, NULL, NULL, NULL); n = whom(0); want(')'); owner.f = NULL; return lib("pl_hear", &t_text, n, NULL, NULL, NULL); }
	{ const char *sp = spot; if ((n = special(nm))) return n; if ((e = entry(s, 0))) { next(); return builtin_call(e, s, NULL); } unknown("there is no function '", s, special_, 0, sp); }
}
static node *postfix(void)
{
	node *n = primary();
	for (;;) {
		if (x.tok == '.') { struct lex k = x; next(); if (isword("items") && isdict(n->t)) { x = k; return n; } n = method(n); }
		else if (x.tok == '[') {
			node *a = NULL, *b = NULL, *st = NULL; const char *sp = x.at; struct fact *own = owner.f; int deep = owner.deep; next(); if (x.tok != ':') a = expr();
			if (skip(':')) { if (x.tok != ']' && x.tok != ':') b = expr(); if (skip(':') && x.tok != ']') st = expr(); want(']'); owner.f = NULL; if (n->t == &t_any) continue; spot = sp; if (!istext(n->t) && !islist(n->t)) { retry(); wrong("only texts and lists can be cut with [a:b]", NULL); }
				if (istext(n->t) && !st) { n = lib("pl_sub", &t_text, n, a ? whole_(a) : num1(0), b ? whole_(b) : num1(0x7fffffff), NULL); continue; } n = lib(istext(n->t) ? "pl_step" : "pl_lsub", known(n->t), n, a ? whole_(a) : num1(1 << 31), b ? whole_(b) : num1(1 << 31), st ? whole_(st) : num1(1)); continue; }
			want(']'); spot = sp; if (n->t == &t_any) n = var(hidden(&t_any)); else if (istext(n->t)) n = lib("pl_char", &t_text, n, whole_(a), here(), NULL); else if (isdict(n->t)) { if (!any(a->t)) { owner.f = own; owner.deep = deep; if (n->t->n == 3) teach(dict_of(&t_void, istext(a->t) ? 1 : 2)); } n = entry_of(n, a); } else if (islist(n->t)) n = element(n, a); else { retry(); wrong("only texts, lists and dictionaries have elements", NULL); } owner.f = own; owner.deep = deep + 1;
		} else return n;
	}
}
static node *unary(void)
{
	node *n, *p; const char *sp; if (skip('-')) { n = number_(unary()); if (n->t->k == T_BOOL) n = cast(n, &t_int); return n->op == N_NUM ? number(n->t->k == T_FLOAT ? n->v ^ (int)0x80000000 : -(u32)n->v, n->t) : mk(N_NEG, n->t, n, NULL); } if (skip('+')) return number_(unary()); if (skip('~')) { n = whole_(unary()); return n->op == N_NUM ? num1(~n->v) : mk(N_COM, &t_int, n, NULL); }
	n = postfix(); sp = x.at; if (skip(L_POW)) { p = unary(); owner.f = NULL; spot = sp; number_(p); number_(n); if (p->op == N_NUM && p->t == &t_int && (p->v == 2 || p->v == 3)) { node *f = NULL, *q, *a = once(n->t->k == T_BOOL ? cast(n, &t_int) : n, &f); q = binary(N_MUL, a, a); if (p->v == 3) q = binary(N_MUL, q, a); return both_(f, q); } if (isint(n->t) && isint(p->t)) return lib("pl_ipow", &t_int, whole_(n), whole_(p), NULL, NULL); return lib("powf", &t_float, cast(n, &t_float), cast(p, &t_float), NULL, NULL); } return n;
}
static node *guess(void) { return number(0, &t_any); }
static node *nozero(node *n) { node *c; if (n->op == N_NUM && n->v << 1) return n; c = mk(N_NOZERO, n->t, n, NULL); c->v = line_; fails = 1; return c; }
static node *operate(int op, node *a, node *b)
{
	owner.f = NULL; if (a->t == &t_any || b->t == &t_any) return guess();
	if (op == N_ADD && istext(a->t) && istext(b->t)) return lib("pl_cat", &t_text, a, b, NULL, NULL); if (op == N_ADD && (istext(a->t) || istext(b->t))) { retry(); wrong(phrase("a text and ", called(istext(a->t) ? b->t : a->t), " cannot be added: use \"..{x}..\" or str(x)", NULL), NULL); } if (op == N_MUL && istext(a->t)) return lib("pl_times", &t_text, a, whole_(b), NULL, NULL); if (op == N_MUL && istext(b->t)) return lib("pl_times", &t_text, b, whole_(a), NULL, NULL);
	if (islist(a->t) || islist(b->t)) { type *t; if (any(a->t) || any(b->t)) return var(hidden(&t_any)); if (op == N_MUL) { if (!islist(a->t)) { node *k = a; a = b; b = k; } return lib("pl_ltimes", known(a->t), a, whole_(b), NULL, NULL); } if (op != N_ADD || !islist(a->t) || !islist(b->t)) { retry(); wrong("lists can only be added to lists", NULL); } t = known(merge(a->t, b->t, "the first list")); if (any(t)) return var(hidden(&t_any)); if (t != (blank(a->t->elem) ? t : a->t) || t != (blank(b->t->elem) ? t : b->t)) wrong("one list has whole numbers, the other one fractions", NULL); return lib("pl_extend", t, lib("pl_lcopy", t, a, NULL, NULL, NULL), b, NULL, NULL); }
	if (op == N_MOD && istext(a->t)) wrong("values go into the text itself: \"{x:.1f}\"", NULL);
	number_(a); number_(b); if (op == N_DIV) return binary(N_DIV, cast(a, &t_float), nozero(cast(b, &t_float)));
	if (op == N_MOD || !op) { int fl = a->t->k == T_FLOAT || b->t->k == T_FLOAT; if (fl) { if (op) return lib("pl_fmod", &t_float, cast(a, &t_float), cast(b, &t_float), here(), NULL); return lib("floorf", &t_float, binary(N_DIV, cast(a, &t_float), nozero(cast(b, &t_float))), NULL, NULL, NULL); }
		a = whole_(a); b = whole_(b); if (b->op == N_NUM && b->v > 0 && !(b->v & (b->v - 1))) { int k = 0; while (1 << k < b->v) k++; return op ? binary(N_AND, a, num1(b->v - 1)) : binary(N_SHR, a, num1(k)); }
		if (b->op == N_NUM && b->v > 0) {	/* rounding down: the bits of a number below 0 are turned before and after */
			node *f = NULL, *q, *g; a = once(a, &f); g = once(binary(N_SHR, a, num1(31)), &f); q = binary(N_XOR, binary(N_DIV, binary(N_XOR, a, g), b), g); if (op) q = binary(N_SUB, a, binary(N_MUL, q, b)); return both_(f, q); }
		{ node *f = NULL, *q, *r; a = once(a, &f); b = once(nozero(b), &f); if (op) q = NULL, r = once(binary(N_MOD, a, b), &f); else q = once(binary(N_DIV, a, b), &f), r = binary(N_SUB, a, binary(N_MUL, q, b));	/* the processor rounds towards 0, we round down */
		  return both_(f, op ? cond(binary(N_LAND, binary(N_LT, binary(N_XOR, r, b), num1(0)), r), binary(N_ADD, r, b), r) : cond(binary(N_LAND, binary(N_LT, binary(N_XOR, a, b), num1(0)), r), binary(N_ADD, q, num1(-1)), q)); } }
	return binary(op, a, b);
}
static int rank(int *op) { switch (x.tok) { case '*': *op = N_MUL; return 6; case '/': *op = N_DIV; return 6; case L_IDIV: *op = 0; return 6; case '%': *op = N_MOD; return 6; case '+': *op = N_ADD; return 5; case '-': *op = N_SUB; return 5; case L_SHL: *op = N_SHL; return 4; case L_SHR: *op = N_SHR; return 4; case '&': *op = N_AND; return 3; case '^': *op = N_XOR; return 2; case '|': *op = N_OR; return 1; } return 0; }
static node *climb(int min) { node *a = unary(), *b; int op, r; while ((r = rank(&op)) >= min && r) { const char *sp = x.at; next(); b = climb(r + 1); spot = sp; a = operate(op, a, b); } return a; }
static node *relation(node *a, int op, node *b)
{
	owner.f = NULL; if (any(a->t) || any(b->t)) return num1(1); if (isbox(a->t) && isbox(b->t) && !a->t->n == !b->t->n) { type *t; if ((islist(a->t) && isrec(known(a->t)->elem)) || (isdict(a->t) && op != N_EQ && op != N_NE)) wrong("these two cannot be compared", NULL); t = known(merge(a->t, b->t, "the first one")); if (known(a->t) != t || known(b->t) != t) if (!blank(a->t->elem) && !blank(b->t->elem)) wrong("these two hold different kinds of values", NULL); return binary(op, lib(isdict(t) ? "pl_dcmp" : "pl_lcmp", &t_int, a, b, NULL, NULL), num1(0)); }
	if (istext(a->t) != istext(b->t) || isbox(a->t) || isbox(b->t) || isrec(a->t) || isrec(b->t)) { retry(); wrong(phrase(phrase(called(a->t), " and ", called(b->t), " cannot be compared"), istext(a->t) != istext(b->t) && (num_(a->t) || num_(b->t)) ? ": int(..) or float(..) make a number of a text" : NULL, NULL, NULL), NULL); }
	if (istext(a->t)) return binary(op, lib("pl_cmp", &t_int, a, b, NULL, NULL), num1(0)); return binary(op, a, b);
}
static node *compared(void)
{
	node *a = climb(1), *b, *r = NULL, *q; int op, not = 0; const char *sp;
	for (;;) {
		sp = x.at; op = x.tok == L_EQ ? N_EQ : x.tok == L_NE ? N_NE : x.tok == '<' ? N_LT : x.tok == '>' ? N_GT : x.tok == L_LE ? N_LE : x.tok == L_GE ? N_GE : 0;
		if (!op && !r) { if (isword("not")) { struct lex k = x; next(); if (!isword("in")) { x = k; return a; } not = 1; } if (word("in")) {
			b = climb(1); spot = sp; owner.f = NULL; if (any(b->t) || any(a->t)) q = num1(1); else if (istext(b->t)) q = lib("pl_has", &t_int, b, text_(a), NULL, NULL); else if (isdict(b->t)) { if (b->t->n != 3 && istext(a->t) != (b->t->n == 1)) { retry(); wrong("this is not the kind of key that the dictionary has", NULL); } q = lib("pl_haskey", &t_int, b, istext(a->t) ? a : whole_(a), NULL, NULL); } else if (islist(b->t)) { type *e = known(b->t)->elem; if (isrec(e)) wrong("records cannot be compared", NULL); q = lib("pl_in", &t_int, b, raw(fit(a, e, "an element")), NULL, NULL); } else { retry(); wrong("'in' needs a text, a list or a dictionary", NULL); }
			q = truth(q); return cast(not ? mk(N_NOT, &t_int, q, NULL) : q, &t_bool); } }
		if (!op) return r ? cast(r, &t_bool) : a;
		next(); b = climb(1); spot = sp; { node *f = NULL; if (x.tok == '<' || x.tok == '>' || x.tok == L_LE || x.tok == L_GE || x.tok == L_EQ || x.tok == L_NE) b = once(b, &f); q = both_(f, relation(a, op, b)); } r = r ? binary(N_LAND, r, q) : q; a = b;
	}
}
static node *negation(void) { node *n; if (word("not")) { n = yes(negation()); return cast(n->op == N_NUM ? num1(!n->v) : mk(N_NOT, &t_int, n, NULL), &t_bool); } return compared(); }
static node *both(void) { node *n = negation(); while (word("and")) n = cast(binary(N_LAND, yes(n), yes(negation())), &t_bool); return n; }
static node *either(void)	/* of two texts it is the first one that is not empty, as in Python: name or "nobody" */
{
	node *n = both(), *m, *first; while (word("or")) { m = both(); if (n->t == &t_any || m->t == &t_any) { if (!isbox(n->t) && !isrec(n->t) && !isbox(m->t) && !isrec(m->t)) { n = var(hidden(&t_any)); continue; } } if (!istext(n->t) || !istext(m->t)) { n = cast(binary(N_LOR, yes(n), yes(m)), &t_bool); continue; } first = NULL; n = once(n, &first); owner.f = NULL; n = both_(first, cast(cond(lib("pl_len", &t_int, n, NULL, NULL, NULL), n, m), &t_text)); } return n;
}
static node *ternary(void)
{
	node *n = either(), *c, *b, *r; const char *sp = x.at; if (!isword("if")) return n; next(); c = yes(either()); if (!word("else")) oops("'else' is missing here", NULL); b = expr(); spot = sp; owner.f = NULL; if (any(n->t) || any(b->t)) return any(n->t) ? b : n;
	if (num_(n->t) != num_(b->t) || (!num_(n->t) && n->t != b->t)) { retry(); wrong(phrase("both sides of 'if .. else' have to be of the same kind, not ", called(n->t), " and ", called(b->t)), NULL); }
	if (isrec(n->t)) { r = mk(N_COND, n->t, n, b); r->c = c; if (c->op == N_NUM) return c->v ? n : b; return plain_(r); } r = cond(c, n, b); if (!num_(n->t)) r = cast(r, n->t); else if (n->t->k == T_BOOL && b->t->k == T_BOOL) r = cast(r, &t_bool); return r;
}
static int nest; static node *expr(void) { node *n; if (++nest > 40 || stack_used() > 13500) oops("this is too deep", NULL); multin = NULL; n = ternary(); nest--; return n; }
/* ---- statements ---- */
static node *clean(node *c)	/* a condition whose texts go away at once */
{ sym *m, *v; if (!temps) return c; temps = 0; m = hidden(&t_mark); v = hidden(&t_int); return seq(assign(var(m), lib("pl_mark", &t_mark, NULL, NULL, NULL, NULL)), seq(assign(var(v), c), seq(lib("pl_release", &t_void, var(m), NULL, NULL, NULL), var(v)))); }
static node *condition(void) { node *c; int k = temps; temps = 0; c = yes(expr()); if (x.tok == '=') oops("'==' compares, '=' gives a value", NULL); c = clean(c); temps = k; return c; }
static node *duration(void) { node *n = number_(expr()); int m = 1000; if (isword("ms")) m = 1, next(); else if (isword("s") || isword("seconds") || isword("second")) next(); else if (isword("min") || isword("minutes") || isword("minute")) m = 60000, next(); else if (isword("h") || isword("hours") || isword("hour")) m = 3600000, next(); return m == 1 ? cast(n, &t_int) : cast(binary(N_MUL, n, n->t->k == T_FLOAT ? real(m) : num1(m)), &t_int); }
static node *body(void) { node *n = NULL, **q = &n; want(':'); block(&q); return mk(S_BLOCK, NULL, n, NULL); }
static node *round_(void) { int k = looptries; node *n; looptries = tries; n = body(); looptries = k; return n; }	/* the body of a loop */
static void one_line(node ***q);
static void line(node ***q)	/* what the lines before have changed does not keep this one from being looked at; `before` remembers it for the end */
{ int k = changed; before |= k; changed = 0; one_line(q); changed |= k; }
static void tofar(void) { oops(opened ? phrase("the lines that belong to '", opened, "' have to stand further to the right", NULL) : "the lines of this block have to stand further to the right", NULL); }
static void block(node ***q) { if (x.tok != L_NL) { line(q); return; } next(); if (x.tok != L_IN) tofar(); next(); while (x.tok != L_OUT && x.tok != L_EOF) line(q); if (x.tok == L_OUT) next(); }
static void shut(void) { if (x.tok == L_EOF && x.paren && x.br) { line_ = x.bline; fault(x.br, "this bracket is never closed", NULL); } }	/* or it would swallow the rest without a word */
static struct lex skip_block(void) { struct lex b = x; int d = 0; if (x.tok != L_NL) { while (x.tok != L_NL && x.tok != L_EOF) next(); shut(); next(); return b; } next(); if (x.tok != L_IN) tofar(); do { if (x.tok == L_IN) d++; if (x.tok == L_OUT) d--; if (x.tok == L_EOF) break; next(); } while (d); shut(); return b; }
static void hardware(node ***q, node *p) { int how = word("on") ? 1 : word("off") ? 0 : word("toggle") ? 2 : word("pullup") ? 3 : word("pulldown") ? 4 : -1; node *v; if (how < 0) { if (!skip('=')) oops("on, off, toggle or = is missing here", NULL); v = yes(expr()); } else v = num1(how); emit(q, stm(p ? lib("pl_pin", &t_void, p, v, here(), NULL) : lib("pl_led", &t_void, v, NULL, NULL, NULL))); }
static node *whom(int many)	/* a caller, or what connect() gave; many: all callers */
{
	node *n = expr(); if (isrec(n->t) && client_ && n->t == client_->t) return fieldof(n, client_->t->m->nm); if (many && islist(n->t) && client_ && n->t->elem == client_->t) return n;
	if (n->t == &t_any) return n; if (!isint(n->t)) { retry(); wrong("this needs a client or what connect(..) gave", NULL); } return whole_(n);
}
static void print_(node ***q)
{
	struct fm f = { 0 }; struct lex by, ending; int br = x.tok == '(', first = 1; f.q = &f.first; by.tok = ending.tok = 0;
	if (br) { struct lex k = x; int d = 0; do { if (x.tok == '(') d++; if (x.tok == ')') d--; next(); if (d == 1 && isword("sep") && follows() == '=') { next(); next(); if (x.tok != L_TEXT) oops("sep needs a text", NULL); by = x; } } while (d && x.tok != L_EOF && x.tok != L_NL); br = x.tok == L_NL || x.tok == L_EOF || isword("to"); x = k; if (br) next(); }
	while (x.tok != L_NL && x.tok != L_EOF && !(br && x.tok == ')')) {
		if (isword("end") && follows() == '=') { next(); next(); if (x.tok != L_TEXT) oops("end needs a text", NULL); ending = x; next(); if (!skip(',')) break; continue; }
		if (by.tok && isword("sep") && follows() == '=') { next(); next(); next(); if (!skip(',')) break; continue; }
		if (!first) { if (by.tok) { struct lex k = x; pieces(&f, by.s, by.n, 1); x = k; } else put(&f, " ", 1); } first = 0;
		if (x.tok == L_TEXT) { struct lex k = x; next(); if (x.tok == ',' || x.tok == L_NL || x.tok == L_EOF || x.tok == ')' || isword("to")) { struct lex after = x; x = k; pieces(&f, k.s, k.n, 1); x = after; if (!skip(',')) break; continue; } x = k; }
		{ node *v; spot = x.at; v = expr(); spot = spot ? spot : x.at; show(&f, v, "", 0); } if (!skip(',')) break;
	}
	if (br) want(')'); if (isword("to")) { node *c, *t; next(); if (ending.tok) { struct lex k = x; pieces(&f, ending.s, ending.n, 1); x = k; } else put(&f, "\n", 1); c = whom(1); t = formatted(&f, "pl_fmt", &t_text); emit(q, stm(lib(islist(c->t) ? "pl_tellall" : "pl_tell", &t_void, c, t, NULL, NULL))); return; }
	if (ending.tok) { struct lex k = x; pieces(&f, ending.s, ending.n, 1); x = k; } else put(&f, "\n", 1); emit(q, stm(formatted(&f, "pl_print", &t_int)));
}
static void single(node *v) { if (multin == v && multi) wrong("this function gives several values: a, b = ..", NULL); if (v->t->k == T_VOID) wrong("this gives no value", NULL); }
static void give(node ***q, name *nm, node *v)	/* nm = v */
{ struct var *w; type *t = norm(v->t); w = var_(nm, t); emit(q, stm(put_in(w, v))); }
static node *place(void) { node *n = postfix(); if (n->op != N_VAR && n->op != N_DEREF) oops("this cannot be given a value", NULL); return n; }
static int bumps; static void bump(node *n, int before) { if (before && n->op == N_CALL && !n->s) bumps = 1; }
static void keepin(node ***q, node *l, node *v, struct fact *f, int deep)	/* l is an element or a field */
{
	type *t = v->t; if (f && !any(t)) learn(f, wrap(f->t, deep, norm(t))); if (changed || any(l->t) || any(t)) return;
	bumps = 0; each(v, bump); if (bumps && !isrec(t)) { sym *h = hidden(l->t); emit(q, stm(assign(var(h), kept(fit(v, l->t, "this"))))); h->v = 2; v = var(h); }	/* it could move the elements: the value first */
	if (l->op == N_DEREF && l->a->op == N_CALL && l->a->a->op == N_FUNC && !strcmp(l->a->a->s->nm->s_, "pl_get")) { node *c = l->a; c->a = var(libfn("pl_put", c->t)); c->s = NULL; c->b->next->next = NULL; c->v = 2; pokes++; if (v->op != N_NUM && !(v->op == N_VAR && !v->s->glob) && !isrec(t)) { sym *h = hidden(l->t); emit(q, stm(assign(var(h), kept(fit(v, l->t, "this"))))); h->v = 2; v = var(h); } }	/* a new key is welcome here, after the value */
	emit(q, stm(into(l, v)));
}
static sym *more(struct inst *t, int i, type **y)	/* result i of a function, 1.. */
{ char b[10] = "result0"; struct fact *f; b[6] += i; f = fact(t->nm, intern(b, 7)); *y = f->t ? known(f->t) : &t_any; if (!t->more[i - 1]) { brief_ = 2; t->more[i - 1] = global(NULL, *y); reserve(t->more[i - 1], 1); brief_ = 1; } return t->more[i - 1]; }
static void tried(node ***q, int n) { while (n-- > 0) emit(q, stm(lib("pl_tried", &t_void, NULL, NULL, NULL, NULL))); }
static node *bare(node *v)	/* a number that comes back: nobody outside takes away the texts that were needed for it */
{ sym *m, *h; if (!temps || any(v->t) || !num_(v->t)) return v; m = hidden(&t_mark); h = hidden(v->t); return seq(assign(var(m), lib("pl_mark", &t_mark, NULL, NULL, NULL, NULL)), seq(assign(var(h), v), seq(lib("pl_release", &t_void, var(m), NULL, NULL, NULL), var(h)))); }
static void give_back(node ***q)	/* after 'return' */
{
	node *g = mk(S_GOTO, NULL, NULL, NULL), *v, *a = NULL; struct fact *rf; struct site *s; int n = 1; if (!cur) oops("return is only possible in a function", NULL); rf = cur->rf;
	if (x.tok != L_NL && x.tok != L_EOF) {
		v = expr(); if (multin == v && multi && x.tok != ',') {	/* return f(x), where f gives several: all of them go on */
			struct inst *t = multi; int i; sym *h = hidden(known(norm(v->t))); type *y; if (!rf->set) rf->set = 1, changed = 1; learn(rf, norm(v->t)); emit(q, stm(assign(var(h), kept(v)))); h->v = 2;
			for (i = 1; i < t->nres; i++) { char b[10] = "result0"; struct fact *f; sym *m = more(t, i, &y), *o; node *w = owned(y) ? lib("pl_take", y, addr_of(var(m)), NULL, NULL, NULL) : var(m); if (any(y)) { unsure = 1; continue; } b[6] += i; f = fact(cur->nm, intern(b, 7)); learn(f, norm(y)); o = more(cur, i, &y); if (any(y)) continue; w = fit(w, y, "the result"); emit(q, stm(assign(var(o), owned(y) ? lib(istext(y) ? "pl_own" : "pl_lown", y, var(o), mine(w), NULL, NULL) : w))); }
			n = t->nres; v = var(h); needout = 1; goto have;
		}
		single(v); if (!rf->set) rf->set = 1, changed = 1; learn(rf, norm(v->t));
		if (x.tok == ',') {
			type *y; sym *h = hidden(known(norm(v->t))); emit(q, stm(assign(var(h), kept(isrec(v->t) ? (oops("records cannot be one of several results", NULL), v) : bare(v))))); while (skip(',')) { char b[10] = "result0"; struct fact *f; if (n > 7) oops("at most 8 results", NULL); b[6] += n; f = fact(cur->nm, intern(b, 7)); v = expr(); single(v); if (isrec(v->t)) oops("records cannot be one of several results", NULL); learn(f, norm(v->t)); { sym *m = more(cur, n, &y); node *o = var(m); if (!any(y)) { v = fit(v, y, "the result"); v = bare(v); emit(q, stm(assign(o, owned(y) ? lib(istext(y) ? "pl_own" : "pl_lown", y, var(m), mine(v), NULL, NULL) : v))); } } n++; }
			v = var(h); needout = 1; }
have:		if (n == 1 && any(v->t)) return;	/* not known yet: it may be several */
		if (rf->n && rf->n != n) { retry(); wrong("this function returns a different number of values elsewhere", NULL); } if (rf->n != n) rf->n = n, changed = 1;
		if (ret && !changed) { type *t = ret->t; if (isrec(v->t)) v = lib("pl_rec", list_of(v->t), num1(what(list_of(v->t))), num1(v->t->n), at(v), NULL); else if (cur->ret && isrec(cur->ret)) { retry(); wrong("this function returns a record elsewhere", NULL); } v = fit(v, t, "the result"); if (n == 1) v = bare(v); a = stm(assign(var(ret), kept(v))); }
	}
	if (walks) early = 1; if (tries) needout = 1; if (a) emit(q, a); tried(q, tries); temps = 0; g->v = 0; emit(q, g); s = tmp_(sizeof *s); s->n = a ? a : g; s->next = sites; sites = s;
}
static void several(node ***q, struct lex start, int n)	/* a, b = ..: all values first; x stands behind the = */
{
	node *v[8]; sym *h[8]; int i, k = 0; if (n > 8) oops("at most 8 at once", NULL);
	do { if (k == n) oops("there are more values than names", NULL); v[k] = expr(); if (k == 0 && x.tok != ',' && n > 1) break; single(v[k]); if (isrec(v[k]->t)) wrong("records are given one at a time", NULL); h[k] = hidden(known(norm(v[k]->t))); emit(q, stm(assign(var(h[k]), owned(h[k]->t) ? kept(v[k]) : cast(v[k], h[k]->t)))); h[k]->v = owned(h[k]->t) * 2; k++; } while (skip(','));
	if (!k) {	/* one value for all of them */
		if (multin == v[0] && multi) { struct inst *t = multi; if (t->nres != n) wrong(phrase("this function gives ", t->nres < n ? "fewer" : "more", " values than there are names", NULL), NULL); h[0] = hidden(known(norm(v[0]->t))); emit(q, stm(assign(var(h[0]), kept(v[0])))); h[0]->v = 2; for (i = 1; i < n; i++) { type *y; sym *m = more(t, i, &y); if (any(y)) unsure = 1; h[i] = hidden(y); emit(q, stm(assign(var(h[i]), owned(y) ? lib("pl_take", y, addr_of(var(m)), NULL, NULL, NULL) : var(m)))); h[i]->v = 2; } }
		else if (islist(v[0]->t) && !isrec(known(v[0]->t)->elem)) { type *t = known(v[0]->t); sym *l = hidden(t); emit(q, stm(assign(var(l), v[0]))); for (i = 0; i < n; i++) { node *e = element(var(l), num1(i)); h[i] = hidden(e->t); emit(q, stm(assign(var(h[i]), kept(e)))); h[i]->v = 2; } }
		else { retry(); if (v[0]->t == &t_any) { unsure = 1; for (i = 0; i < n; i++) h[i] = hidden(&t_any); } else wrong("there are more names than values", NULL); } }
	else if (k < n) oops("there are more names than values", NULL);
	{ struct lex end = x; x = start; for (i = 0; i < n; i++) { int f = follows(); if (x.tok == L_NAME && (f == ',' || f == '=')) { name *nm = x.nm; next(); give(q, nm, var(h[i])); } else { node *l = place(); keepin(q, l, var(h[i]), owner.f, owner.deep); } if (i < n - 1) want(','); } x = end; line_ = x.line; }
}
static struct mod *module(name *n); static void toplevel(node ***q);
static void import_(node ***q)
{
	int from = isword("from"); struct mod *m; name *n; do { next(); if (x.tok != L_NAME) oops("the name of a file is missing here", NULL); n = x.nm; m = module(n); next(); while (x.tok != L_NL && x.tok != L_EOF && !(!from && x.tok == ',')) next(); if (scope != home || depth_) oops("import is only possible at the left edge", NULL);
	if (!m->ran && m->done) m->ran = 1; if (!m->ran) { struct lex k = x; struct var *kv = vars; name *kh = home; const char *sp = spot; m->ran = 1; memset(&x, 0, sizeof x); x.src = x.p = m->src; x.end = m->end; x.file = m->file; x.line = 1; x.bol = 1; home = scope = m->nm; vars = NULL; toplevel(q); home = scope = kh; vars = kv; x = k; line_ = x.line; file_ = x.file; spot = sp; } } while (x.tok == ',');
}
static void simple(node ***q)
{
	int nx = follows(); struct lex begin = x;
	if (x.tok == L_TEXT && !talk_) { do next(); while (x.tok == L_TEXT); if (x.tok == L_NL) return; x = begin; }	/* a text alone describes something, as in Python */
	if (isword("print") && nx != '=' && nx != '.') { next(); print_(q); return; }
	if (x.tok == L_NAME && nx != '=' && nx != '.' && nx != '[' && nx != ',') {
		if (isword("led") && nx != '(') { next(); hardware(q, NULL); return; }
		if (isword("wait")) { next(); emit(q, stm(lib("pl_wait", &t_void, duration(), NULL, NULL, NULL))); return; }
		if (isword("stop")) { next(); emit(q, stm(lib("exit", &t_void, x.tok == L_NL ? num1(0) : whole_(expr()), NULL, NULL, NULL))); return; }
		if (isword("pin")) { node *p; next(); p = whole_(climb(1)); hardware(q, p); return; }
		if (isword("del")) { node *l; next(); l = postfix(); if (any(l->t)) return; if (l->op == N_DEREF && l->a->op == N_CALL && l->a->a->op == N_FUNC && !strcmp(l->a->a->s->nm->s_, "pl_get")) { node *c = l->a; c->a = var(libfn("pl_unkey", &t_void)); c->s = NULL; c->t = &t_void; pokes++; emit(q, stm(c)); return; } if (l->op == N_DEREF && l->a->op == N_ADD && l->a->b->op == N_SHL) ; oops("del takes d[key] away; for lists: l.pop(position)", NULL); }
		if ((isword("exit") || isword("quit")) && nx == '(' && !findef(x.nm, home)) { next(); next(); emit(q, stm(lib("exit", &t_void, x.tok == ')' ? num1(0) : whole_(expr()), NULL, NULL, NULL))); want(')'); return; }
		if (isword("raise")) { node *v; next(); if (x.tok == L_NAME && follows() == '(' && !findef(x.nm, home) && !entry(x.nm->s_, 0) && !among(special_, x.nm->s_)) { next(); next(); v = x.tok == ')' ? cast(text("error", 5), &t_text) : expr(); want(')'); } else v = expr(); emit(q, stm(lib("pl_raise", &t_void, text_(v), here(), NULL, NULL))); return; }
		if (isword("reply") && nx != '(') { node *t, *k = cast(text("", 0), &t_text); next(); t = text_(expr()); if (skip(',')) k = text_(expr()); emit(q, stm(lib("pl_reply", &t_void, t, k, NULL, NULL))); return; }
		if (isword("close") && !findef(x.nm, home)) { next(); emit(q, stm(lib("pl_hangup", &t_void, whom(0), NULL, NULL, NULL))); return; }
		if (isword("send") && nx != '(') { next(); emit(q, stm(lib("pl_send", &t_void, text_(expr()), NULL, NULL, NULL))); return; }
		if (isword("import") || isword("from")) { import_(q); return; }
	}
	if (isword("led") && nx == '=') { next(); hardware(q, NULL); return; }
	if (word("global")) { do { name *n = x.nm; if (x.tok != L_NAME) oops("a name is missing here", NULL); spot = x.at; next(); if (!cur) continue; if (!look(vars, n) && !bind(n)) { retry(); wrong("the main program has no '@'", n->s_); } } while (skip(',')); return; }
	if (word("pass")) return; if (word("break")) { tried(q, tries - looptries); emit(q, mk(S_BREAK, NULL, NULL, NULL)); return; } if (word("continue")) { tried(q, tries - looptries); emit(q, mk(S_CONT, NULL, NULL, NULL)); return; }
	if (word("return")) { give_back(q); return; }
	if (x.tok == L_NAME && (nx == '=' || nx == ',')) {	/* a = .., a, b = .. */
		struct lex k = x; name *nm = x.nm; const char *sp = x.at; next(); if (x.tok == '=') { struct fact *f; next(); f = fact(scope, nm); hint = f->t; { node *v = expr(); hint = NULL; if (x.tok == ',') oops("one value for one name", NULL); if (x.tok == '=') oops("one '=' for each line", NULL); single(v); spot = sp; give(q, nm, v); } return; } x = k;
	}
	{
		struct lex start = x; int n = 1; while (x.tok != L_NL && x.tok != L_EOF && x.tok != '=') { if (x.tok == ',' && x.paren == start.paren) n++; next(); }
		if (n > 1 && x.tok == '=') { next(); several(q, start, n); return; } x = start; line_ = x.line;
	}
	{
		name *nm = x.nm; int simple_ = 0; node *l, *v; const char *sp = x.at; struct fact *of; int deep; if (x.tok == L_NAME) { struct lex k = x; next(); simple_ = x.tok == L_SET; x = k; }
		if (simple_) {
			struct var *w; int op; node *a; if (!(w = var_(nm, NULL))) { retry(); spot = sp; unknown("this name has no value yet: '", nm->s_, NULL, 0, sp); } next(); op = x.op; sp = x.at; next(); a = value(w); hint = w->t; v = expr(); hint = NULL; single(v); spot = sp;
			if (op == N_ADD && isbox(w->t)) { type *t; if (!any(v->t) && !islist(v->t)) wrong("only a list can be added to a list: use append", NULL); learn(w->f, norm(v->t)); if (any(v->t) || changed) return; t = known(w->t); emit(q, stm(lib("pl_extend", t, value(w), fit(v, t, "the list"), NULL, NULL))); return; }
			if (op == N_ADD && istext(w->t) && istext(v->t)) { if (v->op == N_VAR && v->s == w->s) v = mine(v); if (w->lent || w->is) { var_(nm, &t_text); return; } if (w->s->glob || w->alias) pokes++; { node *d = value(w); emit(q, stm(assign(d, lib("pl_tack", &t_text, value(w), v, NULL, NULL)))); } return; }
			v = operate(op, a, v); if (!any(v->t)) { if (w->lent || w->is) var_(nm, norm(v->t)); else if (!w->alias) learn(w->f, norm(v->t)); } emit(q, stm(put_in(w, v))); return; }
		l = expr(); of = owner.f; deep = owner.deep; spot = sp; if (x.tok == '=') { if (l->op != N_VAR && l->op != N_DEREF) oops("this cannot be given a value", NULL); next(); hint = l->t; v = expr(); hint = NULL; single(v); spot = sp; keepin(q, l, v, of, deep); return; }
		if (x.tok == L_SET) {
			int op = x.op; node *f = NULL, *a; if (l->op != N_VAR && l->op != N_DEREF) oops("this cannot be given a value", NULL); next(); v = expr(); single(v); spot = sp; if (any(l->t) || any(v->t)) { if (op == N_ADD && isbox(l->t) && of && !blank(v->t)) learn(of, wrap(of->t, deep, v->t)); return; } if (op == N_ADD && islist(l->t)) { if (of) learn(of, wrap(of->t, deep, norm(v->t))); if (!changed) emit(q, stm(lib("pl_extend", l->t, l, fit(v, l->t, "the list"), NULL, NULL))); return; }
			bumps = 0; each(v, bump); if (bumps) { sym *h = hidden(known(norm(v->t))); emit(q, stm(assign(var(h), kept(cast(v, h->t))))); h->v = 2; v = var(h); } a = once(addr_of(l), &f); if (f) emit(q, stm(f)); { type *lt = l->t; l = deref(a); l->t = lt; } keepin(q, l, operate(op, l, v), of, deep); return; }
		if (talk_ && !cur && l->t->k != T_VOID && l->t != &t_any && scope == home) { x = begin; print_(q); return; }
		if (l->op != N_CALL && !(l->op == N_CAST && l->t->k == T_VOID) && l->op != N_NUM && l->op != N_COMMA && l->op != N_CAST && l->op != N_STM && !(l->op == N_DEREF && isrec(l->t)) && l->t != &t_any) { retry(); wrong(x.tok == L_NAME || x.tok == L_TEXT || x.tok == L_INT ? "this is not a statement: is a '(' or ',' missing?" : "this line does nothing with its value", NULL); } if (isrec(l->t)) l = l->op == N_DEREF ? at(l) : l; emit(q, stm(l)); }
}
static void segment(node *b, int event);
static void event(node *n) { nevent++; if (split) segment(n, 1); else emit(&eq, n); }
static int comes(const char *w) { struct lex k = x; int r; next(); r = isword(w); x = k; line_ = x.line; return r; }
static node *calling(node ***pq, node ***oq)	/* after 'when': client on PORT, line from X, X leaves; pq: what comes before the block, oq: behind it */
{
	node *c, *e; sym *h; int mine_ = isword("client") && callers; if (isword("client") && comes("on")) { struct var *l = shared_(home, intern("clients", 7)); if (home != n_main) oops("clients are for the main program, not for a file that is imported", NULL); next(); next(); h = hidden(ptr_to(client_->t)); c = lib("pl_client", h->t, value(l), whole_(expr()), addr_of(var(client_->zero)), here()); c = truth(assign(var(h), c)); goto client; }
	if (isword("line") && comes("from")) {
		struct var *w = var_(x.nm, &t_text); next(); next(); if (!w->s->glob) { if (!w->f->shared) w->f->shared = changed = 1; } if (w->lent) return num1(0); e = addr_of(var(w->s)); if (!isword("client") || follows() != ':') { c = truth(lib("pl_said", &t_int, whom(0), cast(e, ptr_to(&t_int)), NULL, NULL)); goto out; }
		if (!callers) oops("there is no 'when client on PORT:' in this program", NULL); next(); h = hidden(ptr_to(client_->t)); c = truth(assign(var(h), lib("pl_spoke", h->t, cast(e, ptr_to(&t_int)), NULL, NULL, NULL))); goto client; }
	if (x.tok != L_NAME || !comes("leaves")) return NULL; if (mine_) { next(); h = hidden(ptr_to(client_->t)); c = truth(assign(var(h), lib("pl_gone", h->t, NULL, NULL, NULL, NULL))); next(); goto client; } if (isword("client")) oops("there is no 'when client on PORT:' in this program", NULL);
	c = truth(lib("pl_over", &t_int, whom(0), NULL, NULL, NULL)); next(); goto out;
client:	emit(pq, stm(assign(var(caller), var(h)))); emit(oq, stm(assign(var(caller), var(nobody))));
out:	temps = 0; return c;
}
static void waiting(const char *s)	/* after 'every' or 'when' */
{
	node *c, *b = NULL, *n, *pre = NULL, **pq = &pre, *post = NULL, **oq = &post; sym *g; int level = 1; name *edge; opened = s; if (scope != home || depth_) oops("'@' is only possible at the left edge", s); next(); temps = 0;
	if (*s == 'e') { g = global(NULL, array_of(&t_int, 2)); reserve(g, 1); c = truth(lib("pl_due", &t_int, addr_of(var(g)), duration(), NULL, NULL)); }
	else {
		if (isword("input") && follows() == ':') next(), c = lib("pl_ready", &t_int, NULL, NULL, NULL, NULL); else if (isword("fetched") && follows() == ':') next(), c = lib("pl_answer", &t_int, NULL, NULL, NULL, NULL); else if (isword("serial") && follows() == ':') next(), c = lib("pl_heard", &t_int, NULL, NULL, NULL, NULL);
		else if ((c = calling(&pq, &oq))) { depth_++; b = round_(); depth_--; if (pre) { emit(&pq, b); emit(&pq, post); b = pre; } n = mk(S_IF, NULL, b, NULL); n->c = c; event(n); return; }
		else if (isword("request")) { next(); c = clean(lib("pl_request", &t_int, x.tok == ':' ? cast(text("", 0), &t_text) : text_(expr()), NULL, NULL, NULL)); }
		else {
			struct lex k = x; c = NULL; if (isword("pin")) { int kind = 0; node *p; next(); p = whole_(primary()); edge = x.tok == L_NAME ? x.nm : NULL; if (edge && (!strcmp(edge->s_, "falls") || !strcmp(edge->s_, "rises") || !strcmp(edge->s_, "changes"))) { kind = edge->s_[0] == 'f' ? 1 : edge->s_[0] == 'r' ? 2 : 3; next(); c = lib("pl_edge", &t_int, p, num1(kind), here(), NULL); } else x = k; }
			if (!c) { level = 0; g = global(NULL, &t_int); reserve(g, 1); c = condition(); { sym *v = hidden(&t_int); c = seq(assign(var(v), c), seq(assign(var(v), binary(N_ADD, binary(N_SHL, var(g), num1(1)), var(v))), seq(assign(var(g), binary(N_AND, var(v), num1(1))), binary(N_EQ, var(v), num1(1))))); } } }
		if (level) c = truth(c); nwhen++; }
	depth_++; b = round_(); depth_--; n = mk(S_IF, NULL, b, NULL); n->c = c; event(n);
}
static void attempt(node ***q)	/* after 'try' */
{
	sym *m = hidden(&t_mark); node *n, *b, *h = NULL, **hq = &h, *g, **gq = &g; name *e = NULL; opened = "try"; emit(q, stm(assign(var(m), lib("pl_try", &t_mark, NULL, NULL, NULL, NULL)))); tries++; b = body(); tries--; g = NULL; tried(&gq, 1); n = mk(S_TRY, NULL, b, NULL); b->next = g;
	if (!word("except")) oops(isword("finally") ? "'finally' is not known here: write it after the block" : "'except:' is missing after the block of 'try'", NULL); opened = "except";
	if (x.tok == L_NAME) { name *k = x.nm; int c = k->s_[0] >= 'A' && k->s_[0] <= 'Z'; if (c && strcmp(k->s_, "Exception")) oops("there is one kind of error only: 'except:' or 'except e:'", NULL); next(); if (word("as")) { k = x.nm; if (x.tok != L_NAME) oops("a name is missing after 'as'", NULL); next(); c = 0; } if (!c) e = k; }
	{ node *t = lib("pl_caught", &t_text, var(m), NULL, NULL, NULL); if (e) { struct var *w = var_(e, &t_text); emit(&hq, stm(put_in(w, t))); } else emit(&hq, stm(t)); emit(&hq, stm(lib("pl_release", &t_void, var(m), NULL, NULL, NULL))); temps = 0; } emit(&hq, body()); n->b = h; emit(q, n);
}
static void compound(node ***q)
{
	node *c, *n; opened = x.nm->s_;
	if (word("if")) { node **t; c = condition(); n = mk(S_IF, NULL, body(), NULL); n->c = c; emit(q, n); t = &n->b; for (;;) { node *m; if (isword("else")) { struct lex k = x; next(); if (isword("if")) oops("write 'elif'", NULL); x = k; } opened = "elif"; if (!word("elif")) break; c = condition(); m = mk(S_IF, NULL, body(), NULL); m->c = c; *t = m; t = &m->b; } if (isword("else")) { opened = "else"; next(); *t = body(); } return; }
	if (word("while")) { depth_++; c = condition(); n = mk(S_LOOP, NULL, round_(), NULL); depth_--; n->c = c; emit(q, n); return; } if (word("forever")) { depth_++; n = mk(S_LOOP, NULL, round_(), NULL); depth_--; emit(q, n); return; }
	if (word("for")) { int k = looptries; looptries = tries; loop(q, NULL); looptries = k; return; } if (word("try")) { attempt(q); return; }
	if (word("repeat")) { sym *k = hidden(&t_int); node *s; emit(q, stm(assign(var(k), whole_(expr())))); depth_++; c = binary(N_GT, var(k), num1(0)); s = stm(assign(var(k), binary(N_ADD, var(k), num1(-1)))); n = mk(S_LOOP, NULL, round_(), s); depth_--; n->c = c; emit(q, n); return; }
}
static void one_line(node ***q)
{
	int nx = follows(), at = x.line, sw = swaps; node *n = NULL, **p = &n; temps = 0; nest = 0; hint = NULL; spot = NULL; owner.f = NULL;
	if (x.tok == L_IN) oops("this line stands too far to the right", NULL);
	if (x.tok == L_NAME && nx != '=' && nx != '.') {
		const char *s = x.nm->s_;
		if (among(" if while forever for repeat elif else def record every when try except class elseif function switch lambda with async do match ", s) && !look(vars, x.nm) && !findef(x.nm, home)) {
			if (!strcmp(s, "elif") || !strcmp(s, "else")) oops("'@' has no 'if' above it at the same place", s); if (!strcmp(s, "except")) oops("'except' has no 'try' above it at the same place", NULL); if (!strcmp(s, "def") || !strcmp(s, "record")) oops("'@' is only possible at the left edge", s);
			if (among(" class elseif function switch lambda with async do match ", s)) unknown("there is no '", s, NULL, 0, x.at);
			if (!strcmp(s, "every") || !strcmp(s, "when")) { waiting(s); return; } compound(&p); emit(q, n); return;
		}
	}
	simple(&p); newline();
	if (n && temps) { sym *m = hidden(&t_mark); node *a = stm(assign(var(m), lib("pl_mark", &t_mark, NULL, NULL, NULL, NULL))), *z = stm(lib("pl_release", &t_void, var(m), NULL, NULL, NULL)); a->line = z->line = at; emit(q, a); emit(q, n); emit(q, z); } else emit(q, n);
	if (scope == home && swaps != sw) emit(q, stm(lib("pl_late", &t_void, NULL, NULL, NULL, NULL)));	/* nobody has the old lists in his hands any more */
	temps = 0;
}
static const char *instead(const char *n)	/* for people who know other languages */
{
	static const char t[] = "None\0a variable always has a value here; use \"\", 0 or an empty list\0null\0a variable always has a value here\0class\0use 'record' for the fields and functions beside it\0elseif\0write 'elif'\0function\0write 'def name(x):'\0switch\0use 'if' and 'elif'\0lambda\0write a function with 'def'\0sleep\0write 'wait 1 s' or 'wait 20 ms'\0delay\0write 'wait 1 s' or 'wait 20 ms'\0sleep_ms\0write 'wait 20 ms'\0ticks_ms\0millis() is the clock\0Pin\0write 'pin 15 on', and 'pin 14' reads\0machine\0write 'pin 15 on', 'pwm(15, 1000, 50)' or 'analog(26)'\0digitalWrite\0write 'pin 15 on'\0digitalRead\0write 'pin 14'\0analogRead\0write 'analog(26)'\0println\0write 'print'\0printf\0write 'print \"{x:5.1f}\"'\0tuple\0use a list or a record\0set\0use a dictionary: d[x] = true\0dict\0write {\"key\": value}\0isinstance\0the kinds are found by the compiler\0open\0use read(file), write(file, text), append(file, text)\0assert\0write 'if not ..: raise \"..\"'\0with\0nothing has to be closed: write(file, text), read(file)\0format\0values go into the text: \"{x:5.1f}\"\0zfill\0write \"{n:05}\"\0divmod\0a // b and a % b\0randint\0random(1, 6)\0bytes\0use a list of whole numbers\0type\0{x=} shows a value\0repr\0print shows it\0finally\0write it below the 'try'\0is\0'==' compares\0zip\0it is for loops: for a, b in zip(l, m)\0enumerate\0it is for loops: for i, x in enumerate(l)\0do\0write 'forever:' and 'if ..: break'\0match\0use 'if' and 'elif'\0setdefault\0write 'if not k in d: d[k] = ..'\0async\0use 'every' and 'when'\0not\0write 'x not in y' or 'not x'\0foreach\0write 'for x in list:'\0let\0just write: x = 5\0var\0just write: x = 5\0int32\0int(..)\0"; const char *p;
	for (p = t; *p; p += strlen(p) + 1) { const char *k = p; p += strlen(p) + 1; if (!strcmp(k, n)) return p; } return NULL;
}
static void definition(void)
{
	struct def *d = tmp_(sizeof *d), *o; next(); if (x.tok != L_NAME) oops("a function needs a name", NULL); d->nm = x.nm; d->mod = home; d->line = x.line; for (o = defs; o; o = o->next) if (o->nm == d->nm && o->mod == home) oops("there are two functions '@'", d->nm->s_); next(); want('(');
	while (x.tok != ')') { int i; if (d->np == 8) oops("at most 8 parameters", NULL); if (x.tok != L_NAME) oops(x.tok == '*' ? "the number of parameters is fixed here: use a list" : "a name is missing here", NULL); for (i = 0; i < d->np; i++) if (d->par[i] == x.nm) oops("this parameter is there twice", NULL); d->par[d->np] = x.nm; next(); if (skip('=')) { d->dflt[d->np] = place_(&x); { int k = 0; while (!((x.tok == ',' || x.tok == ')') && !k)) { if (x.tok == '(' || x.tok == '[' || x.tok == '{') k++; if (x.tok == ')' || x.tok == ']' || x.tok == '}') k--; if (x.tok == L_EOF) oops("')' is missing here", NULL); next(); } } } else if (d->np && d->dflt[d->np - 1]) oops("parameters without a value of their own come first", NULL); d->np++; if (x.tok == ':') oops("types are found by the compiler: just the name", NULL); if (!skip(',')) break; }
	want(')'); if (x.tok == L_ARROW) oops("types are found by the compiler: just ':'", NULL); opened = "def"; want(':');
	{ struct lex k = x; if (x.tok == L_NL) { next(); if (x.tok == L_IN) next(); } if (isword("return")) { const char *from; struct lex v; int c = 0, deep; next(); v = x; from = x.at; deep = x.paren - (x.tok == '(' || x.tok == '[' || x.tok == '{'); while (x.tok != L_NL && x.tok != L_EOF) { if (x.tok == ',' && x.paren == deep) c = 1; if (x.tok == L_NAME && x.nm == d->nm) d->deep++; next(); } d->deep = d->deep < 2 ? 5 : d->deep < 3 ? 4 : 2; if (x.at - from < 90 && x.at != from && !c) { if (k.tok != L_NL) d->simple = 1; else { next(); d->simple = x.tok == L_OUT || x.tok == L_EOF; } } if (d->simple) d->value = place_(&v); } x = k; }
	{ struct lex k = skip_block(); d->body = place_(&k); } d->next = defs; defs = d;
}
static u32 fixed(const void *p, u32 n) { u32 o = data_room(n + 9, 4); memset(data_ + o, 0, n + 9); memcpy(data_ + o + 8, p, n); return o + 8; }	/* a text or an empty list, as it looks in memory, that is never given back */
static void aside(struct lex *l, const char *s, u32 n) { const char *f = x.file; memset(l, 0, sizeof *l); l->src = l->p = s; l->end = s + n; l->file = f; l->line = 1; l->bol = 1; }
static void record(void)
{
	struct lex user = { 0 };
	struct rec *r = tmp_(sizeof *r), *o_; type *t; sym **q; u32 o = 0, init[32], ref[32]; memset(init, 0, sizeof init); memset(ref, 0, sizeof ref); next(); if (x.tok != L_NAME) oops("a record needs a name", NULL); r->nm = x.nm; r->mod = home; for (o_ = recs; o_; o_ = o_->next) if (o_->nm == r->nm && o_->mod == home) oops("there are two records '@'", r->nm->s_); next(); opened = "record"; want(':'); if (x.tok != L_NL) oops("the fields follow on the next lines", NULL); next(); if (x.tok != L_IN) tofar(); next();
	{ struct fact *f = fact(r->nm, n_ret); if (!f->t) { f->t = mem(sizeof *t); f->t->k = T_STRUCT; f->t->align = 4; } t = f->t; } t->m = NULL; t->n = 0; q = &t->m;
	if (callers == 1 && home == n_main && !strcmp(r->nm->s_, "Client")) { static const char own[] = "id = 0\naddress = \"\"\n"; user = x; aside(&x, own, sizeof own - 1); next(); client_ = r; }
	for (;;) {
		if (x.tok == L_EOF && user.src) { x = user; user.src = NULL; line_ = x.line; } if (x.tok == L_OUT || x.tok == L_EOF) break; {
		sym *m = tmp_(MEMBER), *o_; node *v; type *y; struct fact *f; const char *at = x.at; if (x.tok != L_NAME) oops("a field looks like: name = value", NULL); if (isword("def")) oops("functions stand beside the record: def move(ball): ball.x += 1", NULL); m->nm = x.nm; next(); if (x.tok == ':') oops("types are found by the compiler: name = value", NULL); want('='); f = fact(r->nm, m->nm); for (o_ = t->m; o_; o_ = o_->next) if (o_->nm == m->nm) fault(at, client_ == r && o_->off < 8 ? "a client has its own '@' already" : "this record has two fields '@'", m->nm->s_); if (o == 31) oops("at most 31 fields", NULL);
		if (x.tok == L_TEXT) { struct fm s = { 0 }; if (!plain(x.s, x.n)) oops("a field begins with a plain text", NULL); s.q = &s.first; pieces(&s, x.s, x.n, -1); next(); if (s.n) put(&s, "", 1), ref[o] = fixed(s.b, s.n); y = &t_text; }
		else if (x.tok == '[' || x.tok == '{') { int d = x.tok == '{'; next(); if (x.tok != (d ? '}' : ']')) oops("a list or dictionary in a record begins empty", NULL); next(); y = d ? dict_of(&t_void, 3) : list_of(&t_void); }
		else { v = unary(); if (v->op != N_NUM || !num_(v->t)) fault(at, "a field begins with a plain number, true, false, a text, [] or {}", NULL); y = norm(v->t); if (f->t && f->t->k == T_FLOAT) v = cast(v, &t_float); init[o] = v->v; }
		learn(f, y); m->t = known(f->t); if (isbox(m->t)) { u32 l[6] = { 0 }; l[3] = owns(m->t); ref[o] = fixed(l, 24); *(u32 *)(data_ + ref[o] - 4) = what(m->t); } if (owned(m->t)) t->n |= 1 << o; m->off = 4 * o++; *q = m; q = &m->next; newline(); } }
	if (x.tok == L_OUT) next(); t->size = 4 * o; r->t = t; r->zero = global(NULL, t); reserve(r->zero, 0); memcpy(data_ + r->zero->off, init, 4 * o); for (o = 0; o < 32; o++) if (ref[o]) { sym *s; brief_ = 2; s = global(NULL, &t_int); brief_ = 1; s->def = 1; s->off = ref[o]; data_ref(r->zero->off + 4 * o, var(s)); } r->next = recs; recs = r;
}
/* ---- files ---- */
static const char *first_file;
static void skim(void);
static struct mod *module(name *n)	/* n.lyne beside the program, or in one of the places for everybody */
{
	static const char *const places[] = { "", "/usr/local/lib/lyne/", "/usr/local/share/lyne/", "/usr/share/lyne/" }; struct mod *m; char p[200]; int i; u32 k, l; char *b = NULL; const char *s; for (m = mods; m; m = m->next) if (m->nm == n) return m;
	for (i = 0; i < 4 && !b; i++) { k = 0; if (!i) { for (l = 0, s = first_file; *s; s++) if (*s == '/') l = s - first_file + 1; if (l > 120) l = 0; memcpy(p, first_file, l); k = l; } else for (s = places[i]; *s; ) p[k++] = *s++; for (s = n->s_; *s && k < 190; ) p[k++] = *s++; memcpy(p + k, ".lyne", 6); b = whole(p, &l, NULL); }
	if (!b) { on_error = NULL; oops(among(" time machine math random sys os network socket json re utime ujson urequests requests uasyncio asyncio rp2 neopixel ", n->s_) ? "there is no module '@' and none is needed: wait, pin, random, sin, json, fetch .. are part of the language" : "there is no @.lyne beside this program, in /usr/local/lib/lyne, /usr/local/share/lyne or /usr/share/lyne; maybe in the store: pkg install @", n->s_); }
	brief_ = 0; m = mem(sizeof *m); m->nm = n; m->ran = -1; s = p; { char *f = mem(strlen(p) + 1); memcpy(f, p, strlen(p) + 1); m->file = f; } m->src = b; m->end = b + l; m->next = mods; mods = m; brief_ = 1; return m;
}
static void over(void) { while (x.tok != L_NL && x.tok != L_EOF) next(); next(); if (x.tok == L_IN) { int d = 0; do { if (x.tok == L_IN) d++; if (x.tok == L_OUT) d--; if (x.tok == L_EOF) break; next(); } while (d); } }	/* a line and what belongs to it */
static void using(void)	/* import a, b, import a as b, from a import b, c */
{
	int from = isword("from"); struct mod *m; struct use *u; name *n; do { next(); if (x.tok != L_NAME) oops("the name of a file is missing here", NULL); n = x.nm; m = module(n); next();
	if (from) { if (!word("import")) oops("'import' is missing here", NULL); do { if (x.tok != L_NAME) oops(x.tok == '*' ? "write the names that you need" : "a name is missing here", NULL); u = tmp_(sizeof *u); u->mod = home; u->nm = u->what = x.nm; u->m = m; next(); if (word("as")) u->nm = x.nm, next(); u->next = uses_; uses_ = u; } while (skip(',')); } else { u = tmp_(sizeof *u); u->mod = home; u->nm = n; u->m = m; if (word("as")) u->nm = x.nm, next(); u->next = uses_; uses_ = u; }
	if (m->ran < 0) { struct lex k = x; name *kh = home; m->ran = 0; memset(&x, 0, sizeof x); x.src = x.p = m->src; x.end = m->end; x.file = m->file; x.line = 1; x.bol = 1; home = scope = m->nm; skim(); home = scope = kh; x = k; } } while (!from && x.tok == ',');
}
static void skim(void)	/* the first look at a file: its functions, records and imports */
{ next(); while (x.tok != L_EOF) { if (isword("def")) definition(); else if (isword("record") && follows() != '=') record(); else if (x.tok == L_NL) next(); else { if ((isword("import") || isword("from")) && follows() != '=') using(); over(); } } }
static node *begin_, **beginq;
static struct seg { struct seg *next; sym *f; int event; } *segs, **segq;	/* the main part of a large program is made in pieces, so that its trees never need much memory; its variables are all shared then */
static void segment(node *b, int event)
{ struct seg *s = *segq; if (!s) *segq = s = mem(sizeof *s), s->f = mem(sizeof *s->f); segq = &s->next; s->event = event; memset(s->f, 0, sizeof *s->f); s->f->kind = K_FUNC; s->f->glob = 1; s->f->nm = n_main; s->f->t = func_of(&t_void); function(s->f, NULL, b); }
static void carefully(node ***q)	/* a line of the main part; when it cannot be understood yet, it is left out of this look */
{
	struct lex k = x; struct var *kv = vars; struct inst *kc = cur; name *ks = scope, *kh = home; sym *kr = ret, *kl = swap_locals(NULL); struct site *kst = sites; int kd = depth_, ku = nuser, kt = tries, klt = looptries, kwa = walks, kn = needout; void *ka[5]; swap_locals(kl); memcpy(ka, again, sizeof ka);
	if (!__builtin_setjmp(again)) line(q);
	else { unsure = 1; brief_ = 1; nest = 0; vars = kv; cur = kc; scope = ks; home = kh; ret = kr; swap_locals(kl); sites = kst; depth_ = kd; nuser = ku; tries = kt; looptries = klt; walks = kwa; needout = kn; x = k; line_ = x.line; over(); }
	memcpy(again, ka, sizeof ka);
}
static void toplevel(node ***q)
{
	struct var *v; void *since[2]; node *b = NULL, **bq = &b; sym *kl = NULL; u32 n0; int own = split && home == n_main; if (own) kl = swap_locals(NULL), trees_since(since, 0); n0 = trees(); next();
	while (x.tok != L_EOF) {
		if (isword("def") || (isword("record") && follows() != '=')) over(); else if (x.tok == L_NL) next(); else carefully(own ? &bq : q);
		if (own && b && (trees() > n0 + 2 || x.tok == L_EOF)) { segment(b, 0); trees_since(since, 1); b = NULL; bq = &b; swap_locals(NULL); }
		if (!split && trees() > n0 + (x.end - x.src > 12000 ? 4 : 9) && !talk_) { split = changed = 1; retry(); } }
	if (own) { if (b) segment(b, 0); swap_locals(kl); trees_since(since, 1); }
	for (v = vars; v; v = v->next) { if (v->s->glob || v->alias || v->lent) continue; if (isrec(v->t)) { int i; for (i = 0; i < 32; i++) if (v->t->n >> i & 1) { node *m = var(v->s); m->t = &t_int; m->v = 4 * i; m->s->taken = 1; emit(&beginq, stm(assign(m, num1(0)))); } } else emit(&beginq, stm(assign(var(v->s), number(0, v->t)))); }
}
static void latecomers(void) { while (late) { struct inst *t; late = 0; for (t = insts; t; t = t->next) if (!t->begun) make(t); } }
static int answers(const char *p, const char *e) { for (; p < e; p++) { if (e - p > 12 && !memcmp(p, "when client ", 12)) { const char *q = p + 12; while (*q == ' ') q++; if (q + 2 < e && q[0] == 'o' && q[1] == 'n') return 1; } while (p < e && *p != '\n') p++; } return 0; }	/* is there a 'when client on'? */
static void reception(node ***q)	/* the list of callers, and one that is nobody */
{
	type *t = client_->t, *l = list_of(t); name *n = intern("clients", 7), *c = intern("client", 6); struct var *v; struct fact *f = fact(home, n); sym *none; f->shared = 1; learn(f, l); fact(home, c)->shared = 1; learn(fact(home, c), t); v = shared_(home, n); emit(q, stm(put_in(v, newlist(l))));
	brief_ = 2; none = global(NULL, l); reserve(none, 1); caller = global(NULL, ptr_to(t)); reserve(caller, 1); nobody = global(NULL, ptr_to(t)); reserve(nobody, 1); v = lasting(sizeof *v); v->nm = c; v->mod = home; v->f = fact(home, c); v->t = t; v->alias = 1; v->s = caller; v->next = globals; globals = v; brief_ = 1;
	emit(q, stm(assign(var(none), lib("pl_lown", l, number(0, l), lib("pl_rec", l, num1(what(l)), num1(t->n), addr_of(var(client_->zero)), NULL), NULL, NULL)))); emit(q, stm(assign(var(nobody), field(var(none), 8, ptr_to(t))))); emit(q, stm(assign(var(caller), var(nobody)))); temps = swaps = pokes = drops = 0;
}
static void look_at(const char *b, u32 n, const char *path)	/* until everything is known about the program; then it is written */
{
	int pass; node *first, **q; sym *m; settled = changed = split = late = 0; brief_ = 1; bottom = (u32)__builtin_frame_address(0); first_file = path; heads_ = 1;
	for (pass = 0; pass < 40; pass++) {
		struct mod *o; on_error = NULL; start_again(); settled = pass && !changed && !before; if (__builtin_setjmp(again)) { nest = 0; latecomers(); continue; } changed = unsure = before = 0; on_error = retry;
		memset(&x, 0, sizeof x); x.src = x.p = b; x.end = b + n; x.file = path; x.line = 1; x.bol = 1; defs = NULL; insts = NULL; recs = NULL; uses_ = NULL; for (o = mods; o; o = o->next) o->ran = -1; globals = vars = NULL; cur = multi = NULL; scope = home = n_main; ret = NULL; events = NULL; eq = &events; client_ = NULL; nwhen = nevent = nuser = late = depth_ = tries = looptries = walks = early = pokes = fails = swaps = drops = nest = 0; trying = talk_; sites = NULL; spot = opened = NULL; begin_ = NULL; beginq = &begin_; begin_function(); first = NULL; q = &first; segq = &segs;
		callers = answers(b, x.end); skim(); if (callers && !client_) { aside(&x, " Client:\n    id = 0\n    address = \"\"\n", 37); x.bol = 0; callers = 2; record(); client_ = recs; } trying_ = trying; memset(&x, 0, sizeof x); x.src = x.p = b; x.end = b + n; x.file = path; x.line = 1; x.bol = 1; if (callers) reception(&q); toplevel(&q);
		latecomers();
		if (split) { struct seg *s; for (s = segs; s && s != *segq; s = s->next) s->f->t = func_of(&t_void), emit(s->event ? &eq : &q, stm(call(var(s->f), NULL, 0))); }
		if (nevent) { node *l; emit(&eq, stm(lib("pl_rest", &t_void, num1(nwhen), NULL, NULL, NULL))); depth_ = 1; l = mk(S_LOOP, NULL, mk(S_BLOCK, NULL, events, NULL), NULL); emit(&q, l); }
		if (changed || unsure || before) continue;
		{ node *z = mk(S_RET, NULL, num1(0), NULL); z->v = 1; emit(&q, z); emit(&beginq, first); brief_ = 0; m = tmp_(sizeof *m); m->nm = n_main; m->t = func_of(&t_int); m->kind = K_FUNC; m->glob = 1; n_main->s = m; if (!talk_) { sym *k = mem(sizeof *k); *k = *m; n_main->s = m = k; } function(m, NULL, begin_); }
		on_error = NULL; return;
	}
	on_error = NULL; die("the kinds of the variables in this program cannot be found out", NULL);
}
static void names_first(void) { static sym lm[2]; lhead.m = lm; n_main = intern("main", 4); n_ret = intern("result", 6); }
void pico_file(const char *path) { u32 n; char *b = whole(path, &n, NULL); if (!b) { file_ = NULL; die("cannot open @", path); } expect(n); facts = NULL; dicts = NULL; mods = NULL; names_first(); look_at(b, n, path); }
/* ---- typing at it: every line is a program of its own, with the functions and variables of the ones before ---- */
static char *told; static u32 ntold, rtold;	/* the functions, records and imports so far */
static void tell(const char *s, u32 n) { if (ntold + n + 1 > rtold) { char *b; rtold = (ntold + n + 4096) & ~4095; b = mem(rtold); memcpy(b, told, ntold); told = b; } memcpy(told + ntold, s, n); ntold += n; }
static u32 piece(const char *s, const char *e) { const char *p = s; do { while (p < e && *p != '\n') p++; if (p < e) p++; } while (p < e && (*p == ' ' || *p == '\t' || *p == '\n')); return p - s; }	/* a line and what stands under it */
static int belongs(const char *s) { return !strncmp(s, "def ", 4) || !strncmp(s, "record ", 7) || !strncmp(s, "import ", 7) || !strncmp(s, "from ", 5); }
static void untell(const char *s)	/* a new function takes the place of the one with its name */
{ u32 l = *s == 'd' ? 4 : 7, i, k; while (letter(s[l]) || digit(s[l])) l++; for (i = 0; i < ntold; i += k) { k = piece(told + i, told + ntold); if (!strncmp(told + i, s, l) && !letter(told[i + l]) && !digit(told[i + l])) { memmove(told + i, told + i + k, ntold - i - k); ntold -= k; return; } } }
static void *stay[5]; static void back_to(void) { __builtin_longjmp(stay, 1); }
static void widen(struct kept *k)	/* whole numbers become fractions where they are */
{ u32 *w = (u32 *)(data_ + k->off); type *a = k->t, *b = k->want; union { float f; u32 u; } v; if (a && a->k == T_INT && b->k == T_FLOAT) v.f = (int)*w, *w = v.u; else if (a && isbox(a) && !a->n && isint(a->elem) && b->elem && b->elem->k == T_FLOAT && *w) { u32 *l = (u32 *)*w, i; for (i = 0; i < l[0]; i++) v.f = ((int *)l[2])[i], ((u32 *)l[2])[i] = v.u; l[-1] = what(b); } else if (a && isbox(b) && *w && owns(a) != owns(b)) ((u32 *)*w)[3] = owns(b), ((u32 *)*w)[-1] = what(b); }
static const char help_[] = "led on   led off   pin 15 on   pin 14   wait 1 s   temp()   analog(26)   millis()\nx = 5   x * 2   \"x is {x}\"   l = [1, 2, 3]   sum(l)   d = {\"a\": 1}\nfor i in range(3): print i        a block ends with an empty line:\ndef area(w, h=1):\n    return w * h\nevery 1 s: led toggle             Ctrl-C ends it\n";
static u32 key_(void) { u8 c; flush(); return sys(NR_read, 0, &c, 1) == 1 ? c : 256; }
static int ask(char *b, u32 max, const char *prompt)	/* a line, with the arrows and the lines before; -1: the end */
{
	static char *hist; static u32 nh; u32 t[15], raw[15], n = 0, cur = 0, c, h, i; int tty = sys(NR_ioctl, 0, 0x5401, t) >= 0; if (!tty) { while ((c = key_()) < 256 && c != '\n') if (n < max - 1) b[n++] = c; b[n] = 0; return c == 256 && !n ? -1 : (int)n; }
	if (!hist) hist = mem(1024); h = nh; memcpy(raw, t, 60); raw[0] &= ~0x500; raw[3] &= ~0xb; ((u8 *)raw)[17 + 6] = 1; ((u8 *)raw)[17 + 5] = 0; sys(NR_ioctl, 0, 0x5402, raw); ps(prompt);
	for (;;) {
		c = key_(); if (c == 256 || (c == 4 && !n)) { n = -1u; break; } if (c == 13 || c == 10) break; if (c == 3) { ps("^C"); n = 0; break; }
		if (c == 27) { c = key_(); if (c == '[' || c == 'O') c = key_() + 256; if (c >= 256 + '0' && c <= 256 + '9') { i = c; key_(); c = i == 256 + '3' ? 4 : 0; } }
		if ((c == 8 || c == 127) && cur) { memmove(b + cur - 1, b + cur, n - cur); cur--; n--; } else if (c == 4 && cur < n) { memmove(b + cur, b + cur + 1, n - cur - 1); n--; } else if (c == 256 + 'D') cur -= cur > 0; else if (c == 256 + 'C') cur += cur < n; else if (c == 1 || c == 256 + 'H') cur = 0; else if (c == 5 || c == 256 + 'F') cur = n; else if (c == 21) n = cur = 0;
		else if (c == 256 + 'A' && h) { for (h--; h && hist[h - 1]; h--) ; for (n = 0; hist[h + n] && n < max - 1; n++) b[n] = hist[h + n]; cur = n; } else if (c == 256 + 'B' && h < nh) { while (hist[h]) h++; h++; for (n = 0; h < nh && hist[h + n] && n < max - 1; n++) b[n] = hist[h + n]; cur = n; }
		else { u32 k = c == 9 ? 4 : c >= 32 && c < 256 ? 1 : 0; if (!k || n + k >= max) continue; memmove(b + cur + k, b + cur, n - cur); while (k--) b[cur++] = c == 9 ? ' ' : c, n++; if (cur == n && c != 9) { pc(c); continue; } }
		pc('\r'); ps(prompt); for (i = 0; i < n; i++) pc(b[i]); ps("\033[K"); if (n > cur) pf("\033[%dD", n - cur);
	}
	sys(NR_ioctl, 0, 0x5402, t); pc('\n'); flush(); if (n == -1u) return -1; b[n] = 0; if (n) { if (nh + n + 1 > 1024) nh = 0; if (n < 1000) memcpy(hist + nh, b, n + 1), nh += n + 1; } return n;
}
static void run_piece(char *s, u32 n)
{
	struct fact *f, *g; struct kept *k; struct rec *r; char *b; u32 old = ntold; for (f = facts, facts = NULL; f; f = g) { int stays = 0; g = f->next; for (k = kepts; k; k = k->next) if (k->nm == f->var && k->mod == f->scope && k->t) { f->t = k->t; f->set = f->left = f->used = 0; f->shared = 1; stays = 1; } for (r = recs; r; r = r->next) if (r->nm == f->scope) stays = 1; if (stays) f->next = facts, facts = f; }
	for (k = kepts; k; k = k->next) k->want = k->t; if (belongs(s)) { if (*s != 'i' && *s != 'f') untell(s); old = ntold; tell(s, n); n = 0; } b = mem(ntold + n + 1); memcpy(b, told, ntold); memcpy(b + ntold, s, n); n += ntold; file_ = "";
	if (__builtin_setjmp(stay)) { ntold = old; return; } on_die = back_to; look_at(b, n, ""); on_die = NULL; for (k = kepts; k; k = k->next) if (k->want) { if (k->t != k->want) widen(k); k->t = k->want; } { struct mod *m; for (m = mods; m; m = m->next) if (m->ran > 0) m->done = 1; } perform(n_main->s);
}
void talk(void)
{
	char *b = mem(4096); u32 n = 0; int open = 0; talk_ = 1; keep_ = 2048; names_first(); facts = NULL; data_room(keep_, 4); memset(data_, 0, keep_); { u32 sa[5] = { 1 }; sys(NR_sigaction, 2, sa, 0, 8); }
	if (sys(NR_ioctl, 0, 0x5401, scratch) >= 0) ps("PicoLyne. Type a line and see what it does: 2 + 3   led on   print temp()   help\nstop or Ctrl-D ends it.\n");
	for (;;) {
		int l = ask(b + n, 4000 - n, open || n ? "... " : ">>> "); char *p = b + n; int c; if (l < 0) break; if (l == 0 && !n) continue; if (!n && !strncmp(p, "help", 5)) { ps(help_); continue; } b[n + l] = '\n'; n += l + 1; b[n] = 0;
		{ int d = 0; char q = 0; for (p = b; *p; p++) { if (q) { if (*p == '\\' && p[1]) p++; else if (*p == q || *p == '\n') q = 0; } else if (*p == '"' || *p == '\'') q = *p; else if (*p == '#') { while (p[1] && p[1] != '\n') p++; } else if (strchr("([{", *p)) d++; else if (strchr(")]}", *p)) d--; } for (c = 0, p = b + n - 1; p > b && (p[-1] == ' '); p--) ; if (p > b && p[-1] == ':') open = 1; if (d > 0 && l) continue; if (open && l && n < 3900) continue; }
		open = 0; (void)c; run_piece(b, n); n = 0;
	}
	pc('\n'); flush();
}
