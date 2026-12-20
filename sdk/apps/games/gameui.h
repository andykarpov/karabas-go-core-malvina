/* Malvina OS (О21): the net half every game with an opponent shares (gameui.c): «Пригласить по сети»,
 * «Войти по коду», «Мои партии», the dialogs' loop. The game sets its hooks and calls these from its window's loop;
 * the net task (mgnet.h) runs the calls. */
#ifndef GAMEUI_H
#define GAMEUI_H
#include "mgnet.h"

enum { GU_INVITE = 1, GU_JOIN, GU_RESUME };   /* how a net game began */

#include "theme.h"
#define GU_PAGE TH(0xFFF7F7F7u, TD_PAGE)
#define GU_WHITE TH(0xFFFFFFFFu, TD_FIELD)
#define GU_TXT TH(0xFF1E2228u, TD_TXT)
#define GU_DIM TH(0xFF646A74u, TD_DIM)
#define GU_ACC TH(0xFF3C5A8Cu, 0xFF8CB0F0u)
#define GU_ACC_L TH(0xFF9CB4DCu, 0xFF50689Au)
#define GU_HIT TH(0xFFCE2E28u, 0xFFF08078u)
#define GU_GREEN TH(0xFF289646u, 0xFF6CC88Au)

struct gu_game {
	const char *id;                     /* the server's name of the game ("ships"), as «Мои партии» list it */
	const char *env;                    /* the tests' variables' prefix ("SHIPS": SHIPS_NOW) */
	int (*rules_ok)(const char *rules); /* a rules text of this game: 1 */
	void (*peek_line)(char *t, int size, const char *rules, const char *by);   /* the joined game told: kind, rules, by */
	void (*begin)(int side, const char *rules, int how);   /* the task's game is now a net game of this side (GU_*) */
	void (*local)(void);                /* a local game again (the invitation cancelled) */
	void (*tick)(void);                 /* the invitation's dialog waits: the net game goes on (0: none) */
	void (*calling)(void);              /* before a dialog's call: a call of the game's own is lost (0: none) */
	void (*cfg)(void);                  /* the token changed: games.cfg to be written (0: none) */
	int (*idle)(void);                  /* 1: nothing of the net game on the table is on its way (asked before another is made) */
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
void gu_stop(void);                     /* the task stopped (the program ends) */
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
