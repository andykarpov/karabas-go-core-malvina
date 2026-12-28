# О70.4: sourced by run.sh
n=0
broken() {   # $1 = what, $2 = sed script, $3 = the source: into $T/m.c
	sed "$2" "$3" > "$T/m.c"
	cmp -s "$3" "$T/m.c" && { echo "o70ssh: mutation '$1' changed nothing"; exit 1; }
	n=$((n + 1))
}
cmutant() {  # of sshcore.c, on the PC: $1 = what, $2 = sed script, $3 = the modes
	mut_gate "$SDK/apps/common/sshcore.c" || return 0
	broken "$1" "$2" "$SDK/apps/common/sshcore.c"
	CORE_W=-w CORE_ONLY="$3" "$HERE/core.sh" "$LIB" "$T/m.c" > "$T/m.txt" 2>&1 && { echo "o70ssh: mutation '$1' NOT caught"; exit 1; }
	grep -q 'FAILED' "$T/m.txt" || { cat "$T/m.txt"; echo "o70ssh: mutation '$1' does not build"; exit 1; }
	return 0
}
mutant() {   # of ssh.c, in the emulator
	mut_gate "$SDK/apps/cmd/ssh.c" || return 0
	broken "$1" "$2" "$SDK/apps/cmd/ssh.c"
	$MK SSH_SRC="$T/m.c" SSH_OUT="$T/m" "$T/m.mvx" > "$T/m.txt" 2>&1 || { cat "$T/m.txt"; echo "o70ssh: mutation '$1' does not build"; exit 1; }
	MALVINA_EMU_STOP_WRONG=1 O70_TIMEOUT=120 passes "$T/m.mvx" "$T/out.txt" && { echo "o70ssh: mutation '$1' NOT caught"; exit 1; }
	return 0
}
cmutant "Poly1305: the last subtraction"  's/uint16_t take = (uint16_t)(0 - (uint16_t)c);/uint16_t take = 0;/' none
cmutant "a changed packet taken"          's/if (d) return fail/if (0) return fail/' all
cmutant "any signature good"              's/if (!signed_by(alg, ks, kn, sg, sn, H))/if (0)/' badsig
cmutant "any RSA signature good"          's/return rsa_ok(full, nn, m, e, en, got) \&\& !memcmp(got, h, 32);/return rsa_ok(full, nn, m, e, en, got) | 1;/' badsig
cmutant "RSA: what is signed not looked at" 's/ \&\& !memcmp(got, h, 32)//' badsig
cmutant "the exponent always 65537"       's/if (en != 3 || e\[0\] != 1 || e\[1\] || e\[2\] != 1 || /if (/' e37
cmutant "a zero secret taken"             's/if (!z) return fail/if (0) return fail/' zero
cmutant "strict: an IGNORE taken"         's/if (s->strict \&\& !s->have_sid \&\&/if (0 \&\&/' lie
cmutant "strict: the numbers go on"       's/if (s->strict) s->rseq = 0;/(void)0;/' ec
cmutant "strict: a packet before all"     's/if (s->rseq != 1) return/if (0) return/' early
cmutant "strict without being asked"      's/if (!s->have_sid \&\& listed(l, n, "kex-strict-s-v00@openssh.com"))/if (!s->have_sid)/' nostrict
cmutant "a wrong guess not skipped"       's/if (r8(\&r) \&\& !guess) skip = 1;/r8(\&r);/' guess
cmutant "new keys: another session's"     's/	if (!s->have_sid) {$/	if (memcpy(s->sid, H, 32), !s->have_sid) {/' rekey
cmutant "the key not asked about"         's/if (s->hostkey(s->ctx, alg, q)) return/if (s->hostkey(s->ctx, alg, q), 0) return/' all
cmutant "the kind known not asked for"    's/ec ? EC "," RSA : RSA "," EC/RSA "," EC/; s/(ec ? he : !hr) ? EC : RSA/!hr ? EC : RSA/' all
cmutant "a banner's control characters"   "s/if ((\*p >= 32 \&\& \*p != 127) || \*p == '\\\\n' || \*p == '\\\\t') o/o/" text+banner+noise
cmutant "a keepalive not answered"        's/if (r8(\&r)) { begin(s, REQUEST_FAILURE);.*$/r8(\&r);/' text+banner+noise
cmutant "no window given back"            's/if (s->lwin <= LWIN \/ 2 \&\& !s->sent_close)/if (0)/' rekey
cmutant "its window not kept to"          's/	if (n > s->rwin) n = s->rwin;/	(void)0;/' small
cmutant "what came together: left lying"  's/	return whole(s);   .*$/	return 0;/' glue
cmutant "the exit code lost"              's/s->code = (int)(r32(\&r) \& 255);/s->code = 0;/' all
cmutant "a new password: asked again"     's/if (t != AUTH_FAILURE) return fail/if (t != AUTH_FAILURE \&\& t != AUTH_60) return fail/' newpw
mutant "a new key taken"                  's/^		return 1;$/		return 0;/'
mutant "a key of another kind: asked about" 's/if ((k = known(0, \&n)) != 0) {/if (0) {/'
mutant "\"no\" is yes"                      's/	if (line(a, sizeof a, 1) < 0 || .*$/	line(a, sizeof a, 1);/'
mutant "the key not kept"                 's/	int o = open(HOSTS, O_WRONLY | O_CREAT | O_APPEND, 0644);/	int o = open("\/ram\/in", O_WRONLY | O_APPEND);/'
mutant "the kind it had not asked for"    's/S.known = k .*$/S.known = "rsa-sha2-256";/'
mutant "the password shown"               's/if (tty \&\& !echo) { u = t;/if (0) { u = t;/'
mutant "~. anywhere"                      's/pty \&\& nl \&\& c == /pty \&\& c == /'
mutant "no raw terminal"                  's/	if (pty) raw(1);/	(void)raw;/'
mutant "a new size not told"              's/if (pty \&\& tcgetwinsize/if (0 \&\& tcgetwinsize/'
mutant "stderr among stdout: lost"        's/if (err \&\& !pty) { out_flush(); write(2, p, n); }/if (err) (void)0;/'
mutant "the end of the input not told"    's/if (ssh_eof(\&S)) failed();/(void)0;/'
mutant "the code not given"               's/	bye(S.code);/	bye(0);/'
[ $n = 0 ] || echo "o70ssh: $n mutations caught"
