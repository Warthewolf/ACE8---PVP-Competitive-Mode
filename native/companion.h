/* companion.h (runtime 0.5.0, 2026-11-21; 0.5.1 2026-11-28): the companion app's work, done by the runtime itself, so RVNG installs as a
 * plain UE4SS mod with nothing else to run. It is client/rvng.js's `run` bridge, ported line for line: the same files
 * in <game>\ProjectRVNG\bridge\ (the Lua side doesn't change), the same signed requests (client/lib/sign.js), the same
 * integrity report (client/lib/scan.js's scan, with its own cache), the same state.json the RVNG menu shows.
 *
 *   mod -> runtime : request.json, runtime.json, lobby.json, link.json, result.json
 *   runtime -> mod : state.json   { state, message, error?, match?, mode?, findings?, at }
 *   the account    : bridge\credentials.json (the website's download: server, apiKey, apiSecret, playerId, name)
 *
 * Lag: everything here runs on one thread of its own, in Windows' background mode (low CPU and disk priority), and never
 * on the game thread. It waits on the network and the disk, the game never waits on it. Files are hashed only at the
 * menu: while a match is armed (CP_BUSY()) the hashing pauses. The scan cache (bridge\scan_cache.txt) means only new or
 * changed files are hashed; a warm-up scan fills it 30 s after boot, so the first queue press doesn't wait for it.
 * Timing goes to the log: each scan's time, files hashed, and the longest single read.
 *
 * Network: WinHTTP (Windows' own HTTPS, its own certificate checks) to the account's server only: https, or http to
 * this PC (the tests). RVNG's EOS wall (eoswall.h) is untouched: it rewires only the EOS SDK's own imports, and
 * nothing here goes through it.
 *
 * Both at once: while the Node companion runs (it writes bridge\companion.alive with the time, every second), this
 * stays passive, so the two never answer the same file. Without credentials.json it does nothing at all.
 *
 * The includer has: win32_min.h, Log (vfmt.h: %s wide, %d %u %x %p only), WLenA, PathJoin, memcpy/memset/memcmp, malloc,
 * free, and CP_BUSY() (1 while a match is on). */
#ifndef RVNG_COMPANION_H
#define RVNG_COMPANION_H

#define CP_SCANNER "rt-" RT_VERSION_A

/* ---- WinHTTP and BCrypt (system DLLs: winhttp.def, bcrypt.def) ------------------------------------------------ */
typedef void* HINTERNET;
IMPORT HINTERNET WINAPI WinHttpOpen(const wchar_t* agent, DWORD access, const wchar_t* proxy, const wchar_t* bypass, DWORD flags);
IMPORT HINTERNET WINAPI WinHttpConnect(HINTERNET s, const wchar_t* host, uint16_t port, DWORD reserved);
IMPORT HINTERNET WINAPI WinHttpOpenRequest(HINTERNET c, const wchar_t* verb, const wchar_t* path, const wchar_t* version,
                                           const wchar_t* referrer, const wchar_t** accept, DWORD flags);
IMPORT BOOL WINAPI WinHttpSendRequest(HINTERNET r, const wchar_t* headers, DWORD headersLen, void* body, DWORD bodyLen,
                                      DWORD total, uintptr_t ctx);
IMPORT BOOL WINAPI WinHttpReceiveResponse(HINTERNET r, void* reserved);
IMPORT BOOL WINAPI WinHttpQueryHeaders(HINTERNET r, DWORD level, const wchar_t* name, void* buf, DWORD* len, DWORD* index);
IMPORT BOOL WINAPI WinHttpReadData(HINTERNET r, void* buf, DWORD n, DWORD* got);
IMPORT BOOL WINAPI WinHttpCloseHandle(HINTERNET h);
IMPORT BOOL WINAPI WinHttpSetTimeouts(HINTERNET h, int resolve, int connect, int send, int receive);
#define CP_WINHTTP_AUTOPROXY  4u
#define CP_WINHTTP_SECURE     0x00800000u
#define CP_WINHTTP_STATUS     (19u | 0x20000000u)        /* WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER */

IMPORT int32_t WINAPI BCryptOpenAlgorithmProvider(void** alg, const wchar_t* id, const wchar_t* impl, DWORD flags);
IMPORT int32_t WINAPI BCryptCreateHash(void* alg, void** hash, uint8_t* obj, DWORD objLen, const uint8_t* secret,
                                       DWORD secretLen, DWORD flags);
IMPORT int32_t WINAPI BCryptHashData(void* hash, const uint8_t* in, DWORD n, DWORD flags);
IMPORT int32_t WINAPI BCryptFinishHash(void* hash, uint8_t* out, DWORD n, DWORD flags);
IMPORT int32_t WINAPI BCryptDestroyHash(void* hash);
IMPORT int32_t WINAPI BCryptGenRandom(void* alg, uint8_t* buf, DWORD n, DWORD flags);

/* ---- KERNEL32 additions --------------------------------------------------------------------------------------- */
typedef struct {                                     /* BY_HANDLE_FILE_INFORMATION (FILETIMEs are 4-byte aligned) */
    DWORD attrs, created[2], accessed[2], written[2], volume, sizeHigh, sizeLow, links, indexHigh, indexLow;
} CpFileInfo;
typedef struct { int64_t created, accessed, written, changed; DWORD attrs; DWORD pad; } CpBasicInfo;   /* FILE_BASIC_INFO */
_Static_assert(sizeof(CpFileInfo) == 52, "BY_HANDLE_FILE_INFORMATION layout");
_Static_assert(sizeof(CpBasicInfo) == 40, "FILE_BASIC_INFO layout");
IMPORT BOOL   WINAPI GetFileInformationByHandle(HANDLE h, CpFileInfo* info);
IMPORT BOOL   WINAPI GetFileInformationByHandleEx(HANDLE h, int cls, void* info, DWORD n);
IMPORT int    WINAPI MultiByteToWideChar(DWORD cp, DWORD flags, const char* in, int inLen, wchar_t* out, int outCap);
IMPORT BOOL   WINAPI SetThreadPriority(HANDLE thread, int prio);
IMPORT HANDLE WINAPI GetCurrentThread(void);
#define CP_BACKGROUND_BEGIN       0x00010000
#define CP_REPARSE                0x400u
#define CP_SHARE_ALL              (FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE)
#define CP_BACKGROUND_END         0x00020000
/* the companion's Log lines: written at normal priority, so the log lock (which the game thread may want) is held only
 * as long as a normal write takes */
#define CP_LOG(...) do { SetThreadPriority(GetCurrentThread(), CP_BACKGROUND_END); Log(__VA_ARGS__); \
                         SetThreadPriority(GetCurrentThread(), CP_BACKGROUND_BEGIN); } while (0)

/* ---- small strings and buffers -------------------------------------------------------------------------------- */
typedef struct { char* p; size_t n, cap; int bad; } CpBuf;              /* always NUL-terminated once anything is put */
static int CpGrow(CpBuf* b, size_t add)
{
    if (b->bad) return 0;
    size_t need = b->n + add + 1;
    if (need <= b->cap) return 1;
    size_t c = b->cap ? b->cap : 256;
    while (c < need) c *= 2;
    char* q = (char*)malloc(c);
    if (!q) { b->bad = 1; return 0; }
    if (b->n) memcpy(q, b->p, b->n);
    free(b->p);
    b->p = q; b->cap = c;
    return 1;
}
static void CpPut(CpBuf* b, const void* s, size_t n) { if (CpGrow(b, n)) { memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0; } }
static void CpPutS(CpBuf* b, const char* s) { CpPut(b, s, WLenA(s)); }
static void CpPutC(CpBuf* b, char c) { CpPut(b, &c, 1); }
static void CpPutI(CpBuf* b, int64_t v)
{
    char t[24]; int n = 0; uint64_t u = v < 0 ? (uint64_t)(-(v + 1)) + 1 : (uint64_t)v;
    do { t[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    if (v < 0) CpPutC(b, '-');
    while (n) CpPutC(b, t[--n]);
}
static void CpPutJStr(CpBuf* b, const char* s, size_t n)               /* a JSON string (UTF-8 kept as it is) */
{
    static const char hx[] = "0123456789abcdef";
    CpPutC(b, '"');
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\') { CpPutC(b, '\\'); CpPutC(b, (char)c); }
        else if (c < 0x20) { char e[6] = { '\\', 'u', '0', '0', hx[c >> 4], hx[c & 15] }; CpPut(b, e, 6); }
        else CpPutC(b, (char)c);
    }
    CpPutC(b, '"');
}
static void CpFree(CpBuf* b) { free(b->p); b->p = NULL; b->n = b->cap = 0; b->bad = 0; }
static char* CpDup(const char* s, size_t n) { char* d = (char*)malloc(n + 1); if (d) { memcpy(d, s, n); d[n] = 0; } return d; }
static void  CpCopy(char* dst, size_t cap, const char* s)
{
    size_t i = 0;
    if (s) for (; s[i] && i + 1 < cap; ++i) dst[i] = s[i];
    dst[i] = 0;
}
static int CpLower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int CpIEq(const char* a, const char* b) { while (*a && CpLower(*a) == CpLower(*b)) { ++a; ++b; } return !*a && !*b; }
static int CpContains(const char* s, const char* sub)
{
    size_t n = WLenA(sub);
    for (; *s; ++s) if (memcmp(s, sub, n) == 0) return 1;
    return 0;
}

/* UTF-8 <-> UTF-16 for paths and the log */
static int CpToW(const char* s, size_t n, wchar_t* out, size_t cap)
{
    int k = n ? MultiByteToWideChar(CP_UTF8, 0, s, (int)n, out, (int)cap - 1) : 0;
    if (k < 0) k = 0;
    out[k] = 0;
    return k;
}
static int CpToU8(const wchar_t* s, char* out, size_t cap)
{
    int k = WideCharToMultiByte(CP_UTF8, 0, s, (int)WLen(s), out, (int)cap - 1, NULL, NULL);
    if (k < 0) k = 0;
    out[k] = 0;
    return k;
}
static const wchar_t* CpW(const char* s)                                /* (only the companion thread logs with it) */
{
    static wchar_t w[600];
    CpToW(s, WLenA(s), w, 600);
    return w;
}

static uint64_t CpNowMs(void)                                           /* Unix time in ms (the signature's clock) */
{
    uint64_t ft; GetSystemTimeAsFileTime(&ft);
    return (ft - 116444736000000000ull) / 10000ull;
}

/* ---- a JSON reader: just enough to find members and read strings and numbers. No recursion (depth is counted). --- */
typedef struct { const char* p; const char* e; } CpJ;                    /* one value's text */
static const char* CpWs(const char* p, const char* e) { while (p < e && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p; return p; }
static const char* CpSkipStr(const char* p, const char* e)
{
    for (++p; p < e; ++p) {
        if (*p == '\\') { ++p; continue; }
        if (*p == '"') return p + 1;
    }
    return NULL;
}
static const char* CpSkip(const char* p, const char* e)
{
    p = CpWs(p, e);
    if (p >= e) return NULL;
    if (*p == '"') return CpSkipStr(p, e);
    if (*p == '{' || *p == '[') {
        int depth = 0;
        while (p < e) {
            char c = *p;
            if (c == '"') { p = CpSkipStr(p, e); if (!p) return NULL; continue; }
            if (c == '{' || c == '[') ++depth;
            else if ((c == '}' || c == ']') && --depth == 0) return p + 1;
            ++p;
        }
        return NULL;
    }
    const char* s = p;
    while (p < e && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\n' && *p != '\r' && *p != '\t') ++p;
    return p > s ? p : NULL;
}
static CpJ CpWhole(const char* s, size_t n) { CpJ j = { s, s ? s + n : s }; if (s) { const char* e = CpSkip(s, s + n); if (e) j.e = e; else j.p = j.e; } return j; }
static int CpIsObj(CpJ v) { const char* p = CpWs(v.p, v.e); return p < v.e && *p == '{'; }
static int CpMember(CpJ obj, const char* key, CpJ* out)
{
    const char* p = CpWs(obj.p, obj.e);
    if (p >= obj.e || *p != '{') return 0;
    size_t kl = WLenA(key);
    for (++p;;) {
        p = CpWs(p, obj.e);
        if (p >= obj.e || *p != '"') return 0;
        const char* ks = p + 1; const char* ke = CpSkipStr(p, obj.e);
        if (!ke) return 0;
        size_t n = (size_t)(ke - 1 - ks);
        p = CpWs(ke, obj.e);
        if (p >= obj.e || *p != ':') return 0;
        p = CpWs(p + 1, obj.e);
        const char* ve = CpSkip(p, obj.e);
        if (!ve) return 0;
        if (n == kl && memcmp(ks, key, kl) == 0) { out->p = p; out->e = ve; return 1; }
        p = CpWs(ve, obj.e);
        if (p < obj.e && *p == ',') ++p; else return 0;
    }
}
static void CpPutU8(char* out, size_t cap, size_t* k, uint32_t cp)
{
    char t[4]; int n;
    if (cp < 0x80) { t[0] = (char)cp; n = 1; }
    else if (cp < 0x800) { t[0] = (char)(0xC0 | (cp >> 6)); t[1] = (char)(0x80 | (cp & 63)); n = 2; }
    else if (cp < 0x10000) { t[0] = (char)(0xE0 | (cp >> 12)); t[1] = (char)(0x80 | ((cp >> 6) & 63)); t[2] = (char)(0x80 | (cp & 63)); n = 3; }
    else { t[0] = (char)(0xF0 | (cp >> 18)); t[1] = (char)(0x80 | ((cp >> 12) & 63)); t[2] = (char)(0x80 | ((cp >> 6) & 63)); t[3] = (char)(0x80 | (cp & 63)); n = 4; }
    if (*k + (size_t)n < cap) { memcpy(out + *k, t, (size_t)n); *k += (size_t)n; }
}
static int CpHex4(const char* p, const char* e, uint32_t* v)
{
    *v = 0;
    if (e - p < 4) return 0;
    for (int i = 0; i < 4; ++i) {
        char c = p[i]; uint32_t d = c >= '0' && c <= '9' ? (uint32_t)(c - '0') : c >= 'a' && c <= 'f' ? (uint32_t)(c - 'a' + 10)
                                    : c >= 'A' && c <= 'F' ? (uint32_t)(c - 'A' + 10) : 99;
        if (d > 15) return 0;
        *v = *v * 16 + d;
    }
    return 1;
}
/* a string value, decoded to UTF-8 in out (cut to cap - 1). 0 when the value isn't a string. */
static int CpStr(CpJ v, char* out, size_t cap)
{
    const char* p = CpWs(v.p, v.e);
    size_t k = 0;
    out[0] = 0;
    if (p >= v.e || *p != '"') return 0;
    for (++p; p < v.e && *p != '"'; ++p) {
        if (*p != '\\') { if (k + 1 < cap) out[k++] = *p; continue; }
        if (++p >= v.e) break;
        char c = *p; uint32_t cp;
        if (c == 'n') cp = '\n'; else if (c == 't') cp = '\t'; else if (c == 'r') cp = '\r'; else if (c == 'b') cp = 8; else if (c == 'f') cp = 12;
        else if (c == 'u' && CpHex4(p + 1, v.e, &cp)) {
            p += 4;
            uint32_t lo;
            if (cp >= 0xD800 && cp < 0xDC00 && p + 2 < v.e && p[1] == '\\' && p[2] == 'u' && CpHex4(p + 3, v.e, &lo) && lo >= 0xDC00 && lo < 0xE000) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); p += 6;
            }
        } else cp = (unsigned char)c;
        CpPutU8(out, cap, &k, cp);
    }
    out[k] = 0;
    return 1;
}
static int CpInt(CpJ v, int64_t* out)
{
    const char* p = CpWs(v.p, v.e); int neg = 0; int64_t n = 0; int any = 0;
    if (p < v.e && *p == '-') { neg = 1; ++p; }
    while (p < v.e && *p >= '0' && *p <= '9') { if (n < 100000000000000000ll) n = n * 10 + (*p - '0'); ++p; any = 1; }
    *out = neg ? -n : n;
    return any;
}
static int CpMemberStr(CpJ obj, const char* key, char* out, size_t cap) { CpJ v; out[0] = 0; return CpMember(obj, key, &v) && CpStr(v, out, cap); }

/* ---- files ------------------------------------------------------------------------------------------------------ */
static wchar_t g_cpRoot[PATH_CAP];                    /* the game install: ...\ACE COMBAT 8 */
static wchar_t g_cpBridge[PATH_CAP];                  /* <root>\ProjectRVNG\bridge */

static wchar_t* CpPath(const wchar_t* name)           /* <bridge>\<name>, in one of 4 rotating buffers */
{
    static wchar_t buf[4][PATH_CAP]; static int i;
    wchar_t* out = buf[i++ & 3];
    if (!PathJoin(out, g_cpBridge, name)) out[0] = 0;
    return out;
}
static char* CpReadFile(const wchar_t* path, size_t max, size_t* len)  /* the whole file (malloc'd, NUL-ended), or NULL */
{
    HANDLE h = CreateFileW(path, GENERIC_READ, CP_SHARE_ALL, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    int64_t size = 0;
    char* out = NULL;
    if (GetFileSizeEx(h, &size) && size >= 0 && (uint64_t)size <= max && (out = (char*)malloc((size_t)size + 1))) {
        size_t got = 0;
        while (got < (size_t)size) {
            DWORD n = 0;
            if (!ReadFile(h, out + got, (DWORD)((size_t)size - got), &n, NULL) || !n) break;
            got += n;
        }
        out[got] = 0;
        if (len) *len = got;
    }
    CloseHandle(h);
    return out;
}
static int CpWriteFile(const wchar_t* path, const char* data, size_t n)  /* atomic: <path>.tmp, then a rename over it */
{
    static wchar_t tmp[PATH_CAP];
    size_t pl = WLen(path);
    if (pl + 5 >= PATH_CAP) return 0;
    memcpy(tmp, path, pl * 2); memcpy(tmp + pl, L".tmp", 10);
    HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD put = 0;
    BOOL ok = WriteFile(h, data, (DWORD)n, &put, NULL) && put == n;
    CloseHandle(h);
    /* (Lua's io.open doesn't share delete: a rename while it reads the file fails; tried again a few times) */
    int moved = 0;
    for (int i = 0; ok && i < 5 && !(moved = MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING)); ++i) Sleep(5);
    if (!moved) { DeleteFileW(tmp); return 0; }
    return 1;
}

/* ---- crypto: SHA-256, HMAC-SHA256, random bytes ------------------------------------------------------------------ */
static void* g_cpSha;
static void* g_cpHmac;
static int CpCryptoInit(void)
{
    if (!g_cpSha && BCryptOpenAlgorithmProvider(&g_cpSha, L"SHA256", NULL, 0) < 0) g_cpSha = NULL;
    if (!g_cpHmac && BCryptOpenAlgorithmProvider(&g_cpHmac, L"SHA256", NULL, 8 /* BCRYPT_ALG_HANDLE_HMAC_FLAG */) < 0) g_cpHmac = NULL;
    return g_cpSha && g_cpHmac;
}
static void CpHex(const uint8_t* in, size_t n, char* out)
{
    static const char hx[] = "0123456789abcdef";
    for (size_t i = 0; i < n; ++i) { out[2 * i] = hx[in[i] >> 4]; out[2 * i + 1] = hx[in[i] & 15]; }
    out[2 * n] = 0;
}
static int CpDigest(void* alg, const uint8_t* key, size_t kl, const void* data, size_t n, char hex[65])
{
    void* h = NULL; uint8_t d[32];
    if (BCryptCreateHash(alg, &h, NULL, 0, key, (DWORD)kl, 0) < 0) return 0;
    int ok = BCryptHashData(h, (const uint8_t*)data, (DWORD)n, 0) >= 0 && BCryptFinishHash(h, d, 32, 0) >= 0;
    BCryptDestroyHash(h);
    if (ok) CpHex(d, 32, hex);
    return ok;
}
static int CpB64Url(char* out, size_t nbytes)                           /* nbytes random bytes as base64url */
{
    static const char a[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    uint8_t r[48];
    if (nbytes > sizeof(r) || BCryptGenRandom(NULL, r, (DWORD)nbytes, 2 /* BCRYPT_USE_SYSTEM_PREFERRED_RNG */) < 0) return 0;
    size_t k = 0;
    for (size_t i = 0; i < nbytes; i += 3) {
        uint32_t v = (uint32_t)r[i] << 16 | (i + 1 < nbytes ? (uint32_t)r[i + 1] << 8 : 0) | (i + 2 < nbytes ? r[i + 2] : 0);
        int chars = i + 2 < nbytes ? 4 : i + 1 < nbytes ? 3 : 2;
        for (int c = 0; c < chars; ++c) out[k++] = a[(v >> (18 - 6 * c)) & 63];
    }
    out[k] = 0;
    return 1;
}

/* ---- the account ------------------------------------------------------------------------------------------------- */
static struct {
    int      loaded;
    char     key[128], secret[128], name[64];
    wchar_t  host[256];
    uint16_t port;
    int      secure;
} g_cpAcct;

/* The server is an origin: https://host[:port], or http://127.0.0.1|localhost[:port] (this PC: the tests). */
static int CpParseServer(const char* url)
{
    int secure;
    if (memcmp(url, "https://", 8) == 0) { secure = 1; url += 8; }
    else if (memcmp(url, "http://", 7) == 0) { secure = 0; url += 7; }
    else return 0;
    char host[256]; size_t n = 0;
    while (url[n] && url[n] != ':' && url[n] != '/' && n < sizeof(host) - 1) { host[n] = url[n]; ++n; }
    host[n] = 0;
    if (!n) return 0;
    uint32_t port = secure ? 443 : 80;
    const char* p = url + n;
    if (*p == ':') { port = 0; for (++p; *p >= '0' && *p <= '9'; ++p) port = port * 10 + (uint32_t)(*p - '0'); if (!port || port > 65535) return 0; }
    while (*p == '/') ++p;
    if (*p) return 0;                                                   /* (a path: not an origin) */
    if (!secure && !CpIEq(host, "127.0.0.1") && !CpIEq(host, "localhost")) return 0;
    CpToW(host, n, g_cpAcct.host, 256);
    g_cpAcct.port = (uint16_t)port;
    g_cpAcct.secure = secure;
    return 1;
}
static int CpLoadAccount(void)
{
    size_t n = 0;
    char* t = CpReadFile(CpPath(L"credentials.json"), 64 * 1024, &n);
    if (!t) return 0;
    CpJ j = CpWhole(t, n);
    char server[300];
    int ok = CpMemberStr(j, "apiKey", g_cpAcct.key, sizeof(g_cpAcct.key)) && g_cpAcct.key[0]
          && CpMemberStr(j, "apiSecret", g_cpAcct.secret, sizeof(g_cpAcct.secret)) && g_cpAcct.secret[0]
          && CpMemberStr(j, "server", server, sizeof(server)) && CpParseServer(server);
    CpMemberStr(j, "name", g_cpAcct.name, sizeof(g_cpAcct.name));
    free(t);
    static int told;
    if (!ok) { if (!told++) CP_LOG(L"companion: bridge\\credentials.json is not a usable account (apiKey, apiSecret, and an https server)"); return 0; }
    told = 0;
    g_cpAcct.loaded = 1;
    CP_LOG(L"companion: signed in as %s", CpW(g_cpAcct.name));
    return 1;
}

/* ---- signed requests -------------------------------------------------------------------------------------------- */
typedef struct { int status; char msg[400]; } CpErr;                    /* status 0: no answer (network) */
static HINTERNET g_cpSession;
static int CpFail(CpErr* e, int status, const char* msg) { e->status = status; CpCopy(e->msg, sizeof(e->msg), msg); return 0; }

/* method + path (with any query) + body; the answer's body in out (JSON). 1 on a 2xx answer. */
static int CpCall(const char* method, const char* path, const char* body, size_t bodyLen, CpBuf* out, CpErr* err)
{
    int sign = g_cpAcct.loaded;                                 /* (only the sign-up goes out unsigned) */
    out->n = 0; if (out->p) out->p[0] = 0;
    if (!g_cpSession) {
        g_cpSession = WinHttpOpen(L"ProjectRVNG/" RT_VERSION, CP_WINHTTP_AUTOPROXY, NULL, NULL, 0);
        if (!g_cpSession) g_cpSession = WinHttpOpen(L"ProjectRVNG/" RT_VERSION, 0, NULL, NULL, 0);
        if (!g_cpSession) return CpFail(err, 0, "network: WinHTTP did not start");
        WinHttpSetTimeouts(g_cpSession, 10000, 10000, 20000, 30000);
    }
    char ts[24], nonce[32], bodyHash[65], sig[65];
    { CpBuf t = { 0 }; CpPutI(&t, (int64_t)CpNowMs()); CpCopy(ts, sizeof(ts), t.p); CpFree(&t); }
    if (!CpB64Url(nonce, 16) || !CpDigest(g_cpSha, NULL, 0, body ? body : "", body ? bodyLen : 0, bodyHash)) return CpFail(err, 0, "crypto failed");
    CpBuf canon = { 0 };
    CpPutS(&canon, method); CpPutC(&canon, '\n'); CpPutS(&canon, path); CpPutC(&canon, '\n');
    CpPutS(&canon, ts); CpPutC(&canon, '\n'); CpPutS(&canon, nonce); CpPutC(&canon, '\n'); CpPutS(&canon, bodyHash);
    int signedOk = !canon.bad && CpDigest(g_cpHmac, (const uint8_t*)g_cpAcct.secret, WLenA(g_cpAcct.secret), canon.p, canon.n, sig);
    CpFree(&canon);
    if (!signedOk) return CpFail(err, 0, "crypto failed");

    CpBuf hd = { 0 };
    if (sign) {
        CpPutS(&hd, "x-player-key: "); CpPutS(&hd, g_cpAcct.key); CpPutS(&hd, "\r\nx-timestamp: "); CpPutS(&hd, ts);
        CpPutS(&hd, "\r\nx-nonce: "); CpPutS(&hd, nonce); CpPutS(&hd, "\r\nx-signature: "); CpPutS(&hd, sig);
        if (bodyLen) CpPutS(&hd, "\r\n");
    }
    if (bodyLen) CpPutS(&hd, "content-type: application/json");
    static wchar_t whd[2048], wpath[1024], wverb[16];
    CpToW(hd.p ? hd.p : "", hd.n, whd, 2048); CpFree(&hd);
    CpToW(path, WLenA(path), wpath, 1024);
    CpToW(method, WLenA(method), wverb, 16);

    int ok = 0;
    HINTERNET c = WinHttpConnect(g_cpSession, g_cpAcct.host, g_cpAcct.port, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, wverb, wpath, NULL, NULL, NULL, g_cpAcct.secure ? CP_WINHTTP_SECURE : 0) : NULL;
    if (!r) { CpFail(err, 0, "network: could not open the request"); goto done; }
    if (!WinHttpSendRequest(r, whd, (DWORD)-1, (void*)body, (DWORD)bodyLen, (DWORD)bodyLen, 0) || !WinHttpReceiveResponse(r, NULL)) {
        char m[80]; CpBuf t = { 0 }; CpPutS(&t, "network: no answer from the server (WinHTTP "); CpPutI(&t, GetLastError()); CpPutS(&t, ")");
        CpCopy(m, sizeof(m), t.p); CpFree(&t); CpFail(err, 0, m); goto done;
    }
    DWORD status = 0, sl = sizeof(status);
    WinHttpQueryHeaders(r, CP_WINHTTP_STATUS, NULL, &status, &sl, NULL);
    for (;;) {
        static char chunk[8192]; DWORD got = 0;
        if (!WinHttpReadData(r, chunk, sizeof(chunk), &got) || !got) break;
        if (out->n + got > 4u * 1024 * 1024) break;
        CpPut(out, chunk, got);
    }
    if (status >= 200 && status < 300) ok = 1;
    else {
        char m[400];
        if (!CpMemberStr(CpWhole(out->p, out->n), "error", m, sizeof(m)) || !m[0]) {
            CpBuf t = { 0 }; CpPutS(&t, "HTTP "); CpPutI(&t, status); CpCopy(m, sizeof(m), t.p); CpFree(&t);
        }
        CpFail(err, (int)status, m);
    }
done:
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    return ok;
}

/* a path segment as encodeURIComponent writes it */
static void CpPutEnc(CpBuf* b, const char* s)
{
    static const char hx[] = "0123456789ABCDEF";
    for (; *s; ++s) {
        unsigned char c = (unsigned char)*s;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '!'
            || c == '~' || c == '*' || c == '\'' || c == '(' || c == ')') CpPutC(b, (char)c);
        else { CpPutC(b, '%'); CpPutC(b, hx[c >> 4]); CpPutC(b, hx[c & 15]); }
    }
}

/* ---- the file scan: client/lib/scan.js, with the same rules ---------------------------------------------------- */
/* Never part of the manifest: user data, logs, crash dumps, RVNG's bridge, the Node scan cache; except that file
 * types the game or a loader can load are always reported. Never read or listed at all: the anti-cheat's folder and
 * the protected launcher at the install root (the project's rule: RVNG doesn't touch, analyse or bypass them). */
static int CpHasExt(const char* rel, const char* const* exts)
{
    const char* dot = NULL;
    for (const char* p = rel; *p; ++p) { if (*p == '.') dot = p; else if (*p == '/') dot = NULL; }
    if (!dot) return 0;
    for (; *exts; ++exts) if (CpIEq(dot + 1, *exts)) return 1;
    return 0;
}
static int CpIPrefix(const char* s, const char* pre) { while (*pre && CpLower(*s) == CpLower(*pre)) { ++s; ++pre; } return !*pre; }
static int CpExcluded(const char* rel)
{
    static const char* const loadable[] = { "pak", "ucas", "utoc", "sig", "dll", "asi", "exe", "lua", "py", "js", NULL };
    static const char* const logs[] = { "log", "dmp", NULL };
    if (CpHasExt(rel, loadable)) return 0;
    /* ^([^/]+/)?saved(/|$) */
    const char* s = rel;
    for (int pass = 0; pass < 2; ++pass) {
        if (CpIPrefix(s, "saved") && (s[5] == '/' || s[5] == 0)) return 1;
        while (*s && *s != '/') ++s;
        if (!*s) break;
        ++s;
    }
    if (CpIPrefix(rel, "projectrvng/bridge") && (rel[18] == '/' || rel[18] == 0)) return 1;
    if (CpIEq(rel, ".rvng-cache.json")) return 1;
    return CpHasExt(rel, logs);
}
static int CpNeverRead(const wchar_t* name)
{
    char u[300]; CpToU8(name, u, sizeof(u));
    /* (0.5.1) and ACZero: another game's mod setup some players keep in this folder, nothing ACE COMBAT 8 loads (the
     * user, 2026-11-28: "this mod does NOT need to read the aczero files"; the server skips it too) */
    return CpIEq(u, "easyanticheat") || CpIEq(u, "start_protected_game.exe") || CpIEq(u, "aczero");
}

typedef struct { char* path; char key[80]; char sha[65]; } CpCacheRow;
typedef struct { CpCacheRow* rows; int n, cap; } CpCache;
static void CpCacheAdd(CpCache* c, const char* path, size_t pl, const char* key, const char* sha)
{
    if (c->n == c->cap) {
        int cap = c->cap ? c->cap * 2 : 256;
        CpCacheRow* r = (CpCacheRow*)malloc(sizeof(CpCacheRow) * (size_t)cap);
        if (!r) return;
        if (c->n) memcpy(r, c->rows, sizeof(CpCacheRow) * (size_t)c->n);
        free(c->rows); c->rows = r; c->cap = cap;
    }
    CpCacheRow* row = &c->rows[c->n];
    if (!(row->path = CpDup(path, pl))) return;
    CpCopy(row->key, sizeof(row->key), key); CpCopy(row->sha, sizeof(row->sha), sha);
    ++c->n;
}
static void CpCacheFree(CpCache* c) { for (int i = 0; i < c->n; ++i) free(c->rows[i].path); free(c->rows); c->rows = NULL; c->n = c->cap = 0; }
/* scan_cache.txt: one "<key>\t<sha256>\t<path>" line per file */
static void CpCacheLoad(CpCache* c)
{
    size_t n = 0;
    char* t = CpReadFile(CpPath(L"scan_cache.txt"), 32u * 1024 * 1024, &n);
    if (!t) return;
    for (char* line = t; line < t + n;) {
        char* end = line; while (end < t + n && *end != '\n') ++end;
        char* tab1 = line; while (tab1 < end && *tab1 != '\t') ++tab1;
        char* tab2 = tab1 + 1; while (tab2 < end && *tab2 != '\t') ++tab2;
        int hex = tab2 < end && tab2 - tab1 - 1 == 64;
        for (char* h = tab1 + 1; hex && h < tab2; ++h) hex = (*h >= '0' && *h <= '9') || (*h >= 'a' && *h <= 'f');
        if (tab1 < end && hex && tab1 - line < 80) {
            *tab1 = 0; tab2[0] = 0;
            char sha[65]; memcpy(sha, tab1 + 1, 64); sha[64] = 0;
            CpCacheAdd(c, tab2 + 1, (size_t)(end - tab2 - 1), line, sha);
        }
        line = end + 1;
    }
    free(t);
}
static const CpCacheRow* CpCacheFind(const CpCache* c, const char* path, int* hint)
{
    /* rows come back in the walk's order, so the next one is nearly always the one */
    for (int k = 0; k < c->n; ++k) {
        int i = (*hint + k) % c->n;
        if (WLenA(c->rows[i].path) == WLenA(path) && memcmp(c->rows[i].path, path, WLenA(path)) == 0) { *hint = i + 1; return &c->rows[i]; }
    }
    return NULL;
}

static struct { volatile int32_t scans, hashed, cached; volatile uint32_t lastMs, worstReadMs; } g_cpScanInfo;
static int g_cpWarming, g_cpWarmShown;      /* the warm-up scan is running; a queue press during it was shown */
static void CpSetState(const char* state, const char* message, const char* error, const char* match, const char* mode, const char* findings);
static uint8_t* g_cpReadBuf;
#define CP_READ_CHUNK (1u << 20)

/* SHA-256 of one file, in 1 MB reads; pauses while a match is on, and briefly every 16 MB */
static int CpHashFile(const wchar_t* path, char hex[65])
{
    if (!g_cpReadBuf && !(g_cpReadBuf = (uint8_t*)malloc(CP_READ_CHUNK))) return 0;
    HANDLE f = CreateFileW(path, GENERIC_READ, CP_SHARE_ALL, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    void* h = NULL; uint8_t d[32];
    int ok = BCryptCreateHash(g_cpSha, &h, NULL, 0, NULL, 0, 0) >= 0;
    for (uint32_t chunks = 0; ok; ++chunks) {
        while (CP_BUSY()) Sleep(250);
        uint64_t t0 = GetTickCount64();
        DWORD got = 0;
        if (!ReadFile(f, g_cpReadBuf, CP_READ_CHUNK, &got, NULL)) { ok = 0; break; }
        uint32_t ms = (uint32_t)(GetTickCount64() - t0);
        if (ms > g_cpScanInfo.worstReadMs) g_cpScanInfo.worstReadMs = ms;
        if (!got) break;
        if (BCryptHashData(h, g_cpReadBuf, got, 0) < 0) ok = 0;
        if ((chunks & 15) == 15) Sleep(2);
    }
    if (h) { if (ok && BCryptFinishHash(h, d, 32, 0) < 0) ok = 0; BCryptDestroyHash(h); }
    CloseHandle(f);
    if (ok) CpHex(d, 32, hex);
    return ok;
}

/* Walks the install (iteratively: a stack of folders) and writes the files array into out:
 * [{"path","size","sha256"}...]; a link or junction is {"path", size -1, sha256 "symlink"} and is never followed. */
static int CpScan(CpBuf* out, int* hashedOut, int* cachedOut)
{
    uint64_t t0 = GetTickCount64();
    CpCache old = { 0 }, next = { 0 };
    CpCacheLoad(&old);
    int hint = 0, hashed = 0, cached = 0, files = 0, okAll = 1;
    typedef struct { wchar_t rel[PATH_CAP]; } Dir;
    int cap = 64, top = 0;
    Dir* stack = (Dir*)malloc(sizeof(Dir) * (size_t)cap);
    if (!stack) { CpCacheFree(&old); return 0; }
    stack[top++].rel[0] = 0;
    CpPutC(out, '[');
    static wchar_t full[PATH_CAP], pattern[PATH_CAP], relW[PATH_CAP];
    static char rel[PATH_CAP * 3];
    while (top > 0 && !out->bad) {
        static Dir d; d = stack[--top];
        if (d.rel[0]) { if (!PathJoin(pattern, g_cpRoot, d.rel)) continue; } else memcpy(pattern, g_cpRoot, (WLen(g_cpRoot) + 1) * 2);
        size_t pl = WLen(pattern);
        if (pl + 3 >= PATH_CAP) continue;
        memcpy(pattern + pl, L"\\*", 6);
        WIN32_FIND_DATAW fd;
        HANDLE fh = FindFirstFileW(pattern, &fd);
        if (fh == INVALID_HANDLE_VALUE) continue;
        do {
            const wchar_t* nm = fd.cFileName;
            if ((nm[0] == L'.' && !nm[1]) || (nm[0] == L'.' && nm[1] == L'.' && !nm[2])) continue;
            if (!d.rel[0] && CpNeverRead(nm)) continue;
            size_t dl = WLen(d.rel), nl = WLen(nm);
            if (dl + nl + 2 >= PATH_CAP) continue;
            if (dl) { memcpy(relW, d.rel, dl * 2); relW[dl] = L'\\'; memcpy(relW + dl + 1, nm, (nl + 1) * 2); }
            else memcpy(relW, nm, (nl + 1) * 2);
            CpToU8(relW, rel, sizeof(rel));
            for (char* p = rel; *p; ++p) if (*p == '\\') *p = '/';
            /* the reparse tag (dwReserved0): IO_REPARSE_TAG_SYMLINK or _MOUNT_POINT (a junction) only */
            int isLink = (fd.dwFileAttributes & CP_REPARSE) && (fd.dwReserved0 == 0xA000000Cu || fd.dwReserved0 == 0xA0000003u);
            if (!isLink && (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                if (top == cap) {
                    Dir* s2 = (Dir*)malloc(sizeof(Dir) * (size_t)cap * 2);
                    if (!s2) { okAll = 0; continue; }
                    memcpy(s2, stack, sizeof(Dir) * (size_t)cap); free(stack); stack = s2; cap *= 2;
                }
                memcpy(stack[top++].rel, relW, (WLen(relW) + 1) * 2);
                continue;
            }
            if (!isLink && CpExcluded(rel)) continue;
            /* a queue press during the warm-up: shown at once (it is answered once the warm-up is done, from the cache) */
            if (g_cpWarming && !g_cpWarmShown && GetFileAttributesW(CpPath(L"request.json")) != INVALID_FILE_ATTRIBUTES) {
                size_t rn = 0; char* rq = CpReadFile(CpPath(L"request.json"), 64 * 1024, &rn);
                char act[16] = "";
                if (rq) { CpMemberStr(CpWhole(rq, rn), "action", act, sizeof(act)); free(rq); }
                if (CpIEq(act, "queue")) { g_cpWarmShown = 1; CpSetState("scanning", "Verifying game files...", "", NULL, NULL, NULL); }
            }
            if (files++) CpPutC(out, ',');
            CpPutS(out, "{\"path\":"); CpPutJStr(out, rel, WLenA(rel));
            if (isLink) { CpPutS(out, ",\"size\":-1,\"sha256\":\"symlink\"}"); continue; }
            if (!PathJoin(full, g_cpRoot, relW)) { okAll = 0; continue; }
            /* the cache key: size, last write, change time and file id (restoring a patched file's mtime is not enough) */
            HANDLE f = CreateFileW(full, GENERIC_READ, CP_SHARE_ALL, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            CpFileInfo fi; CpBasicInfo bi;
            int haveInfo = f != INVALID_HANDLE_VALUE && GetFileInformationByHandle(f, &fi) && GetFileInformationByHandleEx(f, 0, &bi, sizeof(bi));
            if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
            if (!haveInfo) { okAll = 0; CpPutS(out, ",\"size\":0,\"sha256\":\"unreadable\"}"); continue; }
            int64_t size = (int64_t)(((uint64_t)fi.sizeHigh << 32) | fi.sizeLow);
            char key[80];
            { CpBuf k = { 0 }; CpPutI(&k, size); CpPutC(&k, ':'); CpPutI(&k, bi.written); CpPutC(&k, ':'); CpPutI(&k, bi.changed); CpPutC(&k, ':');
              CpPutI(&k, (int64_t)(((uint64_t)fi.indexHigh << 32) | fi.indexLow)); CpCopy(key, sizeof(key), k.p); CpFree(&k); }
            const CpCacheRow* hit = CpCacheFind(&old, rel, &hint);
            char sha[65];
            if (hit && CpIEq(hit->key, key)) { memcpy(sha, hit->sha, 65); ++cached; }
            else if (CpHashFile(full, sha)) ++hashed;
            else { okAll = 0; CpCopy(sha, sizeof(sha), "unreadable"); }
            if (sha[0] != 'u') CpCacheAdd(&next, rel, WLenA(rel), key, sha);
            CpPutS(out, ",\"size\":"); CpPutI(out, size); CpPutS(out, ",\"sha256\":\""); CpPutS(out, sha); CpPutS(out, "\"}");
        } while (FindNextFileW(fh, &fd));
        FindClose(fh);
    }
    free(stack);
    CpPutC(out, ']');
    /* the new cache: only what this scan saw */
    CpBuf cb = { 0 };
    for (int i = 0; i < next.n; ++i) {
        CpPutS(&cb, next.rows[i].key); CpPutC(&cb, '\t'); CpPutS(&cb, next.rows[i].sha); CpPutC(&cb, '\t'); CpPutS(&cb, next.rows[i].path); CpPutC(&cb, '\n');
    }
    if (!cb.bad) CpWriteFile(CpPath(L"scan_cache.txt"), cb.p ? cb.p : "", cb.n);
    CpFree(&cb); CpCacheFree(&old); CpCacheFree(&next);
    uint32_t ms = (uint32_t)(GetTickCount64() - t0);
    __sync_fetch_and_add(&g_cpScanInfo.scans, 1);
    g_cpScanInfo.hashed = hashed; g_cpScanInfo.cached = cached; g_cpScanInfo.lastMs = ms;
    CP_LOG(L"companion: scan %d files in %u ms (%d hashed, %d from the cache; longest read %u ms)%s", (int32_t)files, ms,
        (int32_t)hashed, (int32_t)cached, g_cpScanInfo.worstReadMs, okAll ? L"" : L" (some files could not be read)");
    if (hashedOut) *hashedOut = hashed;
    if (cachedOut) *cachedOut = cached;
    return !out->bad;
}

/* steam-<buildid>, from steamapps\appmanifest_<appid>.acf next to common\ (client/rvng.js steamBuild). The app id:
 * Game\Binaries\Win64\steam_appid.txt when it names one with an appmanifest, else ACE COMBAT 8's own. That file is not
 * part of Steam's download (launch tools write it): a clean install without one sent no game version at all and every
 * scan was refused as an unsupported version (0.5.1, 2026-11-28). */
#define CP_STEAM_APPID "2288340"
static int CpSteamBuildOf(const char* appid, char* out, size_t cap);
static int CpSteamBuild(char* out, size_t cap)
{
    out[0] = 0;
    static wchar_t p[PATH_CAP]; size_t n = 0;
    char appid[16]; size_t k = 0;
    char* id = PathJoin(p, g_cpRoot, L"Game\\Binaries\\Win64\\steam_appid.txt") ? CpReadFile(p, 64, &n) : NULL;
    if (id) {
        size_t i = 0;
        while (i < n && (id[i] == ' ' || id[i] == '\t' || id[i] == '\r' || id[i] == '\n')) ++i;
        while (i < n && id[i] >= '0' && id[i] <= '9' && k < 11) appid[k++] = id[i++];
        while (i < n && (id[i] == ' ' || id[i] == '\t' || id[i] == '\r' || id[i] == '\n')) ++i;
        if (k > 10 || i < n) k = 0;                                     /* not one number: not followed */
        free(id);
    }
    appid[k] = 0;
    if (k && CpSteamBuildOf(appid, out, cap)) return 1;
    return CpSteamBuildOf(CP_STEAM_APPID, out, cap);
}
static int CpSteamBuildOf(const char* appid, char* out, size_t cap)
{
    out[0] = 0;
    static wchar_t p[PATH_CAP]; size_t n = 0;
    /* <root>\..\..\appmanifest_<id>.acf */
    static wchar_t dir[PATH_CAP]; memcpy(dir, g_cpRoot, (WLen(g_cpRoot) + 1) * 2);
    for (int cut = 0; cut < 2; ++cut) { wchar_t* s = dir + WLen(dir); while (s > dir && *s != L'\\') --s; *s = 0; }
    wchar_t name[64]; CpBuf t = { 0 }; CpPutS(&t, "appmanifest_"); CpPutS(&t, appid); CpPutS(&t, ".acf");
    CpToW(t.p, t.n, name, 64); CpFree(&t);
    if (!PathJoin(p, dir, name)) return 0;
    char* acf = CpReadFile(p, 1024 * 1024, &n);
    if (!acf) return 0;
    const char* b = acf; int found = 0;
    for (; *b; ++b) if (memcmp(b, "\"buildid\"", 9) == 0) { b += 9; found = 1; break; }
    if (found) {
        while (*b == ' ' || *b == '\t') ++b;
        if (*b == '"') {
            ++b; CpBuf v = { 0 }; CpPutS(&v, "steam-");
            size_t digits = 0;
            while (*b >= '0' && *b <= '9' && digits < 12) { CpPutC(&v, *b++); ++digits; }
            if (digits && *b == '"') CpCopy(out, cap, v.p);
            CpFree(&v);
        }
    }
    free(acf);
    return out[0] != 0;
}

/* The integrity report: { scannerVersion, gameVersion, files, scanStats, runtime: { stats, aircraft, loadedModules } } */
static int CpBuildReport(CpBuf* r)
{
    CpBuf files = { 0 };
    int hashed = 0, cached = 0;
    if (!CpScan(&files, &hashed, &cached)) { CpFree(&files); return 0; }
    size_t rn = 0;
    char* rt = CpReadFile(CpPath(L"runtime.json"), 16u * 1024 * 1024, &rn);
    CpJ rj = CpWhole(rt, rn);
    char ver[64];
    if (!CpSteamBuild(ver, sizeof(ver))) CpMemberStr(rj, "gameVersion", ver, sizeof(ver));
    CpPutS(r, "{\"scannerVersion\":\"" CP_SCANNER "\"");
    if (ver[0]) { CpPutS(r, ",\"gameVersion\":"); CpPutJStr(r, ver, WLenA(ver)); }
    CpPutS(r, ",\"files\":"); CpPut(r, files.p, files.n);
    CpPutS(r, ",\"scanStats\":{\"hashed\":"); CpPutI(r, hashed); CpPutS(r, ",\"cached\":"); CpPutI(r, cached); CpPutS(r, "},\"runtime\":{");
    static const char* const parts[] = { "stats", "aircraft", "loadedModules" };
    int any = 0;
    for (int i = 0; i < 3; ++i) {
        CpJ v;
        if (rt && CpMember(rj, parts[i], &v) && !(v.e - v.p == 4 && memcmp(v.p, "null", 4) == 0)) {
            if (any++) CpPutC(r, ',');
            CpPutJStr(r, parts[i], WLenA(parts[i])); CpPutC(r, ':'); CpPut(r, v.p, (size_t)(v.e - v.p));
        }
    }
    CpPutS(r, "}}");
    free(rt); CpFree(&files);
    return !r->bad;
}

/* ---- the bridge: client/rvng.js createBridge, line for line ------------------------------------------------------ */
typedef struct { char state[24]; char* match; char mode[16]; } CpWhere;  /* where the server has this pilot */
static CpWhere g_cpCur = { "idle", NULL, "" };
static struct { char state[24]; char message[320]; char error[420]; char mode[16]; char* match; char* findings; } g_cpLast = { "idle", "", "", "", NULL, NULL };
static struct { int on; char* req; uint64_t at; } g_cpRetry;            /* a queue request the server asked to repeat */
static struct { int on; uint64_t at, delay; } g_cpUnsynced;               /* the last status call failed: ask again then */

static int g_cpStateDirty;
static void CpWriteState(void)
{
    CpBuf b = { 0 };
    CpPutS(&b, "{\"state\":"); CpPutJStr(&b, g_cpLast.state, WLenA(g_cpLast.state));
    if (g_cpLast.message[0]) { CpPutS(&b, ",\"message\":"); CpPutJStr(&b, g_cpLast.message, WLenA(g_cpLast.message)); }
    if (g_cpLast.error[0]) { CpPutS(&b, ",\"error\":"); CpPutJStr(&b, g_cpLast.error, WLenA(g_cpLast.error)); }
    if (g_cpLast.mode[0]) { CpPutS(&b, ",\"mode\":"); CpPutJStr(&b, g_cpLast.mode, WLenA(g_cpLast.mode)); }
    if (g_cpLast.match) { CpPutS(&b, ",\"match\":"); CpPutS(&b, g_cpLast.match); }
    if (g_cpLast.findings) { CpPutS(&b, ",\"findings\":"); CpPutS(&b, g_cpLast.findings); }
    CpPutS(&b, ",\"at\":"); CpPutI(&b, (int64_t)CpNowMs()); CpPutC(&b, '}');
    g_cpStateDirty = b.bad || !CpWriteFile(CpPath(L"state.json"), b.p, b.n);     /* (written again next tick if it failed) */
    CpFree(&b);
}
/* setState(state, extra): everything not given is cleared, as a new object in rvng.js is */
static void CpSetState(const char* state, const char* message, const char* error, const char* match, const char* mode, const char* findings)
{
    char* m = match ? CpDup(match, WLenA(match)) : NULL;
    char* f = findings ? CpDup(findings, WLenA(findings)) : NULL;
    free(g_cpLast.match); free(g_cpLast.findings);
    g_cpLast.match = m; g_cpLast.findings = f;
    CpCopy(g_cpLast.state, sizeof(g_cpLast.state), state);
    CpCopy(g_cpLast.message, sizeof(g_cpLast.message), message);
    CpCopy(g_cpLast.error, sizeof(g_cpLast.error), error);
    CpCopy(g_cpLast.mode, sizeof(g_cpLast.mode), mode);
    CpWriteState();
}

/* show(q, message): q is a /api/queue/status answer */
static void CpShow(CpJ q, const char* message)
{
    char state[24], mode[16]; CpJ mv; int64_t waiting = 0;
    CpMemberStr(q, "state", state, sizeof(state));
    CpMemberStr(q, "mode", mode, sizeof(mode));
    char* match = CpMember(q, "match", &mv) && CpIsObj(mv) ? CpDup(mv.p, (size_t)(mv.e - mv.p)) : NULL;
    { CpJ w; if (CpMember(q, "waitingSec", &w)) CpInt(w, &waiting); }
    CpCopy(g_cpCur.state, sizeof(g_cpCur.state), state[0] ? state : "idle");
    free(g_cpCur.match); g_cpCur.match = match;
    CpCopy(g_cpCur.mode, sizeof(g_cpCur.mode), mode);
    char msg[320];
    if (!WLenA(state) || CpIEq(state, "idle")) { CpSetState(g_cpCur.state, message ? message : "Ready", "", NULL, NULL, NULL); return; }
    if (CpIEq(state, "matched")) {
        if (message) CpCopy(msg, sizeof(msg), message);
        else {
            char id[80] = "", ms[32] = ""; CpJ mj = CpWhole(match, match ? WLenA(match) : 0);
            CpMemberStr(mj, "id", id, sizeof(id)); CpMemberStr(mj, "state", ms, sizeof(ms));
            CpBuf t = { 0 }; CpPutS(&t, "Match "); CpPutS(&t, id); CpPutS(&t, " ("); CpPutS(&t, ms); CpPutS(&t, ")"); CpCopy(msg, sizeof(msg), t.p); CpFree(&t);
        }
        CpSetState("matched", msg, "", match, NULL, NULL);
    } else if (CpIEq(state, "queued")) {
        if (message) CpCopy(msg, sizeof(msg), message);
        else { CpBuf t = { 0 }; CpPutS(&t, "Searching... "); CpPutI(&t, waiting); CpPutS(&t, "s"); CpCopy(msg, sizeof(msg), t.p); CpFree(&t); }
        CpSetState("queued", msg, "", NULL, mode[0] ? mode : NULL, NULL);
    } else CpSetState(state, message ? message : "Ready", "", NULL, NULL, NULL);
}
static void CpShowCurrent(const char* message)               /* show(current): from what g_cpCur holds */
{
    CpBuf q = { 0 };
    CpPutS(&q, "{\"state\":"); CpPutJStr(&q, g_cpCur.state, WLenA(g_cpCur.state));
    if (g_cpCur.mode[0]) { CpPutS(&q, ",\"mode\":"); CpPutJStr(&q, g_cpCur.mode, WLenA(g_cpCur.mode)); }
    if (g_cpCur.match) { CpPutS(&q, ",\"match\":"); CpPutS(&q, g_cpCur.match); }
    CpPutS(&q, ",\"waitingSec\":0}");
    if (!q.bad) CpShow(CpWhole(q.p, q.n), message);
    CpFree(&q);
}

/* resync(message): ask the server where this pilot stands; back off (2 s, doubling, at most a minute) while it fails */
static int CpResync(const char* message, CpErr* err)
{
    CpBuf out = { 0 };
    int ok = CpCall("GET", "/api/queue/status", NULL, 0, &out, err);
    if (ok) { CpShow(CpWhole(out.p, out.n), message); g_cpUnsynced.on = 0; }
    else {
        uint64_t delay = g_cpUnsynced.on ? (g_cpUnsynced.delay * 2 > 60000 ? 60000 : g_cpUnsynced.delay * 2) : 2000;
        g_cpUnsynced.on = 1; g_cpUnsynced.delay = delay; g_cpUnsynced.at = GetTickCount64() + delay;
    }
    CpFree(&out);
    return ok;
}

/* fail(e): keep what the mod shows, with the error; a transient state goes back to where the server has this pilot */
static void CpFailTick(const CpErr* e)
{
    int transient = CpIEq(g_cpLast.state, "scanning") || (CpIEq(g_cpLast.state, "waiting") && !g_cpRetry.on);
    if (transient) CpShowCurrent(NULL);
    CpCopy(g_cpLast.error, sizeof(g_cpLast.error), e->msg);
    CpWriteState();
}

/* Rejections of the content itself: the file is set aside as <name>.failed. Anything else keeps it for the next tick. */
static int CpPermanent(int s) { return s == 400 || s == 403 || s == 404 || s == 409 || s == 410 || s == 413 || s == 422; }
static void CpFinish(const wchar_t* name, int ok)
{
    const wchar_t* f = CpPath(name);
    if (ok) { DeleteFileW(f); return; }
    static wchar_t to[PATH_CAP]; size_t n = WLen(f);
    if (n + 8 >= PATH_CAP) return;
    memcpy(to, f, n * 2); memcpy(to + n, L".failed", 16);
    MoveFileExW(f, to, MOVEFILE_REPLACE_EXISTING);
}

/* queueUp(req): scan, report, join */
static int CpQueueUp(const char* req, CpErr* err)
{
    CpSetState("scanning", "Verifying game files...", "", NULL, NULL, NULL);
    CpJ rq = CpWhole(req, WLenA(req));
    CpBuf report = { 0 }, out = { 0 };
    int ok = 0;
    if (!CpBuildReport(&report)) { CpFail(err, 0, "the file scan failed"); goto caught; }
    if (!CpCall("POST", "/api/integrity/report", report.p, report.n, &out, err)) goto caught;
    {
        CpJ res = CpWhole(out.p, out.n);
        char verdict[24], token[200];
        CpMemberStr(res, "verdict", verdict, sizeof(verdict));
        if (!CpIEq(verdict, "clean")) {
            CpCopy(g_cpCur.state, sizeof(g_cpCur.state), "rejected"); free(g_cpCur.match); g_cpCur.match = NULL; g_cpCur.mode[0] = 0;
            /* the first 20 findings */
            CpJ fv; CpBuf f = { 0 };
            CpPutC(&f, '[');
            if (CpMember(res, "findings", &fv)) {
                const char* p = CpWs(fv.p, fv.e);
                if (p < fv.e && *p == '[') {
                    ++p;
                    for (int i = 0; i < 20; ++i) {
                        p = CpWs(p, fv.e);
                        if (p >= fv.e || *p == ']') break;
                        const char* e = CpSkip(p, fv.e);
                        if (!e) break;
                        if (i) CpPutC(&f, ',');
                        CpPut(&f, p, (size_t)(e - p));
                        p = CpWs(e, fv.e);
                        if (p < fv.e && *p == ',') ++p; else break;
                    }
                }
            }
            CpPutC(&f, ']');
            CpSetState("rejected", "Integrity check failed", "", NULL, NULL, f.bad ? "[]" : f.p);
            CpFree(&f);
            ok = 1; goto end;
        }
        CpMemberStr(res, "integrityToken", token, sizeof(token));
        char region[24] = "", mode[16] = "";
        CpMemberStr(rq, "region", region, sizeof(region));
        CpMemberStr(rq, "mode", mode, sizeof(mode));
        for (char* p = region; *p; ++p) *p = (char)CpLower(*p);
        for (char* p = mode; *p; ++p) *p = (char)CpLower(*p);
        CpBuf body = { 0 };
        CpPutS(&body, "{\"integrityToken\":"); CpPutJStr(&body, token, WLenA(token));
        CpPutS(&body, ",\"region\":"); CpPutJStr(&body, region[0] ? region : "global", WLenA(region[0] ? region : "global"));
        if (mode[0]) { CpPutS(&body, ",\"mode\":"); CpPutJStr(&body, mode, WLenA(mode)); }
        CpPutC(&body, '}');
        int joined = CpCall("POST", "/api/queue/join", body.p, body.n, &out, err);
        CpFree(&body);
        if (joined) {
            CpJ q = CpWhole(out.p, out.n); char st[24];
            CpMemberStr(q, "state", st, sizeof(st));
            CpShow(q, CpIEq(st, "queued") ? "Searching for opponent" : "Opponent found");
            ok = 1; goto end;
        }
        if (err->status == 409) { CpErr e2 = { 0 }; ok = CpResync("You already have an open match", &e2); if (!ok) *err = e2; else goto end; }
    }
caught:
    if (err->status == 429) {                       /* scans are spaced out: keep the request, repeat it when allowed */
        int wait = 5;
        for (const char* p = err->msg; *p; ++p) {
            if (*p >= '0' && *p <= '9') {
                int v = 0; const char* q = p;
                while (*q >= '0' && *q <= '9') { if (v < 100000) v = v * 10 + (*q - '0'); ++q; }
                if (*q == 's') { wait = v ? v : 5; break; }
                p = q - 1;
            }
        }
        if (wait > 60) wait = 60;
        free(g_cpRetry.req); g_cpRetry.req = CpDup(req, WLenA(req)); g_cpRetry.on = 1; g_cpRetry.at = GetTickCount64() + (uint64_t)wait * 1000;
        char msg[64]; CpBuf t = { 0 }; CpPutS(&t, "Scanning again in "); CpPutI(&t, wait); CpPutS(&t, "s"); CpCopy(msg, sizeof(msg), t.p); CpFree(&t);
        CpSetState("waiting", msg, err->msg, NULL, NULL, NULL);
        ok = 1; goto end;
    }
    /* never leave the transient 'scanning' behind: back to where the server has this pilot */
    CpSetState(g_cpCur.state, "Could not join the queue", err->msg, g_cpCur.match, NULL, NULL);
    ok = 0;
end:
    CpFree(&report); CpFree(&out);
    return ok;
}

/* submit(name, send, alreadyDone): 1 sent (res in out), 2 already done, 0 nothing to send, -1 failed (err) */
typedef int (*CpSendFn)(CpJ data, CpBuf* out, CpErr* err);
typedef int (*CpDoneFn)(const CpErr* e);
static int CpSubmit(const wchar_t* name, CpSendFn send, CpDoneFn done, char** dataOut, CpBuf* out, CpErr* err)
{
    size_t n = 0;
    char* data = CpReadFile(CpPath(name), 8u * 1024 * 1024, &n);
    if (!data) return 0;
    CpJ j = CpWhole(data, n);
    if (!CpIsObj(j)) { free(data); return 0; }                    /* (half-written or not JSON: as readJson's null) */
    int r;
    if (send(j, out, err)) { CpFinish(name, 1); r = 1; }
    else if (done(err)) { CpFinish(name, 1); r = 2; }
    else { if (CpPermanent(err->status)) CpFinish(name, 0); r = -1; }
    if (dataOut) *dataOut = data; else free(data);
    return r;
}
static int CpMatchPath(CpJ d, const char* tail, CpBuf* path)
{
    char id[128];
    CpJ v;
    if (!CpMember(d, "matchId", &v)) return 0;
    if (!CpStr(v, id, sizeof(id))) { int64_t k; if (!CpInt(v, &k)) return 0; CpBuf t = { 0 }; CpPutI(&t, k); CpCopy(id, sizeof(id), t.p); CpFree(&t); }
    CpPutS(path, "/api/matches/"); CpPutEnc(path, id); CpPutS(path, tail);
    return 1;
}
static int CpSendResult(CpJ d, CpBuf* out, CpErr* err)
{
    CpBuf path = { 0 }; int ok = 0;
    if (CpMatchPath(d, "/report", &path)) ok = CpCall("POST", path.p, d.p, (size_t)(d.e - d.p), out, err);
    else CpFail(err, 400, "result.json has no matchId");
    CpFree(&path); return ok;
}
static int CpDoneResult(const CpErr* e) { return e->status == 409 && CpContains(e->msg, "already submitted"); }
static int CpSendLobby(CpJ d, CpBuf* out, CpErr* err)
{
    CpBuf path = { 0 }, body = { 0 }; int ok = 0; char code[128] = "";
    CpMemberStr(d, "lobbyCode", code, sizeof(code));
    CpPutS(&body, "{\"lobbyCode\":"); CpPutJStr(&body, code, WLenA(code)); CpPutC(&body, '}');
    if (CpMatchPath(d, "/lobby", &path)) ok = CpCall("POST", path.p, body.p, body.n, out, err);
    else CpFail(err, 400, "lobby.json has no matchId");
    CpFree(&path); CpFree(&body); return ok;
}
static int CpSendLink(CpJ d, CpBuf* out, CpErr* err)
{
    CpBuf path = { 0 }, body = { 0 }; int ok = 0; char sid[64] = ""; CpJ v;
    if (CpMember(d, "steamId", &v) && !CpStr(v, sid, sizeof(sid))) { int64_t k; if (CpInt(v, &k)) { CpBuf t = { 0 }; CpPutI(&t, k); CpCopy(sid, sizeof(sid), t.p); CpFree(&t); } }
    CpPutS(&body, "{\"steamId\":"); CpPutJStr(&body, sid, WLenA(sid)); CpPutC(&body, '}');
    if (CpMatchPath(d, "/link", &path)) ok = CpCall("POST", path.p, body.p, body.n, out, err);
    else CpFail(err, 400, "link.json has no matchId");
    CpFree(&path); CpFree(&body); return ok;
}
static int CpDone409(const CpErr* e) { return e->status == 409; }

static int CpInList(const char* s) { return CpIEq(s, "queued") || CpIEq(s, "matched"); }
static void CpMatchId(const char* match, char* id, size_t cap) { CpMemberStr(CpWhole(match, match ? WLenA(match) : 0), "id", id, cap); }

/* sendResult(): the finished match's log, archived first */
static int CpSendResultFile(CpErr* err)
{
    size_t n = 0;
    char* raw = CpReadFile(CpPath(L"result.json"), 8u * 1024 * 1024, &n);
    if (!raw) return 1;
    CpJ j = CpWhole(raw, n);
    if (!CpIsObj(j)) { free(raw); return 1; }
    char id[128] = "unknown", safe[128]; size_t k = 0;
    { CpJ v; if (CpMember(j, "matchId", &v)) { if (!CpStr(v, id, sizeof(id))) { int64_t x; if (CpInt(v, &x)) { CpBuf t = { 0 }; CpPutI(&t, x); CpCopy(id, sizeof(id), t.p); CpFree(&t); } } } }
    for (const char* p = id; *p && k < sizeof(safe) - 1; ++p) if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_' || *p == '-') safe[k++] = *p;
    safe[k] = 0;
    CreateDirectoryW(CpPath(L"archive"), NULL);
    { wchar_t name[200]; CpBuf t = { 0 }; CpPutS(&t, "archive\\"); CpPutS(&t, safe); CpPutS(&t, ".json");
      CpToW(t.p, t.n, name, 200); CpFree(&t); CpWriteFile(CpPath(name), raw, n); }
    free(raw);

    CpBuf out = { 0 }; char* data = NULL;
    int r = CpSubmit(L"result.json", CpSendResult, CpDoneResult, &data, &out, err);
    if (r <= 0) { free(data); CpFree(&out); return r == 0; }
    char sid[128] = "";
    { CpJ v; CpJ dj = CpWhole(data, WLenA(data)); if (CpMember(dj, "matchId", &v) && !CpStr(v, sid, sizeof(sid))) { int64_t x; if (CpInt(v, &x)) { CpBuf t = { 0 }; CpPutI(&t, x); CpCopy(sid, sizeof(sid), t.p); CpFree(&t); } } }
    char sent[160], rs[32] = "";
    if (r == 1) { CpMemberStr(CpWhole(out.p, out.n), "state", rs, sizeof(rs)); CpBuf t = { 0 }; CpPutS(&t, "Result submitted ("); CpPutS(&t, rs); CpPutS(&t, ")"); CpCopy(sent, sizeof(sent), t.p); CpFree(&t); }
    else CpCopy(sent, sizeof(sent), "Result already submitted");
    char curId[128] = ""; CpMatchId(g_cpCur.match, curId, sizeof(curId));
    if (CpInList(g_cpCur.state) && !(g_cpCur.match && CpIEq(curId, sid))) {
        CpBuf t = { 0 }; CpPutS(&t, sent); CpPutS(&t, " for "); CpPutS(&t, sid); CpPutS(&t, "; ");
        if (CpIEq(g_cpCur.state, "matched")) { char ms[32] = ""; CpMemberStr(CpWhole(g_cpCur.match, g_cpCur.match ? WLenA(g_cpCur.match) : 0), "state", ms, sizeof(ms));
            CpPutS(&t, "Match "); CpPutS(&t, curId); CpPutS(&t, " ("); CpPutS(&t, ms); CpPutS(&t, ")"); }
        else CpPutS(&t, "Searching for opponent");
        CpSetState(g_cpCur.state, t.p, "", g_cpCur.match, NULL, NULL);
        CpFree(&t);
    } else {
        CpCopy(g_cpCur.state, sizeof(g_cpCur.state), "reported"); free(g_cpCur.match); g_cpCur.match = NULL; g_cpCur.mode[0] = 0;
        CpSetState("reported", sent, "", r == 1 && CpIsObj(CpWhole(out.p, out.n)) ? out.p : NULL, NULL, NULL);
    }
    free(data); CpFree(&out);
    return 1;
}

/* (0.5.4) POST /api/matches/<id>/leave: this pilot left that match before its result. 1 when the server has it (or
 * refused it for good: not this pilot's, over), 0 on a network error or a server error (to be tried again). */
static int CpLeaveMatch(const char* id, CpErr* err)
{
    CpBuf path = { 0 }, out = { 0 };
    CpPutS(&path, "/api/matches/"); CpPutEnc(&path, id); CpPutS(&path, "/leave");
    int ok = !path.bad && CpCall("POST", path.p, "{}", 2, &out, err);
    if (ok) CP_LOG(L"companion: left match %s", CpW(id));
    else if (err->status && CpPermanent(err->status)) { CP_LOG(L"companion: leaving match %s refused (%d)", CpW(id), err->status); ok = 1; }
    CpFree(&path); CpFree(&out);
    return ok;
}

/* (0.5.4) once, when the companion first connects (the game has just started): a match still open for this pilot
 * belongs to an earlier game session (it crashed or was closed in the lobby or the match), so it is left, not rejoined
 * (2026-11-28: both games rejoined a crashed lobby on every start, until the server's sweep 25 minutes later) */
static void CpLeaveStale(void)
{
    CpBuf out = { 0 }; CpErr err = { 0 };
    if (CpCall("GET", "/api/queue/status", NULL, 0, &out, &err)) {
        CpJ q = CpWhole(out.p, out.n), m; char st[24] = "", id[64] = "", ms[24] = "";
        CpMemberStr(q, "state", st, sizeof(st));
        if (CpIEq(st, "matched") && CpMember(q, "match", &m) && CpIsObj(m)) {
            CpMemberStr(m, "id", id, sizeof(id));
            CpMemberStr(m, "state", ms, sizeof(ms));
            if (id[0] && (CpIEq(ms, "pending") || CpIEq(ms, "live"))) {
                CP_LOG(L"companion: match %s is still open from an earlier game session: leaving it", CpW(id));
                CpErr e2 = { 0 };
                CpLeaveMatch(id, &e2);
            }
        }
    }
    CpFree(&out);
}

static int CpAfterResult(CpErr* err)
{
    size_t n = 0;
    char* req = CpReadFile(CpPath(L"request.json"), 64 * 1024, &n);
    if (req && !CpIsObj(CpWhole(req, n))) { free(req); req = NULL; }     /* (half-written: read again next tick) */
    if (req) { DeleteFileW(CpPath(L"request.json")); g_cpRetry.on = 0; free(g_cpRetry.req); g_cpRetry.req = NULL; }
    else if (g_cpRetry.on && GetTickCount64() >= g_cpRetry.at) { req = g_cpRetry.req; g_cpRetry.req = NULL; g_cpRetry.on = 0; }
    if (req) {
        char action[16] = "";
        CpMemberStr(CpWhole(req, WLenA(req)), "action", action, sizeof(action));
        if (CpIEq(action, "cancel")) {
            CpBuf out = { 0 }; CpErr ignore = { 0 };
            CpCall("POST", "/api/queue/leave", NULL, 0, &out, &ignore); CpFree(&out);
            if (!CpResync("Left queue", err)) { free(req); return 0; }
            if (CpIEq(g_cpCur.state, "matched")) CpSetState("matched", "An opponent was already found: the match stays open", "", g_cpCur.match, NULL, NULL);
        }
        if (CpIEq(action, "leave")) {
            /* (0.5.4) the mod left a match before its result (the lobby left, the link lost): the server closes it
             * once both pilots have; a network failure keeps the request for the next try */
            char id[64] = "";
            CpMemberStr(CpWhole(req, WLenA(req)), "matchId", id, sizeof(id));
            if (id[0] && !CpLeaveMatch(id, err)) {
                g_cpRetry.on = 1; g_cpRetry.req = req; g_cpRetry.at = GetTickCount64() + 2000;
                return 0;
            }
            CpBuf out = { 0 }; CpErr ignore = { 0 };
            CpCall("POST", "/api/queue/leave", NULL, 0, &out, &ignore); CpFree(&out);
            if (!CpResync("Left the match", err)) { free(req); return 0; }
        }
        if (CpIEq(action, "queue") && !CpQueueUp(req, err)) { free(req); return 0; }
        free(req);
    }
    if (CpInList(g_cpCur.state)) {
        CpBuf out = { 0 };
        char was[24]; CpCopy(was, sizeof(was), g_cpCur.state);
        if (!CpCall("GET", "/api/queue/status", NULL, 0, &out, err)) { CpFree(&out); return 0; }
        CpJ q = CpWhole(out.p, out.n); char st[24];
        CpMemberStr(q, "state", st, sizeof(st));
        if (CpIEq(st, "idle")) CpShow(q, CpIEq(was, "queued") ? "Queue timed out" : "Match closed"); else CpShow(q, NULL);
        CpFree(&out);
    }
    CpBuf out = { 0 };
    int r = CpSubmit(L"lobby.json", CpSendLobby, CpDone409, NULL, &out, err);
    if (r >= 0) r = CpSubmit(L"link.json", CpSendLink, CpDone409, NULL, &out, err);
    CpFree(&out);
    return r >= 0;
}

/* tick(): a pending result first (it can settle the match that decides where the pilot is queued), then the rest */
static int CpTick(CpErr* err)
{
    if (g_cpUnsynced.on && GetTickCount64() >= g_cpUnsynced.at && !CpResync("Reconnected", err)) return 0;
    CpErr resultErr = { 0 };
    int resultOk = CpSendResultFile(&resultErr);
    CpErr afterErr = { 0 };
    if (!CpAfterResult(&afterErr)) {
        if (!resultOk) {
            CpBuf t = { 0 }; CpPutS(&t, resultErr.msg); CpPutS(&t, "; "); CpPutS(&t, afterErr.msg);
            err->status = afterErr.status; CpCopy(err->msg, sizeof(err->msg), t.p); CpFree(&t);
        } else *err = afterErr;
        return 0;
    }
    if (!resultOk) { *err = resultErr; return 0; }
    return 1;
}

/* ---- no account yet: the sign-up, and the answer to any other request ------------------------------------------ */
#define CP_DEFAULT_SERVER "https://playrvngpvp.org"
static void CpServerFor(char* out, size_t cap)                /* where a sign-up goes */
{
    CpCopy(out, cap, CP_DEFAULT_SERVER);
#ifdef CP_TEST_SERVER_FILE                                     /* (tests only: bridge\server.txt names this PC's server) */
    size_t n = 0; char* t = CpReadFile(CpPath(L"server.txt"), 300, &n);
    if (t) { while (n && (t[n - 1] == '\n' || t[n - 1] == '\r' || t[n - 1] == ' ')) t[--n] = 0; CpCopy(out, cap, t); free(t); }
#endif
}
static const char kCpSignedOut[] = "No RVNG account on this PC yet. Sign up at playrvngpvp.org, then save credentials.json in "
                                   "the game folder's ProjectRVNG\\bridge folder.";
/* request.json while signed out: { action: "register", name } signs up (the server's own name rules), else the menu is
 * told there's no account. The new account is saved as bridge\credentials.json, the same file the website gives. */
static void CpSignedOutRequest(void)
{
    size_t n = 0;
    char* req = CpReadFile(CpPath(L"request.json"), 64 * 1024, &n);
    if (!req) return;
    CpJ rq = CpWhole(req, n);
    if (!CpIsObj(rq)) { free(req); return; }
    DeleteFileW(CpPath(L"request.json"));
    char action[16] = "", name[64] = "", server[300];
    CpMemberStr(rq, "action", action, sizeof(action));
    CpMemberStr(rq, "name", name, sizeof(name));
    free(req);
    if (!CpIEq(action, "register") || !name[0]) { CpSetState("signedout", kCpSignedOut, "", NULL, NULL, NULL); return; }
    CpServerFor(server, sizeof(server));
    if (!CpParseServer(server)) { CpSetState("signedout", "The sign-up server address is not usable.", "", NULL, NULL, NULL); return; }
    CpBuf body = { 0 }, out = { 0 }; CpErr err = { 0 };
    CpPutS(&body, "{\"name\":"); CpPutJStr(&body, name, WLenA(name)); CpPutC(&body, '}');
    int ok = CpCall("POST", "/api/players/register", body.p, body.n, &out, &err);
    CpFree(&body);
    if (!ok) { CpSetState("signedout", "Sign-up failed.", err.msg, NULL, NULL, NULL); CpFree(&out); return; }
    CpJ r = CpWhole(out.p, out.n);
    char key[128], secret[128], nm[64], status[24]; int64_t id = 0; CpJ v;
    CpMemberStr(r, "apiKey", key, sizeof(key)); CpMemberStr(r, "apiSecret", secret, sizeof(secret));
    CpMemberStr(r, "name", nm, sizeof(nm)); CpMemberStr(r, "status", status, sizeof(status));
    if (CpMember(r, "id", &v)) CpInt(v, &id);
    CpBuf c = { 0 };
    CpPutS(&c, "{\n  \"server\": "); CpPutJStr(&c, server, WLenA(server));
    CpPutS(&c, ",\n  \"apiKey\": "); CpPutJStr(&c, key, WLenA(key));
    CpPutS(&c, ",\n  \"apiSecret\": "); CpPutJStr(&c, secret, WLenA(secret));
    CpPutS(&c, ",\n  \"playerId\": "); CpPutI(&c, id);
    CpPutS(&c, ",\n  \"name\": "); CpPutJStr(&c, nm, WLenA(nm)); CpPutS(&c, "\n}\n");
    int saved = key[0] && secret[0] && !c.bad && CpWriteFile(CpPath(L"credentials.json"), c.p, c.n);
    CpFree(&c); CpFree(&out);
    if (!saved) { CpSetState("signedout", "Signed up, but credentials.json could not be saved.", "", NULL, NULL, NULL); return; }
    CP_LOG(L"companion: signed up as %s", CpW(nm));
    CpLoadAccount();
    char msg[160]; CpBuf t = { 0 }; CpPutS(&t, "Signed up as "); CpPutS(&t, nm);
    CpPutS(&t, CpIEq(status, "pending") ? ". An admin has to let you in before you can queue." : ". Press to queue.");
    CpCopy(msg, sizeof(msg), t.p); CpFree(&t);
    CpSetState("idle", msg, "", NULL, NULL, NULL);
}

/* ---- the thread ---------------------------------------------------------------------------------------------------- */
static volatile int32_t g_cpOn, g_cpTicks, g_cpPassive;

/* The Node companion's heartbeat: bridge\companion.alive holds its last tick's time (ms). Fresh: stay passive. */
static int CpNodeAlive(void)
{
    size_t n = 0;
    char* t = CpReadFile(CpPath(L"companion.alive"), 64, &n);
    if (!t) return 0;
    int64_t at = 0; CpJ j = { t, t + n }; CpInt(j, &at); free(t);
    int64_t now = (int64_t)CpNowMs();
    return at > 0 && now - at < 5000 && now - at > -5000;
}

/* the game root: the mod folder is <root>\Game\Binaries\Win64\ue4ss\Mods\ProjectRVNG */
static int CpPaths(const wchar_t* modRoot)
{
    memcpy(g_cpRoot, modRoot, (WLen(modRoot) + 1) * 2);
    for (int cut = 0; cut < 6; ++cut) { wchar_t* s = g_cpRoot + WLen(g_cpRoot); while (s > g_cpRoot && *s != L'\\' && *s != L'/') --s; if (s == g_cpRoot) return 0; *s = 0; }
    static wchar_t game[PATH_CAP];
    if (!PathJoin(game, g_cpRoot, L"Game")) return 0;
    DWORD a = GetFileAttributesW(game);
    if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) return 0;
    static wchar_t pr[PATH_CAP];
    if (!PathJoin(pr, g_cpRoot, L"ProjectRVNG") || !PathJoin(g_cpBridge, g_cpRoot, L"ProjectRVNG\\bridge")) return 0;
    CreateDirectoryW(pr, NULL);
    CreateDirectoryW(g_cpBridge, NULL);
    return 1;
}

/* one second of the companion: 1 when it did something (an account, and no Node companion running) */
static uint64_t g_cpStart, g_cpWarmAt;
static int g_cpConnected;
static int CpStep(void)
{
    if (!g_cpAcct.loaded) {
        static uint64_t nextTry;
        if (GetTickCount64() >= nextTry) { nextTry = GetTickCount64() + 5000; CpLoadAccount(); }
        if (!g_cpAcct.loaded) { if (!CpNodeAlive()) CpSignedOutRequest(); return 0; }
    }
    if (CpNodeAlive()) {
        if (!g_cpPassive) CP_LOG(L"companion: the Node companion is running; the runtime's stays passive");
        g_cpPassive = 1; g_cpConnected = 0;
        return 0;
    }
    if (g_cpPassive) { CP_LOG(L"companion: the Node companion stopped; the runtime's takes over"); g_cpPassive = 0; }
    CpErr err = { 0 };
    if (!g_cpConnected) {
        g_cpConnected = 1;
        static int staleChecked;                       /* (once per game: not again after a Node companion hands back) */
        if (!staleChecked) { staleChecked = 1; CpLeaveStale(); }
        if (!CpResync("Companion connected", &err)) CpSetState("idle", "Companion connected (server unreachable)", err.msg, NULL, NULL, NULL);
        return 1;
    }
    /* the warm-up scan: once, at the menu, so the first queue press finds the cache filled */
    if (g_cpWarmAt && GetTickCount64() >= g_cpWarmAt && !CP_BUSY() && CpIEq(g_cpLast.state, "idle")) {
        g_cpWarmAt = 0;
        g_cpWarming = 1; g_cpWarmShown = 0;
        CpBuf files = { 0 }; CpScan(&files, NULL, NULL); CpFree(&files);
        g_cpWarming = 0;
    }
    if (g_cpStateDirty) CpWriteState();
    if (!CpTick(&err)) {
        CP_LOG(L"companion: %s", CpW(err.msg));
        CpFailTick(&err);
    }
    __sync_fetch_and_add(&g_cpTicks, 1);
    return 1;
}

static DWORD WINAPI CpThread(void* arg)
{
    (void)arg;
    SetThreadPriority(GetCurrentThread(), CP_BACKGROUND_BEGIN);        /* low CPU and disk priority for everything below */
    if (!CpCryptoInit()) { CP_LOG(L"companion: Windows crypto (BCrypt) unavailable; off"); return 0; }
    g_cpStart = GetTickCount64();
    g_cpWarmAt = g_cpStart + 30000;
    g_cpOn = 1;
    for (;;) {
        CpStep();
        Sleep(1000);
    }
}

/* from start_mod: finds the bridge and starts the thread (it waits for credentials.json by itself) */
static void CpStart(const wchar_t* modRoot)
{
    if (!CpPaths(modRoot)) { CP_LOG(L"companion: the game folder was not found above the mod folder; off"); return; }
    HANDLE th = CreateThread(NULL, 0, CpThread, NULL, 0, NULL);
    if (th) CloseHandle(th); else CP_LOG(L"companion: could not start its thread");
}

#endif /* RVNG_COMPANION_H */
