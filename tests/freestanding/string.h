/* C library subset supplied by src/f15_bytes.c for this standalone target.
   Use only on the freestanding include path, alongside compiler headers. */
#ifndef F15_FREESTANDING_STRING_H
#define F15_FREESTANDING_STRING_H
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif
void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);
int memcmp(const void *, const void *, size_t);
int strcmp(const char *, const char *);
void __aeabi_memcpy8(void *, const void *, size_t);
void __aeabi_memclr8(void *, size_t);
#ifdef __cplusplus
}
#endif
#endif
