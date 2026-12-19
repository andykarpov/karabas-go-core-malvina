/* Malvina OS (О21): the net half every game with an opponent shares (gameui.c): hello, «Пригласить по сети»,
 * «Войти по коду», «Мои партии», the dialogs' loop. The game sets its hooks and calls these from its window's loop;
 * the net task (mgnet.h) runs the calls. */
#ifndef GAMEUI_H
#define GAMEUI_H
#include "mgnet.h"

enum { GU_INVITE = 1, GU_JOIN, GU_RESUME };   /* how a net game began */

#define GU_PAGE 0xFFF7F7F7u
#define GU_WHITE 0xFFFFFFFFu
#define GU_TXT 0xFF1E2228u
#define GU_DIM 0xFF646A74u
#define GU_ACC 0xFF3C5A8Cu
#define GU_ACC_L 0xFF9CB4DCu
#define GU_HIT 0xFFCE2E28u
#define GU_GREEN 0xFF289646u

struct gu_game {
	const char *id;                     /* the server's name of the game ("ships"), as «Мои партии» list it */
	const char *env;                    /* the tests' variables' prefix ("SHIPS": SHIPS_NOW) */
	int (*rules_ok)(const char *rules); /* a rules text of this game: 1 */
	void (*peek_line)(char *t, int size, const char *rules, const char *by);   /* the joined game told: kind, rules, by */
	void (*begin)(int side, const char *rules, int how);   /* the task's game is now a net game of this side (GU_*) */
	void (*quit)(void);                 /* the current net game left (its last move waited for), none: nothing */
	void (*local)(void);                /* a local game again (a call failed, the invitation cancelled) */
	void (*tick)(void);                 /* the invitation's dialog waits: the net game goes on (0: none) */
	void (*calling)(void);              /* before a dialog's call: a call of the game's own is lost (0: none) */
	void (*cfg)(void);                  /* the token changed: games.cfg to be written (0: none) */
};

extern const struct gu_game *gu_g;
extern mv_ui_t *gu_ui;                  /* the main window's (alerts) */
extern const char *gu_server;           /* MG_BASE, or the test's */
extern char gu_nick[MG_NICK + 1], gu_token[33];   /* games.cfg "net." */
extern mv_font_t *gu_r12, *gu_r13, *gu_b24;
extern int gu_fast;                     /* the tests: no spinner */
extern const char *const gu_okb[1];

void gu_init(const struct gu_game *g, mv_ui_t *main_ui);
int gu_cfg_line(const char *ln);        /* a "net." line of games.cfg taken: 1 */
void gu_cfg_save(void);                 /* the "net." lines written */
int64_t gu_now(void);                   /* the time (<env>_NOW in the tests) */
int gu_hello(void);                     /* the task started, the player known to the server */
void gu_stop(void);                     /* the task stopped (the program ends) */
int gu_call(int op, const char *a, const char *b, int x, struct mn_result *out);   /* a call waited for */
const char *gu_why(const char *why);    /* a refusal told */
int gu_dialog_loop(mv_win_t *d, mv_ui_t *du, int32_t ok, int32_t cancel, int32_t extra, int *pressed_extra,
                   void (*on)(const struct mv_ui_act *a));
mv_win_t *gu_dlg_open(const char *title, int ww, int hh, mv_ui_t **du);
int32_t gu_add(mv_ui_t *du, int kind, int fl, int x, int y, int ww, int hh, const char *t, int32_t value, int group);
void gu_invite(const char *rules, int deck, const char *prev);   /* a game made, its code shown (D) */
void gu_join(const char *given);        /* «Войти по коду» */
void gu_my_games(void);                 /* «Мои партии» (E); another game's «Открыть»: its program, "--open CODE" */
void gu_open(const char *code);         /* a game of this player opened again (a program's "--open CODE") */
#endif
