' О10.4 o10ui: BEEP ждёт; PLAY в фоне: WAV, MIDI, MOD; новый PLAY останавливает прежний; PLAY STOP
t = TICKS: BEEP 880, 300: IF TICKS - t < 290 THEN PRINT "BEEP не ждал: "; TICKS - t
PLAY "a.wav": SLEEP 0.6
PLAY "a.mid": SLEEP 0.5
PLAY "a.mod": SLEEP 0.4
PLAY STOP
SLEEP 0.3
PRINT "конец"
