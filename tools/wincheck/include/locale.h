#pragma once
#define LC_ALL 0
#define LC_CTYPE 2
#define LC_NUMERIC 4
struct lconv { char *decimal_point, *thousands_sep; }; char *setlocale(int, const char *); struct lconv *localeconv(void);
