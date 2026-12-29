/* Exercise the exact freestanding implementation under private test names.
   Leave the host C library, sanitizer and coverage runtimes alone. */
#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void) {
    uint64_t storage[4], source[4];
    unsigned char *a = (unsigned char *)storage, *b = (unsigned char *)source;
    for (size_t i = 0; i < sizeof source; ++i) b[i] = (unsigned char)(239 + i);
    for (size_t n = 0; n <= sizeof storage - 2; ++n) {
        assert(memset(a, -2, sizeof storage) == a);
        assert(memcpy(a + 1, b + 1, n) == a + 1);
        assert(a[0] == 254 && a[n + 1] == 254 && !memcmp(a + 1, b + 1, n));
        for (size_t i = 0; i < n; ++i) assert(a[i + 1] == b[i + 1]);
        assert(memset(a + 1, 257, n) == a + 1);
        for (size_t i = 0; i < n; ++i) assert(a[i + 1] == 1);
        assert(a[0] == 254 && a[n + 1] == 254);
    }
    assert(memcmp("\377", "\001", 1) > 0 && memcmp("ab", "ac", 2) < 0);
    assert(!strcmp("", "") && !strcmp("1234", "1234"));
    assert(strcmp("1", "12") < 0 && strcmp("12", "11") > 0 && strcmp("\377", "z") > 0);
    __aeabi_memcpy8(a, b, sizeof storage);
    assert(!memcmp(a, b, sizeof storage));
    __aeabi_memclr8(a, sizeof storage - 1);
    for (size_t i = 0; i < sizeof storage - 1; ++i) assert(a[i] == 0);
    assert(a[sizeof storage - 1] == b[sizeof storage - 1]);
    return 0;
}
