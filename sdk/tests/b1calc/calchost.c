/* Б1.1: the Calculator's core (apps/calc/calccore.c) on the PC: key sequences against the shown lines.
 *   keys: 0-9 . digits; A-F (only in CM_PROG); + - * / ^ = ( ); C (C), E (CE), < (⌫), N (±), I (2nd), X (Exp);
 *   {name} a named key (sin, sqr, pct, mod, and, mc …). Exit 1 if any check is wrong. */
#include <stdio.h>
#include <string.h>
#include "calccore.h"

static int n, bad;

static const struct { const char *name; int key; } named[] = {
	{ "mod", K_MOD }, { "root", K_ROOT }, { "and", K_AND }, { "or", K_OR }, { "xor", K_XOR }, { "shl", K_SHL },
	{ "shr", K_SHR }, { "pct", K_PCT }, { "inv", K_INV }, { "sqr", K_SQR }, { "cube", K_CUBE }, { "sqrt", K_SQRT },
	{ "cbrt", K_CBRT }, { "sin", K_SIN }, { "cos", K_COS }, { "tan", K_TAN }, { "fact", K_FACT }, { "abs", K_ABS },
	{ "exp10", K_EXP10 }, { "log", K_LOG }, { "expe", K_EXPE }, { "ln", K_LN }, { "log2", K_LOG2 }, { "int", K_INT },
	{ "not", K_NOT }, { "pi", K_PI }, { "e", K_E }, { "mc", K_MC }, { "mr", K_MR }, { "m+", K_MADD }, { "m-", K_MSUB },
	{ "ms", K_MS },
};

static void keys(struct calc *c, const char *s)
{
	for (; *s; s++) {
		int k = -1;
		if (*s >= '0' && *s <= '9') k = *s - '0';
		else if (*s >= 'A' && *s <= 'F' && c->mode == CM_PROG) k = *s - 'A' + 10;
		else if (*s == '{') {
			const char *e = strchr(s, '}');
			for (unsigned i = 0; i < sizeof named / sizeof named[0]; i++)
				if ((size_t)(e - s - 1) == strlen(named[i].name) && !strncmp(s + 1, named[i].name, (size_t)(e - s - 1))) k = named[i].key;
			if (k < 0) { printf("no key %.*s\n", (int)(e - s + 1), s); bad++; }
			s = e;
		} else switch (*s) {
		case '.': k = K_POINT; break;
		case '+': k = K_ADD; break;
		case '-': k = K_SUB; break;
		case '*': k = K_MUL; break;
		case '/': k = K_DIV; break;
		case '^': k = K_POW; break;
		case '=': k = K_EQ; break;
		case '(': k = K_LP; break;
		case ')': k = K_RP; break;
		case 'C': k = K_C; break;
		case 'E': k = K_CE; break;
		case '<': k = K_BACK; break;
		case 'N': k = K_SIGN; break;
		case 'I': k = K_2ND; break;
		case 'X': k = K_EXP; break;
		case ' ': continue;
		default: printf("bad key %c\n", *s); bad++; continue;
		}
		if (k >= 0) calc_key(c, k);
	}
}

/* the result line (err: "ERR") and, if want_expr, the expression line */
static void check(int mode, const char *what, const char *ks, const char *want, const char *want_expr)
{
	struct calc c;
	calc_init(&c, mode, ',', ' ');
	keys(&c, ks);
	char r[100];
	calc_result(&c, r, sizeof r);
	if (c.err) snprintf(r, sizeof r, "ERR");
	n++;
	int ok = !strcmp(r, want) && (!want_expr || !strcmp(c.expr, want_expr));
	if (!ok) {
		bad++;
		printf("WRONG %s: keys \"%s\": \"%s\" [%s], want \"%s\"", what, ks, r, c.expr, want);
		if (want_expr) printf(" [%s]", want_expr);
		printf("\n");
	} else printf("%-50s ok\n", what);
}

static void checkp(int base, int bits, int sign, const char *what, const char *ks, const char *want)
{
	struct calc c;
	calc_init(&c, CM_PROG, ',', ' ');
	calc_bits(&c, bits, sign);
	calc_base(&c, base);
	keys(&c, ks);
	char r[100];
	calc_result(&c, r, sizeof r);
	if (c.err) snprintf(r, sizeof r, "ERR");
	n++;
	if (strcmp(r, want)) { bad++; printf("WRONG %s: keys \"%s\": \"%s\" [%s], want \"%s\"\n", what, ks, r, c.expr, want); }
	else printf("%-50s ok\n", what);
}

int main(void)
{
	/* typing and showing */
	check(CM_STD, "digits grouped", "1234567", "1 234 567", "");
	check(CM_STD, "leading zero replaced", "007", "7", 0);
	check(CM_STD, "point", "3.25", "3,25", 0);
	check(CM_STD, "point first", ".5", "0,5", 0);
	check(CM_STD, "one point only", "1.2.3", "1,23", 0);
	check(CM_STD, "15 digits at most", "12345678901234567", "123 456 789 012 345", 0);
	check(CM_STD, "backspace", "123<", "12", 0);
	check(CM_STD, "backspace to 0", "5<", "0", 0);
	check(CM_STD, "sign while typing", "12N", "-12", 0);
	check(CM_STD, "sign twice", "12NN", "12", 0);
	/* arithmetic and precedence */
	check(CM_STD, "125 × 8", "125*8=", "1 000", "125 × 8 =");
	check(CM_STD, "precedence", "2+3*4=", "14", "2 + 3 × 4 =");
	check(CM_STD, "left to right", "10-4-3=", "3", 0);
	check(CM_STD, "division", "1/4=", "0,25", 0);
	check(CM_STD, "15 significant digits", "1/3=", "0,333333333333333", 0);
	check(CM_STD, "0.1 + 0.2", ".1+.2=", "0,3", 0);
	check(CM_STD, "÷ 0 is an error", "5/0=", "ERR", 0);
	check(CM_STD, "error until C", "5/0=C7", "7", 0);
	check(CM_STD, "error: a digit starts anew", "5/0=8", "8", 0);
	check(CM_STD, "operator replaced", "5+*3=", "15", "5 × 3 =");
	check(CM_STD, "partial result shown", "2+3*4+", "14", "2 + 3 × 4 +");
	check(CM_STD, "no reduce before higher op", "2+3*", "3", 0);
	check(CM_STD, "= repeats", "2+3==", "8", "5 + 3 =");
	check(CM_STD, "= with no right operand", "5+=", "10", "5 + 5 =");
	check(CM_STD, "result then digit: new", "2+3=7", "7", "");
	check(CM_STD, "result then operator: continues", "2+3=*2=", "10", "5 × 2 =");
	check(CM_STD, "CE clears the entry", "5+3E2=", "7", 0);
	check(CM_STD, "C clears all", "5+3C", "0", "");
	check(CM_STD, "big numbers in exponent", "99999999*99999999*99999999=", "9,9999997e+23", 0);
	check(CM_STD, "negative result", "3-5=", "-2", 0);
	check(CM_STD, "sign of a result", "3-5=N", "2", 0);
	check(CM_STD, "backspace after = keeps result", "2+3=<", "5", "");
	check(CM_STD, "no -0", "5-5=N", "0", 0);
	/* functions */
	check(CM_STD, "x²", "7{sqr}", "49", "sqr(7)");
	check(CM_STD, "√", "2{sqrt}", "1,4142135623731", 0);
	check(CM_STD, "√ of negative", "4N{sqrt}", "ERR", 0);
	check(CM_STD, "1/x", "8{inv}", "0,125", "1/(8)");
	check(CM_STD, "1/0", "0{inv}", "ERR", 0);
	check(CM_STD, "function in an expression", "5+9{sqrt}=", "8", "5 + √(9) =");
	check(CM_STD, "function of a function", "16{sqrt}{sqrt}", "2", "√(√(16))");
	check(CM_STD, "function after =", "2+2={sqr}", "16", "sqr(4)");
	check(CM_STD, "%: 200 + 10 %", "200+10{pct}=", "220", 0);
	check(CM_STD, "%: 50 × 10 %", "50*10{pct}=", "5", 0);
	check(CM_ENG, "sin 30°", "30{sin}", "0,5", "sin(30)");
	check(CM_ENG, "sin 180° exactly 0", "180{sin}", "0", 0);
	check(CM_ENG, "cos 90° exactly 0", "90{cos}", "0", 0);
	check(CM_ENG, "tan 45°", "45{tan}", "1", 0);
	check(CM_ENG, "tan 90° is an error", "90{tan}", "ERR", 0);
	check(CM_ENG, "sin -270°", "270N{sin}", "1", 0);
	check(CM_ENG, "asin (2nd)", "I.5{sin}", "30", "asin(0,5)");
	check(CM_ENG, "acos out of domain", "I2{cos}", "ERR", 0);
	check(CM_ENG, "x^y", "2^10=", "1 024", "2 ^ 10 =");
	check(CM_ENG, "power right to left", "2^3^2=", "512", 0);
	check(CM_ENG, "power above ×", "2*3^2=", "18", 0);
	check(CM_ENG, "y-root by 2nd", "I8^3=", "2", "8 ʸ√ 3 =");
	check(CM_ENG, "root of a negative, odd", "8N{root}3=", "-2", 0);
	check(CM_ENG, "root of a negative, even", "8N{root}2=", "ERR", 0);
	check(CM_ENG, "brackets", "(2+3)*4=", "20", "(2 + 3) × 4 =");
	check(CM_ENG, "nested brackets", "((1+2)*(3+4))=", "21", 0);
	check(CM_ENG, "unclosed closed by =", "2*(3+4=", "14", "2 × (3 + 4) =");
	check(CM_ENG, ") shows the group", "(2+3)", "5", 0);
	check(CM_ENG, "function of a group", "(2+7){sqrt}", "3", "√((2 + 7))");
	check(CM_ENG, "function of a group in an expression", "1+(2+7){sqrt}=", "4", 0);
	check(CM_ENG, "no digit after )", "(2+3)7=", "5", 0);
	check(CM_ENG, "π", "{pi}", "3,14159265358979", "π");
	check(CM_ENG, "2π", "2*{pi}=", "6,28318530717959", "2 × π =");
	check(CM_ENG, "n!", "10{fact}", "3 628 800", 0);
	check(CM_ENG, "n! of a fraction", "2.5{fact}", "ERR", 0);
	check(CM_ENG, "171! too big", "171{fact}", "ERR", 0);
	check(CM_ENG, "log", "1000{log}", "3", 0);
	check(CM_ENG, "ln of 0", "0{ln}", "ERR", 0);
	check(CM_ENG, "eˣ by 2nd ln", "I1{ln}", "2,71828182845905", 0);
	check(CM_ENG, "10ˣ by 2nd log", "I3{log}", "1 000", 0);
	check(CM_ENG, "log₂", "1024{log2}", "10", 0);
	check(CM_ENG, "int", "7.9N{int}", "-7", 0);
	check(CM_ENG, "√ by 2nd x²", "I9{sqr}", "3", 0);
	check(CM_ENG, "170!", "170{fact}", "7,25741561530799e+306", 0);
	check(CM_ENG, "ln e", "{e}{ln}", "1", 0);
	check(CM_ENG, "abs", "5N{abs}", "5", 0);
	check(CM_ENG, "x³", "3{cube}", "27", 0);
	check(CM_ENG, "∛", "27N{cbrt}", "-3", 0);
	check(CM_ENG, "mod", "17{mod}5=", "2", 0);
	check(CM_ENG, "mod 0", "17{mod}0=", "ERR", 0);
	check(CM_ENG, "Exp: 1.5e3", "1.5X3", "1,5e3", 0);
	check(CM_ENG, "Exp value", "1.5X3+1=", "1 501", 0);
	check(CM_ENG, "Exp negative", "2X3N*1=", "0,002", 0);
	check(CM_ENG, "overflow is an error", "10^400=", "ERR", 0);
	/* memory */
	check(CM_STD, "MS MR", "42{ms}C{mr}", "42", 0);
	check(CM_STD, "M+ M-", "10{ms}5{m+}3{m-}C{mr}", "12", 0);
	check(CM_STD, "MC", "10{ms}{mc}C5{mr}", "5", 0);
	check(CM_STD, "M+ then digit new", "7{m+}3", "3", 0);
	/* the programmer's */
	checkp(16, 32, 1, "hex typing", "BEEF", "BEEF");
	checkp(16, 32, 1, "hex OR", "BE00{or}EF=", "BEEF");
	checkp(10, 32, 1, "dec AND", "12{and}10=", "8");
	checkp(10, 32, 1, "XOR", "12{xor}10=", "6");
	checkp(10, 32, 1, "NOT signed", "0{not}", "-1");
	checkp(16, 32, 0, "NOT unsigned hex", "0{not}", "FFFF FFFF");
	checkp(16, 8, 0, "NOT 8 bits", "0{not}", "FF");
	checkp(10, 8, 1, "wrap 8 bits signed", "127+1=", "-128");
	checkp(10, 8, 0, "wrap 8 bits unsigned", "255+1=", "0");
	checkp(10, 32, 1, "integer division", "7/2=", "3");
	checkp(10, 32, 1, "signed division", "7N/2=", "-3");
	checkp(10, 32, 1, "÷ 0 an error", "7/0=", "ERR");
	checkp(10, 32, 1, "shl", "1{shl}4=", "16");
	checkp(10, 32, 1, "shr signed keeps the sign", "16N{shr}2=", "-4");
	checkp(16, 32, 0, "shr unsigned", "80000000{shr}1F=", "1");
	checkp(10, 32, 1, "shl past the word", "1{shl}40=", "0");
	checkp(10, 32, 1, "precedence: AND below +", "1+2{and}3=", "3");
	checkp(10, 32, 1, "precedence: OR lowest", "1{or}2{and}3=", "3");
	checkp(10, 32, 1, "precedence: AND above OR", "4{or}1{and}2=", "4");
	checkp(2, 8, 0, "binary typing", "1011", "1011");
	checkp(2, 8, 0, "binary: digit 2 ignored", "12", "1");
	checkp(8, 32, 1, "octal", "17+1=", "20");
	checkp(16, 8, 0, "no digit past the word", "1FF", "1F");
	checkp(10, 16, 1, "dec grouped", "65535", "-1");
	checkp(10, 32, 1, "dec groups", "1234567", "1 234 567");
	checkp(2, 16, 0, "bin groups of 4", "111110000", "1 1111 0000");
	checkp(10, 32, 1, "no point in programmer", "5.5", "55");
	checkp(10, 32, 1, "no sin in programmer", "5{sin}", "5");
	checkp(10, 32, 1, "backspace in programmer", "123<", "12");
	checkp(10, 32, 1, "sign in programmer", "5N", "-5");
	{       /* base switch keeps the number; bits toggled; mode changes */
		struct calc c;
		calc_init(&c, CM_PROG, ',', ' ');
		calc_base(&c, 10);
		keys(&c, "255");
		calc_base(&c, 16);
		char r[100];
		calc_result(&c, r, sizeof r);
		n++; if (strcmp(r, "FF")) { bad++; printf("WRONG base switch: %s\n", r); } else printf("%-50s ok\n", "base switch keeps the value");
		calc_toggle_bit(&c, 8);
		calc_result(&c, r, sizeof r);
		n++; if (strcmp(r, "1FF") || calc_bits_value(&c) != 0x1FF) { bad++; printf("WRONG bit toggle: %s\n", r); } else printf("%-50s ok\n", "bit 8 toggled");
		calc_toggle_bit(&c, 31);
		calc_base(&c, 10);
		calc_result(&c, r, sizeof r);
		n++; if (strcmp(r, "-2 147 483 137")) { bad++; printf("WRONG sign bit: %s\n", r); } else printf("%-50s ok\n", "bit 31: negative");
		calc_bits(&c, 8, 0);
		calc_result(&c, r, sizeof r);
		n++; if (strcmp(r, "255")) { bad++; printf("WRONG to 8 bits: %s\n", r); } else printf("%-50s ok\n", "to 8 bits unsigned");
		calc_mode(&c, CM_STD);
		calc_result(&c, r, sizeof r);
		n++; if (strcmp(r, "255")) { bad++; printf("WRONG mode to std: %s\n", r); } else printf("%-50s ok\n", "programmer -> standard keeps it");
		keys(&c, "C7.9N");
		calc_bits(&c, 32, 1);
		calc_mode(&c, CM_PROG);
		calc_result(&c, r, sizeof r);
		n++; if (strcmp(r, "-7")) { bad++; printf("WRONG mode to prog: %s\n", r); } else printf("%-50s ok\n", "standard -> programmer truncates");
	}
	{       /* history, copy, paste */
		struct calc c;
		calc_init(&c, CM_STD, ',', ' ');
		char e[200], r[64];
		double hv = 0;
		n++; if (calc_take_history(&c, e, sizeof e, r, sizeof r, &hv)) { bad++; printf("WRONG history at start\n"); } else printf("%-50s ok\n", "no history at start");
		keys(&c, "125*8=");
		n++; if (!calc_take_history(&c, e, sizeof e, r, sizeof r, &hv) || strcmp(e, "125 × 8 =") || strcmp(r, "1 000")) { bad++; printf("WRONG history: %s %s\n", e, r); }
		else printf("%-50s ok\n", "history of =");
		n++; if (hv != 1000) { bad++; printf("WRONG history value\n"); } else printf("%-50s ok\n", "history: its value");
		n++; if (calc_take_history(&c, e, sizeof e, r, sizeof r, &hv)) { bad++; printf("WRONG history twice\n"); } else printf("%-50s ok\n", "history taken once");
		char b[64];
		keys(&c, "C1234.5");
		calc_copy(&c, b, sizeof b);
		n++; if (strcmp(b, "1234.5")) { bad++; printf("WRONG copy: %s\n", b); } else printf("%-50s ok\n", "copy: plain");
		n++; if (calc_paste(&c, "1 234,75") || c.v != 1234.75) { bad++; printf("WRONG paste\n"); } else printf("%-50s ok\n", "paste: groups and comma");
		n++; if (calc_paste(&c, "12abc") != -1) { bad++; printf("WRONG paste of text\n"); } else printf("%-50s ok\n", "paste: not a number");
		keys(&c, "*2=");
		calc_result(&c, b, sizeof b);
		n++; if (strcmp(b, "2 469,5")) { bad++; printf("WRONG after paste: %s\n", b); } else printf("%-50s ok\n", "paste then ×2");
		calc_init(&c, CM_PROG, ',', ' ');
		calc_base(&c, 16);
		n++; if (calc_paste(&c, "0xbeef") || c.iv != 0xBEEF) { bad++; printf("WRONG paste hex\n"); } else printf("%-50s ok\n", "paste 0x in programmer");
		calc_copy(&c, b, sizeof b);
		n++; if (strcmp(b, "BEEF")) { bad++; printf("WRONG copy hex: %s\n", b); } else printf("%-50s ok\n", "copy hex");
		calc_paste(&c, "BEEF00");
		calc_copy(&c, b, sizeof b);
		n++; if (strcmp(b, "BEEF00")) { bad++; printf("WRONG copy hex groups: %s\n", b); } else printf("%-50s ok\n", "copy hex: no groups");
		calc_base(&c, 10);
		n++; if (calc_paste(&c, "0xff") || c.iv != 255) { bad++; printf("WRONG paste 0x in DEC\n"); } else printf("%-50s ok\n", "paste 0x in DEC");
		calc_init(&c, CM_STD, ',', ' ');
		n++; if (calc_paste(&c, "1\xc2\xa0" "234") || c.v != 1234) { bad++; printf("WRONG paste nbsp\n"); } else printf("%-50s ok\n", "paste: a no-break space");
		calc_init(&c, CM_PROG, ',', ' ');
		calc_base(&c, 16);
		calc_put(&c, 1024);
		calc_result(&c, b, sizeof b);
		n++; if (strcmp(b, "400")) { bad++; printf("WRONG put 1024 in HEX: %s\n", b); } else printf("%-50s ok\n", "a value put in HEX");
		calc_bits(&c, 8, 1);
		calc_put(&c, -129.7);
		calc_result(&c, b, sizeof b);
		n++; if (strcmp(b, "7F")) { bad++; printf("WRONG put -129.7 in 8 bits: %s\n", b); } else printf("%-50s ok\n", "a value put: truncated, wrapped");
		calc_base(&c, 10);
		calc_result(&c, b, sizeof b);
		n++; if (strcmp(b, "127")) { bad++; printf("WRONG put -129.7 in 8 bits, DEC: %s\n", b); } else printf("%-50s ok\n", "  in DEC: 127");
		calc_base(&c, 16);
		keys(&c, "5=");                 /* (C here: the digit) */
		n++; if (!calc_take_history(&c, e, sizeof e, r, sizeof r, &hv) || hv != 5) { bad++; printf("WRONG prog history value\n"); } else printf("%-50s ok\n", "programmer history: its value");
		calc_mode(&c, CM_STD);
		calc_put(&c, 0x3C);
		calc_result(&c, b, sizeof b);
		n++; if (strcmp(b, "60")) { bad++; printf("WRONG put in std: %s\n", b); } else printf("%-50s ok\n", "a value put in standard");
		calc_init(&c, CM_ENG, ',', ' ');
		c.angle = ANG_GRAD;
		keys(&c, "50{sin}");
		calc_result(&c, b, sizeof b);
		n++; if (strcmp(b, "0,707106781186547")) { bad++; printf("WRONG sin 50 grad: %s\n", b); } else printf("%-50s ok\n", "sin 50 grad");
	}
	{       /* no separators: "Разделять разряды" off; '.' decimal (en) */
		struct calc c;
		calc_init(&c, CM_STD, '.', 0);
		keys(&c, "1234567.5");
		char r[64];
		calc_result(&c, r, sizeof r);
		n++; if (strcmp(r, "1234567.5")) { bad++; printf("WRONG no groups: %s\n", r); } else printf("%-50s ok\n", "no groups, '.'");
	}
	printf("b1calc: %d checks, %d WRONG\n", n, bad);
	return bad != 0;
}
