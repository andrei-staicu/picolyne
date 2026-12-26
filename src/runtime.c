/* What PicoLyne programs need: texts, lists, pins, time. Included by libc.c.
 * A variable owns its text or list. What an expression makes on the way is on a chain and goes away at the end of
 * the statement (mark, release), so there is no garbage collector and no pause. */
struct temp { struct temp *next; int what; };		/* in front of a text: what is 0; a list begins with it: kind of its elements + 1 */
enum { L_INT = 1, L_FLOAT, L_TEXT, L_BOOL, L_RECORD };
struct list { struct temp h; u32 n, room; char *p; };	/* the compiler knows these places */
#define HEAD(t) ((struct temp *)((char *)(t) - 8))
#define ESIZE(l) ((l)->h.what >> 8)
#define KIND(l) ((l)->h.what & 255)
void __attribute__((noreturn)) pl_stop(const char *m, int line) { fflush(NULL); if (line) snprintf32(S->small, 64, "line %d: ", line), fputs_err(S->small); fputs_err(m); fputs_err("\n"); exit(1); }
static void *need(u32 n) { void *p = malloc(n); if (!p) pl_stop("out of memory", 0); return p; }
void *pl_mark(void) { return S->temps; }
static void lfree(struct list *l) { u32 i; if (KIND(l) == L_TEXT) for (i = 0; i < l->n; i++) if (((char **)l->p)[i]) free(HEAD(((char **)l->p)[i])); free(l->p); free(l); }
void pl_release(void *m) { struct temp *t; while ((t = S->temps) != m && t) { S->temps = t->next; if (t->what) lfree((struct list *)t); else free(t); } }
static char *room_(u32 n) { struct temp *t = need(n + 9); t->what = 0; t->next = S->temps; S->temps = t; ((char *)(t + 1))[n] = 0; return (char *)(t + 1); }	/* a text on the chain */
static char *bring(const char *s, u32 n) { char *p = room_(n); memcpy(p, s, n); return p; }
char *pl_keep(const char *s) { if (!s) s = ""; return S->temps && HEAD(s) == S->temps ? (char *)s : bring(s, strlen(s)); }
char *pl_own(char *old, const char *s)	/* the new content of a variable */
{ char *p; if (!s) { if (old) free(HEAD(old)); return NULL; } p = pl_keep(s); S->temps = HEAD(p)->next; if (old) free(HEAD(old)); return p; }
static const char *T0(const char *s) { return s ? s : ""; }
int pl_len(const char *s) { return strlen(T0(s)); }
char *pl_fmt(const char *f, ...) { va_list a, b; int n; char *p; va_start(a, f); va_copy(b, a); n = tomem(S->small, 0, f, a, 0); p = room_(n); tomem(p, n + 1, f, b, 0); return p; }
char *pl_cat(const char *a, const char *b) { u32 n = pl_len(a), m = pl_len(b); char *p = room_(n + m); memcpy(p, T0(a), n); memcpy(p + n, T0(b), m); return p; }
char *pl_times(const char *a, int k) { u32 n = pl_len(a); char *p; int i; if (k < 0) k = 0; p = room_(n * k); for (i = 0; i < k; i++) memcpy(p + i * n, a, n); return p; }
char *pl_sub(const char *s, int a, int b) { int n = pl_len(s); if (a < 0) a += n; if (b < 0) b += n; if (a < 0) a = 0; if (b > n) b = n; return b > a ? bring(s + a, b - a) : room_(0); }
char *pl_char(const char *s, int i, int line) { int n = pl_len(s); if (i < 0) i += n; if (i < 0 || i >= n) { snprintf32(S->small + 32, 32, "no character %d here", i); pl_stop(S->small + 32, line); } return bring(s + i, 1); }
char *pl_chr(int c) { char *p = room_(1); p[0] = c; return p; } int pl_ord(const char *s) { return s ? (u8)*s : 0; }
int pl_cmp(const char *a, const char *b) { return strcmp(T0(a), T0(b)); }
char *pl_upper(const char *s) { char *p = bring(T0(s), pl_len(s)), *q; for (q = p; *q; q++) *q = toupper((u8)*q); return p; } char *pl_lower(const char *s) { char *p = bring(T0(s), pl_len(s)), *q; for (q = p; *q; q++) *q = tolower((u8)*q); return p; }
char *pl_strip(const char *s) { u32 n; s = T0(s); while (isspace((u8)*s)) s++; for (n = strlen(s); n && isspace((u8)s[n - 1]); n--) ; return bring(s, n); }
int pl_find(const char *s, const char *t) { const char *p = strstr(T0(s), T0(t)); return p ? p - s : -1; } int pl_has(const char *s, const char *t) { return pl_find(s, t) >= 0; }
int pl_starts(const char *s, const char *t) { return !strncmp(T0(s), T0(t), pl_len(t)); } int pl_ends(const char *s, const char *t) { int n = pl_len(s), m = pl_len(t); return n >= m && !strcmp(T0(s) + n - m, T0(t)); }
int pl_count(const char *s, const char *t) { int n = 0, m = pl_len(t); if (m) for (s = T0(s); (s = strstr(s, t)); s += m) n++; return n; }
char *pl_replace(const char *s, const char *a, const char *b) { u32 m = pl_len(a), k = pl_len(b); char *p = room_(pl_len(s) + pl_count(s, a) * ((int)k - (int)m)), *o = p; const char *q; s = T0(s); if (m) while ((q = strstr(s, a))) { memcpy(o, s, q - s); o += q - s; memcpy(o, b, k); o += k; s = q + m; } strcpy(o, s); return p; }
int pl_isnum(const char *s) { char *e; s = T0(s); strtod64(s, &e); if (e == s) return 0; while (isspace((u8)*e)) e++; return !*e; }
int pl_int(const char *s, int line) { char *e; int v; s = T0(s); v = strtol(s, &e, 0); if (*s == '0' && isdigit((u8)s[1])) v = strtol(s, &e, 10); while (isspace((u8)*e)) e++; if (*e == '.') { double d = strtod64(s, &e); v = d; } if (e == s || *e) { snprintf32(S->small + 24, 40, "\"%.20s\" is not a number", s); pl_stop(S->small + 24, line); } return v; }
float pl_float(const char *s, int line) { if (!pl_isnum(s)) { snprintf32(S->small + 24, 40, "\"%.20s\" is not a number", T0(s)); pl_stop(S->small + 24, line); } return strtod64(s, NULL); }
/* lists */
struct list *pl_list(int what) { struct list *l = need(sizeof *l); l->h.next = S->temps; S->temps = &l->h; l->h.what = what; l->n = l->room = 0; l->p = NULL; return l; }
void *pl_more(struct list *l) { u32 s = ESIZE(l); if (l->n == l->room) { char *p; l->room = l->room ? l->room * 2 : 4; if (!(p = realloc(l->p, l->room * s))) pl_stop("out of memory", 0); l->p = p; } return l->p + l->n++ * s; }
struct list *pl_add(struct list *l, int v) { *(int *)pl_more(l) = v; return l; }
struct list *pl_addt(struct list *l, const char *s) { char *t = pl_own(NULL, T0(s)); *(char **)pl_more(l) = t; return l; }
struct list *pl_addr(struct list *l, const void *r) { S->small[0] = 0; { u32 at = (const char *)r - l->p; int in = l->p && (const char *)r >= l->p && at < l->n * ESIZE(l); void *d = pl_more(l); memcpy(d, in ? l->p + at : r, ESIZE(l)); } return l; }
struct list *pl_lcopy(struct list *l) { struct list *c; u32 i; c = pl_list(l->h.what); if (l->n) { c->p = need(l->n * ESIZE(l)); c->room = c->n = l->n; memcpy(c->p, l->p, l->n * ESIZE(l)); if (KIND(l) == L_TEXT) for (i = 0; i < l->n; i++) ((char **)c->p)[i] = pl_own(NULL, ((char **)l->p)[i]); } return c; }
struct list *pl_lkeep(struct list *l) { return S->temps == &l->h ? l : pl_lcopy(l); }
struct list *pl_lown(struct list *old, struct list *l) { if (l) { l = pl_lkeep(l); S->temps = l->h.next; } if (old) lfree(old); return l; }
void *pl_at(struct list *l, int i, int line) { int k = i < 0 ? i + (int)l->n : i; if (k < 0 || k >= (int)l->n) { if (l->n) snprintf32(S->small + 16, 48, "no element %d in a list of %d", i, l->n); else strcpy(S->small + 16, "the list is empty"); pl_stop(S->small + 16, line); } return l->p + k * ESIZE(l); }
void pl_del(struct list *l, int i, int line) { char *p = pl_at(l, i, line); u32 s = ESIZE(l); if (KIND(l) == L_TEXT) pl_own(*(char **)p, NULL); memmove(p, p + s, l->p + --l->n * s - p); }
int pl_pop(struct list *l, int i, int line) { int v = *(int *)pl_at(l, i, line); if (KIND(l) == L_TEXT) { struct temp *t = HEAD(v); v = (int)bring((char *)v, strlen((char *)v)); (void)t; } pl_del(l, i, line); return v; }
void pl_insert(struct list *l, int i, int v) { int *p, k; if (KIND(l) == L_TEXT) v = (int)pl_own(NULL, (char *)v); pl_more(l); p = (int *)l->p; if (i < 0) i += l->n - 1; if (i < 0) i = 0; if (i > (int)l->n - 1) i = l->n - 1; for (k = l->n - 1; k > i; k--) p[k] = p[k - 1]; p[i] = v; }
void pl_clear(struct list *l) { u32 i; if (KIND(l) == L_TEXT) for (i = 0; i < l->n; i++) pl_own(((char **)l->p)[i], NULL); l->n = 0; }
static int byint(const void *a, const void *b) { int x = *(int *)a, y = *(int *)b; return x < y ? -1 : x > y; } static int byfloat(const void *a, const void *b) { float x = *(float *)a, y = *(float *)b; return x < y ? -1 : x > y; } static int bytext(const void *a, const void *b) { return pl_cmp(*(char **)a, *(char **)b); }
void pl_sort(struct list *l) { qsort(l->p, l->n, 4, KIND(l) == L_FLOAT ? byfloat : KIND(l) == L_TEXT ? bytext : byint); }
void pl_reverse(struct list *l) { int *p = (int *)l->p, i, j, t; for (i = 0, j = l->n - 1; i < j; i++, j--) t = p[i], p[i] = p[j], p[j] = t; }
int pl_index(struct list *l, int v) { u32 i; for (i = 0; i < l->n; i++) if (KIND(l) == L_TEXT ? !pl_cmp(((char **)l->p)[i], (char *)v) : ((int *)l->p)[i] == v) return i; return -1; } int pl_in(struct list *l, int v) { return pl_index(l, v) >= 0; }
int pl_sum(struct list *l) { u32 i; int s = 0; for (i = 0; i < l->n; i++) s += ((int *)l->p)[i]; return s; } float pl_fsum(struct list *l) { u32 i; float s = 0; for (i = 0; i < l->n; i++) s += ((float *)l->p)[i]; return s; }
int pl_best(struct list *l, int max, int line) { u32 i; int *b = pl_at(l, 0, line); for (i = 1; i < l->n; i++) { int *p = (int *)l->p + i, c = KIND(l) == L_FLOAT ? byfloat(p, b) : KIND(l) == L_TEXT ? bytext(p, b) : byint(p, b); if (max ? c > 0 : c < 0) b = p; } return *b; }
char *pl_ltext(struct list *l)	/* as it is printed */
{ u32 i, n = 2, pass; char *o = NULL, *b = S->small; for (pass = 0; pass < 2; pass++) { if (pass) o = room_(n), n = 0; if (pass) o[n++] = '['; for (i = 0; i < l->n; i++) { int v = KIND(l) == L_RECORD ? 0 : ((int *)l->p)[i], k; float f; memcpy(&f, &v, 4); if (KIND(l) == L_TEXT) { if (pass) k = snprintf32(o + n, ~0u, "\"%s\"", v); else k = pl_len((char *)v) + 2; } else k = KIND(l) == L_FLOAT ? snprintf32(pass ? o + n : b, 32, "%g", f) : KIND(l) == L_BOOL ? snprintf32(pass ? o + n : b, 32, "%s", v ? "true" : "false") : KIND(l) == L_RECORD ? snprintf32(pass ? o + n : b, 32, "{..}") : snprintf32(pass ? o + n : b, 32, "%d", v); n += k; if (i + 1 < l->n) { if (pass) o[n] = ',', o[n + 1] = ' '; n += 2; } } if (pass) o[n++] = ']', o[n] = 0; } return o; }
struct list *pl_split(const char *s, const char *sep) { struct list *l = pl_list(4 << 8 | L_TEXT); u32 m = pl_len(sep); s = T0(s); for (;;) { const char *e; struct temp *t; char *c; if (!m) { while (isspace((u8)*s)) s++; if (!*s) break; for (e = s; *e && !isspace((u8)*e); e++) ; } else if (!(e = strstr(s, sep))) e = s + strlen(s); c = bring(s, e - s); t = HEAD(c); S->temps = t->next; *(char **)pl_more(l) = c; if (!*e) break; s = e + m; } return l; }
char *pl_join(const char *sep, struct list *l) { u32 i, n = 0, m = pl_len(sep); char *p, *o; for (i = 0; i < l->n; i++) n += pl_len(((char **)l->p)[i]) + (i ? m : 0); o = p = room_(n); for (i = 0; i < l->n; i++) { if (i) memcpy(o, sep, m), o += m; strcpy(o, ((char **)l->p)[i]); o += strlen(o); } return p; }
struct list *pl_fill(int what, int v, int n) { struct list *l = pl_list(what); if (n > 0) { l->p = need(n * 4); l->room = n; while (l->n < (u32)n) ((int *)l->p)[l->n++] = v; } return l; }
/* a[i] outside of the list: from the end when i is below 0, else it is over. On the stack are the line, the length
 * and i, which it changes; all registers stay as they are. */
int __attribute__((used)) index_(int line, int n, int i) { if (i < 0 && i + n >= 0) return i + n; if (n) snprintf32(S->small + 16, 48, "no element %d in a list of %d", i, n); else strcpy(S->small + 16, "the list is empty"); pl_stop(S->small + 16, line); }
void __attribute__((naked)) pl_index_(void) { __asm__("push {r0-r3, r12, lr}\n ldrd r0, r1, [sp, #24]\n ldr r2, [sp, #32]\n bl index_\n str r0, [sp, #32]\n pop {r0-r3, r12, pc}"); }
void pl_zero(int line) { pl_stop("division by zero", line); }
/* numbers */
float fmodf(float, float);
int pl_ipow(int a, int n) { int r = 1; if (n < 0) return a == 1 ? 1 : a == -1 ? n & 1 ? -1 : 1 : 0; for (; n; n >>= 1, a *= a) if (n & 1) r *= a; return r; }
int pl_idiv(int a, int b, int line) { int q; if (!b) pl_stop("division by zero", line); if (b == -1) return -(u32)a; q = a / b; return q * b != a && (a ^ b) < 0 ? q - 1 : q; } int pl_imod(int a, int b, int line) { int r; if (!b) pl_stop("division by zero", line); if (b == -1) return 0; r = a % b; return r && (r ^ b) < 0 ? r + b : r; }
float pl_fdiv(float a, float b, int line) { if (b == 0) pl_stop("division by zero", line); return a / b; } float pl_fmod(float a, float b, int line) { float r; if (b == 0) pl_stop("division by zero", line); r = fmodf(a, b); return r != 0 && (r < 0) != (b < 0) ? r + b : r; }
int pl_random(int a, int b) { if (S->seed == 1) { int fd = open("/dev/urandom", 0, 0); read(fd, &S->seed, 4); close(fd); S->seed |= 2; } return b < a ? a : a + rand() % (b - a + 1); }
/* files and commands */
char *pl_read(const char *f) { int fd = open(f, 0, 0), r; u32 n = 0, k = 1024; struct temp *t; char *p; if (fd < 0) { snprintf32(S->small + 16, 48, "cannot read %.30s", f); pl_stop(S->small + 16, 0); } t = need(k + 9); while ((r = read(fd, (char *)(t + 1) + n, k - n)) > 0) if ((n += r) == k) { if (!(t = realloc(t, (k *= 2) + 9))) pl_stop("out of memory", 0); } close(fd); t->what = 0; t->next = S->temps; S->temps = t; p = (char *)(t + 1); p[n] = 0; return p; }
static void put_(const char *f, const char *s, int how) { int fd = open(f, 01 | 0100 | how, 0644), n = pl_len(s); if (fd < 0 || write(fd, T0(s), n) != n) { snprintf32(S->small + 16, 48, "cannot write %.30s", f); pl_stop(S->small + 16, 0); } close(fd); }
void pl_write(const char *f, const char *s) { put_(f, s, 01000); } void pl_append(const char *f, const char *s) { put_(f, s, 02000); } int pl_exists(const char *f) { u32 k[26]; int e = E, r = SYS(195, f, k, 0); E = e; return r == 0; }
int pl_run(const char *c) { int r = system(c); return r < 0 ? r : r >> 8 & 255; }
char *pl_output(const char *c) { char *p, t[24]; u32 n; snprintf32(t, 24, "/tmp/.pl%d", getpid()); p = pl_cat("{ ", c); p = pl_cat(p, "\n} >"); pl_run(pl_cat(p, t)); p = pl_read(t); unlink(t); n = strlen(p); if (n && p[n - 1] == '\n') p[n - 1] = 0; return p; }
char *pl_fetch(const char *u) { return pl_output(pl_cat(pl_cat("curl -sL '", u), "'")); } char *pl_time(const char *f) { return pl_output(pl_cat(pl_cat("date '+", f), "'")); }
char *pl_input(const char *q) { char *p = NULL, b[128]; int n; fputs(T0(q), &S->f[1]); fflush(&S->f[1]); if (!fgets(b, 128, &S->f[0])) { S->eof = 1; return room_(0); } n = strlen(b); if (n && b[n - 1] == '\n') n--; p = bring(b, n); return p; } int pl_eof(void) { int c; if (S->eof) return 1; c = fgetc(&S->f[0]); if (c == EOF) return 1; ungetc(c, &S->f[0]); return 0; }
char *pl_arg(int i) { return bring(i < S->argc ? S->argv[i] : "", i < S->argc ? strlen(S->argv[i]) : 0); } int pl_args(void) { return S->argc - 1; }
/* time and pins */
void pl_wait(int ms) { fflush(NULL); if (ms > 0) { while (ms > 1000000) sleep(1000), ms -= 1000000; usleep(ms * 1000); } }
int pl_due(u32 *t, int ms) { u32 now = millis(); int left; if (ms < 1) ms = 1; if (!t[1]) t[1] = 1, t[0] = now + ms; left = t[0] - now; if (left > 0) { if (!S->rest || left < S->rest) S->rest = left; return 0; } t[0] += ms; if ((int)(t[0] - now) <= 0) t[0] = now + ms; left = t[0] - now; if (!S->rest || left < S->rest) S->rest = left; return 1; }
void pl_rest(int polls) { int n = S->rest; if (polls && (!n || n > 10)) n = 10; S->rest = 0; fflush(NULL); usleep(n * 1000); }
int pl_pins(int p, int line) { if (p < 0 || p > 28 || (p > 22 && p < 26)) pl_stop("the pin must be 0 to 22 or 26 to 28", line); return p; }
void pl_pin(int p, int how, int line) { pl_pins(p, line); if (how == 3) { gpio_mode(p, 2); return; } if (how == 4) { gpio_mode(p, 3); return; } if (how == 2) gpio_toggle(p); else gpio_write(p, how); if (!(R(0xd0000030) >> p & 1) || (R(0x40028004 + p * 8) & 31) != 5) gpio_mode(p, 1); }
int pl_level(int p, int line) { pl_pins(p, line); if ((R(0x40028004 + p * 8) & 31) == 31) gpio_mode(p, 0); return gpio_read(p); }
void pl_led(int how) { pico(how == 2 ? "led t" : how ? "led 1" : "led 0", NULL, 0); } int pl_button(void) { char b[8]; b[0] = 0; pico("button", b, 8); return b[0] == '1'; }
float pl_analog(int p, int line) { int i, s = 0; if (p >= 26) p -= 26; if (p < 0 || p > 2) pl_stop("analog needs pin 26, 27 or 28", line); for (i = 0; i < 8; i++) s += adc_read(p); return s * (3.3f / 32760); }
float pl_temp(void) { int i, s = 0; adc_read(4); usleep(500); for (i = 0; i < 16; i++) s += adc_read(4); return 27 - (s * (3.3f / 65536) - 0.706f) * (1 / 0.001721f); }
static void pwm_(int p, u32 f, float duty, int servo, int line) { u32 s = 0x400a8000 + (p >> 1 & 7) * 20, div, top, lv; pl_pins(p, line); if (f < 9 || f > 37500000) pl_stop("pwm goes from 9 Hz to 37 MHz", line); div = (150000000u / 4096 + f - 1) / f; if (div < 16) div = 16; top = 2400000000u / div / f - 1; if (top > 65535) top = 65535; if (duty < 0) duty = 0; if (duty > (servo ? 180 : 100)) duty = servo ? 180 : 100; lv = (top + 1) * (servo ? 0.025f + duty * (0.1f / 180) : duty * 0.01f); R(s + 4) = div; R(s + 16) = top; R(s + 12) = p & 1 ? (R(s + 12) & 0xffff) | lv << 16 : (R(s + 12) & ~0xffffu) | lv; R(s) = 1; R(0x40038004 + p * 4) = 0x52; R(0x40028004 + p * 8) = 4; }
void pl_pwm(int p, int f, float d, int line) { R(0x40023000) = 1 << 16; pwm_(p, f, d, 0, line); } void pl_servo(int p, float d, int line) { R(0x40023000) = 1 << 16; pwm_(p, 50, d, 1, line); }
