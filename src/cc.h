/* What the two front ends (C and PicoLyne) share: types, symbols, trees, and the code generator behind them. */
#include "pico.h"
typedef struct type type; typedef struct sym sym; typedef struct node node; typedef struct name name;
enum { T_VOID, T_BOOL, T_CHAR, T_SHORT, T_INT, T_FLOAT, T_PTR, T_ARRAY, T_STRUCT, T_FUNC };
struct type { u8 k, uns, vararg, open, uni; u32 size, align; int n; type *of; sym *m; type *ptr, *elem, *list; };	/* m: members or parameters; ptr: the pointer to this type, once made */
enum { K_VAR, K_FUNC, K_TYPE, K_ENUM, K_TAG };
struct sym { name *nm; type *t; sym *next; int off, v; sym *up; union { sym *hide; node *from; }; sym *par_next; u32 weight; u8 seen, kind, glob, bss, taken, reg, freg, def, lev, par, ix, sure; int lo, hi; };	/* from: what a value that was calculated before a loop stands for */
#define MEMBER 20	/* members and the parameters of types end after v */
struct name { name *next; sym *s, *tag; struct macro *mac; u32 h; short kw; u8 busy; char s_[]; };
enum { N_NUM, N_VAR, N_FUNC, N_ADDR, N_DEREF, N_CALL, N_ASSIGN, N_COND, N_LAND, N_LOR, N_NOT, N_NEG, N_COM, N_CAST, N_COMMA, N_CHECK, N_NOZERO, N_HEAD, N_PEEK, N_STM,
	N_ADD, N_SUB, N_MUL, N_DIV, N_MOD, N_AND, N_OR, N_XOR, N_SHL, N_SHR, N_LT, N_LE, N_GT, N_GE, N_EQ, N_NE,
	S_EXPR, S_IF, S_LOOP, S_DO, S_RET, S_BREAK, S_CONT, S_SWITCH, S_CASE, S_GOTO, S_LABEL, S_BLOCK, S_TRY };
struct node { u8 op, need; u16 line; type *t; node *a, *b, *c, *next; int v; sym *s; };	/* N_VAR, N_DEREF, N_ADDR of a variable: v is an offset in bytes. N_HEAD: a word in the head of a list, which only calls change; N_PEEK: the same, 0 without a list; N_STM: statements a, then the value b. N_CALL: s is set when it changes no head. S_LOOP: s is a variable that goes up from v. S_TRY: when something fails in a, b goes on */
extern type t_void, t_bool, t_char, t_uchar, t_short, t_ushort, t_int, t_uint, t_float;
extern const char *file_; extern int line_; extern int depth_;		/* where errors are; how many loops around */
extern u8 *data_; extern u32 ndata; extern int nuser;	/* labels of the front end: 0.. */
void die(const char *msg, const char *name) __attribute__((noreturn));
void *mem(u32 n), *tmp_(u32 n), *lasting(u32 n); u32 trees(void); void drop_trees(void); extern int brief_; void trees_since(void **m, int back); name *intern(const char *s, u32 n); char *whole(const char *path, u32 *n, u32 *room); void expect(u32 n);
type *ptr_to(type *t), *array_of(type *t, int n), *func_of(type *ret); int isint(type *t), scalar(type *t), num_(type *t);
node *mk(int op, type *t, node *a, node *b), *number(int v, type *t), *real(float f), *var(sym *s), *decay(node *n), *addr_of(node *n), *deref(node *n), *cast(node *n, type *t), *binary(int op, node *a, node *b),
	*assign(node *l, node *r), *update(int op, node *l, node *r, int post), *call(node *f, node *args, int nargs), *text(const char *s, u32 n), *truth(node *n), *cond(node *c, node *a, node *b), *member(node *n, name *m);
sym *local(name *nm, type *t), *global(name *nm, type *t), *declare(name *nm, type *t, int kind), *library(const char *s, type *t); void enter(void), leave_(void);
void function(sym *f, sym *params, node *body); void reserve(sym *s, int zero); void data_ref(u32 at, node *n); u32 data_room(u32 n, u32 align);
void each(node *n, void (*f)(node *n, int before));	/* n and all below it, before and after what is below */
sym *locals_(void); void begin_function(void);
extern int heads_, trying_;	/* functions work with lists; errors are caught: calls with 256 in v can fail */
/* typing at it: what is written is made in memory and called at once; variables stay below keep_ in the data */
extern int talk_; extern u32 keep_; extern void (*on_die)(void); int perform(sym *m); void talk(void);
extern const char *spot_, *from_;	/* where in the text an error is, and where the text begins */
void start_again(void); extern void (*on_error)(void); sym *swap_locals(sym *s); float number_text(const char *p, const char *e);
void c_file(const char *path), pico_file(const char *path); void c_define(const char *s);
