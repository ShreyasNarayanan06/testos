#pragma once
#include <stddef.h>
#include <stdint.h>

size_t strlen(const char *str);
int str_cmp(const char *str1, const char *str2);
char *strcpy(char *dest, const char *src);
void *memset(void *dest, int c, size_t n);
void *memcpy(void *dest, const void *src, size_t n);
