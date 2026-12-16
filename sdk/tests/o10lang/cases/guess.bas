#!/disk/System/Bin/basic
' O10 sketch 1: the console. Guess the number (the terminal, no windows).
' No line numbers; keywords in any case; ' and REM start a comment.

RANDOMIZE 7                    ' in the test: the same numbers each time (the sketch: RANDOMIZE TIMER)
secret = INT(RND * 100) + 1
tries = 0

PRINT "I'm thinking of a number from 1 to 100."
DO
  INPUT "Your guess: ", guess
  tries = tries + 1
  SELECT CASE guess
    CASE IS < secret: PRINT "Higher."
    CASE IS > secret: PRINT "Lower."
    CASE ELSE
      PRINT "You got it in "; tries; " "; Plural(tries, "try", "tries"); "!"
      EXIT DO
  END SELECT
LOOP

' functions and subroutines: their own names inside are local
FUNCTION Plural(n, one$, many$)
  IF n = 1 THEN RETURN one$
  RETURN many$
END FUNCTION
