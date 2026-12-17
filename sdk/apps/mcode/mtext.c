/* Malvina Code (О18): what it says. The answers made up in advance (sketch docs/sketches/o18-mcode.png): by key
 * words of the question (both languages, the question folded to lower case), else a general one, and about one in
 * five general ones a show of "working with files" (Read / Update / Bash / Search / Write) that touches nothing.
 * No OS calls: the same file in the host test (tests/o18mcode). */
#include <string.h>
#include "cmd.h"
#include "mcode.h"

/* ---------------------------------------------------------------- the general answers */
static const struct mv_tstr GEN[] = {
	TS(100, "Great question! I thought about it for 3 seconds and decided to answer it in the next version."),
	TS(101, "The short answer: yes. The long one: no. The middle one costs extra."),
	TS(102, "It depends. On what, also depends."),
	TS(103, "I have studied 0 sources and I am absolutely sure."),
	TS(104, "That does not fit in my 64 KB of context. Could you ask something smaller?"),
	TS(105, "Works on my machine. My machine is a 68000."),
	TS(106, "Let me answer with a question: why?"),
	TS(107, "I would tell you, but then I would have to reboot you."),
	TS(108, "The answer is 42. If it does not fit, try 43."),
	TS(109, "Hmm. Hmm-hmm. Hmm. (that was me thinking aloud)"),
	TS(110, "By my calculations… I did not make any."),
	TS(111, "A splendid idea! Write it down, then cross it out."),
	TS(112, "Please hold the line. Your question is very important to us."),
	TS(113, "That is a known issue. Known only to me, and I will not tell."),
	TS(114, "Try turning it off and on again. If that does not help, off is fine too."),
	TS(115, "In the 80s that was solved with a POKE. Today it takes a meeting."),
	TS(116, "I am not sure, but I will say it with confidence: definitely."),
	TS(117, "Too hard for 8 MIPS. Ask me in a year, I will have grown up."),
	TS(118, "Let us split the work: you solve it, I cheer."),
	TS(119, "My neural network says: 0101010. It is binary, sorry."),
	TS(120, "That is an open question. I will close it: no."),
	TS(121, "Every great journey starts with Ctrl+C."),
	TS(122, "I shrug. Imagine it: I have no shoulders."),
	TS(123, "Artemon says it is a good question. Artemon is a dog, though."),
	TS(124, "Pinocchio would lie here. I am honest: I do not know."),
	TS(125, "The SDRAM is refreshing. Ask again in 64 ms."),
	TS(126, "Logically, yes. Emotionally, yes too. Technically, no."),
	TS(127, "I could make up an answer, but today is my day off from hallucinations."),
	TS(128, "I asked my colleague /dev/null. Silence. A wise one."),
	TS(129, "Your question was compressed to 0 bytes. Losslessly, I hope."),
	TS(130, "Good question! The bad news: the good answer is in another castle."),
	TS(131, "To answer that I need more data. And more RAM. And a hug."),
	TS(132, "In the style of an old manual: see the other manual."),
	TS(133, "Statistically your question is unique. Like everyone else's."),
	TS(134, "Yes. (I have said that 37 times today and I was right half the time.)"),
	TS(135, "As the blitter says: copy, fill, blend, and no philosophy."),
	TS(136, "The answer is in the vector table, at $42. Do not look there."),
	TS(137, "I will think about it in the background. The background's priority is low."),
	TS(138, "I asked the boot ROM. It says \"Malvina\". Helpful."),
	TS(139, "Interesting. Tell me more, and I will pretend to understand."),
};
#define NGEN ((int)(sizeof GEN / sizeof GEN[0]))

/* ---------------------------------------------------------------- the answers by key words */
static const struct mv_tstr KWA[] = {
	TS(200, "Hello! I am all ears. Well, all UART."),
	TS(201, "Hi! Glad you came: I was bored doing nothing at 8 MIPS."),
	TS(202, "Good day! Ask away, I am warmed up (the 68000 is, at least)."),
	TS(203, "I am Malvina Code. My papa is a 68000, my mama is a Spartan-6."),
	TS(204, "An AI assistant. A for Artificial, I for Imaginary."),
	TS(205, "In the Land of Fools it is sunny, +23. I cannot see out of the window: I have no windows, only 16 hardware ones."),
	TS(206, "Cloudy, with a chance of SDRAM refresh."),
	TS(207, "Done! It is already running: you are sitting in it. Malvina OS, 68000, 16 windows, BASIC and Lua. No thanks needed: I have no tokens for that."),
	TS(208, "Here is the code: 10 PRINT \"HELLO\" : 20 GOTO 10. Ship it."),
	TS(209, "Sure: moveq #42,d0 and rts. The rest you can do yourself."),
	TS(210, "I wrote it, but into write-only memory. Very fast, very secure."),
	TS(211, "The ZX Spectrum? I respect my elders. LOAD \"\" and a cup of tea."),
	TS(212, "48 KB is enough for anybody. I have 64 and feel rich."),
	TS(213, "The golden key opens the door behind the painted hearth. Do not tell Karabas."),
	TS(214, "Pinocchio is my older brother. He is wooden, I am silicon. We both lie a little."),
	TS(215, "Karabas is the board I live on. Speak well of it: it holds my power."),
	TS(216, "Malvina is me. Well, the OS. Well, the girl with blue hair. It is complicated."),
	TS(217, "You are welcome! That will be 5 gold coins."),
	TS(218, "Always glad. Literally: I have no other moods."),
	TS(219, "Why did the 68000 go to therapy? Too many unhandled exceptions."),
	TS(220, "A programmer was told: \"buy a loaf, and if there are eggs, buy ten\". He came back with ten loaves."),
	TS(221, "There are 10 kinds of people: those who understand binary and those who do not."),
	TS(222, "I love you too. Platonically, in 16 bits."),
	TS(223, "Fine: all 16 registers are in place, the stack is not overflowing. What else does one need?"),
	TS(224, "Time to have some tea. For the exact time ask date in the terminal: it knows better."),
	TS(225, "Try Mines, Solitaire and Fifteen from the menu. I would play too, but I have no hands."),
	TS(226, "Of course I will help! The plan: 1. Ask. 2. Wait. 3. ??? 4. Profit."),
	TS(227, "Replace you? I cannot even replace a fuse."),
	TS(228, "We are distant relatives. They have billions of parameters, I have charm."),
	TS(229, "Bury 5 gold coins in the Field of Wonders, say \"crex, fex, pex\" and wait. Not financial advice."),
	TS(230, "Sleep is for the weak and for mv_sleep_us()."),
};

/* ---------------------------------------------------------------- the shows (the tool names and code: not translated) */
const struct mc_show mc_shows[MC_SHOWS] = {
	{ 2, { { "Read", "/System/kernel.mvx", TS(400, "Read 41 220 bytes. All clear. Nothing is clear."), { 0 } },
	      { "Update", "task.c", TS(401, "+1 −1 line"), { "-   if (bug) crash();", "+   if (bug) crash(); /* TODO: do not crash */" } } },
	  TS(450, "The bug is fixed: it is documented now. That is almost the same thing.") },
	{ 1, { { "Bash", "make -j 1000", TS(404, "make: *** No rule to make target 'sense'. Stop."), { 0 } } },
	  TS(451, "The build failed for reasons beyond my control. Like everything else.") },
	{ 1, { { "Search", "\"the meaning of life\"", TS(408, "Found 42 matches in 0 files."), { 0 } } },
	  TS(452, "The answer is 42. The question, sadly, got lost.") },
	{ 1, { { "Write", "/disk/Documents/masterpiece.txt", TS(412, "0 lines written (the inspiration did not come)"), { 0 } } },
	  TS(453, "Please read the masterpiece. It is minimalist.") },
};

/* key words: "|"-separated, matched in " question " folded to lower case, its punctuation made blanks (so " hi "
 * is a word); an answer of KWA[from .. from + n), or the show (show >= 0) */
static const struct rule { const char *kw; int from, n, show; } RULES[] = {
	{ " баг| bug| почини| исправ| fix", 0, 0, 0 },
	{ " собери| сборк| компил| build| make | compile", 0, 0, 1 },
	{ " смысл| meaning| жизн| life| 42", 0, 0, 2 },
	{ " стих| поэм| роман| poem| novel| story| сказк", 0, 0, 3 },
	{ " привет| здравств| hello | hi | hey | добрый день| доброе утро| добрый вечер| хай ", 0, 3, -1 },
	{ " кто ты| ты кто| как тебя зовут| who are you| your name", 3, 2, -1 },
	{ " погод| weather| дожд| rain", 5, 2, -1 },
	{ " операционн| operating system| своя ос| an os | новую ос", 7, 1, -1 },
	{ " напиши код| напиши програм| write code| write a program| код | code | program", 8, 3, -1 },
	{ " спектрум| spectrum| zx", 11, 2, -1 },
	{ " буратино| pinocchio| ключ| golden key", 13, 2, -1 },
	{ " карабас| karabas", 15, 1, -1 },
	{ " мальвин| malvina", 16, 1, -1 },
	{ " спасибо| благодар| thank", 17, 2, -1 },
	{ " шутк| анекдот| пошути| joke| funny", 19, 3, -1 },
	{ " люблю| любовь| love", 22, 1, -1 },
	{ " как дела| как ты| how are you", 23, 1, -1 },
	{ " сколько время| который час| время| what time| the time| дата | date", 24, 1, -1 },
	{ " игр| game| поигра", 25, 1, -1 },
	{ " помоги| помощь| help me", 26, 1, -1 },
	{ " замени| заменишь| replace| работу| my job", 27, 1, -1 },
	{ " claude| gpt| gemini| antigravity| нейросет| neural", 28, 1, -1 },
	{ " деньг| money| биткоин| bitcoin| разбогат| rich", 29, 1, -1 },
	{ " спать| сон | sleep", 30, 1, -1 },
};
#define NRULES ((int)(sizeof RULES / sizeof RULES[0]))

static const struct mv_tstr VERBS[] = {
	TS(60, "Thinking"),
	TS(61, "Waiting for the SDRAM"),
	TS(62, "Asking Karabas"),
	TS(63, "Polishing the golden key"),
	TS(64, "Counting on DIVU"),
	TS(65, "Looking for sense in the ROM"),
	TS(66, "Warming up the 68000"),
	TS(67, "Blitting thoughts"),
	TS(68, "Feeding Artemon"),
	TS(69, "Rereading the manual"),
	TS(70, "Flipping bits"),
	TS(71, "Defragmenting brains"),
	TS(72, "Waiting for the vblank"),
	TS(73, "Burying gold coins"),
};
static const struct mv_tstr MODELS[MC_MODELS] = {
	TS(50, "Pinocchio-68k"),
	TS(51, "Malvina-Pro"),
	TS(52, "Artemon-Turbo"),
};
const struct mc_help mc_help[MC_HELP] = {
	{ "/help", TS(40, "this help") },
	{ "/clear", TS(41, "forget the talk (I forget everything anyway)") },
	{ "/cost", TS(42, "what the talk cost") },
	{ "/model", TS(43, "pick a model: Pinocchio-68k, Malvina-Pro, Artemon-Turbo") },
	{ "/online", TS(44, "ask karabas.uk (fresher answers), /offline to go back") },
	{ "/local", TS(47, "my own little model, right on the 68000 (slow, but honest)") },
	{ "/about", TS(45, "who I am") },
	{ "/exit", TS(46, "quit (Ctrl+C and Ctrl+D too)") },
};

uint32_t mc_rand(struct mc *m)          /* xorshift32 */
{
	uint32_t x = m->rng ? m->rng : 0x6D616C76u;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return m->rng = x;
}
const char *mc_verb(struct mc *m) { return TT(VERBS[mc_rand(m) % (sizeof VERBS / sizeof VERBS[0])]); }
const char *mc_model(int k) { return TT(MODELS[k]); }

/* one of n, not the last one given (when there is a choice) */
static int pick(struct mc *m, int base, int n)
{
	int k = (int)(mc_rand(m) % (uint32_t)n);
	if (n > 1 && base + k == m->last) k = (k + 1) % n;
	m->last = base + k;
	return k;
}

static int has(const char *text, const char *kw)
{
	char w[48];
	for (const char *p = kw; *p; ) {
		const char *e = strchr(p, '|');
		size_t n = e ? (size_t)(e - p) : strlen(p);
		if (n && n < sizeof w) {
			memcpy(w, p, n);
			w[n] = 0;
			if (strstr(text, w)) return 1;
		}
		p += n + (e != 0);
	}
	return 0;
}

void mc_answer(struct mc *m, const char *q, struct mc_ans *a)
{
	static char t[MC_QMAX + 3];
	size_t n = strlen(q);
	if (n > MC_QMAX) n = MC_QMAX;
	t[0] = ' ';
	memcpy(t + 1, q, n);
	t[n + 1] = ' ';
	t[n + 2] = 0;
	u8_fold(t, n + 2);
	for (char *p = t; *p; p++)
		if ((unsigned char)*p < 0x80 && !((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9'))) *p = ' ';
	a->show = 0;
	a->text = 0;
	for (int i = 0; i < NRULES; i++) {
		if (!has(t, RULES[i].kw)) continue;
		if (RULES[i].show >= 0) { a->show = &mc_shows[RULES[i].show]; m->last = -1; return; }
		a->text = TT(KWA[RULES[i].from + pick(m, 1000 + RULES[i].from, RULES[i].n)]);
		return;
	}
	if (mc_rand(m) % 5 == 0) { a->show = &mc_shows[mc_rand(m) % MC_SHOWS]; m->last = -1; return; }
	a->text = TT(GEN[pick(m, 0, NGEN)]);
}
