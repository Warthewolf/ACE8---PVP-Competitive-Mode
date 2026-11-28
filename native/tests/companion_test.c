/* companion_test.c : the runtime's companion (companion.h) outside the game. Built by tests/companion.sh.
 *   companion_test.exe unit                         offline checks: the JSON reader, the scan rules, the server URL
 *   companion_test.exe run <mod folder> <seconds>   the bridge itself, against a server on this PC (tests/companion.test.js):
 *                                                   it ticks every 250 ms, logs to stdout, and stops early when
 *                                                   <bridge>\stop appears. A file <bridge>\busy stands for a match being on. */
#define IMPORT
#define CP_TEST_SERVER_FILE      /* (bridge\server.txt: the sign-up goes to the test server) */
#include "../rvng_rt.c"

IMPORT HANDLE   WINAPI GetStdHandle(DWORD n);
IMPORT void     WINAPI ExitProcess(uint32_t code);
IMPORT wchar_t* WINAPI GetCommandLineW(void);

void* UE4SS_ModBase_Ctor(void* self) { return self; }
void  UE4SS_ModBase_Dtor(void* self) { (void)self; }

static int g_fail, g_pass;
static void Out(const char* s) { DWORD put; WriteFile(GetStdHandle((DWORD)-11), s, (DWORD)WLenA(s), &put, NULL); }
#define CHECK(cond, what) do { if (cond) ++g_pass; else { ++g_fail; Out("FAIL: "); Out(what); Out("\n"); } } while (0)

static int JEq(CpJ v, const char* text) { size_t n = WLenA(text); return (size_t)(v.e - v.p) == n && memcmp(v.p, text, n) == 0; }

static void Unit(void)
{
    /* the JSON reader */
    const char* doc = "{ \"a\" : 1, \"s\":\"x\\\"y\\u00e9\\ud83d\\ude00\", \"o\":{\"k\":[1,{\"z\":\"}\"}],\"m\":\"v\"}, \"n\":null, \"neg\":-42 }";
    CpJ j = CpWhole(doc, WLenA(doc)), v;
    char s[64]; int64_t k = 0;
    CHECK(CpMember(j, "a", &v) && JEq(v, "1"), "number member");
    CHECK(CpMember(j, "s", &v) && CpStr(v, s, sizeof(s)) && memcmp(s, "x\"y\xc3\xa9\xf0\x9f\x98\x80", 9) == 0 && !s[9], "string escapes and surrogates");
    CHECK(CpMember(j, "o", &v) && CpIsObj(v), "object member");
    CHECK(CpMember(v, "m", &v) && CpStr(v, s, sizeof(s)) && s[0] == 'v' && !s[1], "nested member after a bracket inside a string");
    CHECK(CpMember(j, "n", &v) && JEq(v, "null"), "null");
    CHECK(CpMember(j, "neg", &v) && CpInt(v, &k) && k == -42, "negative number");
    CHECK(!CpMember(j, "missing", &v), "missing member");
    CHECK(CpInt(CpWhole("99999999999999999999999999", 26), &k) && k > 0, "a huge number doesn't overflow");
    CHECK(!CpMember(CpWhole("{\"a\":", 5), "a", &v), "cut-off object");
    CHECK(!CpIsObj(CpWhole("[1]", 3)) && !CpIsObj(CpWhole(NULL, 0)), "not an object");
    CHECK(CpStr(CpWhole("\"abcdef\"", 8), s, 4) && s[0] == 'a' && s[2] == 'c' && !s[3], "a long string is cut, still ended");
    CpBuf b = { 0 };
    CpPutJStr(&b, "q\"\\\n\x01", 5);
    CHECK(b.p && memcmp(b.p, "\"q\\\"\\\\\\u000a\\u0001\"", 19) == 0, "string writer escapes");
    CpFree(&b);

    /* the scan rules (client/lib/scan.js) */
    CHECK(CpExcluded("Saved/Config/Game.ini") && CpExcluded("Game/Saved/Logs/x.txt") && CpExcluded("saved"), "Saved folders");
    CHECK(!CpExcluded("Game/Content/Paks/~mods/Saved/x.ini"), "a deeper folder named Saved is scanned");
    CHECK(!CpExcluded("Game/Saved/evil.dll") && !CpExcluded("Saved/x.PAK"), "loadable files are always scanned");
    CHECK(CpExcluded("ProjectRVNG/bridge/state.json") && CpExcluded("projectrvng/bridge") && !CpExcluded("ProjectRVNG/bridgex/a.txt"), "the bridge");
    CHECK(CpExcluded("a/b/UE4SS.log") && CpExcluded("x.DMP") && CpExcluded(".rvng-cache.json") && !CpExcluded("a/.rvng-cache.json"), "logs, dumps, the Node cache");
    CHECK(!CpExcluded("Game/Binaries/Win64/AceCombat8.exe") && !CpExcluded("Game/Binaries/Win64/ue4ss/UE4SS-settings.ini"), "game files");
    CHECK(CpNeverRead(L"EasyAntiCheat") && CpNeverRead(L"easyanticheat") && CpNeverRead(L"start_protected_game.exe") && !CpNeverRead(L"Game"), "never read");
    CHECK(CpNeverRead(L"ACZero") && CpNeverRead(L"aczero") && !CpNeverRead(L"ACZeroX") && !CpNeverRead(L"Zero"), "never read: ACZero (0.5.1)");

    /* the server: an origin, https or this PC */
    CHECK(CpParseServer("https://playrvngpvp.org") && g_cpAcct.secure && g_cpAcct.port == 443 && WEq(g_cpAcct.host, L"playrvngpvp.org"), "https origin");
    CHECK(CpParseServer("https://playrvngpvp.org/") && CpParseServer("http://127.0.0.1:8787") && !g_cpAcct.secure && g_cpAcct.port == 8787, "trailing slash, local http");
    CHECK(!CpParseServer("http://playrvngpvp.org") && !CpParseServer("ftp://x") && !CpParseServer("https://x.org/api") && !CpParseServer("https://:1")
          && !CpParseServer("https://x.org:99999"), "refused servers");

    /* crypto: SHA-256 of "abc" and a 16-byte nonce */
    char hex[65], nonce[32];
    CHECK(CpCryptoInit(), "BCrypt");
    CHECK(CpDigest(g_cpSha, NULL, 0, "abc", 3, hex) && memcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", 64) == 0, "sha256");
    CHECK(CpDigest(g_cpHmac, (const uint8_t*)"key", 3, "The quick brown fox jumps over the lazy dog", 43, hex)
          && memcmp(hex, "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8", 64) == 0, "hmac-sha256");
    CHECK(CpB64Url(nonce, 16) && WLenA(nonce) == 22, "nonce");
    /* fuzz: random and cut-off JSON through every reader, in buffers exactly as long as the text (VirtualAlloc'd up to
     * a no-access page, so one byte read past the end crashes the test, as it would the game) */
    {
        uint8_t* pages = (uint8_t*)VirtualAlloc(NULL, 0x20000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        DWORD old; VirtualProtect(pages + 0x10000, 0x10000, PAGE_NOACCESS, &old);
        static const char* const seeds[] = {
            "{\"state\":\"matched\",\"match\":{\"id\":\"m_1\",\"state\":\"live\",\"lobbyCode\":\"ROOM\",\"link\":{\"peer\":\"7656\"}},\"waitingSec\":12}",
            "{\"verdict\":\"rejected\",\"findings\":[{\"code\":\"x\",\"path\":\"a\\\\b\\u00e9\"},{\"code\":\"y\"}],\"integrityToken\":\"t\"}",
            "{\"error\":\"too soon: wait 12s\",\"a\":[[[[{\"b\":\"]}\"}]]]],\"n\":-0.5e3,\"t\":true}",
        };
        uint32_t rnd = 12345;
        int crashes = 0;
        for (int iter = 0; iter < 40000; ++iter) {
            const char* seed = seeds[iter % 3];
            size_t n = WLenA(seed);
            static char t[512];
            memcpy(t, seed, n);
            rnd = rnd * 1103515245u + 12345u;
            size_t cut = (rnd >> 8) % (n + 1);                       /* cut off anywhere */
            for (int k = 0; k < (int)((rnd >> 20) % 4); ++k) {        /* and up to 3 bytes changed */
                rnd = rnd * 1103515245u + 12345u;
                t[(rnd >> 9) % n] = (char)("{}[]\",:\\u0aZ \x80"[(rnd >> 4) % 15]);
            }
            char* at = (char*)pages + 0x10000 - cut;                 /* the text ends at the no-access page */
            memcpy(at, t, cut);
            CpJ j = CpWhole(at, cut), v, w;
            char out[64]; int64_t num;
            static const char* const keys[] = { "state", "match", "findings", "error", "id", "link", "a", "n", "zz" };
            for (int k = 0; k < 9; ++k) {
                if (CpMember(j, keys[k], &v)) {
                    CpStr(v, out, sizeof(out)); CpInt(v, &num); CpIsObj(v);
                    if (CpMember(v, "id", &w)) CpStr(w, out, sizeof(out));
                    if (CpMember(v, "peer", &w)) CpStr(w, out, sizeof(out));
                }
            }
            CpStr(j, out, sizeof(out));
            CpSkip(at, at + cut);
        }
        CHECK(!crashes, "fuzz: 40,000 random and cut-off inputs, nothing read past the end");
    }

    CpBuf e = { 0 }; CpPutEnc(&e, "m_1 a/b?");
    CHECK(e.p && memcmp(e.p, "m_1%20a%2Fb%3F", 14) == 0 && !e.p[14], "encodeURIComponent");
    CpFree(&e);
}

static int CpExists_(const wchar_t* path) { return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES; }
static int Arg(const wchar_t** p, wchar_t* out, size_t cap)
{
    const wchar_t* s = *p; size_t n = 0;
    while (*s == L' ') ++s;
    if (!*s) return 0;
    int q = *s == L'"'; if (q) ++s;
    while (*s && (q ? *s != L'"' : *s != L' ')) { if (n + 1 < cap) out[n++] = *s; ++s; }
    if (q && *s) ++s;
    out[n] = 0; *p = s;
    return 1;
}

/* stands in for the game's match flag: set from another thread, as the match hooks set it in the game */
static wchar_t g_busyPath[PATH_CAP];
static DWORD WINAPI BusyWatch(void* arg) { (void)arg; for (;;) { g_matchOn = CpExists_(g_busyPath); Sleep(50); } }

void TestMain(void)
{
    g_log = GetStdHandle((DWORD)-11);
    const wchar_t* cl = GetCommandLineW();
    static wchar_t exe[PATH_CAP], mode[16], mod[PATH_CAP], secs[16];
    Arg(&cl, exe, PATH_CAP);
    if (!Arg(&cl, mode, 16) || WEq(mode, L"unit")) {
        Unit();
        char line[64]; CpBuf t = { 0 }; CpPutS(&t, "companion_test: "); CpPutI(&t, g_pass); CpPutS(&t, " passed, "); CpPutI(&t, g_fail); CpPutS(&t, " failed\n");
        CpCopy(line, sizeof(line), t.p); Out(line); CpFree(&t);
        ExitProcess(g_fail ? 1 : 0);
    }
    if (!Arg(&cl, mod, PATH_CAP) || !Arg(&cl, secs, 16)) { Out("usage: companion_test run <mod folder> <seconds>\n"); ExitProcess(2); }
    uint32_t seconds = 0; for (const wchar_t* p = secs; *p >= L'0' && *p <= L'9'; ++p) seconds = seconds * 10 + (uint32_t)(*p - L'0');
    if (!CpPaths(mod)) { Out("no game folder above the mod folder\n"); ExitProcess(2); }
    if (!CpCryptoInit()) { Out("no BCrypt\n"); ExitProcess(2); }
    memcpy(g_busyPath, CpPath(L"busy"), sizeof(g_busyPath));
    { HANDLE th = CreateThread(NULL, 0, BusyWatch, NULL, 0, NULL); if (th) CloseHandle(th); }
    g_cpWarmAt = 0;                                          /* (the warm-up scan is checked on its own: "warm" file) */
    uint64_t end = GetTickCount64() + (uint64_t)seconds * 1000;
    Log(L"companion_test: running %u s", seconds);
    while (GetTickCount64() < end && !CpExists_(CpPath(L"stop"))) {
        if (CpExists_(CpPath(L"warm"))) { DeleteFileW(CpPath(L"warm")); g_cpWarmAt = GetTickCount64(); }
        CpStep();
        Sleep(250);
    }
    Log(L"companion_test: stopped");
    ExitProcess(0);
}
