' О10.1 o10lang: END с кодом выхода; END не ловится TRY
PRINT "старт"
TRY
  Stop
CATCH
  PRINT "поймано END — так нельзя"
END TRY
PRINT "не печатается"
SUB Stop
  PRINT "стоп"
  END 3
END SUB
