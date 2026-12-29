/* Only linked inside the freestanding library. Keep these byte operations
   independent of host headers, allocation, alignment and compiler runtimes. */
#include <string.h>

void *memcpy(void *dest, const void *source, size_t count) {
    unsigned char *out = dest;
    const unsigned char *in = source;
    for (size_t i = 0; i < count; ++i) out[i] = in[i];
    return dest;
}

void *memset(void *dest, int value, size_t count) {
    unsigned char *out = dest;
    for (size_t i = 0; i < count; ++i) out[i] = (unsigned char)value;
    return dest;
}

int memcmp(const void *left, const void *right, size_t count) {
    const unsigned char *a = left, *b = right;
    for (size_t i = 0; i < count; ++i) {
        if (a[i] != b[i]) return a[i] - b[i];
    }
    return 0;
}

int strcmp(const char *left, const char *right) {
    while (*left && *left == *right) {
        ++left;
        ++right;
    }
    return (unsigned char)*left - (unsigned char)*right;
}

/* The Arm compiler emits aligned copies and zero fills for C structures.
   The underlying routines accept arbitrary byte lengths and alignments. */
void __aeabi_memcpy8(void *dest, const void *source, size_t count) {
    memcpy(dest, source, count);
}

void __aeabi_memclr8(void *dest, size_t count) {
    memset(dest, 0, count);
}
