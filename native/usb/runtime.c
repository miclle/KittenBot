#include <string.h>

void *memcpy(void *dest, const void *src, size_t n) {
    unsigned char *out = dest;
    const unsigned char *in = src;
    while (n--) *out++ = *in++;
    return dest;
}

void *memset(void *dest, int value, size_t n) {
    unsigned char *out = dest;
    while (n--) *out++ = value;
    return dest;
}

size_t strlen(const char *s) {
    const char *end = s;
    while (*end) end++;
    return end - s;
}
