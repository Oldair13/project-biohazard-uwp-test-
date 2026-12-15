/*
 * uwp_compat.c - Phase 1 & 2 UWP / UCRT / WinRT import shims and diagnostic stubs.
 */
#include "w64.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>

extern FILE *w64_ucrt_fp(uint64_t a);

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

/* ---- Generic return helpers ---- */
static void uwp_ret0_(CPU *c)       { RET(0); }
static void uwp_ret1_(CPU *c)       { RET(1); }
static void uwp_retv_(CPU *c)       { RETV(); }
static void uwp_enotimpl_(CPU *c)   { RET(0x80004001u); /* E_NOTIMPL */ }
static void uwp_enoiface_(CPU *c)   { RET(0x80004002u); /* E_NOINTERFACE */ }

/* ---- C++ EH4 ---- */
static void uwp_CxxFrameHandler4_(CPU *c) { RET(1); /* ExceptionContinueSearch */ }

/* ---- CRT Locale (fixes msvcp140_app DllMain __pctype_func NULL deref) ---- */
static uint16_t g_pctype_buf[257];
static uint16_t *g_pctype = &g_pctype_buf[1];
static int g_pctype_ready;
static pthread_mutex_t g_locale_mu;

static void init_pctype(void)
{
    if (g_pctype_ready) return;
    for (int i = 0; i < 128; i++) {
        uint16_t f = 0;
        if (i >= 'A' && i <= 'Z') f |= 0x0001; /* _UPPER */
        if (i >= 'a' && i <= 'z') f |= 0x0002; /* _LOWER */
        if (i >= '0' && i <= '9') f |= 0x0004; /* _DIGIT */
        if (i == ' ' || (i >= 9 && i <= 13)) f |= 0x0008; /* _SPACE */
        if (ispunct(i)) f |= 0x0010; /* _PUNCT */
        if (i < 0x20 || i == 0x7f) f |= 0x0020; /* _CONTROL */
        if (i == ' ' || i == '\t') f |= 0x0040; /* _BLANK */
        if ((i >= '0' && i <= '9') || (i >= 'A' && i <= 'F') || (i >= 'a' && i <= 'f')) f |= 0x0080; /* _HEX */
        g_pctype[i] = f;
    }
    g_pctype_ready = 1;
}

static void uwp_pctype_func_(CPU *c)
{
    init_pctype();
    RET((uintptr_t)g_pctype);
}

static void uwp_lc_codepage_func_(CPU *c)   { RET(0); }
static void uwp_lc_collate_cp_func_(CPU *c) { RET(0); }
static void uwp_mb_cur_max_func_(CPU *c)    { RET(1); }

static const uint16_t *g_lc_names[6] = { NULL, NULL, NULL, NULL, NULL, NULL };
static void uwp_lc_locale_name_func_(CPU *c) { RET((uintptr_t)g_lc_names); }

static void uwp_lock_locales_(CPU *c)   { pthread_mutex_lock(&g_locale_mu); RETV(); }
static void uwp_unlock_locales_(CPU *c) { pthread_mutex_unlock(&g_locale_mu); RETV(); }

/* Win64 MSVC struct lconv */
typedef struct {
    char *decimal_point;
    char *thousands_sep;
    char *grouping;
    char *int_curr_symbol;
    char *currency_symbol;
    char *mon_decimal_point;
    char *mon_thousands_sep;
    char *mon_grouping;
    char *positive_sign;
    char *negative_sign;
    char int_frac_digits;
    char frac_digits;
    char p_cs_precedes;
    char p_sep_by_space;
    char n_cs_precedes;
    char n_sep_by_space;
    char p_sign_posn;
    char n_sign_posn;
    uint16_t *_W_decimal_point;
    uint16_t *_W_thousands_sep;
    uint16_t *_W_int_curr_symbol;
    uint16_t *_W_currency_symbol;
    uint16_t *_W_mon_decimal_point;
    uint16_t *_W_mon_thousands_sep;
    uint16_t *_W_positive_sign;
    uint16_t *_W_negative_sign;
} uwp_lconv_t;

static uint16_t g_wdot[] = { '.', 0 };
static uint16_t g_wempty[] = { 0 };
static uwp_lconv_t g_lconv = {
    ".", "", "", "", "", "", "", "", "", "",
    127, 127, 127, 127, 127, 127, 127, 127,
    g_wdot, g_wempty, g_wempty, g_wempty, g_wempty, g_wempty, g_wempty, g_wempty
};
static void uwp_localeconv_(CPU *c) { RET((uintptr_t)&g_lconv); }

/* ---- CRT String ---- */
static void uwp_wcslen_(CPU *c) { RET(w16len(AW(0))); }

static void uwp_wcsdup_(CPU *c)
{
    const uint16_t *s = AW(0);
    if (!s) RET(0);
    size_t n = w16len(s) + 1;
    uint16_t *d = malloc(n * 2);
    if (d) memcpy(d, s, n * 2);
    RET((uintptr_t)d);
}

static void uwp_wcstok_s_(CPU *c)
{
    uint16_t *s = (uint16_t *)AP(0);
    const uint16_t *delim = AW(1);
    uint64_t ctx_ptr = A(2);
    if (!delim || !ctx_ptr) RET(0);
    if (!s) s = (uint16_t *)(uintptr_t)rd64(ctx_ptr);
    if (!s) RET(0);
    while (*s) {
        int found = 0;
        for (const uint16_t *d = delim; *d; d++) if (*s == *d) { found = 1; break; }
        if (!found) break;
        s++;
    }
    if (!*s) { wr64(ctx_ptr, 0); RET(0); }
    uint16_t *tok = s;
    while (*s) {
        int found = 0;
        for (const uint16_t *d = delim; *d; d++) if (*s == *d) { found = 1; break; }
        if (found) { *s++ = 0; break; }
        s++;
    }
    wr64(ctx_ptr, (uint64_t)(uintptr_t)(*s ? s : NULL));
    RET((uintptr_t)tok);
}

static void uwp_isctype_l_(CPU *c)
{
    int ch = AI(0);
    int mask = AI(1);
    init_pctype();
    RET((ch >= 0 && ch < 256) ? (g_pctype[ch] & (uint16_t)mask) : 0);
}

static void uwp_isupper_(CPU *c) { int ch = AI(0); RET((ch >= 'A' && ch <= 'Z') ? 1 : 0); }
static void uwp_islower_(CPU *c) { int ch = AI(0); RET((ch >= 'a' && ch <= 'z') ? 1 : 0); }

static void uwp_strncnt_(CPU *c)
{
    const char *s = AS(0);
    size_t maxn = (size_t)A(1), n = 0;
    if (s) while (n < maxn && s[n]) n++;
    RET(n);
}

/* ---- CRT Convert ---- */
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

static int fmt_u64_a(uint64_t v, int neg, char *buf, size_t cap, int radix)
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
    for (size_t i = 0; i < n; i++) buf[i] = tmp[n - 1 - i];
    buf[n] = 0;
    return 0;
}

static void uwp_i64tow_s_(CPU *c)
{
    int64_t v = (int64_t)A(0); int radix = AI(3);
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
    int32_t v = AI(0); int radix = AI(3);
    int neg = (radix == 10 && v < 0);
    uint64_t uv = neg ? (uint64_t)(-(int64_t)v) : (uint64_t)(uint32_t)v;
    RET((uint32_t)fmt_u64_w16(uv, neg, (uint16_t *)AP(1), (size_t)A(2), radix));
}

static void uwp_i64toa_s_(CPU *c)
{
    int64_t v = (int64_t)A(0); int radix = AI(3);
    int neg = (radix == 10 && v < 0);
    uint64_t uv = neg ? (uint64_t)(-(v + 1)) + 1ull : (uint64_t)v;
    RET((uint32_t)fmt_u64_a(uv, neg, (char *)AP(1), (size_t)A(2), radix));
}

static void uwp_ui64toa_s_(CPU *c)
{
    RET((uint32_t)fmt_u64_a(A(0), 0, (char *)AP(1), (size_t)A(2), AI(3)));
}

static void uwp_wcstod_l_(CPU *c)
{
    const uint16_t *w = AW(0);
    char *s = w16_to_utf8(w, -1);
    char *end = NULL;
    double r = strtod(s, &end);
    if (A(1)) wr64(A(1), (uint64_t)(uintptr_t)(w + (end ? (size_t)(end - s) : 0)));
    free(s);
    RETD(r);
}

static void uwp_wcstoll_(CPU *c)
{
    const uint16_t *w = AW(0);
    char *s = w16_to_utf8(w, -1);
    char *end = NULL;
    long long r = strtoll(s, &end, AI(2));
    if (A(1)) wr64(A(1), (uint64_t)(uintptr_t)(w + (end ? (size_t)(end - s) : 0)));
    free(s);
    RET((uint64_t)r);
}

static void uwp_wcstoull_(CPU *c)
{
    const uint16_t *w = AW(0);
    char *s = w16_to_utf8(w, -1);
    char *end = NULL;
    unsigned long long r = strtoull(s, &end, AI(2));
    if (A(1)) wr64(A(1), (uint64_t)(uintptr_t)(w + (end ? (size_t)(end - s) : 0)));
    free(s);
    RET((uint64_t)r);
}

static void uwp_strtof_(CPU *c)
{
    const char *s = AS(0);
    char *end = NULL;
    float r = s ? strtof(s, &end) : 0.0f;
    if (A(1)) wr64(A(1), (uint64_t)(uintptr_t)end);
    RETF(r);
}

static void uwp_btowc_(CPU *c)
{
    int ch = AI(0);
    RET((ch >= 0 && ch < 128) ? (uint32_t)ch : 0xFFFFu);
}

static void uwp_mbstowcs_s_(CPU *c)
{
    uint64_t pRet = A(0);
    uint16_t *dst = (uint16_t *)AP(1);
    size_t dst_cap = (size_t)A(2);
    const char *src = AS(3);
    size_t maxc = (size_t)A(4);
    if (!src) { if (pRet) wr64(pRet, 0); RET(EINVAL); }
    int needed = utf8_to_w16(src, NULL, 0);
    if (!dst && dst_cap == 0) { if (pRet) wr64(pRet, (uint64_t)needed); RET(0); }
    size_t lim = dst_cap;
    if (maxc != (size_t)-1 && maxc + 1 < lim) lim = maxc + 1;
    int wrote = utf8_to_w16(src, dst, (int)lim);
    if ((size_t)wrote > lim && lim > 0) dst[lim - 1] = 0;
    if (pRet) wr64(pRet, (uint64_t)((size_t)wrote < lim ? (size_t)wrote : lim));
    RET(0);
}

/* ---- CRT Stdio ---- */
static void uwp_get_stream_buffer_pointers_(CPU *c)
{
    if (A(1)) wr64(A(1), 0);
    if (A(2)) wr64(A(2), 0);
    if (A(3)) wr64(A(3), 0);
    RET(0);
}

static void uwp_fgetpos_(CPU *c)
{
    FILE *f = w64_ucrt_fp(A(0));
    if (!f || !A(1)) RET(-1);
    off_t pos = ftello(f);
    if (pos < 0) RET(-1);
    wr64(A(1), (uint64_t)pos);
    RET(0);
}

static void uwp_fsetpos_(CPU *c)
{
    FILE *f = w64_ucrt_fp(A(0));
    if (!f || !A(1)) RET(-1);
    RET((uint32_t)fseeko(f, (off_t)(int64_t)rd64(A(1)), SEEK_SET));
}

static void uwp_fgetwc_(CPU *c)
{
    FILE *f = w64_ucrt_fp(A(0));
    if (!f) RET(0xFFFFu);
    int ch = fgetc(f);
    RET(ch == EOF ? 0xFFFFu : (uint32_t)(ch & 0xFF));
}

static void uwp_fputwc_(CPU *c)
{
    uint16_t ch = (uint16_t)AU(0);
    FILE *f = w64_ucrt_fp(A(1));
    if (!f) RET(0xFFFFu);
    int r = fputc(ch & 0xFF, f);
    RET(r == EOF ? 0xFFFFu : (uint32_t)ch);
}

static void uwp_ungetwc_(CPU *c)
{
    uint16_t ch = (uint16_t)AU(0);
    FILE *f = w64_ucrt_fp(A(1));
    if (!f || ch == 0xFFFFu) RET(0xFFFFu);
    int r = ungetc(ch & 0xFF, f);
    RET(r == EOF ? 0xFFFFu : (uint32_t)ch);
}

static FILE *open_mode_clean(const char *path, const char *mode)
{
    char hm[16]; int j = 0;
    for (int i = 0; mode && mode[i] && j < 12; i++)
        if (mode[i] == 'r' || mode[i] == 'w' || mode[i] == 'a' || mode[i] == '+' || mode[i] == 'b')
            hm[j++] = mode[i];
    hm[j] = 0;
    return fopen(path, hm[0] ? hm : "rb");
}

static void uwp_fsopen_(CPU *c)
{
    char p[1024];
    w64_host_path(AS(0), p, sizeof p);
    RET((uintptr_t)open_mode_clean(p, AS(1)));
}

static void uwp_wfsopen_(CPU *c)
{
    char *u = w16_to_utf8(AW(0), -1);
    char *m = w16_to_utf8(AW(1), -1);
    char p[1024];
    w64_host_path(u, p, sizeof p);
    FILE *f = open_mode_clean(p, m);
    free(u); free(m);
    RET((uintptr_t)f);
}

/* ---- CRT Runtime & Heap ---- */
static void uwp_beginthreadex_(CPU *c)
{
    static w64_fn ct_fn;
    if (!ct_fn) ct_fn = w64_find("KERNEL32.dll", "CreateThread");
    if (ct_fn) { ct_fn(c); return; }
    RET(0);
}

static void uwp_endthreadex_(CPU *c)
{
    static w64_fn et_fn;
    if (!et_fn) et_fn = w64_find("KERNEL32.dll", "ExitThread");
    if (et_fn) { et_fn(c); return; }
    RETV();
}

static int g_uwp_argc = 1;
static uint16_t g_uwp_argv0[] = { 'r', 'e', '7', '.', 'e', 'x', 'e', 0 };
static uint16_t *g_uwp_wargv_arr[2] = { g_uwp_argv0, NULL };
static uint16_t **g_uwp_wargv_ptr = g_uwp_wargv_arr;
static void uwp_p_argc_(CPU *c)  { RET((uintptr_t)&g_uwp_argc); }
static void uwp_p_wargv_(CPU *c) { RET((uintptr_t)&g_uwp_wargv_ptr); }

static void uwp_aligned_offset_malloc_(CPU *c)
{
    size_t sz = (size_t)A(0);
    size_t al = (size_t)A(1);
    if (al < sizeof(void *)) al = sizeof(void *);
    if (sz == 0) sz = 1;
    void *p = NULL;
    if (posix_memalign(&p, al, sz) != 0) p = malloc(sz);
    RET((uintptr_t)p);
}

/* ---- CRT Filesystem ---- */
static void uwp_wremove_(CPU *c)
{
    char *u = w16_to_utf8(AW(0), -1); char p[1024];
    w64_host_path(u, p, sizeof p); free(u);
    RET((uint32_t)unlink(p));
}

static void uwp_wrmdir_(CPU *c)
{
    char *u = w16_to_utf8(AW(0), -1); char p[1024];
    w64_host_path(u, p, sizeof p); free(u);
    RET((uint32_t)rmdir(p));
}

static void uwp_wrename_(CPU *c)
{
    char *u1 = w16_to_utf8(AW(0), -1), *u2 = w16_to_utf8(AW(1), -1);
    char p1[1024], p2[1024];
    w64_host_path(u1, p1, sizeof p1); w64_host_path(u2, p2, sizeof p2);
    free(u1); free(u2);
    RET((uint32_t)rename(p1, p2));
}

/* ---- CRT Time ---- */
static const char k_days[] = ":Sun:Sunday:Mon:Monday:Tue:Tuesday:Wed:Wednesday:Thu:Thursday:Fri:Friday:Sat:Saturday";
static const char k_months[] = ":Jan:January:Feb:February:Mar:March:Apr:April:May:May:Jun:June:Jul:July:Aug:August:Sep:September:Oct:October:Nov:November:Dec:December";
static void uwp_Getdays_(CPU *c)     { RET((uintptr_t)strdup(k_days)); }
static void uwp_Getmonths_(CPU *c)   { RET((uintptr_t)strdup(k_months)); }
static void uwp_Gettnames_(CPU *c)   { RET((uintptr_t)calloc(1, 64)); }
static void uwp_W_Getdays_(CPU *c)   { RET((uintptr_t)utf8_to_w16_dup(k_days)); }
static void uwp_W_Getmonths_(CPU *c) { RET((uintptr_t)utf8_to_w16_dup(k_months)); }
static void uwp_W_Gettnames_(CPU *c) { RET((uintptr_t)calloc(1, 64)); }

static void uwp_Strftime_(CPU *c)
{
    char *buf = (char *)AP(0);
    size_t maxsz = (size_t)A(1);
    const char *fmt = AS(2);
    const struct tm *tm_p = (const struct tm *)AP(3);
    RET(buf && fmt && tm_p ? strftime(buf, maxsz, fmt, tm_p) : 0);
}

static void uwp_Wcsftime_(CPU *c)
{
    uint16_t *buf = (uint16_t *)AP(0);
    size_t maxsz = (size_t)A(1);
    char *fmt = w16_to_utf8(AW(2), -1);
    const struct tm *tm_p = (const struct tm *)AP(3);
    char tmp[256];
    size_t n = (fmt && tm_p) ? strftime(tmp, sizeof tmp, fmt, tm_p) : 0;
    free(fmt);
    if (buf && maxsz > 0) {
        int w = utf8_to_w16(n ? tmp : "", buf, (int)maxsz);
        RET((size_t)(w > 0 ? w - 1 : 0));
    }
    RET(0);
}

/* ---- CRT Math & Utility ---- */
static void uwp_ldclass_(CPU *c)
{
    double x = AD(0);
    if (isnan(x)) RET(2);      /* FP_NAN */
    if (isinf(x)) RET(1);      /* FP_INFINITE */
    if (x == 0.0) RET(0);      /* FP_ZERO */
    RET(-1);                   /* FP_NORMAL */
}

static void uwp_copysign_(CPU *c) { RETD(copysign(AD(0), AD(1))); }

static void uwp_rand_s_(CPU *c)
{
    if (!A(0)) RET(EINVAL);
    wr32(A(0), (uint32_t)rand());
    RET(0);
}

/* ---- Kernel32 DateTime & File2 ---- */
static void uwp_GetTimeFormatEx_(CPU *c)
{
    uint16_t *out = (uint16_t *)AP(4);
    int cap = AI(5);
    const char *s = "12:00:00";
    int n = utf8_to_w16(s, out, cap);
    RET((uint32_t)n);
}

static void uwp_GetDateFormatEx_(CPU *c)
{
    uint16_t *out = (uint16_t *)AP(4);
    int cap = AI(5);
    const char *s = "2026-12-15";
    int n = utf8_to_w16(s, out, cap);
    RET((uint32_t)n);
}

static void uwp_CopyFile2_(CPU *c)
{
    char *u1 = w16_to_utf8(AW(0), -1), *u2 = w16_to_utf8(AW(1), -1);
    char p1[1024], p2[1024];
    w64_host_path(u1, p1, sizeof p1); w64_host_path(u2, p2, sizeof p2);
    free(u1); free(u2);
    FILE *in = fopen(p1, "rb");
    if (!in) RET(0x80070002u); /* HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) */
    FILE *out = fopen(p2, "wb");
    if (!out) { fclose(in); RET(0x80070005u); }
    char buf[8192]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
    fclose(in); fclose(out);
    RET(0);
}

/* ---- Minimal WinRT HSTRING implementation ---- */
typedef struct {
    uint32_t magic;   /* 0x48535452 "HSTR" */
    uint32_t len;
    int32_t  refcnt;  /* -1 = fast-pass reference */
    uint16_t *buf;
} uwp_hstr_t;

static uwp_hstr_t *hstr_alloc(const uint16_t *src, uint32_t len)
{
    uwp_hstr_t *h = calloc(1, sizeof *h);
    h->magic = 0x48535452u;
    h->len = len;
    h->refcnt = 1;
    h->buf = calloc((size_t)len + 1, sizeof(uint16_t));
    if (src && len) memcpy(h->buf, src, (size_t)len * 2);
    return h;
}

static void uwp_WindowsCreateString_(CPU *c)
{
    const uint16_t *src = AW(0);
    uint32_t len = AU(1);
    if (!A(2)) RET(0x80070057u);
    if (!src || len == 0) { wr64(A(2), 0); RET(0); }
    wr64(A(2), (uint64_t)(uintptr_t)hstr_alloc(src, len));
    RET(0);
}

static void uwp_WindowsCreateStringReference_(CPU *c)
{
    const uint16_t *src = AW(0);
    uint32_t len = AU(1);
    uwp_hstr_t *hdr = (uwp_hstr_t *)AP(2);
    if (!A(3)) RET(0x80070057u);
    if (!src || len == 0) { wr64(A(3), 0); RET(0); }
    if (hdr) {
        hdr->magic = 0x48535452u; hdr->len = len; hdr->refcnt = -1; hdr->buf = (uint16_t *)src;
        wr64(A(3), (uint64_t)(uintptr_t)hdr);
    } else {
        wr64(A(3), (uint64_t)(uintptr_t)hstr_alloc(src, len));
    }
    RET(0);
}

static void uwp_WindowsDeleteString_(CPU *c)
{
    uwp_hstr_t *h = (uwp_hstr_t *)AP(0);
    if (h && h->magic == 0x48535452u && h->refcnt > 0 && --h->refcnt == 0) {
        free(h->buf); free(h);
    }
    RET(0);
}

static void uwp_WindowsDuplicateString_(CPU *c)
{
    uwp_hstr_t *h = (uwp_hstr_t *)AP(0);
    if (!A(1)) RET(0x80070057u);
    if (!h) { wr64(A(1), 0); RET(0); }
    if (h->refcnt > 0) { h->refcnt++; wr64(A(1), (uint64_t)(uintptr_t)h); }
    else wr64(A(1), (uint64_t)(uintptr_t)hstr_alloc(h->buf, h->len));
    RET(0);
}

static void uwp_WindowsGetStringRawBuffer_(CPU *c)
{
    uwp_hstr_t *h = (uwp_hstr_t *)AP(0);
    if (!h) { if (A(1)) wr32(A(1), 0); RET((uintptr_t)g_wempty); }
    if (A(1)) wr32(A(1), h->len);
    RET((uintptr_t)(h->buf ? h->buf : g_wempty));
}

static void uwp_WindowsGetStringLen_(CPU *c)
{
    uwp_hstr_t *h = (uwp_hstr_t *)AP(0);
    RET(h ? h->len : 0);
}

static void uwp_WindowsIsStringEmpty_(CPU *c)
{
    uwp_hstr_t *h = (uwp_hstr_t *)AP(0);
    RET((!h || h->len == 0) ? 1 : 0);
}

static void uwp_WindowsStringHasEmbeddedNull_(CPU *c)
{
    uwp_hstr_t *h = (uwp_hstr_t *)AP(0);
    int has = 0;
    if (h && h->buf) for (uint32_t i = 0; i < h->len; i++) if (h->buf[i] == 0) { has = 1; break; }
    if (A(1)) wr32(A(1), (uint32_t)has);
    RET(0);
}

static void uwp_WindowsConcatString_(CPU *c)
{
    uwp_hstr_t *h1 = (uwp_hstr_t *)AP(0);
    uwp_hstr_t *h2 = (uwp_hstr_t *)AP(1);
    if (!A(2)) RET(0x80070057u);
    uint32_t l1 = h1 ? h1->len : 0, l2 = h2 ? h2->len : 0;
    if (l1 + l2 == 0) { wr64(A(2), 0); RET(0); }
    uwp_hstr_t *out = hstr_alloc(NULL, l1 + l2);
    if (l1 && h1->buf) memcpy(out->buf, h1->buf, (size_t)l1 * 2);
    if (l2 && h2->buf) memcpy(out->buf + l1, h2->buf, (size_t)l2 * 2);
    wr64(A(2), (uint64_t)(uintptr_t)out);
    RET(0);
}

/* ---- WinRT Activation / Apartment / Error / COM ---- */
static void uwp_RoGetApartmentIdentifier_(CPU *c)
{
    if (A(0)) wr64(A(0), 1);
    RET(0);
}

static void uwp_RoRegisterForApartmentShutdown_(CPU *c)
{
    if (A(1)) wr64(A(1), 1);
    if (A(2)) wr64(A(2), 1);
    RET(0);
}

static void uwp_RoGetActivationFactory_(CPU *c)
{
    uwp_hstr_t *h = (uwp_hstr_t *)AP(0);
    char *cls = (h && h->buf) ? w16_to_utf8(h->buf, (int)h->len) : strdup("<null>");
    w64_log("[uwp] RoGetActivationFactory(%s) -> REGDB_E_CLASSNOTREG", cls);
    free(cls);
    if (A(2)) wr64(A(2), 0);
    RET(0x80040154u); /* REGDB_E_CLASSNOTREG */
}

static void uwp_RoFailFastWithErrorContext_(CPU *c)
{
    w64_log("[uwp] RoFailFastWithErrorContext(hr=%#x)", AU(0));
    RETV();
}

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
    /* Memory & File & DateTime */
    { "api-ms-win-core-memory-l1-1-4.dll",   "VirtualAllocFromApp", uwp_VirtualAllocFromApp_ },
    { "KERNEL32.dll",                        "VirtualAllocFromApp", uwp_VirtualAllocFromApp_ },
    { "api-ms-win-core-datetime-l1-1-1.dll", "GetTimeFormatEx",     uwp_GetTimeFormatEx_ },
    { "api-ms-win-core-datetime-l1-1-1.dll", "GetDateFormatEx",     uwp_GetDateFormatEx_ },
    { "api-ms-win-core-file-l2-1-0.dll",     "CopyFile2",           uwp_CopyFile2_ },

    /* C++ EH4 */
    { "VCRUNTIME140_1_APP.dll", "__CxxFrameHandler4", uwp_CxxFrameHandler4_ },
    { "VCRUNTIME140_1.dll",     "__CxxFrameHandler4", uwp_CxxFrameHandler4_ },

    /* AMD AGS UWP */
    { "amd_ags_uwp_x64.dll", "agsInit",                               uwp_ags_init_ },
    { "amd_ags_uwp_x64.dll", "agsInitialize",                         uwp_ags_init_ },
    { "amd_ags_uwp_x64.dll", "agsDeInit",                             uwp_ags_deinit_ },
    { "amd_ags_uwp_x64.dll", "agsDeInitialize",                       uwp_ags_deinit_ },
    { "amd_ags_uwp_x64.dll", "agsSetDisplayMode",                     uwp_ags_fail_ },
    { "amd_ags_uwp_x64.dll", "agsDriverExtensionsDX11_CreateDevice",  uwp_ags_fail_ },
    { "amd_ags_uwp_x64.dll", "agsDriverExtensionsDX11_DestroyDevice", uwp_ags_fail_ },
    { "amd_ags_uwp_x64.dll", "agsDriverExtensionsDX11_Init",          uwp_ags_fail_ },
    { "amd_ags_uwp_x64.dll", "agsDriverExtensionsDX11_DeInit",        uwp_ags_deinit_ },

    /* ETW eventing */
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventRegister",          uwp_ret0_ },
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventUnregister",        uwp_ret0_ },
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventWrite",             uwp_ret0_ },
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventWriteTransfer",     uwp_ret0_ },
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventWriteEx",           uwp_ret0_ },
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventSetInformation",    uwp_ret0_ },
    { "api-ms-win-eventing-provider-l1-1-0.dll", "EventActivityIdControl", uwp_ret0_ },

    /* UCRT Locale */
    { "api-ms-win-crt-locale-l1-1-0.dll", "__pctype_func",        uwp_pctype_func_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "___lc_codepage_func",  uwp_lc_codepage_func_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "___lc_collate_cp_func",uwp_lc_collate_cp_func_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "___mb_cur_max_func",   uwp_mb_cur_max_func_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "___lc_locale_name_func",uwp_lc_locale_name_func_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "localeconv",           uwp_localeconv_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "_lock_locales",        uwp_lock_locales_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "_unlock_locales",      uwp_unlock_locales_ },
    { "api-ms-win-crt-locale-l1-1-0.dll", "_free_locale",         uwp_retv_ },

    /* UCRT String */
    { "api-ms-win-crt-string-l1-1-0.dll", "wcslen",     uwp_wcslen_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "_wcsdup",    uwp_wcsdup_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "wcstok_s",   uwp_wcstok_s_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "_isctype_l", uwp_isctype_l_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "isupper",    uwp_isupper_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "islower",    uwp_islower_ },
    { "api-ms-win-crt-string-l1-1-0.dll", "__strncnt",  uwp_strncnt_ },

    /* UCRT Convert */
    { "api-ms-win-crt-convert-l1-1-0.dll", "_i64tow_s",  uwp_i64tow_s_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_ui64tow_s", uwp_ui64tow_s_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_itow_s",    uwp_itow_s_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_i64toa_s",  uwp_i64toa_s_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_ui64toa_s", uwp_ui64toa_s_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "_wcstod_l",  uwp_wcstod_l_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "wcstoll",    uwp_wcstoll_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "wcstoull",   uwp_wcstoull_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "strtof",     uwp_strtof_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "btowc",      uwp_btowc_ },
    { "api-ms-win-crt-convert-l1-1-0.dll", "mbstowcs_s", uwp_mbstowcs_s_ },

    /* UCRT Stdio */
    { "api-ms-win-crt-stdio-l1-1-0.dll", "_get_stream_buffer_pointers", uwp_get_stream_buffer_pointers_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "fgetpos",  uwp_fgetpos_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "fsetpos",  uwp_fsetpos_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "fgetwc",   uwp_fgetwc_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "fputwc",   uwp_fputwc_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "ungetwc",  uwp_ungetwc_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "_fsopen",  uwp_fsopen_ },
    { "api-ms-win-crt-stdio-l1-1-0.dll", "_wfsopen", uwp_wfsopen_ },

    /* UCRT Runtime & Heap */
    { "api-ms-win-crt-runtime-l1-1-0.dll", "_beginthreadex",      uwp_beginthreadex_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "_endthreadex",        uwp_endthreadex_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "_seh_filter_dll",     uwp_ret0_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "_execute_onexit_table", uwp_ret0_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "_set_new_handler",    uwp_ret0_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "_configure_wide_argv",uwp_ret0_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "__p___argc",          uwp_p_argc_ },
    { "api-ms-win-crt-runtime-l1-1-0.dll", "__p___wargv",         uwp_p_wargv_ },
    { "api-ms-win-crt-heap-l1-1-0.dll",    "_callnewh",           uwp_ret0_ },
    { "api-ms-win-crt-heap-l1-1-0.dll",    "_aligned_offset_malloc", uwp_aligned_offset_malloc_ },

    /* UCRT Filesystem, Time, Math, Utility */
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_wremove",  uwp_wremove_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_wrmdir",   uwp_wrmdir_ },
    { "api-ms-win-crt-filesystem-l1-1-0.dll", "_wrename",  uwp_wrename_ },
    { "api-ms-win-crt-time-l1-1-0.dll",       "_Getdays",    uwp_Getdays_ },
    { "api-ms-win-crt-time-l1-1-0.dll",       "_Getmonths",  uwp_Getmonths_ },
    { "api-ms-win-crt-time-l1-1-0.dll",       "_Gettnames",  uwp_Gettnames_ },
    { "api-ms-win-crt-time-l1-1-0.dll",       "_W_Getdays",  uwp_W_Getdays_ },
    { "api-ms-win-crt-time-l1-1-0.dll",       "_W_Getmonths",uwp_W_Getmonths_ },
    { "api-ms-win-crt-time-l1-1-0.dll",       "_W_Gettnames",uwp_W_Gettnames_ },
    { "api-ms-win-crt-time-l1-1-0.dll",       "_Strftime",   uwp_Strftime_ },
    { "api-ms-win-crt-time-l1-1-0.dll",       "_Wcsftime",   uwp_Wcsftime_ },
    { "api-ms-win-crt-math-l1-1-0.dll",       "_ldclass",    uwp_ldclass_ },
    { "api-ms-win-crt-math-l1-1-0.dll",       "copysign",    uwp_copysign_ },
    { "api-ms-win-crt-utility-l1-1-0.dll",    "rand_s",      uwp_rand_s_ },

    /* WinRT String (HSTRING) */
    { "api-ms-win-core-winrt-string-l1-1-0.dll", "WindowsCreateString",          uwp_WindowsCreateString_ },
    { "api-ms-win-core-winrt-string-l1-1-0.dll", "WindowsCreateStringReference", uwp_WindowsCreateStringReference_ },
    { "api-ms-win-core-winrt-string-l1-1-0.dll", "WindowsDeleteString",          uwp_WindowsDeleteString_ },
    { "api-ms-win-core-winrt-string-l1-1-0.dll", "WindowsDuplicateString",       uwp_WindowsDuplicateString_ },
    { "api-ms-win-core-winrt-string-l1-1-0.dll", "WindowsGetStringRawBuffer",    uwp_WindowsGetStringRawBuffer_ },
    { "api-ms-win-core-winrt-string-l1-1-0.dll", "WindowsGetStringLen",          uwp_WindowsGetStringLen_ },
    { "api-ms-win-core-winrt-string-l1-1-0.dll", "WindowsIsStringEmpty",         uwp_WindowsIsStringEmpty_ },
    { "api-ms-win-core-winrt-string-l1-1-0.dll", "WindowsStringHasEmbeddedNull", uwp_WindowsStringHasEmbeddedNull_ },
    { "api-ms-win-core-winrt-string-l1-1-0.dll", "WindowsConcatString",          uwp_WindowsConcatString_ },

    /* WinRT Error */
    { "api-ms-win-core-winrt-error-l1-1-0.dll", "SetRestrictedErrorInfo",       uwp_ret0_ },
    { "api-ms-win-core-winrt-error-l1-1-1.dll", "SetRestrictedErrorInfo",       uwp_ret0_ },
    { "api-ms-win-core-winrt-error-l1-1-0.dll", "RoFailFastWithErrorContext",   uwp_RoFailFastWithErrorContext_ },
    { "api-ms-win-core-winrt-error-l1-1-1.dll", "RoFailFastWithErrorContext",   uwp_RoFailFastWithErrorContext_ },
    { "api-ms-win-core-winrt-error-l1-1-1.dll", "RoReportUnhandledError",       uwp_ret0_ },
    { "api-ms-win-core-winrt-error-l1-1-0.dll", "RoOriginateError",             uwp_ret1_ },
    { "api-ms-win-core-winrt-error-l1-1-0.dll", "RoTransformError",             uwp_ret1_ },
    { "api-ms-win-core-winrt-error-l1-1-1.dll", "RoOriginateLanguageException", uwp_ret1_ },

    /* WinRT Activation & Apartment */
    { "api-ms-win-core-winrt-l1-1-0.dll", "RoInitialize",                     uwp_ret0_ },
    { "api-ms-win-core-winrt-l1-1-0.dll", "RoUninitialize",                   uwp_retv_ },
    { "api-ms-win-core-winrt-l1-1-0.dll", "RoGetActivationFactory",           uwp_RoGetActivationFactory_ },
    { "api-ms-win-core-winrt-l1-1-0.dll", "RoGetApartmentIdentifier",         uwp_RoGetApartmentIdentifier_ },
    { "api-ms-win-core-winrt-l1-1-0.dll", "RoRegisterForApartmentShutdown",   uwp_RoRegisterForApartmentShutdown_ },
    { "api-ms-win-core-winrt-l1-1-0.dll", "RoUnregisterForApartmentShutdown", uwp_ret0_ },

    /* COM & Media Foundation */
    { "api-ms-win-core-com-l1-1-1.dll", "CoCreateInstanceFromApp",               uwp_CoCreateInstanceFromApp_ },
    { "api-ms-win-core-com-l1-1-0.dll", "CoGetObjectContext",                    uwp_enoiface_ },
    { "api-ms-win-core-com-l1-1-0.dll", "CoMarshalInterThreadInterfaceInStream", uwp_enotimpl_ },
    { "api-ms-win-core-com-l1-1-0.dll", "CoGetInterfaceAndReleaseStream",        uwp_enotimpl_ },
    { "MFPlat.DLL",                     "MFCreateMFByteStreamOnStreamEx",        uwp_MFCreateMFByteStreamOnStreamEx_ },
    { 0 }
};

__attribute__((constructor(105))) static void uwp_compat_init(void)
{
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&g_locale_mu, &a);
    pthread_mutexattr_destroy(&a);
    w64_register(uwp_compat_exports);
}
