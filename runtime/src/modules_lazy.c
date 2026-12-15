/*
 * modules_lazy.c - Clean-room module layout table for RE Engine (2019) Lazy JIT builds.
 * Loads re2.exe from the user's PC copy at runtime.
 */
#ifdef W64_LAZY_JIT
#include "w64_gen.h"

static const uint32_t k_zero_disp = 0;

const w64_modspec_t w64_modspecs[] = {
    { "re7",              "re7.exe",              0x140000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "vcruntime140_app", "vcruntime140_app.dll", 0x180000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "msvcp140_app",     "msvcp140_app.dll",     0x181000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "concrt140_app",    "concrt140_app.dll",    0x182000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "vccorlib140_app",  "vccorlib140_app.dll",  0x183000000ull, NULL, &k_zero_disp, NULL, 0 },
};

const int w64_nmodspecs = (int)(sizeof(w64_modspecs) / sizeof(w64_modspecs[0]));
#endif /* W64_LAZY_JIT */
