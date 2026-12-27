# О64 o64mesh: the broken sources (sourced by run.sh)
cmutant "a broken frame skipped whole"      's/ms, \&ev)) { at += 2; m->bad++; continue; }/ms, \&ev)) { at += l + 4; m->bad++; continue; }/'
cmutant "an unfinished frame waited for"    's/if (m->have \&\& ms - m->t_in >= PART_MS)/if (0)/'
cmutant "a field past the end"              's/if (k > room) { b->bad = 1; return 0; }//'
cmutant "another node: the old ones stay"   's/if (my != m->my) {/if (0) {/; s/if (d) return d;/if (d) return d; if (m->my) return 0;/'
cmutant "the wrong answer ends the settings" 's/b.v == m->nonce \&\& m->my/m->my == 0/'
cmutant "a channel failed when not passed on" 's/!priv \&\& err == MC_E_NOACK/0/'
cmutant "delivered by a neighbours word" 's/priv \&\& k->from == g->key ? MC_DONE/priv ? MC_AIR/'
cmutant "a message told twice"              's/if (g->id == k->id \&\& g->from == k->from \&\& (k->sealed || g->state != MC_SEALED)) return;//'
cmutant "a sealed one, then open: taken as told"  's/ \&\& (k->sealed || g->state != MC_SEALED)) return;/) return;/'
cmutant "others private messages"      's/(k->to != MC_ALL \&\& k->to != m->my) ||//'
cmutant "unread in the open talk"           's/key != m->open \&\& t->unread/t->unread/'
cmutant "the nodes clock taken as ours" 's/m->skew = (int32_t)(now - k.time)/m->skew = 0/'
cmutant "minus lost"                        's/return v >> 31 ? -(int)m : (int)m;/return (int)m;/'
cmutant "letters not looked at"             's/if (i != l || !l)/if (!l)/'
cmutant "no sign of life"                   's/ms - m->t_in >= BEAT_MS/0/'
cmutant "a dead node not noticed"           's/ms - m->t_out >= ANSWER_MS/0/'
cmutant "the settings asked for in the middle" 's/? m->t_in : m->t_ask;/? m->t_ask : m->t_ask;/'
cmutant "a long message: a short length"    's/pn > 127 ? f : f + 1/f + 1/'
cmutant "no end of waiting"                 's/>= WAIT_S/>= 100000/'
cmutant "we fall out of the table"          's/m->node\[i\].num != m->my \&\& //'
cmutant "a new start not heard"             's/if (take \&\& b.v) { mc_ask/if (0) { mc_ask/'
cmutant "the sealed ones not counted"       's/m->sealed++;//'
# the window
mutant "the port not tried again" 's/if (P.fd < 0 \&\& P.fd != MV_ENODEV \&\& ms/if (0 \&\& ms/; s/^\tport_open();$/\t(void)0;/'
mutant "the talk shown last not kept" 's/^\tcfg_write();$/\t(void)0;/'
mutant "no unread badge" 's/int sel = key == cur, unread = k ? M->talk\[k - 1\].unread : 0;/int sel = key == cur, unread = 0;/'
mutant "a double sending of a refused one's note" 's/if (!said) {/if (0) {/'
mutant "a lost node not said" 's/was == MC_READY \&\& M->ntalks/0/'
mutant "the counter of the field stands" 's/^\tdraw_count();$/\t(void)0;/'
mutant "the history not written" 's/^\tif (ev \& (MC_EV_MSG | MC_EV_STATE)) hist_put(0, 0);$/\t(void)0;/'
mutant "the history not read" 's/while ((k = mv_read(fd, b, sizeof b)) > 0) {/while ((k = 0)) {/'
mutant "a closed talk not kept closed" 's/{ hist_put(cur, 0); mc_close/{ mc_close/'
mutant "the date of another day not shown" 's|if (s / 86400 != d / 86400) {|if (0) {|'
cmutant "the history: a state for a wrong message"  's/if (g->from != v\[0\] || g->id != v\[1\]/if (0/'
cmutant "the history: SNR's sign lost"              's/g->snr = (int16_t)snr;/g->snr = (int16_t)(snr < 0 ? -snr : snr);/'
cmutant "another node: the old messages stay"       's/^\tm->first = m->nmsgs = 0;$//'
# О66: the node's name
cmutant "a new name: the flags lost"                "s/if (m->mine \& 2) {/if (0) {/"
cmutant "a new name: the licence lost"              "s/if (m->mine \& 1) {/if (0) {/"
cmutant "a new name: the flags of anybody"          "s/if (d \&\& n == m->my) m->mine/if (d) m->mine/"
cmutant "a new name: the node asked while it restarts" "s/^\tif (m->restart) {\$/\tif (0) {/"
cmutant "a short name of 5 bytes"                   "s/|| k > MC_SNAME) return 0/) return 0/"
mutant "a name too long taken" 's/^\tmv_ui_enable(du, d_ok, ok);$/\t(void)0;/; s/if (!l || l > (k ? MC_SNAME : MC_NAME)) {/if (!l) {/'
mutant "a restart told as a lost node" 's/^\t\twas_link = MC_NONE;  .*$//'
mutant "a name not kept: not said" 's/^\t\trenamed();$//'
mutant "the same name sent" 's/if (new\[0\] || new\[1\]) {/new[0] = 1; if (1) {/'
mutant "the spaces around a name sent" "s/^\twhile (\*b == ' ') b++;\$//"
