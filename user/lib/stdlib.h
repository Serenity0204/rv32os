#ifndef STDLIB_H
#define STDLIB_H

unsigned int strlen(const char* str);

void* malloc(int size);
void* calloc(int count, int size);
void* realloc(void* ptr, int size);
void free(void*);
int abs(int x);
int atoi(const char* str);
char* getenv(const char* name);
void abort();
int system(const char* cmd);
double atof(const char* str);

#endif