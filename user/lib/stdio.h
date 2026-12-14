#ifndef STDIO_H
#define STDIO_H

#include "stddef.h"
#include "syscall.h"

#define EOF -1
#define STDIN 0
#define STDOUT 1
#define STDERR 2

typedef struct
{
    int fd;
    int eof;
    int pushback; // single-char pushback buffer, -1 when empty
} FILE;

extern FILE __stdin_file;
extern FILE __stdout_file;
extern FILE __stderr_file;
#define stdin (&__stdin_file)
#define stdout (&__stdout_file)
#define stderr (&__stderr_file)

void putchar(char c);
void putstr(const char* s);
void putint(int n);

int getchar();
int getline(char* buf, int max_len);

FILE* fopen(const char* path, const char* mode);
int fclose(FILE* f);
size_t fread(void* ptr, size_t size, size_t nmemb, FILE* f);
size_t fwrite(const void* ptr, size_t size, size_t nmemb, FILE* f);
int fseek(FILE* f, long offset, int whence);
long ftell(FILE* f);
int feof(FILE* f);
char* fgets(char* s, int n, FILE* f);
int fputs(const char* s, FILE* f);
int fputc(int c, FILE* f);
int fgetc(FILE* f);
int ungetc(int c, FILE* f);
int fflush(FILE* f);
int remove(const char* path);
int rename(const char* oldpath, const char* newpath);
int fileno(FILE* f);
int printf(const char* fmt, ...);
int fprintf(FILE* f, const char* fmt, ...);
int sprintf(char* out, const char* fmt, ...);
int snprintf(char* out, size_t size, const char* fmt, ...);
int vfprintf(FILE* f, const char* fmt, __builtin_va_list args);
int puts(const char* s);
int vsnprintf(char* out, size_t size, const char* fmt, __builtin_va_list args);
int sscanf(const char* str, const char* fmt, ...);
int fscanf(FILE* f, const char* fmt, ...);

#endif
