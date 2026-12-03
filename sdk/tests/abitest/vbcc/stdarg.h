#ifndef _STDARG_H
#define _STDARG_H
typedef char *va_list;
typedef char *__gnuc_va_list;
#define va_start(ap,last) ((ap)=(char*)&(last)+((sizeof(last)+3)&~3))
#define va_arg(ap,t) (*(t*)((ap)+=((sizeof(t)+3)&~3), (ap)-(sizeof(t)<4?sizeof(t):((sizeof(t)+3)&~3))))
#define va_end(ap) ((void)0)
#define va_copy(d,s) ((d)=(s))
#endif
