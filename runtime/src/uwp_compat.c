/*
 * uwp_compat.c - Phase 1 UWP / WinRT import shims and diagnostic stubs.
 */
#include "w64.h"
#include <errno.h>

/* ---- Memory ---- */
static void uwp_VirtualAllocFromApp_(CPU *c)
{
    static w64_fn va_fn;
    if (!va_fn) va_fn = w64_find("KERNEL32.dll", "VirtualAlloc");
    if (va_fn) { va_fn(c); return; }
    RET(0);
}

/* ---- AMD AGS UWP (match re2_compat.c: 4 = AGS_NO_AMD_DRIVER_INSTALLED) ---- */
static void uwp_ags_init_(CPU *c)   { RET(4); }
static void uwp_ags_deinit_(CPU *c) { RET(0); }
static void uwp_ags_fail_(CPU *c)   { RET(1); }

/* ---- ETW eventing no-ops (ERROR_SUCCESS = 0) ---- */
static void uwp_ret0_(CPU *c)       { RET(0); }

/* ---- Missing UCRT _s wide integer converters ---- */
static int fmt_u64_w16(uint64_t v, int neg, uint16_t *buf, size_t cap, int radix)
{
    if (!buf || cap == 0 || radix < 2 || radix > 36) return EINVAL;
    char tmp[70];
    size_t n = 0;
    do {
        unsigned d = (unsigned)(v % (uint64_t)radix);
        tmp[n++] = (char)(d < 10 ? ('0' + d) : ('a' + (d - 10)));
        v /= (uint64_t)radix;
    } while (v);
    if (neg) tmp[n++] = '-';
    if (n + 1 > cap) { buf[0] = 0; return ERANGE; }
    for (size_t i = 0; i < n; i++) buf[i] = (uint16_t)(unsigned char)tmp[n - 1 - i];
    buf[n] = 0;
    return 0;
}

static void uwp_i64tow_s_(CPU *c)
{
    int64_t v = (int64_t)A(0);
    int radix = AI(3);
    int neg = (radix == 10 && v < 0);
    uint64_t uv = neg ? (uint64_t)(-(v + 1)) + 1ull : (uint64_t)v;
    RET((uint32_t)fmt_u64_w16(uv, neg, (uint16_t *)AP(1), (size_t)A(2), radix));
}

static void uwp_ui64tow_s_(CPU *c)
{
    RET((uint32_t)fmt_u64_w16(A(0), 0, (uint16_t *)AP(1), (size_t)A(2), AI(3)));
}

static void uwp_itow_s_(CPU *c)
{
    int32_t v = AI(0);
    int radix = AI(3);
    int neg = (radix == 10 && v < 0);
    uint64_t uv = neg ? (uint64_t)(-(int64_t)v) : (uint64_t)(uint32_t)v;
    RET((uint32_t)fmt_u64_w16(uv, neg, (uint16_t *)AP(1), (size_t)A(2), radix));
}

/* ---- COM / Media Foundation logging stubs ---- */
static void uwp_CoCreateInstanceFromApp_(CPU *c)
{
    const uint8_t *g = (const uint8_t *)AP(0);
    if (g) {
        uint32_t d1; uint16_t d2, d3;
        memcpy(&d1, g, 4); memcpy(&d2, g + 4, 2); memcpy(&d3, g + 6, 2);
        w64_log("[uwp] CoCreateInstanceFromApp CLSID {%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x} -> E_NOINTERFACE",
                d1, d2, d3, g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15]);
    }
    RET(0x80004002u); /* E_NOINTERFACE */
}

static void uwp_MFCreateMFByteStreamOnStreamEx_(CPU *c)
{
    w64_log("[uwp] MFCreateMFByteStreamOnStreamEx -> E_NOTIMPL");
    RET(0x80004001u); /* E_NOTIMPL */
}

static const w64_export_t uwp_compat_exports[] = {
    { "api-ms-win-core-memory-l1-1-4.dll", "VirtualAllocFromApp", uwp_VirtualAllocFromApp_ },
    { "KERNEL32.dll",                      "VirtualAllocFromApp", uwp_VirtualAllocFromApp_ },

    { "amd_ags_uwp_x64.dll", "agsInit",                               uwp_ags_init_ },
    { "amd_ags_uwp_x64.dll", "agsInitialize",                         uwp_ags_init_ },
    { "amd_ags_uwp_x64.dll", "agsDeInit",                             uwp_ags_deinit_ },
    { "amd_ags_uwp_x64.dll", "agsDeInitialize",                       uwp_ags_deinit_ },
    { "amd_ags_uwp_x64.dll", "agsSetDisplayMode",                     uwp_ags_fail_ },
    { "amd_ags_uwp_x64.dll", "agsDriverExtensionsDX11_CreateDevice",  uwp_ags_fail_ },
    { "amd_ags_uwp_x64.dll", "agsDriverExtensionsDX11_DestroyDevice", uwp_ags_fail_ },
    { "amd_ags_uwp_x64.dll", "agsDriverExtensionsDX11_Init",          uwp_ags_fail_ },
    { "amd_ags_uwp_x64.dll", "agsDriverExtensionsDX11_DeInit",        uwp_ags_deinit_ },

    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventRegister",          uwp_ret0_ },
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventUnregister",        uwp_ret0_ },
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventWrite",             uwp_ret0_ },
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventWriteTransfer",     uwp_ret0_ },
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventWriteEx",           uwp_ret0_ },
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventSetInformation",    uwp_ret0_ },
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventActivityIdControl", uwp_ret0_ },

    { "api-ms-win-crt-convert-l1-1-0.dll", "_i64tow_s",  uwp_i64tow_s_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_ui64tow_s", uwp_ui64tow_s_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_itow_s",    uwp_itow_s_ },

    { "api-ms-win-core-com-l1-1-1.dll", "CoCreateInstanceFromApp",        uwp_CoCreateInstanceFromApp_ },
    { "MFPlat.DLL",                     "MFCreateMFByteStreamOnStreamEx", uwp_MFCreateMFByteStreamOnStreamEx_ },
    { 0 }
};

__attribute__((constructor(105))) static void uwp_compat_init(void) { w64_register(uwp_compat_exports); }
