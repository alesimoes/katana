#pragma once
#include <corecrt.h>
typedef long clock_t;
#define CLOCKS_PER_SEC ((clock_t)1000)
#define TIME_UTC 1
time_t time(time_t *); clock_t clock(void); double difftime(time_t, time_t); time_t mktime(struct tm *); time_t _mkgmtime(struct tm *); struct tm *localtime(const time_t *); struct tm *gmtime(const time_t *); errno_t localtime_s(struct tm *, const time_t *); errno_t gmtime_s(struct tm *, const time_t *);
size_t strftime(char *, size_t, const char *, const struct tm *); char *ctime(const time_t *); char *asctime(const struct tm *); int timespec_get(struct timespec *, int); void _tzset(void); void tzset(void); errno_t _get_timezone(long *);
