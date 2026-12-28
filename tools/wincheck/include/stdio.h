#pragma once
#include <corecrt.h>
typedef struct _iobuf { void *_Placeholder; } FILE;
FILE *__acrt_iob_func(unsigned);
#define stdin (__acrt_iob_func(0))
#define stdout (__acrt_iob_func(1))
#define stderr (__acrt_iob_func(2))
typedef __int64 fpos_t;
#define EOF (-1)
#define SEEK_CUR 1
#define SEEK_END 2
#define SEEK_SET 0
#define _IOFBF 0
#define _IOLBF 0x40
#define _IONBF 4
#define BUFSIZ 512
#define FILENAME_MAX 260
#define TMP_MAX 0x7fffffff
#define L_tmpnam 260
int printf(const char *, ...); int fprintf(FILE *, const char *, ...); int sprintf(char *, const char *, ...); int snprintf(char *, size_t, const char *, ...);
int vprintf(const char *, va_list); int vfprintf(FILE *, const char *, va_list); int vsprintf(char *, const char *, va_list); int vsnprintf(char *, size_t, const char *, va_list);
int scanf(const char *, ...); int fscanf(FILE *, const char *, ...); int sscanf(const char *, const char *, ...); int vsscanf(const char *, const char *, va_list);
FILE *fopen(const char *, const char *); errno_t fopen_s(FILE **, const char *, const char *); FILE *freopen(const char *, const char *, FILE *); FILE *_wfopen(const wchar_t *, const wchar_t *);
int fclose(FILE *); int fflush(FILE *); size_t fread(void *, size_t, size_t, FILE *); size_t fwrite(const void *, size_t, size_t, FILE *);
int fseek(FILE *, long, int); long ftell(FILE *); int _fseeki64(FILE *, __int64, int); __int64 _ftelli64(FILE *); void rewind(FILE *); int fgetpos(FILE *, fpos_t *); int fsetpos(FILE *, const fpos_t *);
int fgetc(FILE *); int getc(FILE *); int getchar(void); int ungetc(int, FILE *); char *fgets(char *, int, FILE *); int fputc(int, FILE *); int putc(int, FILE *); int putchar(int); int fputs(const char *, FILE *); int puts(const char *);
int feof(FILE *); int ferror(FILE *); void clearerr(FILE *); void perror(const char *); int remove(const char *); int rename(const char *, const char *); FILE *tmpfile(void); char *tmpnam(char *);
void setbuf(FILE *, char *); int setvbuf(FILE *, char *, int, size_t); int _fileno(FILE *); int fileno(FILE *); FILE *_fdopen(int, const char *); FILE *fdopen(int, const char *); FILE *_popen(const char *, const char *); int _pclose(FILE *); int _fcloseall(void);
int _scprintf(const char *, ...); int _vscprintf(const char *, va_list); FILE *_fsopen(const char *, const char *, int);
