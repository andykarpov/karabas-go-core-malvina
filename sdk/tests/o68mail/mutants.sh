# О68: broken sources of mailcore.c (core.sh must fail) and mail.c (the emulator's mode must fail); sourced by run.sh
cmutant "a character cut between two words"      's/if (n && strcasecmp(c2, cs)) {/if (n) {/'
cmutant "a header not unfolded"                  "s/if (z + 1 >= e || (z\\[1\\] != ' ' && z\\[1\\] != '\\\\t')) break;/break;/"
cmutant "the date's zone the wrong way"          "s/(\\*p == '-' ? -1 : 1)/(*p == '-' ? 1 : -1)/"
cmutant "a literal's bytes as a line"            's/if (v > LINE_MAX) return MC_EMEM;/break;/'
cmutant "a soft end of a line kept"              "s/if (b\\[i\\] == '\\\\n') { d->n = 0; continue; }/if (b[i] == '\\\\n') { d->n = 0; o[k++] = b[i]; continue; }/"
cmutant "a file as the letter's text"            's/if (p == &over || p->attach) return 0;/if (p == \&over) return 0;/'
cmutant "gone: the numbers below stay"           's/if (n < m->first) m->first--;//'
cmutant "new letters not asked for"              's/return heads(m, a, m->exists);/return 0;/'
cmutant "no UIDPLUS: all marked ones expunged"   's/return m->caps & MC_UIDPLUS ? \(.*\) : 0;/return m->caps \& MC_UIDPLUS ? \1 : run(m, cmd(m, "EXPUNGE"));/'
cmutant "a quote in the password not escaped"    "s/if (\\*s == '\"' || \\*s == '\\\\\\\\') o\\[n++\\] = '\\\\\\\\';//"
mutant "the unread stay bold"                    's/if (N.j.on && (r = im_flag/if (0 \&\& (r = im_flag/' ok
mutant "a lost connection: not again"            's/if (r != MC_ENET || !old || again || N.j.kind == J_SEND) break;/break;/' drop
mutant "the answer to From, not Reply-To"        's/mc_header(v->hd, hn, "Reply-To", raw, sizeof raw) <= 0 && //' ok
mutant "no copy of the letter sent"              's/if (!r && N.j.to\[0\]) {/if (0) {/' ok
mutant "the trash: not asked"                    's/if (t >= 0 && t != cur) { trash_go(0); return; }/{ trash_go(t < 0 || t == cur); return; }/' ok
mutant "sent or not: told as not sent"           's/code == MC_EMAYBE ? T(153, "Send") : T(165/code == -99 ? T(153, "Send") : T(165/' lost
mutant "a refused password: no dialog"           's/if (code == MC_EAUTH && j.kind != J_SEND) account_open();//' login
mutant "the service not by the address"          's/da.sv = k; mv_ui_set(du, d_sv, k); }/(void)0; }/' login
mutant "the attached file forgotten"             's/O.nf = ncf;/O.nf = 0;/' login
mutant "the ZiFi32 told as no network"           's/ ? E_ZIFI : E_DOWN;/ ? E_DOWN : E_DOWN;/' zifi
mutant "a link's address not shown"              's/hover = k;$/hover = -1;/' ok
mutant "a password not remembered: remembered"   's/if (ac.addr\[0\] && !ac.pass\[0\]) ac.keep = 0;//' ask
mutant "a password to a service nobody chose"    "s/if (!d_picked && da.sv != OTHER/if (0 \\&\\& da.sv != OTHER/" login
mutant "STARTTLS as TLS at once"                 's/N.ac.sport, !start)/N.ac.sport, 1)/' drop
mutant "the files opened stay in /ram"           's/while (nopened) mv_unlink(opened\[--nopened\]);//' ok
