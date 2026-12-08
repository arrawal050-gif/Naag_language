#include <stdint.h>
#include <string.h>

#ifdef _WIN32
#define NAAG_EXPORT __declspec(dllexport)
#else
#define NAAG_EXPORT __attribute__((visibility("default")))
#endif

static int32_t g_last_void_val = 0;

NAAG_EXPORT int32_t naag_add_i32(int32_t a, int32_t b) {
    return a + b;
}

NAAG_EXPORT double naag_mul_f64(double a, double b) {
    return a * b;
}

NAAG_EXPORT int32_t naag_str_len(const char* s) {
    return s ? (int32_t)strlen(s) : -1;
}

NAAG_EXPORT const char* naag_echo_str(const char* s) {
    return s ? s : "";
}

NAAG_EXPORT int naag_invert_bool(int b) {
    return b ? 0 : 1;
}

NAAG_EXPORT void naag_set_val(int32_t v) {
    g_last_void_val = v;
}

NAAG_EXPORT int32_t naag_get_val(void) {
    return g_last_void_val;
}
