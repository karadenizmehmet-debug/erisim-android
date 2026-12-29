// Windows 7 (32 bit) kurulum bölümü: gerekli programları indirir, doğrular ve sessizce kurar.
// Mehmet Karadeniz, 2026-2027
#pragma once
#include <windows.h>
#include <sddl.h>
#include <powrprof.h>
#include <shellapi.h>
#include <shlobj.h>
#include <softpub.h>
#include <wincrypt.h>
#include <wininet.h>
#include <wintrust.h>
#include <string>
#include <vector>

namespace setup7 {

enum Item { CERT, SHA2, VC, NET, DX, JAVA, FIREFOX, CHROME, PKG_COUNT, DEFBROWSER = PKG_COUNT, HOME, HOMEBTN, CLEAN, SPEED, COUNT };
static const wchar_t* const LABEL[COUNT] = {
    L"Kök sertifikalar ve TLS 1.2", L"SHA-2 güncellemeleri", L"Visual C++ 2008-2022",
    L".NET Framework 4.8",          L"DirectX 9",            L"Java 8",
    L"Firefox ESR 115",             L"Chrome 109",           L"Chrome'u varsayılan yap",
    L"Ana sayfa",                   L"Ana sayfa düğmesi: Google", L"Geçici dosyaları temizle",
    L"Bilgisayarı hızlandır"};
static const wchar_t* const DEFAULT_HOME = L"https://www.eba.gov.tr";
static const wchar_t* const BUTTON_HOME = L"https://www.google.com";  // Chrome'daki ev düğmesinin adresi
static const wchar_t* const CHROME_POLICY = L"SOFTWARE\\Policies\\Google\\Chrome";
static const DWORD ALL = (1u << COUNT) - 1, PACKAGES = (1u << PKG_COUNT) - 1;
static const DWORD UNDO = 1u << COUNT;  // hızlandırmayı geri al (listede görünmez)
static const DWORD UNDO_BTN = 1u << (COUNT + 1);  // ana sayfa düğmesini geri al (listede görünmez)

enum State { IDLE, BUSY, DONE, FAILED };
enum Exit { EXIT_OK = 0, EXIT_FAIL = 1, EXIT_CANCELLED = 4, EXIT_UNSUPPORTED = 5 };

// ---------- dosya listesi ----------
// Her dosya ya sabit özet (hash) ya da imzalayan şirketin adı ile doğrulanır.
struct File {
    Item item;
    const wchar_t* name;
    const wchar_t* url;
    const char* hash;       // 40 hane SHA-1 veya 64 hane SHA-256
    const wchar_t* signer;  // hash yoksa zorunlu
    const wchar_t* args;    // exe için parametreler
    const wchar_t* kb;      // msu için güncelleme adı
};
#define WU L"http://download.windowsupdate.com/c/msdownload/update/software/"
#define MSDL L"https://download.microsoft.com/download/"
static const wchar_t* const MS = L"Microsoft Corporation";
static const File FILES[] = {
    {CERT, L"kb3140245-x86.msu",
     WU L"updt/2016/04/windows6.1-kb3140245-x86_cdafb409afbe28db07e2254f40047774a0654f18.msu",
     "cdafb409afbe28db07e2254f40047774a0654f18", nullptr, nullptr, L"KB3140245"},
    {SHA2, L"kb4490628-x86.msu",
     WU L"secu/2019/03/windows6.1-kb4490628-x86_3cdb3df55b9cd7ef7fcb24fc4e237ea287ad0992.msu",
     "3cdb3df55b9cd7ef7fcb24fc4e237ea287ad0992", nullptr, nullptr, L"KB4490628"},
    {SHA2, L"kb4474419-v3-x86.msu",
     WU L"secu/2019/09/windows6.1-kb4474419-v3-x86_0f687d50402790f340087c576886501b3223bec6.msu",
     "0f687d50402790f340087c576886501b3223bec6", nullptr, nullptr, L"KB4474419"},
    {VC, L"vcredist2008-x86.exe",
     MSDL L"5/D/8/5D8C65CB-C849-4025-8E95-C3966CAFD8AE/vcredist_x86.exe", nullptr, MS, L"/q", nullptr},
    {VC, L"vcredist2010-x86.exe",
     MSDL L"1/6/5/165255E7-1014-4D0A-B094-B6A430A6BFFC/vcredist_x86.exe", nullptr, MS,
     L"/q /norestart", nullptr},
    {VC, L"vcredist2012-x86.exe",
     MSDL L"1/6/B/16B06F60-3B20-4FF2-B699-5E9B7962F9AE/VSU_4/vcredist_x86.exe", nullptr, MS,
     L"/install /quiet /norestart", nullptr},
    {VC, L"vcredist2013-x86.exe", L"https://aka.ms/highdpimfc2013x86enu", nullptr, MS,
     L"/install /quiet /norestart", nullptr},
    // 14.44.35211 Windows 7'de çalışan son sürümdür, bu yüzden adres sabit.
    {VC, L"vcredist2022-x86.exe", L"https://aka.ms/vs/17/release/14.44.35211/VC_redist.x86.exe",
     nullptr, MS, L"/install /quiet /norestart", nullptr},
    {NET, L"kb4019990-x86.msu",
     WU L"updt/2017/05/windows6.1-kb4019990-x86_1365fb557d5e5917cbf59b507eac066ad89ea3f7.msu",
     "1365fb557d5e5917cbf59b507eac066ad89ea3f7", nullptr, nullptr, L"KB4019990"},
    {NET, L"ndp48-x86-x64-allos-enu.exe",
     L"https://download.visualstudio.microsoft.com/download/pr/2d6bb6b2-226a-4baa-bdec-798822606ff1/"
     L"8494001c276a4b96804cde7829c04d7f/ndp48-x86-x64-allos-enu.exe",
     nullptr, MS, L"/q /norestart", nullptr},
    {DX, L"directx_Jun2010_redist.exe",
     MSDL L"8/4/A/84A35BF1-DAFE-4AE8-82AF-AD2AE20B6B14/directx_Jun2010_redist.exe",
     "f8f1217f666bf2f6863631a7d5e5fb3a8d1542df", nullptr, nullptr, nullptr},
    // Temurin'in 32 bit Windows için yayımlanan son sürümü.
    {JAVA, L"temurin8-jre-x86.msi",
     L"https://github.com/adoptium/temurin8-binaries/releases/download/jdk8u472-b08/"
     L"OpenJDK8U-jre_x86-32_windows_hotspot_8u472b08.msi",
     "a469a375c2a2358dd86bdfbb8237756c3897f6c4259af7418b0bd626a259e360", nullptr, nullptr, nullptr},
    {FIREFOX, L"firefox-esr115-x86.exe",
     L"https://download.mozilla.org/?product=firefox-esr115-latest-ssl&os=win&lang=tr", nullptr,
     L"Mozilla Corporation", L"/S", nullptr},
    {CHROME, L"chrome109-x86.exe",
     L"https://dl.google.com/release2/chrome/acihtkcueyye3ymoj2afvv7ulzxa_109.0.5414.120/"
     L"109.0.5414.120_chrome_installer.exe",
     nullptr, L"Google LLC", L"--system-level --do-not-launch-chrome", nullptr},
};
#undef WU
#undef MSDL
static const int FILE_COUNT = sizeof(FILES) / sizeof(FILES[0]);

// ---------- durum: yönetici süreci buraya yazar, pencere buradan okur ----------
struct Shared {
    volatile LONG state[COUNT];
    wchar_t text[COUNT][48];
    volatile LONG reboot;
    ULONGLONG ffMin;  // güncelleme kontrolünde bulunan en yeni Firefox, 0 ise bakılmaz
};
static Shared g_local;
static Shared* g_sh = &g_local;
static HWND g_notify = nullptr;
static const UINT WM_SETUP = WM_APP + 7;

static void Set(int i, State st, const std::wstring& t) {
    lstrcpynW(g_sh->text[i], t.c_str(), 48);
    InterlockedExchange(&g_sh->state[i], st);
    if (g_notify) PostMessageW(g_notify, WM_SETUP, 0, 0);
}

// ---------- yardımcılar ----------
static std::wstring WinDir() {
    wchar_t b[MAX_PATH];
    GetWindowsDirectoryW(b, MAX_PATH);
    return b;
}
static std::wstring Sys(const wchar_t* f) {
    wchar_t b[MAX_PATH];
    GetSystemDirectoryW(b, MAX_PATH);
    return std::wstring(b) + L"\\" + f;
}
static bool IsFile(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
static void Log(const std::wstring& s) {
    HANDLE f = CreateFileW((WinDir() + L"\\Logs\\Erisim-kurulum.log").c_str(), FILE_APPEND_DATA,
                           FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t d[32];
    wsprintfW(d, L"%04d-%02d-%02d %02d:%02d ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    std::wstring line = d + s + L"\r\n";
    char u[2048];
    int n = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), (int)line.size(), u, sizeof(u), nullptr, nullptr);
    DWORD w;
    if (n > 0) WriteFile(f, u, n, &w, nullptr);
    CloseHandle(f);
}
static DWORD RegDw(HKEY root, const wchar_t* key, const wchar_t* val, DWORD def = 0) {
    DWORD v = 0, n = sizeof(v);
    return RegGetValueW(root, key, val, RRF_RT_REG_DWORD, nullptr, &v, &n) == ERROR_SUCCESS ? v : def;
}
static std::wstring RegStr(HKEY root, const wchar_t* key, const wchar_t* val) {
    wchar_t b[1024];
    DWORD n = sizeof(b);
    return RegGetValueW(root, key, val, RRF_RT_REG_SZ, nullptr, b, &n) == ERROR_SUCCESS ? b : L"";
}
static bool PutDw(HKEY root, const wchar_t* key, const wchar_t* val, DWORD v) {
    return RegSetKeyValueW(root, key, val, REG_DWORD, &v, sizeof(v)) == ERROR_SUCCESS;
}
static bool KeyExists(HKEY root, const wchar_t* key) {
    HKEY k;
    if (RegOpenKeyExW(root, key, 0, KEY_READ, &k) != ERROR_SUCCESS) return false;
    RegCloseKey(k);
    return true;
}
static bool WriteFileAll(const std::wstring& p, const std::string& s) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    bool ok = WriteFile(f, s.data(), (DWORD)s.size(), &w, nullptr) && w == s.size();
    CloseHandle(f);
    return ok;
}
static std::string ReadFileAll(const std::wstring& p) {
    std::string s;
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return s;
    char b[4096];
    DWORD n;
    while (s.size() < (1u << 20) && ReadFile(f, b, sizeof(b), &n, nullptr) && n) s.append(b, n);
    CloseHandle(f);
    return s;
}
static std::string U8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    if (n) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
static ULONGLONG FileVer(const std::wstring& p) {
    DWORD h, n = GetFileVersionInfoSizeW(p.c_str(), &h);
    if (!n) return 0;
    std::vector<char> b(n);
    VS_FIXEDFILEINFO* v = nullptr;
    UINT l = 0;
    if (!GetFileVersionInfoW(p.c_str(), 0, n, b.data()) || !VerQueryValueW(b.data(), L"\\", (void**)&v, &l) || !v)
        return 0;
    return ((ULONGLONG)v->dwFileVersionMS << 32) | v->dwFileVersionLS;
}
static std::wstring VerText(ULONGLONG v) {
    wchar_t b[48];
    wsprintfW(b, L"%u.%u.%u.%u", (UINT)(v >> 48), (UINT)(v >> 32) & 0xFFFF, (UINT)(v >> 16) & 0xFFFF,
              (UINT)v & 0xFFFF);
    return b;
}
static bool Elevated() {
    HANDLE t;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return false;
    TOKEN_ELEVATION e{};
    DWORD n = sizeof(e);
    bool ok = GetTokenInformation(t, TokenElevation, &e, sizeof(e), &n) && e.TokenIsElevated;
    CloseHandle(t);
    return ok;
}
static OSVERSIONINFOEXW OsVer() {
    OSVERSIONINFOEXW v{};
    v.dwOSVersionInfoSize = sizeof(v);
    typedef LONG(WINAPI * Fn)(OSVERSIONINFOEXW*);
    Fn f = (Fn)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (f) f(&v);
    return v;
}
static bool Is64() {
    SYSTEM_INFO s;
    GetNativeSystemInfo(&s);
    return s.wProcessorArchitecture != PROCESSOR_ARCHITECTURE_INTEL;
}
// Paketler yalnızca Windows 7 SP1 32 bit içindir, başka Windows'ta kurulum yapılmaz.
static bool Supported() {
#ifdef KUR_TEST
    return true;
#else
    OSVERSIONINFOEXW v = OsVer();
    return v.dwMajorVersion == 6 && v.dwMinorVersion == 1 && v.wServicePackMajor >= 1 && !Is64();
#endif
}
static bool ValidUrl(const std::wstring& u) {
    if (u.size() > 200 || (u.compare(0, 7, L"http://") != 0 && u.compare(0, 8, L"https://") != 0)) return false;
    if (u.size() < 11 || u.find(L'.') == std::wstring::npos) return false;
    for (wchar_t c : u)
        if (c <= 32 || c > 126 || wcschr(L"\"'\\<>^|`{}", c)) return false;
    return true;
}

// ---------- kurulu mu ----------
static const wchar_t* const OWN = L"SOFTWARE\\MehmetKaradeniz\\Erisim\\Kurulum";
static bool KbInstalled(const wchar_t* kb) {
    if (RegDw(HKEY_LOCAL_MACHINE, OWN, kb)) return true;
    HKEY k;
    const wchar_t* path = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Component Based Servicing\\Packages";
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_READ, &k) != ERROR_SUCCESS) return false;
    std::wstring pre = std::wstring(L"Package_for_") + kb + L"~";
    bool found = false;
    wchar_t name[256];
    for (DWORD i = 0, n = 256; !found; i++, n = 256) {
        LONG r = RegEnumKeyExW(k, i, name, &n, nullptr, nullptr, nullptr, nullptr);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r != ERROR_SUCCESS || _wcsnicmp(name, pre.c_str(), pre.size()) != 0) continue;
        DWORD st = RegDw(k, name, L"CurrentState");
        found = st == 0x70 || st == 0x60;  // kurulu veya yeniden başlatma bekliyor
    }
    RegCloseKey(k);
    return found;
}
static std::wstring ChromePath() {
    const wchar_t* key = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\chrome.exe";
    for (HKEY r : {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER}) {
        std::wstring p = RegStr(r, key, nullptr);
        if (!p.empty() && IsFile(p)) return p;
    }
    return L"";
}
static std::wstring FirefoxDir() {
    std::wstring p = RegStr(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\firefox.exe", L"Path");
    while (!p.empty() && p.back() == L'\\') p.pop_back();
    return !p.empty() && IsFile(p + L"\\firefox.exe") ? p : L"";
}
static bool FileDone(const File& f) {
    const HKEY M = HKEY_LOCAL_MACHINE;
    if (f.kb) return KbInstalled(f.kb);
    if (f.item == VC) {
        if (wcsstr(f.name, L"2008"))
            return KeyExists(M, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{9BE518E6-ECC6-35A9-88E4-87755C07200F}");
        if (wcsstr(f.name, L"2010"))
            return RegDw(M, L"SOFTWARE\\Microsoft\\VisualStudio\\10.0\\VC\\VCRedist\\x86", L"Installed") == 1;
        if (wcsstr(f.name, L"2012"))
            return RegDw(M, L"SOFTWARE\\Microsoft\\VisualStudio\\11.0\\VC\\Runtimes\\x86", L"Installed") == 1;
        if (wcsstr(f.name, L"2013"))
            return RegDw(M, L"SOFTWARE\\Microsoft\\VisualStudio\\12.0\\VC\\Runtimes\\x86", L"Installed") == 1;
        const wchar_t* k = L"SOFTWARE\\Microsoft\\VisualStudio\\14.0\\VC\\Runtimes\\x86";
        return RegDw(M, k, L"Installed") == 1 && RegDw(M, k, L"Minor") >= 44;
    }
    switch (f.item) {
        case NET:
            return RegDw(M, L"SOFTWARE\\Microsoft\\NET Framework Setup\\NDP\\v4\\Full", L"Release") >= 528040;
        case DX:
            return IsFile(Sys(L"d3dx9_43.dll")) && IsFile(Sys(L"XAudio2_7.dll"));
        case JAVA: {
            std::wstring h = RegStr(M, L"SOFTWARE\\JavaSoft\\Java Runtime Environment\\1.8", L"JavaHome");
            return !h.empty() && IsFile(h + L"\\bin\\java.exe");
        }
        case FIREFOX: {
            std::wstring d = FirefoxDir();
            return !d.empty() && FileVer(d + L"\\firefox.exe") >= max(115ULL << 48, g_sh->ffMin);
        }
        case CHROME:
            return FileVer(ChromePath()) >= ((109ULL << 48) | (5414ULL << 16) | 120);
        default:
            return false;
    }
}
static const DWORD ROOTS_VERSION = 20261130;  // gömülü sertifika listesinin tarihi
static const wchar_t* const FAST = L"SOFTWARE\\MehmetKaradeniz\\Erisim\\Hizlandirma";
static bool Installed(int i) {
    if (i == SPEED) return RegDw(HKEY_LOCAL_MACHINE, FAST, L"Yapildi") >= 2 && RegDw(HKEY_CURRENT_USER, FAST, L"Yapildi");
    if (i == HOMEBTN) return RegDw(HKEY_LOCAL_MACHINE, OWN, L"AnaSayfaDugmesi") == 1 && RegDw(HKEY_LOCAL_MACHINE, CHROME_POLICY, L"ShowHomeButton") == 1;
    if (i >= PKG_COUNT) return false;
    if (i == CERT && RegDw(HKEY_LOCAL_MACHINE, OWN, L"Sertifika") < ROOTS_VERSION) return false;
    for (const File& f : FILES)
        if (f.item == i && !FileDone(f)) return false;
    return true;
}
static bool Downloaded(int i, const std::wstring& dir) {
    if (i >= PKG_COUNT) return false;
    for (const File& f : FILES)
        if (f.item == i && !IsFile(dir + L"\\" + f.name)) return false;
    return true;
}

// ---------- doğrulama ----------
static std::string HashOf(const std::wstring& p, ALG_ID alg) {
    std::string out;
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return out;
    HCRYPTPROV pr = 0;
    HCRYPTHASH h = 0;
    if (CryptAcquireContextW(&pr, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) &&
        CryptCreateHash(pr, alg, 0, 0, &h)) {
        std::vector<BYTE> b(1 << 18);
        DWORD n = 0;
        BOOL ok;
        while ((ok = ReadFile(f, b.data(), (DWORD)b.size(), &n, nullptr)) && n)
            if (!CryptHashData(h, b.data(), n, 0)) {
                ok = FALSE;
                break;
            }
        BYTE d[32];
        DWORD l = sizeof(d);
        if (ok && CryptGetHashParam(h, HP_HASHVAL, d, &l, 0))
            for (DWORD i = 0; i < l; i++) {
                char x[3];
                wsprintfA(x, "%02x", d[i]);
                out += x;
            }
    }
    if (h) CryptDestroyHash(h);
    if (pr) CryptReleaseContext(pr, 0);
    CloseHandle(f);
    return out;
}
// İmza geçerliyse imzalayanın adını döndürür.
static std::wstring Signer(const std::wstring& p) {
    WINTRUST_FILE_INFO fi{};
    fi.cbStruct = sizeof(fi);
    fi.pcwszFilePath = p.c_str();
    WINTRUST_DATA wd{};
    wd.cbStruct = sizeof(wd);
    wd.dwUIChoice = WTD_UI_NONE;
    wd.fdwRevocationChecks = WTD_REVOKE_NONE;
    wd.dwUnionChoice = WTD_CHOICE_FILE;
    wd.pFile = &fi;
    wd.dwStateAction = WTD_STATEACTION_VERIFY;
    GUID act = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    std::wstring name;
    LONG r = WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &act, &wd);
    if (r == ERROR_SUCCESS) {
        CRYPT_PROVIDER_DATA* d = WTHelperProvDataFromStateData(wd.hWVTStateData);
        CRYPT_PROVIDER_SGNR* s = d ? WTHelperGetProvSignerFromChain(d, 0, FALSE, 0) : nullptr;
        CRYPT_PROVIDER_CERT* c = s ? WTHelperGetProvCertFromChain(s, 0) : nullptr;
        // Zinciri güvenilir bir köke ulaşmayan imza, sonuç başarılı dönse bile kabul edilmez.
        const DWORD BAD = CERT_TRUST_IS_UNTRUSTED_ROOT | CERT_TRUST_IS_PARTIAL_CHAIN | CERT_TRUST_IS_REVOKED |
                          CERT_TRUST_IS_NOT_SIGNATURE_VALID | CERT_TRUST_IS_CYCLIC;
        if (!s || !s->pChainContext || (s->pChainContext->TrustStatus.dwErrorStatus & BAD)) c = nullptr;
        wchar_t b[256];
        if (c && CertGetNameStringW(c->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, b, 256) > 1) name = b;
    }
    wd.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &act, &wd);
    return name;
}
static bool Verify(const File& f, const std::wstring& path) {
    if (f.hash) return HashOf(path, strlen(f.hash) == 40 ? CALG_SHA1 : CALG_SHA_256) == f.hash;
#ifdef KUR_TEST
    return ReadFileAll(path).size() > 0;
#else
    return Signer(path) == f.signer;
#endif
}

// ---------- indirme ----------
static bool Fetch(const File& f, const std::wstring& dst, std::wstring& err) {
#ifdef KUR_TEST
    std::wstring url = std::wstring(L"http://127.0.0.1:8099/") + f.name;
#else
    std::wstring url = f.url;
#endif
    HINTERNET net = InternetOpenW(L"Erisim", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
    if (!net) {
        err = L"internet yok";
        return false;
    }
    DWORD ms = 30000;
    InternetSetOptionW(net, INTERNET_OPTION_CONNECT_TIMEOUT, &ms, sizeof(ms));
    InternetSetOptionW(net, INTERNET_OPTION_RECEIVE_TIMEOUT, &ms, sizeof(ms));
    HINTERNET h = InternetOpenUrlW(net, url.c_str(), nullptr, 0,
                                   INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_UI |
                                       INTERNET_FLAG_NO_COOKIES,
                                   0);
    DWORD code = 0, n = sizeof(code), len = 0;
    bool ok = false;
    if (!h) {
        err = L"bağlanamadı (" + std::to_wstring(GetLastError()) + L")";
    } else if (!HttpQueryInfoW(h, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &code, &n, nullptr) ||
               code != 200) {
        err = L"sunucu hatası " + std::to_wstring(code);
    } else {
        n = sizeof(len);
        if (!HttpQueryInfoW(h, HTTP_QUERY_CONTENT_LENGTH | HTTP_QUERY_FLAG_NUMBER, &len, &n, nullptr)) len = 0;
        std::wstring part = dst + L".indiriliyor";
        HANDLE o = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (o == INVALID_HANDLE_VALUE) {
            err = L"dosya yazılamadı";
        } else {
            std::vector<char> b(1 << 16);
            DWORD got = 0, w = 0, last = 0;
            ok = true;
            while (true) {
                if (!InternetReadFile(h, b.data(), (DWORD)b.size(), &n)) {
                    ok = false;
                    err = L"bağlantı koptu";
                    break;
                }
                if (!n) break;
                if (!WriteFile(o, b.data(), n, &w, nullptr) || w != n) {
                    ok = false;
                    err = L"disk dolu";
                    break;
                }
                got += n;
                if (GetTickCount() - last > 300) {
                    last = GetTickCount();
                    Set(f.item, BUSY, len ? L"iniyor %" + std::to_wstring((int)(got * 100.0 / len))
                                          : L"iniyor " + std::to_wstring(got >> 20) + L" MB");
                }
            }
            CloseHandle(o);
            if (ok && (!got || (len && got != len))) {
                ok = false;
                err = L"eksik indi";
            }
            if (ok) {
                Set(f.item, BUSY, L"kontrol ediliyor");
                if (!Verify(f, part)) {
                    ok = false;
                    err = L"imza doğrulanamadı";
                }
            }
            if (ok && !MoveFileExW(part.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                ok = false;
                err = L"dosya yazılamadı";
            }
            if (!ok) DeleteFileW(part.c_str());
        }
    }
    if (h) InternetCloseHandle(h);
    InternetCloseHandle(net);
    return ok;
}
// Windows 7'de TLS 1.2 kapalı gelir, açılmadan HTTPS siteler bağlanmaz.
static void UserTls() {
    const wchar_t* k = L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings";
    if (OsVer().dwMajorVersion != 6) return;
    DWORD v = RegDw(HKEY_CURRENT_USER, k, L"SecureProtocols", 0xA0);
    if ((v & 0xA00) != 0xA00) PutDw(HKEY_CURRENT_USER, k, L"SecureProtocols", v | 0xA00);
}
static bool Download(DWORD mask, const std::wstring& dir) {
    CreateDirectoryW(dir.c_str(), nullptr);
    UserTls();
    bool all = true;
    for (int i = 0; i < PKG_COUNT; i++) {
        if (!(mask & (1u << i))) continue;
        std::wstring err;
        bool ok = true;
        for (const File& f : FILES) {
            if (f.item != i) continue;
            std::wstring dst = dir + L"\\" + f.name;
            Set(i, BUSY, L"kontrol ediliyor");
            if (IsFile(dst) && Verify(f, dst)) continue;
            if (!Fetch(f, dst, err)) {
                ok = false;
                break;
            }
        }
        Set(i, ok ? DONE : FAILED, ok ? L"indirildi" : err);
        all = all && ok;
    }
    return all;
}

// ---------- yönetici tarafı ----------
// Yalnızca yöneticinin yazabildiği klasör. Dosyalar burada doğrulanıp çalıştırılır.
static std::wstring PrivateDir() {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, FALSE};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;OICI;GA;;;BA)(A;OICI;GA;;;SY)",
                                                              SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr))
        return L"";
    std::wstring res;
    for (int i = 0; i < 20 && res.empty(); i++) {
        std::wstring d = WinDir() + L"\\Temp\\Erisim-" + std::to_wstring(GetTickCount() + i * 7919);
        if (CreateDirectoryW(d.c_str(), &sa)) res = d;
    }
    LocalFree(sa.lpSecurityDescriptor);
    return res;
}
static void RemoveTree(const std::wstring& d) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            std::wstring p = d + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                RemoveTree(p);
            else
                DeleteFileW(p.c_str());
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(d.c_str());
}
static bool RunWait(const std::wstring& cmdline, DWORD& code, DWORD minutes = 45) {
    std::wstring c = cmdline;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, &c[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        code = GetLastError();
        return false;
    }
    bool ok = WaitForSingleObject(pi.hProcess, minutes * 60000) == WAIT_OBJECT_0;
    code = WAIT_TIMEOUT;
    if (ok) GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return ok;
}
// Güncelleme kurmak için Windows Update hizmeti gerekir. Kapalıysa iş bitene kadar açılır.
struct WuService {
    bool changed = false;
    WuService() {
        if (SetStart(SERVICE_DISABLED, SERVICE_DEMAND_START)) changed = true;
    }
    ~WuService() {
        if (changed) SetStart(0xFFFFFFFF, SERVICE_DISABLED);
    }
    static bool SetStart(DWORD onlyIf, DWORD want) {
        SC_HANDLE m = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        SC_HANDLE s = m ? OpenServiceW(m, L"wuauserv", SERVICE_QUERY_CONFIG | SERVICE_CHANGE_CONFIG) : nullptr;
        bool ok = false;
        if (s) {
            std::vector<BYTE> b(8192);
            DWORD n;
            QUERY_SERVICE_CONFIGW* q = (QUERY_SERVICE_CONFIGW*)b.data();
            if (onlyIf == 0xFFFFFFFF || (QueryServiceConfigW(s, q, 8192, &n) && q->dwStartType == onlyIf))
                ok = ChangeServiceConfigW(s, SERVICE_NO_CHANGE, want, SERVICE_NO_CHANGE, nullptr, nullptr, nullptr,
                                          nullptr, nullptr, nullptr, nullptr);
            CloseServiceHandle(s);
        }
        if (m) CloseServiceHandle(m);
        return ok;
    }
};
static bool AddRoots() {
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(120), MAKEINTRESOURCEW(10));
    if (!r) return false;
    std::string pem((const char*)LockResource(LoadResource(nullptr, r)), SizeofResource(nullptr, r));
    HCERTSTORE st = CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0, CERT_SYSTEM_STORE_LOCAL_MACHINE, L"ROOT");
    if (!st) return false;
    const char *B = "-----BEGIN CERTIFICATE-----", *E = "-----END CERTIFICATE-----";
    int bad = 0, total = 0;
    for (size_t p = 0; (p = pem.find(B, p)) != std::string::npos;) {
        size_t e = pem.find(E, p);
        if (e == std::string::npos) break;
        e += strlen(E);
        std::vector<BYTE> der(e - p);
        DWORD n = (DWORD)der.size();
        total++;
        if (!CryptStringToBinaryA(&pem[p], (DWORD)(e - p), CRYPT_STRING_BASE64HEADER, der.data(), &n, nullptr, nullptr) ||
            (!CertAddEncodedCertificateToStore(st, X509_ASN_ENCODING, der.data(), n, CERT_STORE_ADD_NEW, nullptr) &&
             GetLastError() != (DWORD)CRYPT_E_EXISTS))
            bad++;
        p = e;
    }
    CertCloseStore(st, 0);
    Log(L"Kök sertifika: " + std::to_wstring(total) + L" kontrol edildi, " + std::to_wstring(bad) + L" eklenemedi");
    return total > 50 && bad == 0;
}
static bool MachineTls() {
    bool ok = true;
    for (const wchar_t* v : {L"TLS 1.1", L"TLS 1.2"}) {
        std::wstring k = std::wstring(L"SYSTEM\\CurrentControlSet\\Control\\SecurityProviders\\SCHANNEL\\Protocols\\") +
                         v + L"\\Client";
        ok = PutDw(HKEY_LOCAL_MACHINE, k.c_str(), L"Enabled", 1) && ok;
        ok = PutDw(HKEY_LOCAL_MACHINE, k.c_str(), L"DisabledByDefault", 0) && ok;
    }
    ok = PutDw(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Internet Settings\\WinHttp",
               L"DefaultSecureProtocols", 0xA80) && ok;
    for (const wchar_t* v : {L"v2.0.50727", L"v4.0.30319"}) {
        std::wstring k = std::wstring(L"SOFTWARE\\Microsoft\\.NETFramework\\") + v;
        ok = PutDw(HKEY_LOCAL_MACHINE, k.c_str(), L"SchUseStrongCrypto", 1) && ok;
        ok = PutDw(HKEY_LOCAL_MACHINE, k.c_str(), L"SystemDefaultTlsVersions", 1) && ok;
    }
    return ok;
}
static bool InstallFile(const File& f, const std::wstring& src, const std::wstring& tmp, std::wstring& err) {
    std::wstring from = src + L"\\" + f.name, p = tmp + L"\\" + f.name;
    bool ready = false;
    // Firefox güncellenirken Kurulum klasöründeki eski dosya kullanılmaz.
    if (IsFile(from) && !(f.item == FIREFOX && g_sh->ffMin)) {
        Set(f.item, BUSY, L"kontrol ediliyor");
        ready = CopyFileW(from.c_str(), p.c_str(), FALSE) && Verify(f, p);
    }
    if (!ready && !Fetch(f, p, err)) return false;
    Set(f.item, BUSY, L"kuruluyor");
    std::wstring q = L"\"" + p + L"\"", cmd, ext = p.substr(p.size() - 4);
    DWORD code = 0;
    if (ext == L".msu") {
        cmd = L"\"" + Sys(L"wusa.exe") + L"\" " + q + L" /quiet /norestart";
    } else if (ext == L".msi") {
        cmd = L"\"" + Sys(L"msiexec.exe") + L"\" /i " + q +
              L" /qn /norestart ADDLOCAL=FeatureMain,FeatureEnvironment,FeatureJarFileRunWith,"
              L"FeatureJavaHome,FeatureOracleJavaSoft";
    } else if (f.item == DX) {
        std::wstring d = tmp + L"\\dx";
        CreateDirectoryW(d.c_str(), nullptr);
        if (!RunWait(q + L" /Q /T:\"" + d + L"\"", code) || code || !IsFile(d + L"\\DXSETUP.exe")) {
            err = L"dosya açılamadı (" + std::to_wstring(code) + L")";
            return false;
        }
        cmd = L"\"" + d + L"\\DXSETUP.exe\" /silent";
    } else {
        cmd = q + L" " + f.args;
    }
    bool ran = RunWait(cmd, code);
    DeleteFileW(p.c_str());
    Log(std::wstring(f.name) + L": kod " + std::to_wstring(code));
    if (code == 3010 || code == 1641) InterlockedExchange(&g_sh->reboot, 1);
    bool ok = ran && (code == 0 || code == 3010 || code == 1641 || code == 1638);
    if (f.kb && (code == 0x240006 || code == 0x80240017)) {
        // Zaten kurulu veya daha yeni bir güncellemenin içinde.
        ok = true;
        PutDw(HKEY_LOCAL_MACHINE, OWN, f.kb, 1);
    }
    if (!ok) {
        err = !ran && code == WAIT_TIMEOUT ? L"süre doldu" : L"kurulamadı (" + std::to_wstring(code) + L")";
        if (g_sh->reboot) err = L"yeniden başlat, tekrar dene";
        return false;
    }
    // Kurulum programı başarı dese bile sonuç ayrıca kontrol edilir.
    if (!f.kb && !FileDone(f) && code != 3010 && code != 1641) {
        err = L"kurulum doğrulanamadı";
        return false;
    }
    return true;
}

// ---------- ana sayfa ve kısayollar ----------
static void ShortcutUrl(const std::wstring& lnk, const std::wstring& url, int& changed) {
    IShellLinkW* sl = nullptr;
    IPersistFile* pf = nullptr;
    if (CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&sl) != S_OK) return;
    if (sl->QueryInterface(IID_IPersistFile, (void**)&pf) == S_OK) {
        wchar_t t[MAX_PATH] = L"", a[1024] = L"";
        if (pf->Load(lnk.c_str(), STGM_READWRITE) == S_OK && sl->GetPath(t, MAX_PATH, nullptr, SLGP_RAWPATH) == S_OK) {
            size_t n = wcslen(t);
            if (n > 11 && _wcsicmp(t + n - 11, L"\\chrome.exe") == 0) {
                sl->GetArguments(a, 1024);
                std::wstring s = a;
                // Uygulama kısayollarına (Dokümanlar, YouTube gibi) dokunulmaz.
                if (s.find(L"--app") == std::wstring::npos) {
                    size_t h = s.rfind(L"http");
                    if (h != std::wstring::npos && (h == 0 || s[h - 1] == L' ')) s.resize(h);
                    while (!s.empty() && s.back() == L' ') s.pop_back();
                    s += (s.empty() ? L"" : L" ") + url;
                    if (sl->SetArguments(s.c_str()) == S_OK && pf->Save(nullptr, TRUE) == S_OK) changed++;
                }
            }
        }
        pf->Release();
    }
    sl->Release();
}
static void ShortcutsIn(int csidl, const wchar_t* sub, const std::wstring& url, int& changed) {
    wchar_t b[MAX_PATH];
    if (SHGetFolderPathW(nullptr, csidl, nullptr, 0, b) != S_OK) return;
    std::wstring d = std::wstring(b) + sub;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((d + L"\\*.lnk").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do ShortcutUrl(d + L"\\" + fd.cFileName, url, changed);
    while (FindNextFileW(h, &fd));
    FindClose(h);
}
// Bizim yazmadığımız ayar dosyalarının üzerine yazılmaz.
static bool WriteOurs(const std::wstring& p, const std::string& s, const char* mark) {
    if (IsFile(p) && ReadFileAll(p).find(mark) == std::string::npos) return false;
    return WriteFileAll(p, s);
}
// Chrome'da yeni açılacak profillerin ayarı. Açılış adresi boşsa dosyadaki eski adres korunur.
static bool ChromeInitial(std::string start) {
    std::wstring c = ChromePath();
    if (c.empty()) return true;
    std::wstring p = c.substr(0, c.rfind(L'\\')) + L"\\initial_preferences";
    if (start.empty() && IsFile(p)) {
        std::string old = ReadFileAll(p), k = "\"startup_urls\":[\"";
        size_t a = old.find(k), b = a == std::string::npos ? a : old.find('"', a + k.size());
        if (b != std::string::npos) start = old.substr(a + k.size(), b - a - k.size());
    }
    std::string home = Installed(HOMEBTN) ? U8(BUTTON_HOME) : start;
    std::string s = "{\"erisim\":1";
    if (!home.empty())
        s += ",\"homepage\":\"" + home + "\",\"homepage_is_newtabpage\":false,\"browser\":{\"show_home_button\":true}";
    if (!start.empty()) s += ",\"session\":{\"restore_on_startup\":4,\"startup_urls\":[\"" + start + "\"]}";
    return WriteOurs(p, s + "}\n", "\"erisim\"");
}
// Ev düğmesi ilke ile her profilde açılır. Adres ilkesini Chrome yalnızca etki alanındaki PC'lerde
// uygular. Diğerlerinde yeni profiller adresi initial_preferences'tan alır, adresi hiç
// ayarlanmamış profillerde düğme yeni sekme sayfasını açar.
static bool HomeButton(bool on) {
    const HKEY M = HKEY_LOCAL_MACHINE;
    bool ok = true;
    if (on) {
        ok = PutDw(M, CHROME_POLICY, L"ShowHomeButton", 1) && PutDw(M, CHROME_POLICY, L"HomepageIsNewTabPage", 0) &&
             RegSetKeyValueW(M, CHROME_POLICY, L"HomepageLocation", REG_SZ, BUTTON_HOME,
                             (DWORD)((wcslen(BUTTON_HOME) + 1) * sizeof(wchar_t))) == ERROR_SUCCESS &&
             PutDw(M, OWN, L"AnaSayfaDugmesi", 1);
    } else if (RegDw(M, OWN, L"AnaSayfaDugmesi") == 1) {  // bizim açmadığımız ilkeye dokunulmaz
        for (const wchar_t* v : {L"ShowHomeButton", L"HomepageIsNewTabPage", L"HomepageLocation"}) {
            LONG e = RegDeleteKeyValueW(M, CHROME_POLICY, v);
            ok = (e == ERROR_SUCCESS || e == ERROR_FILE_NOT_FOUND) && ok;
        }
        if (ok) RegDeleteKeyValueW(M, OWN, L"AnaSayfaDugmesi");
    } else {
        return true;
    }
    if (!ChromeInitial("")) Log(L"Ana sayfa düğmesi: initial_preferences yazılamadı");
    return ok;
}
// Profilde daha önce başka bir ana sayfa seçilmişse düğme oraya gider. Bu ayar Chrome'un
// koruması altındadır, dışarıdan değiştirilmez.
static bool OtherHomeSet() {
    wchar_t b[MAX_PATH], dom[256] = L"";
    DWORD n = 256;
    if (GetComputerNameExW(ComputerNameDnsDomain, dom, &n) && dom[0]) return false;  // adres ilkesi geçerli
    if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, b) != S_OK) return false;
    std::wstring d = std::wstring(b) + L"\\Google\\Chrome\\User Data";
    std::vector<std::wstring> dirs{d + L"\\Default"};
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((d + L"\\Profile *").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do dirs.push_back(d + L"\\" + fd.cFileName);
        while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    for (const std::wstring& p : dirs)
        for (const wchar_t* f : {L"\\Secure Preferences", L"\\Preferences"}) {
            if (!IsFile(p + f)) continue;
            std::string s = ReadFileAll(p + f);
            size_t a = s.find("\"homepage\":\"http");
            if (a == std::string::npos || s.find("\"homepage_is_newtabpage\":false") == std::string::npos) continue;
            std::string u = s.substr(a + 12, s.find('"', a + 12) - a - 12);
            if (u.find("://www.google.") == std::string::npos && u.find("://google.") == std::string::npos) return true;
        }
    return false;
}
static bool MachineHome(const std::wstring& url) {
    std::string u = U8(url);
    int n = 0;
    bool ok = ChromeInitial(u);
    if (!ChromePath().empty()) {
        ShortcutsIn(CSIDL_COMMON_DESKTOPDIRECTORY, L"", url, n);
        ShortcutsIn(CSIDL_COMMON_PROGRAMS, L"", url, n);
    }
    std::wstring f = FirefoxDir();
    if (!f.empty()) {
        CreateDirectoryW((f + L"\\distribution").c_str(), nullptr);
        ok = WriteOurs(f + L"\\distribution\\policies.json",
                       "{\"policies\":{\"Homepage\":{\"URL\":\"" + u +
                           "\",\"Locked\":false,\"StartPage\":\"homepage\"}}}\n",
                       "{\"policies\":{\"Homepage\":{\"URL\":\"") && ok;
    }
    return ok;
}
static void UserHome(const std::wstring& url) {
    int n = 0;
    ShortcutsIn(CSIDL_DESKTOPDIRECTORY, L"", url, n);
    ShortcutsIn(CSIDL_PROGRAMS, L"", url, n);
    ShortcutsIn(CSIDL_APPDATA, L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar", url, n);
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Internet Explorer\\Main", L"Start Page", REG_SZ,
                    url.c_str(), (DWORD)((url.size() + 1) * sizeof(wchar_t)));
}

// ---------- geçici dosya temizliği ----------
// Bir günden eski dosyaları siler. Bağlantı (junction) klasörlerinin içine girmez.
static ULONGLONG CleanDir(const std::wstring& d, const FILETIME& limit, int depth = 0) {
    ULONGLONG freed = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..") ||
            (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            continue;
        std::wstring p = d + L"\\" + fd.cFileName;
        bool old = CompareFileTime(&fd.ftLastWriteTime, &limit) < 0 && CompareFileTime(&fd.ftCreationTime, &limit) < 0;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth < 20) freed += CleanDir(p, limit, depth + 1);
            if (old) RemoveDirectoryW(p.c_str());  // yalnızca boşsa silinir
        } else if (old && DeleteFileW(p.c_str())) {
            freed += ((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return freed;
}
static ULONGLONG Clean(std::wstring d) {
    while (!d.empty() && d.back() == L'\\') d.pop_back();
    // Yanlış ayarlanmış bir TEMP değişkeni başka klasörü sildirmesin.
    size_t s = d.rfind(L'\\');
    if (s == std::wstring::npos || (_wcsicmp(d.c_str() + s, L"\\temp") != 0 && _wcsicmp(d.c_str() + s, L"\\tmp") != 0))
        return 0;
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULONGLONG t = (((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime) - 864000000000ULL;
    ft = {(DWORD)t, (DWORD)(t >> 32)};
    return CleanDir(d, ft);
}

// ---------- hızlandırma ----------
// Değişen her ayarın eski hâli FAST anahtarında saklanır, /hizlandir-geri hepsini geri yükler.
static const wchar_t* const RUN = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run";
static std::wstring FastKey(const wchar_t* sub) { return std::wstring(FAST) + L"\\" + sub; }
static bool ReadRaw(HKEY root, const wchar_t* key, const wchar_t* val, DWORD& type, std::vector<BYTE>& d) {
    HKEY k;
    if (RegOpenKeyExW(root, key, 0, KEY_READ, &k) != ERROR_SUCCESS) return false;
    DWORD n = 0;
    bool ok = RegQueryValueExW(k, val, nullptr, &type, nullptr, &n) == ERROR_SUCCESS;
    d.resize(n + 2);
    ok = ok && RegQueryValueExW(k, val, nullptr, &type, d.data(), &n) == ERROR_SUCCESS;
    RegCloseKey(k);
    d.resize(ok ? n : 0);
    return ok;
}
// Eski değeri bir kez saklar. Değer hiç yoksa REG_NONE yazılır, geri alırken silinir.
static bool Backup(HKEY root, const wchar_t* key, const wchar_t* val) {
    std::wstring name = std::wstring(key) + L"|" + val, bk = FastKey(L"Ayar");
    DWORD t = REG_NONE;
    std::vector<BYTE> d;
    if (ReadRaw(root, bk.c_str(), name.c_str(), t, d)) return true;
    t = REG_NONE;
    if (!ReadRaw(root, key, val, t, d)) {
        t = REG_NONE;
        d.clear();
    }
    BYTE none = 0;
    return RegSetKeyValueW(root, bk.c_str(), name.c_str(), t, d.empty() ? &none : d.data(), (DWORD)d.size()) == ERROR_SUCCESS;
}
static bool Tune(HKEY root, const wchar_t* key, const wchar_t* val, DWORD v) {
    return Backup(root, key, val) && PutDw(root, key, val, v);
}
// Yalnızca bu listedeki programlar açılıştan çıkarılır. Sürücü, antivirüs, NetSupport listede yok.
static bool Unneeded(std::wstring name, std::wstring cmd) {
    static const wchar_t* const EXE[] = {
        L"jusched.exe",      L"reader_sl.exe", L"adobearm.exe",  L"ituneshelper.exe", L"qttask.exe",
        L"skype.exe",        L"steam.exe",     L"spotify.exe",   L"spotifywebhelper.exe", L"utorrent.exe",
        L"bittorrent.exe",   L"onedrive.exe",  L"skydrive.exe",  L"ccleaner.exe",     L"ccleaner64.exe",
        L"epicgameslauncher.exe", L"discord.exe", L"msnmsgr.exe", L"dtlite.exe",      L"realsched.exe",
        L"winampa.exe",      L"googletoolbarnotifier.exe"};
    CharLowerW(&name[0]);
    CharLowerW(&cmd[0]);
    if (name.compare(0, 22, L"googlechromeautolaunch") == 0) return true;
    for (const wchar_t* e : EXE) {
        size_t p = cmd.find(e);
        if (p != std::wstring::npos && (p == 0 || wcschr(L"\\/\" ", cmd[p - 1]))) return true;
    }
    return false;
}
static std::vector<std::wstring> ValueNames(HKEY root, const wchar_t* key) {
    std::vector<std::wstring> v;
    HKEY k;
    if (RegOpenKeyExW(root, key, 0, KEY_READ, &k) != ERROR_SUCCESS) return v;
    std::vector<wchar_t> b(16384);
    for (DWORD i = 0;; i++) {
        DWORD n = (DWORD)b.size();
        if (RegEnumValueW(k, i, b.data(), &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        v.push_back(std::wstring(b.data(), n));
    }
    RegCloseKey(k);
    return v;
}
static int TrimStartup(HKEY root) {
    int count = 0;
    std::wstring bk = FastKey(L"Run");
    for (const std::wstring& name : ValueNames(root, RUN)) {
        DWORD t = 0;
        std::vector<BYTE> d;
        if (name.empty() || !ReadRaw(root, RUN, name.c_str(), t, d) || (t != REG_SZ && t != REG_EXPAND_SZ)) continue;
        std::wstring cmd((const wchar_t*)d.data(), d.size() / sizeof(wchar_t));
        if (cmd.empty() || !Unneeded(name, cmd)) continue;
        // Yedek yazılamadıysa silinmez.
        if (RegSetKeyValueW(root, bk.c_str(), name.c_str(), t, d.data(), (DWORD)d.size()) == ERROR_SUCCESS &&
            RegDeleteKeyValueW(root, RUN, name.c_str()) == ERROR_SUCCESS)
            count++;
    }
    return count;
}
static bool RestoreAll(HKEY root) {
    bool ok = true;
    std::wstring run = FastKey(L"Run"), set = FastKey(L"Ayar");
    DWORD t = 0;
    std::vector<BYTE> d;
    for (const std::wstring& n : ValueNames(root, run.c_str()))
        ok = ReadRaw(root, run.c_str(), n.c_str(), t, d) &&
             RegSetKeyValueW(root, RUN, n.c_str(), t, d.data(), (DWORD)d.size()) == ERROR_SUCCESS && ok;
    for (const std::wstring& n : ValueNames(root, set.c_str())) {
        size_t p = n.rfind(L'|');
        if (p == std::wstring::npos || !ReadRaw(root, set.c_str(), n.c_str(), t, d)) continue;
        std::wstring key = n.substr(0, p), val = n.substr(p + 1);
        if (t == REG_NONE) {
            LONG e = RegDeleteKeyValueW(root, key.c_str(), val.c_str());
            ok = (e == ERROR_SUCCESS || e == ERROR_FILE_NOT_FOUND) && ok;
        } else {
            ok = RegSetKeyValueW(root, key.c_str(), val.c_str(), t, d.data(), (DWORD)d.size()) == ERROR_SUCCESS && ok;
        }
    }
    if (ok) RegDeleteTreeW(root, FAST);  // hata varsa yedek kalır
    return ok;
}
static const GUID HIGH_PERF = {0x8c5e7fda, 0xe8bf, 0x4a96, {0x9a, 0x85, 0xa6, 0xe2, 0x3a, 0x8c, 0x63, 0x5c}};
// ---------- hizmetler, Chrome ve sanal bellek ----------
// Arama dizini, faks, uzak kayıt defteri, medya paylaşımı, telemetri. Yazıcı ve ağ hizmetleri listede yok.
static const wchar_t* const SERVICES[] = {L"WSearch", L"Fax", L"RemoteRegistry", L"WMPNetworkSvc", L"DiagTrack"};
static std::wstring ServiceKey(const wchar_t* n) { return std::wstring(L"SYSTEM\\CurrentControlSet\\Services\\") + n; }
static bool ServiceStart(const wchar_t* name, DWORD start, bool stop) {
    SC_HANDLE m = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    SC_HANDLE s = m ? OpenServiceW(m, name, SERVICE_CHANGE_CONFIG | SERVICE_STOP) : nullptr;
    bool ok = !m ? false : !s ? GetLastError() == ERROR_SERVICE_DOES_NOT_EXIST
                              : ChangeServiceConfigW(s, SERVICE_NO_CHANGE, start, SERVICE_NO_CHANGE, nullptr, nullptr, nullptr,
                                                     nullptr, nullptr, nullptr, nullptr) != 0;
    SERVICE_STATUS st;
    if (s && ok && stop) ControlService(s, SERVICE_CONTROL_STOP, &st);
    if (s) CloseServiceHandle(s);
    if (m) CloseServiceHandle(m);
    return ok;
}
static bool TrimServices() {
    bool ok = true;
    for (const wchar_t* n : SERVICES) {
        std::wstring k = ServiceKey(n);
        DWORD start = RegDw(HKEY_LOCAL_MACHINE, k.c_str(), L"Start", 99);
        if (start == 99 || start == SERVICE_DISABLED) continue;  // yok veya zaten kapalı
        bool one = Backup(HKEY_LOCAL_MACHINE, k.c_str(), L"Start") && ServiceStart(n, SERVICE_DISABLED, true);
        if (!one) Log(std::wstring(L"Hizmet kapatılamadı: ") + n);
        ok = one && ok;
    }
    return ok;
}
static void RestoreServices() {
    std::wstring bk = FastKey(L"Ayar");
    for (const wchar_t* n : SERVICES) {
        DWORD v = RegDw(HKEY_LOCAL_MACHINE, bk.c_str(), (ServiceKey(n) + L"|Start").c_str(), 99);
        if (v != 99) ServiceStart(n, v, false);
    }
}
// Sanal bellek kapalıysa veya 1 GB'tan küçük sabitlenmişse bozuk sayılır. Elle ayarlanmış sağlam değere dokunulmaz.
static bool PagingBroken(const std::wstring& v) {
    if (v.empty()) return true;
    if (v[0] == L'?') return false;
    size_t p = v.find(L".sys");
    unsigned lo = 0, hi = 0;
    if (p == std::wstring::npos || swscanf(v.c_str() + p + 4, L"%u %u", &lo, &hi) != 2) return false;
    return hi != 0 && hi < 1024;  // 0 0: boyutu Windows belirler
}
static bool FixPaging() {
    const wchar_t* k = L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Memory Management";
    DWORD t = 0;
    std::vector<BYTE> d;
    if (!ReadRaw(HKEY_LOCAL_MACHINE, k, L"PagingFiles", t, d)) d.clear();
    d.resize(d.size() + 4);
    const wchar_t* w = (const wchar_t*)d.data();
    // Birden fazla diskte dosya varsa toplamı yeterli olabilir, dokunulmaz.
    if (*w && w[wcslen(w) + 1]) return true;
    if (!PagingBroken(w)) return true;
    static const wchar_t AUTO[] = L"?:\\pagefile.sys\0";
    if (!Backup(HKEY_LOCAL_MACHINE, k, L"PagingFiles") ||
        RegSetKeyValueW(HKEY_LOCAL_MACHINE, k, L"PagingFiles", REG_MULTI_SZ, AUTO, sizeof(AUTO)) != ERROR_SUCCESS)
        return false;
    Log(L"Sanal bellek otomatiğe alındı");
    InterlockedExchange(&g_sh->reboot, 1);
    return true;
}
static bool SpeedAdmin(int& count) {
    count = TrimStartup(HKEY_LOCAL_MACHINE);
    GUID* old = nullptr;
    if (PowerGetActiveScheme(nullptr, &old) != ERROR_SUCCESS || !old) return false;
    DWORD t = 0;
    std::vector<BYTE> d;
    bool ok = ReadRaw(HKEY_LOCAL_MACHINE, FAST, L"GucPlani", t, d) ||
              RegSetKeyValueW(HKEY_LOCAL_MACHINE, FAST, L"GucPlani", REG_BINARY, old, sizeof(GUID)) == ERROR_SUCCESS;
    LocalFree(old);
    ok = Tune(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Google\\Chrome", L"BackgroundModeEnabled", 0) && ok;
    ok = TrimServices() && ok;
    ok = FixPaging() && ok;
    // Yalnızca her şey başarılıysa "yapıldı" sayılır.
    return ok && PowerSetActiveScheme(nullptr, &HIGH_PERF) == ERROR_SUCCESS && PutDw(HKEY_LOCAL_MACHINE, FAST, L"Yapildi", 2);
}
static bool SpeedUser(int& count) {
    const HKEY U = HKEY_CURRENT_USER;
    const wchar_t* adv = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
    const wchar_t* dwm = L"Software\\Microsoft\\Windows\\DWM";
    PutDw(U, FAST, L"Yapildi", 1);
    count = TrimStartup(U);
    bool ok = Tune(U, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\VisualEffects", L"VisualFXSetting", 3);
    ok = Tune(U, adv, L"TaskbarAnimations", 0) && ok;
    ok = Tune(U, adv, L"ListviewShadow", 0) && ok;
    ok = Tune(U, adv, L"ListviewAlphaSelect", 0) && ok;
    ok = Tune(U, dwm, L"EnableAeroPeek", 0) && ok;
    ok = Tune(U, dwm, L"ColorizationOpaqueBlend", 1) && ok;
    // Aşağıdaki çağrılar bu iki değeri değiştirir. Yazı yumuşatma ve tema açık kalır.
    ok = Backup(U, L"Control Panel\\Desktop", L"UserPreferencesMask") && ok;
    ok = Backup(U, L"Control Panel\\Desktop\\WindowMetrics", L"MinAnimate") && ok;
    if (!ok) return false;
    ANIMATIONINFO a{sizeof(a), 0};
    SystemParametersInfoW(SPI_SETANIMATION, sizeof(a), &a, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    for (UINT id : {SPI_SETCOMBOBOXANIMATION, SPI_SETLISTBOXSMOOTHSCROLLING, SPI_SETMENUANIMATION, SPI_SETTOOLTIPANIMATION,
                    SPI_SETSELECTIONFADE, SPI_SETCLIENTAREAANIMATION, SPI_SETCURSORSHADOW, SPI_SETDROPSHADOW})
        SystemParametersInfoW(id, 0, nullptr, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    return true;
}
static bool UndoAdmin() {
    DWORD t = 0;
    std::vector<BYTE> d;
    bool ok = true;
    if (ReadRaw(HKEY_LOCAL_MACHINE, FAST, L"GucPlani", t, d) && d.size() == sizeof(GUID))
        ok = PowerSetActiveScheme(nullptr, (const GUID*)d.data()) == ERROR_SUCCESS;
    RestoreServices();
    return ok && RestoreAll(HKEY_LOCAL_MACHINE);
}

// Yönetici yetkisi isteyen bütün işler.
static void AdminWork(DWORD mask, const std::wstring& src, const std::wstring& url) {
    Log(L"--- kurulum başladı, seçim " + std::to_wstring(mask));
    std::wstring tmp = PrivateDir();
    UserTls();
    {
        WuService wu;
        for (int i = 0; i < PKG_COUNT; i++) {
            if (!(mask & (1u << i))) continue;
            if (Installed(i)) {
                Set(i, DONE, L"kurulu");
                continue;
            }
            std::wstring err;
            bool ok = !tmp.empty();
            if (!ok) err = L"geçici klasör açılamadı";
            if (i == CERT && ok) {
                Set(i, BUSY, L"kuruluyor");
                ok = MachineTls() && AddRoots();
                if (ok)
                    PutDw(HKEY_LOCAL_MACHINE, OWN, L"Sertifika", ROOTS_VERSION);
                else
                    err = L"sertifika eklenemedi";
            }
            // Bir dosya kurulamasa da aynı gruptaki diğerleri denenir.
            for (const File& f : FILES) {
                std::wstring e;
                if (tmp.empty() || f.item != i || FileDone(f)) continue;
                if (!InstallFile(f, src, tmp, e)) {
                    ok = false;
                    err = e;
                    Log(std::wstring(f.name) + L": " + e);
                }
            }
            Set(i, ok ? DONE : FAILED, ok ? L"kuruldu" : err);
        }
    }
    if (mask & UNDO_BTN) Set(HOMEBTN, HomeButton(false) ? BUSY : FAILED, L"geri alınamadı");
    if (mask & (1u << HOMEBTN)) {
        bool have = !ChromePath().empty();
        Set(HOMEBTN, have && HomeButton(true) ? BUSY : FAILED, have ? L"ayarlanamadı" : L"Chrome yok");
    }
    if (mask & (1u << HOME)) Set(HOME, MachineHome(url) ? BUSY : FAILED, L"ayar dosyası değiştirilemedi");
    if (mask & (1u << CLEAN)) {
        Set(CLEAN, BUSY, L"temizleniyor");
        ULONGLONG n = Clean(WinDir() + L"\\Temp");
        Set(CLEAN, BUSY, std::to_wstring((unsigned)(n >> 20)));
    }
    if (mask & (1u << SPEED)) {
        int n = 0;
        bool ok = SpeedAdmin(n);
        Set(SPEED, ok ? BUSY : FAILED, ok ? std::to_wstring(n) : L"bazı ayarlar yapılamadı");
        Log(L"Hızlandırma: açılıştan " + std::to_wstring(n) + L" program çıkarıldı, ayarlar " + (ok ? L"tamam" : L"eksik kaldı"));
    }
    if (mask & UNDO) Set(SPEED, UndoAdmin() ? BUSY : FAILED, L"geri alınamadı");
    if (!tmp.empty()) RemoveTree(tmp);
    Log(L"--- kurulum bitti");
}
// Oturum açan kullanıcının kendi ayarları. Yönetici olarak çalıştırılmaz.
static void UserWork(DWORD mask, const std::wstring& url) {
    UserTls();
    if (mask & (1u << HOME)) {
        UserHome(url);
        if (g_sh->state[HOME] != FAILED) Set(HOME, DONE, L"ayarlandı");
    }
    if ((mask & (1u << HOMEBTN)) && g_sh->state[HOMEBTN] != FAILED)
        Set(HOMEBTN, DONE, OtherHomeSet() ? L"adresi elle seç" : L"ayarlandı");
    if ((mask & UNDO_BTN) && g_sh->state[HOMEBTN] != FAILED) Set(HOMEBTN, DONE, L"geri alındı");
    if (mask & (1u << DEFBROWSER)) {
        std::wstring c = ChromePath();
        DWORD code = 1;
        bool ok = !c.empty() && RunWait(L"\"" + c + L"\" --make-default-browser", code, 1);
        std::wstring p = RegStr(HKEY_CURRENT_USER,
                                L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\http\\UserChoice",
                                L"Progid");
        ok = ok && p.compare(0, 10, L"ChromeHTML") == 0;
        Set(DEFBROWSER, ok ? DONE : FAILED, ok ? L"ayarlandı" : c.empty() ? L"Chrome yok" : L"ayarlanamadı");
    }
    if (mask & (1u << CLEAN)) {
        wchar_t t[MAX_PATH];
        ULONGLONG n = GetTempPathW(MAX_PATH, t) ? Clean(t) : 0;
        unsigned mb = (unsigned)(n >> 20) + _wtoi(g_sh->text[CLEAN]);
        Set(CLEAN, DONE, std::to_wstring(mb) + L" MB silindi");
    }
    if (mask & (1u << SPEED)) {
        int n = 0, m = _wtoi(g_sh->text[SPEED]);
        bool ok = SpeedUser(n);
        if (g_sh->state[SPEED] != FAILED)
            Set(SPEED, ok ? DONE : FAILED, ok ? L"yapıldı, " + std::to_wstring(n + m) + L" program" : L"ayarlanamadı");
    }
    if (mask & UNDO) {
        bool ok = RestoreAll(HKEY_CURRENT_USER) && g_sh->state[SPEED] != FAILED;
        Set(SPEED, ok ? DONE : FAILED, ok ? L"geri alındı" : L"geri alınamadı");
    }
}

static std::wstring ExePath() {
    wchar_t b[MAX_PATH];
    GetModuleFileNameW(nullptr, b, MAX_PATH);
    return b;
}
static std::wstring ExeDir() {
    std::wstring p = ExePath();
    return p.substr(0, p.rfind(L'\\'));
}
static std::wstring PackDir() { return ExeDir() + L"\\Kurulum"; }

static HANDLE OpenShared(const std::wstring& name, bool create) {
    HANDLE m;
    if (create) {
        // Onayı başka bir yönetici hesabı verirse o hesap da yazabilmeli.
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, FALSE};
        ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:(A;;GA;;;OW)(A;;GA;;;BA)(A;;GA;;;SY)", SDDL_REVISION_1,
                                                             &sa.lpSecurityDescriptor, nullptr);
        m = CreateFileMappingW(INVALID_HANDLE_VALUE, sa.lpSecurityDescriptor ? &sa : nullptr, PAGE_READWRITE, 0,
                               sizeof(Shared), name.c_str());
        if (sa.lpSecurityDescriptor) LocalFree(sa.lpSecurityDescriptor);
    } else {
        m = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name.c_str());
    }
    if (!m) return nullptr;
    Shared* s = (Shared*)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared));
    if (!s) {
        CloseHandle(m);
        return nullptr;
    }
    if (create) *s = g_local;
    g_sh = s;
    return m;
}
static int Result(DWORD mask) {
    if ((mask & UNDO) && g_sh->state[SPEED] != DONE) return EXIT_FAIL;
    if ((mask & UNDO_BTN) && g_sh->state[HOMEBTN] != DONE) return EXIT_FAIL;
    for (int i = 0; i < COUNT; i++)
        if ((mask & (1u << i)) && g_sh->state[i] != DONE) return EXIT_FAIL;
    return g_sh->reboot ? 3010 : EXIT_OK;
}
// /kur-yonetici <seçim> <paylaşım adı> <ana sayfa> <klasör>
static int AdminMain(int argc, wchar_t** argv) {
    if (argc != 6 || !Elevated() || !Supported()) return EXIT_FAIL;
    std::wstring url = argv[4];
    DWORD mask = wcstoul(argv[2], nullptr, 10) & (ALL | UNDO | UNDO_BTN);
    if (!ValidUrl(url)) mask &= ~(1u << HOME);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (!OpenShared(argv[3], false)) return EXIT_FAIL;
    AdminWork(mask, argv[5], url);
    return EXIT_OK;
}
// Seçilenleri kurar. Yetki yoksa Windows onayı ister.
static int Install(HWND owner, DWORD mask, const std::wstring& url) {
    if (!Supported()) return EXIT_UNSUPPORTED;
    g_sh->reboot = 0;
    std::wstring src = PackDir();
    if (Elevated()) {
        AdminWork(mask, src, url);
        UserWork(mask, url);
        return Result(mask);
    }
    std::wstring exe = ExePath(), stage;
    wchar_t root[4] = {exe[0], L':', L'\\', 0};
    if (exe.compare(0, 2, L"\\\\") == 0 || GetDriveTypeW(root) == DRIVE_REMOTE) {
        // Yönetici oturumu ağ sürücüsünü görmez, dosyalar önce bu PC'ye kopyalanır.
        wchar_t t[MAX_PATH];
        GetTempPathW(MAX_PATH, t);
        stage = std::wstring(t) + L"Erisim-kaynak";
        CreateDirectoryW(stage.c_str(), nullptr);
        CopyFileW(exe.c_str(), (stage + L"\\Erisim.exe").c_str(), FALSE);
        for (const File& f : FILES) {
            if (!(mask & (1u << f.item)) || FileDone(f)) continue;
            Set(f.item, BUSY, L"kopyalanıyor");
            CopyFileW((src + L"\\" + f.name).c_str(), (stage + L"\\" + f.name).c_str(), FALSE);
        }
        exe = stage + L"\\Erisim.exe";
        src = stage;
    }
    std::wstring name = L"Local\\ErisimKurulum" + std::to_wstring(GetCurrentProcessId());
    HANDLE map = OpenShared(name, true);
    std::wstring args = L"/kur-yonetici " + std::to_wstring(mask) + L" " + name + L" " + url + L" \"" + src + L"\"";
    SHELLEXECUTEINFOW s{};
    s.cbSize = sizeof(s);
    s.fMask = SEE_MASK_NOCLOSEPROCESS;
    s.hwnd = owner;
    s.lpVerb = L"runas";
    s.lpFile = exe.c_str();
    s.lpParameters = args.c_str();
    s.nShow = SW_HIDE;
    int res = EXIT_CANCELLED;
    if (map && ShellExecuteExW(&s) && s.hProcess) {
        while (WaitForSingleObject(s.hProcess, 400) == WAIT_TIMEOUT)
            if (g_notify) PostMessageW(g_notify, WM_SETUP, 0, 0);
        DWORD code = EXIT_FAIL;
        GetExitCodeProcess(s.hProcess, &code);
        CloseHandle(s.hProcess);
        res = EXIT_FAIL;
        if (code == EXIT_OK) UserWork(mask, url);
        for (int i = 0; i < COUNT; i++)
            if ((mask & (1u << i)) && (g_sh->state[i] == BUSY || g_sh->state[i] == IDLE)) Set(i, FAILED, L"yarıda kaldı");
        res = Result(mask);
    } else {
        for (int i = 0; i < COUNT; i++) Set(i, IDLE, L"");
    }
    if (map) {
        g_local = *g_sh;
        Shared* old = g_sh;
        g_sh = &g_local;
        UnmapViewOfFile(old);
        CloseHandle(map);
    }
    if (!stage.empty()) RemoveTree(stage);
    return res;
}

// ---------- güncelleme kontrolü ----------
// "FIREFOX_ESR115": "115.47.0esr" satırından sürümü okur. Beklenmeyen içerikte 0 döner.
static ULONGLONG ParseEsr(const std::string& j) {
    size_t p = j.find("\"FIREFOX_ESR115\"");
    if (p == std::string::npos || (p = j.find(':', p)) == std::string::npos || (p = j.find('"', p)) == std::string::npos)
        return 0;
    unsigned a = 0, b = 0, c = 0;
    if (sscanf(j.c_str() + p + 1, "%u.%u.%u", &a, &b, &c) < 2 || a != 115 || b > 999 || c > 999) return 0;
    return ((ULONGLONG)a << 48) | ((ULONGLONG)b << 32) | ((ULONGLONG)c << 16);
}
static ULONGLONG LatestFirefox() {
#ifdef KUR_TEST
    const wchar_t* url = L"http://127.0.0.1:8099/firefox_versions.json";
#else
    const wchar_t* url = L"https://product-details.mozilla.org/1.0/firefox_versions.json";
#endif
    std::string s;
    UserTls();
    HINTERNET net = InternetOpenW(L"Erisim", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
    DWORD ms = 15000, n = 0;
    if (net) {
        InternetSetOptionW(net, INTERNET_OPTION_CONNECT_TIMEOUT, &ms, sizeof(ms));
        InternetSetOptionW(net, INTERNET_OPTION_RECEIVE_TIMEOUT, &ms, sizeof(ms));
    }
    HINTERNET h = net ? InternetOpenUrlW(net, url, nullptr, 0,
                                         INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_UI |
                                             INTERNET_FLAG_NO_COOKIES, 0)
                      : nullptr;
    char b[4096];
    while (h && s.size() < 65536 && InternetReadFile(h, b, sizeof(b), &n) && n) s.append(b, n);
    if (h) InternetCloseHandle(h);
    if (net) InternetCloseHandle(net);
    return ParseEsr(s);
}
// Eksik veya eski paketler. Windows 7'de sürümü hâlâ değişen tek program Firefox'tur, diğerlerinin son sürümü sabittir.
static DWORD FindUpdates() {
    ULONGLONG v = LatestFirefox();
    g_sh->ffMin = v;
    DWORD m = 0;
    for (int i = 0; i < PKG_COUNT; i++)
        if (!Installed(i)) m |= 1u << i;
    return m;
}
static std::wstring UpdateList(DWORD m) {
    std::wstring r;
    for (int i = 0; i < PKG_COUNT; i++) {
        if (!(m & (1u << i))) continue;
        bool old = (i == FIREFOX && !FirefoxDir().empty()) || (i == CHROME && !ChromePath().empty());
        r += std::wstring(L"•  ") + LABEL[i] + (old ? L" (eski sürüm)" : L" (eksik)") + L"\n";
    }
    return r;
}

// ---------- PC raporu ----------
static std::wstring Report(const std::wstring& extra) {
    std::wstring r;
    auto line = [&](const std::wstring& a, const std::wstring& b) { r += a + L": " + b + L"\r\n"; };
    wchar_t b[256];
    DWORD n = 256;
    GetComputerNameW(b, &n);
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t d[40];
    wsprintfW(d, L"%02d.%02d.%d %02d:%02d", t.wDay, t.wMonth, t.wYear, t.wHour, t.wMinute);
    r = L"PC RAPORU\r\n\r\n";
    line(L"Bilgisayar", b);
    line(L"Tarih", d);
    OSVERSIONINFOEXW v = OsVer();
    std::wstring os = RegStr(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"ProductName");
    line(L"Windows", os + L" " + v.szCSDVersion + (Is64() ? L" 64 bit" : L" 32 bit") + L" (" +
                         std::to_wstring(v.dwBuildNumber) + L")");
    if (v.dwMajorVersion == 6 && v.dwMinorVersion == 1 && !v.wServicePackMajor)
        line(L"UYARI", L"Service Pack 1 yok, önce SP1 kurulmalı");
    line(L"İşlemci", RegStr(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString"));
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof(m);
    GlobalMemoryStatusEx(&m);
    line(L"RAM", std::to_wstring((unsigned)((m.ullTotalPhys + (1 << 19)) >> 20)) + L" MB");
    ULARGE_INTEGER fr{}, to{};
    std::wstring sys = WinDir().substr(0, 3);
    if (GetDiskFreeSpaceExW(sys.c_str(), nullptr, &to, &fr)) {
        line(L"Disk " + sys.substr(0, 1), std::to_wstring((unsigned)(fr.QuadPart >> 30)) + L" GB boş / " +
                                             std::to_wstring((unsigned)(to.QuadPart >> 30)) + L" GB");
        if ((fr.QuadPart >> 30) < 6) line(L"UYARI", L"Kurulum için en az 6 GB boş alan önerilir");
    }
    std::wstring c = ChromePath(), f = FirefoxDir();
    line(L"Chrome", c.empty() ? L"yok" : VerText(FileVer(c)));
    line(L"Firefox", f.empty() ? L"yok" : VerText(FileVer(f + L"\\firefox.exe")));
    r += L"\r\nPAKETLER\r\n";
    for (int i = 0; i < PKG_COUNT; i++) line(LABEL[i], Installed(i) ? L"kurulu" : L"EKSİK");
    r += extra;
    std::string log = ReadFileAll(WinDir() + L"\\Logs\\Erisim-kurulum.log");
    if (!log.empty()) {
        if (log.size() > 3000) log = log.substr(log.find('\n', log.size() - 3000) + 1);
        int k = MultiByteToWideChar(CP_UTF8, 0, log.data(), (int)log.size(), nullptr, 0);
        std::wstring w(k, 0);
        MultiByteToWideChar(CP_UTF8, 0, log.data(), (int)log.size(), &w[0], k);
        r += L"\r\nSON KURULUM KAYDI\r\n" + w;
    }
    r += L"\r\nMehmet Karadeniz, 2026-2027\r\n";
    return r;
}
// Raporu programın yanındaki Raporlar klasörüne, olmazsa masaüstüne yazar.
static std::wstring SaveReport(const std::wstring& extra) {
    wchar_t pc[64];
    DWORD n = 64;
    if (!GetComputerNameW(pc, &n)) lstrcpyW(pc, L"PC");
    std::string s = "\xEF\xBB\xBF" + U8(Report(extra));
    std::wstring d = ExeDir() + L"\\Raporlar";
    CreateDirectoryW(d.c_str(), nullptr);
    std::wstring p = d + L"\\" + pc + L".txt";
    if (WriteFileAll(p, s)) return p;
    wchar_t b[MAX_PATH];
    if (SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, b) != S_OK) return L"";
    p = std::wstring(b) + L"\\Rapor-" + pc + L".txt";
    return WriteFileAll(p, s) ? p : L"";
}

}  // namespace setup7
