// Erişim - Scratch ve GitHub erişim aracı (zapret2/winws2 başlatıcı)
// Mehmet Karadeniz, 2026-2027
#define UNICODE
#define _UNICODE
#define NOMINMAX
#include <windows.h>
#include <algorithm>
using std::max;
using std::min;
#include <gdiplus.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <string>
#include "bookmarks.h"
#include "clock.h"
#include "limiter.h"
#include "setup7.h"
#include "drivers.h"
#include "version.h"
using namespace Gdiplus;

static const wchar_t* APP_NAME = L"Erişim";
static const wchar_t* APP_VER = L"v1.20";
#ifdef _WIN64
static const wchar_t* DOMAINS =
    L"scratch.mit.edu,github.com,github.io,githubusercontent.com,githubassets.com,"
    L"steampowered.com,steamcommunity.com,steamstatic.com,steamcontent.com,steamserver.net,"
    L"steamusercontent.com,steam-chat.com,steamgames.com,valvesoftware.com,"
    L"epicgames.com,epicgames.dev,epicgames.net,epicgamescdn.com,unrealengine.com";
#else
// 32 bit Windows sürümünde yalnızca Scratch alan adları işlenir.
static const wchar_t* DOMAINS =
    L"scratch.mit.edu,recaptcha.net,gstatic.com,wistia.com,wistia.net,akamaihd.net";
#endif
static const wchar_t* STRATEGY =
    L" --wf-l3=ipv4 --wf-tcp-out=80,443"
    L" --payload=tls_client_hello"
    L" --lua-desync=fake:blob=fake_default_tls:tcp_md5:repeats=1"
    L" --payload=http_req"
    L" --lua-desync=fake:blob=fake_default_http:tcp_md5:repeats=1"
    L" --hostlist-domains=";
// 2. profil: Rockstar / ROS sunucuları için farklı strateji (ERR_SSL_PROTOCOL_ERROR için)
// fake (düşük ip_ttl) + multisplit (seqovl). badseq bu lua'da yok, ip_ttl kullanıldı.
static const wchar_t* PROFILE2 =
    L" --new"
    L" --payload=tls_client_hello"
    L" --lua-desync=fakedsplit:pos=1,midsld:ip_ttl=4:badsum:repeats=2"
    L" --payload=http_req"
    L" --lua-desync=fakedsplit:pos=1,host:ip_ttl=4:badsum:repeats=2"
    L" --hostlist-domains=rockstargames.com,rockstar-games.com,rockstargames.net";
// 3. profil: Xbox Live. MEB ağında test edildi: ip_ttl=5 sahte paket gerçek sunucuya ulaştırıyor.
static const wchar_t* PROFILE3 =
    L" --new"
    L" --payload=tls_client_hello"
    L" --lua-desync=fake:blob=fake_default_tls:ip_ttl=5:repeats=2"
    L" --payload=http_req"
    L" --lua-desync=fake:blob=fake_default_http:ip_ttl=5:repeats=2"
    L" --hostlist-domains=xboxlive.com,xboxservices.com,xboxab.com,playfabapi.com,playfab.com,xbox.com,gamepass.com,ecs.office.com";

static const int W = 360, H = 640;  // istemci alanı (96 DPI)
enum { BTN_SHARE, BTN_THEME, BTN_SITES, BTN_CIRCLE, BTN_MAIN, BTN_APPS, BTN_BACK, BTN_ADDAPPS, BTN_CLOCK, BTN_SETUP, BTN_UPDATE, BTN_DRIVERS, BTN_RESCAN, BTN_DEVMGR, BTN_DOWNLOAD, BTN_REPORT, BTN_NEWVER, BTN_ROW0,
       BTN_COUNT = BTN_ROW0 + setup7::COUNT };

// 64 bit sürümün mevcut kapsamı korunur. 32 bit sürüm yalnızca Scratch için bypass kullanır.
#ifdef _WIN64
static const bool HAS_BYPASS = true;
static const bool SCRATCH_ONLY = false;
static const bool HAS_SETUP = false;
#else
static const bool HAS_BYPASS = true;
static const bool SCRATCH_ONLY = true;
static const bool HAS_SETUP = true;
#endif

static HWND g_hwnd;
static HANDLE g_proc = nullptr;
static bool g_dark = false;
static int g_dpi = 96;
static int g_hover = -1, g_press = -1;
static std::wstring g_err;
static std::wstring g_custom;  // kullanıcının eklediği siteler, satır satır
static HWND g_mgr = nullptr;
static wchar_t g_dir[MAX_PATH];
static wchar_t g_bin[MAX_PATH];  // dosyaların açıldığı klasör
static wchar_t g_exe[MAX_PATH];
static RectF g_btn[BTN_COUNT];
static bool g_apps = !HAS_BYPASS;  // internet uygulamaları bölümü açık
static std::wstring g_appsMsg;
static bool g_appsOk = false;
static bool g_setup = false;                   // Windows 7 kurulum bölümü açık
static bool g_drv = false;                     // sürücü bölümü açık
static std::vector<drivers::Device> g_devs;    // yalnızca pencere iş parçacığı değiştirir
static bool g_scanning = false;
static std::wstring g_drvMsg;
static bool g_drvOk = false;
static bool g_checking = false;                // güncelleme kontrolü sürüyor
static bool g_can = false;                     // bu PC'ye kurulabilir (Windows 7 SP1, 32 bit)
static DWORD g_sel = 0;                        // işaretli satırlar
static volatile LONG g_work = 0;               // indirme veya kurulum sürüyor
static std::wstring g_setupMsg;
static bool g_setupOk = false;
static HWND g_homeEdit = nullptr;
static WNDPROC g_homeOld = nullptr;
static HFONT g_homeFont = nullptr;
static HWND g_limEdit = nullptr;
static HFONT g_limFont = nullptr;
static std::wstring g_limText;  // kutudaki geçerli son değer, boş = sınırsız
static double g_limit = 0;      // Mbps (megabit/sn), 0 = sınırsız
static bool g_limBad = false;   // kutuda geçersiz değer var
static std::wstring g_limErr;
static int g_newVer = 0;        // yayındaki daha yeni sürüm, yoksa 0
static bool g_verBusy = false;  // sürüm kontrolü sürüyor
static bool g_verAgain = false; // süren kontrol sonuç vermezse bir kez daha bakılacak
static const double LIMIT_MIN = 0.5, LIMIT_MAX = 8000;

struct Theme {
    Color bg, text, sub, chip, border, hover, accent, idle, danger;
};
static Theme Light() {
    return {Color(255, 247, 247, 248), Color(255, 17, 24, 39),   Color(255, 107, 114, 128),
            Color(255, 255, 255, 255), Color(255, 229, 231, 235), Color(255, 236, 238, 241),
            Color(255, 22, 163, 74),   Color(255, 209, 213, 219), Color(255, 220, 38, 38)};
}
static Theme Dark() {
    return {Color(255, 22, 24, 29),    Color(255, 243, 244, 246), Color(255, 156, 163, 175),
            Color(255, 34, 37, 44),    Color(255, 46, 50, 58),    Color(255, 40, 44, 51),
            Color(255, 34, 197, 94),   Color(255, 58, 63, 72),    Color(255, 248, 113, 113)};
}

// Bu iki işlev yalnızca Windows 10'da vardır, eski sürümlerde karşılıkları kullanılır.
static int SystemDpi() {
    typedef UINT(WINAPI * Fn)();
    Fn f = (Fn)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForSystem");
    if (f) return (int)f();
    HDC dc = GetDC(nullptr);
    int v = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    return v;
}
static void WindowFrame(RECT* r, DWORD style) {
    typedef BOOL(WINAPI * Fn)(LPRECT, DWORD, BOOL, DWORD, UINT);
    Fn f = (Fn)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi");
    if (f)
        f(r, style, FALSE, 0, g_dpi);
    else
        AdjustWindowRectEx(r, style, FALSE, 0);
}

static REAL S(REAL v) { return v * g_dpi / 96.0f; }
static bool Active() { return g_proc != nullptr; }

// ---------- ayarlar ----------
static const wchar_t* REG_KEY = L"Software\\MehmetKaradeniz\\Erisim";
static void LoadTheme() {
    DWORD v = 0, sz = sizeof(v);
    if (RegGetValueW(HKEY_CURRENT_USER, REG_KEY, L"Dark", RRF_RT_REG_DWORD, nullptr, &v, &sz) ==
        ERROR_SUCCESS) {
        g_dark = v != 0;
        return;
    }
    DWORD light = 1;
    sz = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER,
                 L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &sz);
    g_dark = light == 0;
}
static void LoadCustom() {
    wchar_t buf[8192];
    DWORD sz = sizeof(buf);
    if (RegGetValueW(HKEY_CURRENT_USER, REG_KEY, L"Custom", RRF_RT_REG_SZ, nullptr, buf, &sz) ==
        ERROR_SUCCESS)
        g_custom = buf;
    else
        g_custom.clear();
}
static void SaveCustom() {
    RegSetKeyValueW(HKEY_CURRENT_USER, REG_KEY, L"Custom", REG_SZ, g_custom.c_str(),
                    (DWORD)((g_custom.size() + 1) * sizeof(wchar_t)));
}
// satır ayrılmış listeyi virgülle birleştir, boşları ve baştaki http(s):// , / kısımlarını temizle
static std::wstring CustomCsv() {
    std::wstring out;
    size_t i = 0;
    while (i < g_custom.size()) {
        size_t j = g_custom.find(L'\n', i);
        if (j == std::wstring::npos) j = g_custom.size();
        std::wstring d = g_custom.substr(i, j - i);
        i = j + 1;
        size_t a = d.find_first_not_of(L" \t\r");
        if (a == std::wstring::npos) continue;
        size_t b = d.find_last_not_of(L" \t\r");
        d = d.substr(a, b - a + 1);
        // şema ve yol temizle
        size_t p = d.find(L"://");
        if (p != std::wstring::npos) d = d.substr(p + 3);
        size_t sl = d.find(L'/');
        if (sl != std::wstring::npos) d = d.substr(0, sl);
        if (d.empty()) continue;
        if (!out.empty()) out += L',';
        out += d;
    }
    return out;
}

// "2", "2,5" veya "2.5" kabul eder. Boş ve 0 sınırsız demektir.
static bool ParseLimit(std::wstring s, double& out, double lo = LIMIT_MIN) {
    size_t a = s.find_first_not_of(L" \t");
    if (a == std::wstring::npos) {
        out = 0;
        return true;
    }
    s = s.substr(a, s.find_last_not_of(L" \t") - a + 1);
    if (s.find_first_not_of(L"0123456789.,") != std::wstring::npos) return false;
    std::replace(s.begin(), s.end(), L',', L'.');
    wchar_t* end = nullptr;
    double v = wcstod(s.c_str(), &end);
    if (end == s.c_str() || *end) return false;
    if (v != 0 && (v < lo || v > LIMIT_MAX)) return false;
    out = v;
    return true;
}
static const wchar_t* LIMIT_VAL = L"LimitMbps";
static void SaveLimit() {
    RegSetKeyValueW(HKEY_CURRENT_USER, REG_KEY, LIMIT_VAL, REG_SZ, g_limText.c_str(),
                    (DWORD)((g_limText.size() + 1) * sizeof(wchar_t)));
}
static void LoadLimit() {
    wchar_t buf[32];
    DWORD sz = sizeof(buf);
    if (RegGetValueW(HKEY_CURRENT_USER, REG_KEY, LIMIT_VAL, RRF_RT_REG_SZ, nullptr, buf, &sz) ==
        ERROR_SUCCESS) {
        if (ParseLimit(buf, g_limit)) g_limText = buf;
        return;
    }
    // v1.18 ve öncesi değeri MB/sn olarak "Limit" adıyla saklardı. Hız aynı kalsın diye 8 ile çarpılır.
    sz = sizeof(buf);
    double mb = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, REG_KEY, L"Limit", RRF_RT_REG_SZ, nullptr, buf, &sz) !=
            ERROR_SUCCESS ||
        !ParseLimit(std::wstring(buf), mb, 0.1) || mb <= 0)
        return;
    g_limit = min(mb * 8, LIMIT_MAX);
    swprintf(buf, 32, L"%.6g", g_limit);
    g_limText = buf;
    std::replace(g_limText.begin(), g_limText.end(), L'.', L',');
    SaveLimit();
}

static void SaveTheme() {
    DWORD v = g_dark ? 1 : 0;
    RegSetKeyValueW(HKEY_CURRENT_USER, REG_KEY, L"Dark", REG_DWORD, &v, sizeof(v));
}
static void ApplyTitleBar() {
    BOOL d = g_dark;
    DwmSetWindowAttribute(g_hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &d, sizeof(d));
}

// ---------- winws2 yönetimi ----------
static void KillByName(const wchar_t* name) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (_wcsicmp(pe.szExeFile, name) != 0) continue;
        HANDLE p = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
        if (!p) continue;
        TerminateProcess(p, 0);
        WaitForSingleObject(p, 3000);
        CloseHandle(p);
    }
    CloseHandle(snap);
}

static void RemoveDriverService() {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return;
    SC_HANDLE svc = OpenServiceW(scm, L"WinDivert", SERVICE_STOP | DELETE);
    if (svc) {
        SERVICE_STATUS st;
        ControlService(svc, SERVICE_CONTROL_STOP, &st);
        DeleteService(svc);
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
}

// Sınır yalnızca araç açıkken geçerlidir.
static void ApplyLimit() {
    DWORD e = limiter::Apply(g_bin, Active() ? g_limit / 8 : 0);  // limiter MB/sn ister
    g_limErr = e ? L"Hız sınırı uygulanamadı (hata " + std::to_wstring(e) + L")" : L"";
}

static void StopBypass() {
    limiter::Stop();  // sürücü kaldırılmadan önce kapanmalı
    g_limErr.clear();
    if (g_proc) {
        TerminateProcess(g_proc, 0);
        WaitForSingleObject(g_proc, 3000);
        CloseHandle(g_proc);
        g_proc = nullptr;
    }
    KillByName(L"winws2.exe");
    RemoveDriverService();
}

// ---------- gömülü dosyalar ----------
struct Embedded { int id; const wchar_t* name; };
#ifdef _WIN64
static const Embedded FILES[] = {
    {101, L"winws2.exe"},      {102, L"cygwin1.dll"},     {103, L"WinDivert.dll"},
    {104, L"WinDivert64.sys"}, {105, L"lua\\lib.lua"},    {106, L"lua\\antidpi.lua"},
    {107, L"lua\\auto.lua"},
};
#else
static const Embedded FILES[] = {
    {101, L"winws2.exe"},      {102, L"cygwin1.dll"},     {103, L"WinDivert.dll"},
    {104, L"WinDivert32.sys"}, {105, L"lua\\lib.lua"},    {106, L"lua\\antidpi.lua"},
    {107, L"lua\\auto.lua"},
};
#endif

// Dosya gömülü içerikle birebir aynı mı? Yalnızca boyuta bakmak yetmez, dosya yönetici yetkisiyle çalışıyor.
static bool SameContent(const std::wstring& path, const void* data, DWORD size) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER len{};
    bool same = GetFileSizeEx(f, &len) && len.QuadPart == size;
    if (same) {
        std::vector<BYTE> b(size);
        DWORD n = 0;
        same = ReadFile(f, b.data(), size, &n, nullptr) && n == size && memcmp(b.data(), data, size) == 0;
    }
    CloseHandle(f);
    return same;
}
static bool WriteIfChanged(const std::wstring& path, const void* data, DWORD size) {
    if (SameContent(path, data, size)) return true;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    BOOL ok = WriteFile(f, data, size, &w, nullptr) && w == size;
    CloseHandle(f);
    return ok;
}

// Program Files altına yalnızca yönetici yazabilir. Eski sürümler LOCALAPPDATA kullanıyordu, orası herkese açıktı.
static std::wstring BaseDir() {
    wchar_t b[MAX_PATH];
    if (SHGetFolderPathW(nullptr, CSIDL_PROGRAM_FILES, nullptr, 0, b) != S_OK) return L"";
#ifdef _WIN64
    return std::wstring(b) + L"\\Erisim";
#else
    // x86 ve x64 motor dosyaları aynı klasörde birbirinin üzerine yazılmasın.
    return std::wstring(b) + L"\\Erisim-32bit";
#endif
}

static bool ExtractFiles() {
    std::wstring dir = BaseDir();
    if (dir.empty()) return false;
    CreateDirectoryW(dir.c_str(), nullptr);
    dir += std::wstring(L"\\") + APP_VER;
    CreateDirectoryW(dir.c_str(), nullptr);
    CreateDirectoryW((dir + L"\\lua").c_str(), nullptr);
    for (const Embedded& e : FILES) {
        HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(e.id), MAKEINTRESOURCEW(10));
        if (!r) return false;
        HGLOBAL g = LoadResource(nullptr, r);
        DWORD size = SizeofResource(nullptr, r);
        if (!g || !WriteIfChanged(dir + L"\\" + e.name, LockResource(g), size)) return false;
    }
    wcscpy(g_bin, dir.c_str());
    return true;
}

// Eski sürüm klasörlerini siler. Yalnızca bizim koyduğumuz dosyalara dokunur, klasör boşalmazsa kalır.
// Bağlantı (junction) olan klasörler atlanır, böylece silme başka bir yere yönlendirilemez.
static void RemoveOldVersions(const std::wstring& base) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((base + L"\\v*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::wstring d = base + L"\\" + fd.cFileName;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
            _wcsicmp(d.c_str(), g_bin) == 0)
            continue;
        DWORD lua = GetFileAttributesW((d + L"\\lua").c_str());
        if (lua != INVALID_FILE_ATTRIBUTES && (lua & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        for (const Embedded& e : FILES) DeleteFileW((d + L"\\" + e.name).c_str());
        RemoveDirectoryW((d + L"\\lua").c_str());
        RemoveDirectoryW(d.c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
static void CleanOld() {
    RemoveOldVersions(BaseDir());
    wchar_t b[MAX_PATH];
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH)) RemoveOldVersions(std::wstring(b) + L"\\Erisim");
}

// Defender istisnasını yalnızca korumalı klasörümüz için ekle ve eski sürümlerin istisnalarını sil.
// Klasör sürümden bağımsızdır, bu yüzden bir kez yeter. Komut başarısızsa sonraki açılışta yeniden denenir.
static void AddDefenderExclusion() {
    DWORD done = 0, sz = sizeof(done);
    if (RegGetValueW(HKEY_CURRENT_USER, REG_KEY, L"Excluded", RRF_RT_REG_DWORD, nullptr, &done,
                     &sz) == ERROR_SUCCESS &&
        done >= 2)
        return;
    std::wstring ps = setup7::Sys(L"WindowsPowerShell\\v1.0\\powershell.exe");
    std::wstring cmd = L"\"" + ps + L"\" -NoProfile -WindowStyle Hidden -Command "
                       L"\"$ErrorActionPreference='Stop'; try { "
                       L"Add-MpPreference -ExclusionPath (Join-Path $env:ProgramFiles 'Erisim'); "
                       L"$o=@((Get-MpPreference).ExclusionPath | Where-Object { $_ -like (Join-Path $env:LOCALAPPDATA 'Erisim\\v*') }); "
                       L"if ($o.Count) { Remove-MpPreference -ExclusionPath $o }; exit 0 } catch { exit 1 }\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(ps.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        nullptr, &si, &pi))
        return;
    DWORD code = 1;
    if (WaitForSingleObject(pi.hProcess, 15000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (code) return;
    DWORD v = 2;
    RegSetKeyValueW(HKEY_CURRENT_USER, REG_KEY, L"Excluded", REG_DWORD, &v, sizeof(v));
}

// ---------- sürüm kontrolü ----------
static const UINT WM_NEWVER = WM_APP + 11;
static DWORD WINAPI VersionThread(void* delay) {
    Sleep((DWORD)(DWORD_PTR)delay);
    PostMessageW(g_hwnd, WM_NEWVER, version::Latest(), 0);
    return 0;
}
static void CheckVersion(DWORD delay) {
    if (g_newVer) return;
    if (g_verBusy) {
        g_verAgain = true;
        return;
    }
    HANDLE t = CreateThread(nullptr, 0, VersionThread, (void*)(DWORD_PTR)delay, 0, nullptr);
    if (!t) return;
    CloseHandle(t);
    g_verBusy = true;
}
// Evet denirse indirme tarayıcıda başlar. explorer.exe tarayıcıyı yönetici yetkisi olmadan açar.
static bool OfferVersion() {
    if (!g_newVer) return false;
    std::wstring q = L"Erişim " + version::Text(g_newVer) + L" yayınlandı. Sendeki sürüm: " + APP_VER +
                     L"\n\nŞimdi indirilsin mi?\nİndikten sonra bu pencereyi kapat ve yeni dosyayı eskisinin üzerine koy.";
    if (MessageBoxW(g_hwnd, q.c_str(), APP_NAME, MB_YESNO | MB_ICONINFORMATION) != IDYES) return false;
    ShellExecuteW(g_hwnd, L"open", L"explorer.exe", version::EXE_URL, nullptr, SW_SHOWNORMAL);
    return true;
}

static void StartBypass() {
    StopBypass();
    bool first = !g_bin[0];
#ifdef _WIN64
    if (first) AddDefenderExclusion();
#endif
    if (first && !ExtractFiles()) {
        g_err = L"Dosyalar açılamadı (" + std::to_wstring(GetLastError()) + L")";
        return;
    }
    if (first) CleanOld();
    std::wstring exe = std::wstring(g_bin) + L"\\winws2.exe";
    std::wstring pre = L"lua/";
    std::wstring lua = L" --lua-init=@" + pre + L"lib.lua --lua-init=@" + pre +
                       L"antidpi.lua --lua-init=@" + pre + L"auto.lua";
    std::wstring domains = DOMAINS;
#ifdef _WIN64
    // x64 sürümünün özel site listesi ve profilleri aynen korunur.
    std::wstring extra = CustomCsv();
    if (!extra.empty()) domains += L"," + extra;
    std::wstring cmd = L"\"" + exe + L"\"" + lua + STRATEGY + domains + PROFILE2 + PROFILE3;
#else
    // x86 sürümünde kullanıcı listesi ve diğer profiller kesinlikle komuta eklenmez.
    std::wstring cmd = L"\"" + exe + L"\"" + lua + STRATEGY + domains;
#endif
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        g_bin, &si, &pi)) {
        g_err = L"Başlatılamadı (hata " + std::to_wstring(GetLastError()) + L")";
        return;
    }
    CloseHandle(pi.hThread);
    g_proc = pi.hProcess;
    g_err.clear();
    if (!SCRATCH_ONLY) ApplyLimit();
    CheckVersion(3000);  // GitHub okul ağında ancak erişim açılınca görülebilir
}

// Süreç kendiliğinden kapandıysa durumu güncelle
static void CheckProcess() {
    if (!g_proc || WaitForSingleObject(g_proc, 0) != WAIT_OBJECT_0) return;
    DWORD code = 0;
    GetExitCodeProcess(g_proc, &code);
    CloseHandle(g_proc);
    g_proc = nullptr;
    limiter::Stop();
    g_limErr.clear();
    RemoveDriverService();
    g_err = L"winws2 beklenmedik şekilde kapandı (kod " + std::to_wstring(code) + L")";
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

static void Share() {
    std::wstring arg = L"/select,\"" + std::wstring(g_exe) + L"\"";
    ShellExecuteW(g_hwnd, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
}

// ---------- çizim ----------
static void RoundPath(GraphicsPath& p, RectF r, REAL rad) {
    REAL d = rad * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
}

static void FillRound(Graphics& g, RectF r, REAL rad, Color fill, const Color* border = nullptr) {
    GraphicsPath p;
    RoundPath(p, r, rad);
    SolidBrush b(fill);
    g.FillPath(&b, &p);
    if (border) {
        Pen pen(*border, S(1));
        g.DrawPath(&pen, &p);
    }
}

static void Text(Graphics& g, const wchar_t* s, RectF r, REAL size, int style, Color c,
                 StringAlignment h = StringAlignmentCenter, const wchar_t* face = L"Segoe UI") {
    Font f(face, S(size), style, UnitPixel);
    StringFormat sf;
    sf.SetAlignment(h);
    sf.SetLineAlignment(StringAlignmentCenter);
    sf.SetFormatFlags(StringFormatFlagsNoWrap);
    SolidBrush b(c);
    g.DrawString(s, -1, &f, r, &sf, &b);
}

static void Icon(Graphics& g, const wchar_t* glyph, RectF r, REAL size, Color c) {
    static const bool mdl2 = FontFamily(L"Segoe MDL2 Assets").IsAvailable();
    if (mdl2) {
        Text(g, glyph, r, size, FontStyleRegular, c, StringAlignmentCenter, L"Segoe MDL2 Assets");
        return;
    }
    // Windows 7 ve 8'de MDL2 yok, Segoe UI Symbol karşılıkları kullanılır.
    const wchar_t* alt = L"\u25CF";
    switch (glyph[0]) {
        case 0xE710: alt = L"+"; break;       // site ekle
        case 0xE72D: alt = L"\u2197"; break;  // paylaş
        case 0xE706: alt = L"\u2600"; break;  // gündüz
        case 0xE708: alt = L"\u263E"; break;  // gece
        case 0xE7E8: alt = L"\u25B6"; break;  // başlat
        case 0xE72B: alt = L"\u2190"; break;  // geri
    }
    Text(g, alt, r, size * 1.2f, FontStyleRegular, c, StringAlignmentCenter, L"Segoe UI Symbol");
}

static void Chip(Graphics& g, const Theme& t, REAL cx, REAL y, const wchar_t* label) {
    Font f(L"Segoe UI", S(13), FontStyleRegular, UnitPixel);
    RectF m;
    g.MeasureString(label, -1, &f, PointF(0, 0), &m);
    REAL w = m.Width + S(30), h = S(28);
    RectF r(cx - w / 2, y, w, h);
    FillRound(g, r, h / 2, t.chip, &t.border);
    SolidBrush dot(Active() ? t.accent : t.idle);
    g.FillEllipse(&dot, r.X + S(12), y + h / 2 - S(3.5f), S(7), S(7));
    Text(g, label, RectF(r.X + S(22), y, w - S(26), h), 13, FontStyleRegular, t.text,
         StringAlignmentNear);
}

static void Footer(Graphics& g, const Theme& t, REAL Wd) {
    REAL half = (Wd - S(88)) / 2;
    if (!HAS_BYPASS || HAS_SETUP) {
        g_btn[BTN_UPDATE] = RectF(S(48) + half, S(494), half, S(40));
        FillRound(g, g_btn[BTN_UPDATE], S(12), g_hover == BTN_UPDATE ? t.hover : t.chip, &t.border);
        Text(g, g_checking ? L"Bakılıyor..." : L"Güncellemeler", g_btn[BTN_UPDATE], 14, FontStyleRegular, g_checking ? t.sub : t.text);
    }
    g_btn[BTN_CLOCK] = RectF(S(40), S(494), (!HAS_BYPASS || HAS_SETUP) ? half : Wd - S(80), S(40));
    FillRound(g, g_btn[BTN_CLOCK], S(12), g_hover == BTN_CLOCK ? t.hover : t.chip, &t.border);
    Text(g, L"Saati düzelt", g_btn[BTN_CLOCK], 14, FontStyleRegular, t.text);
    g_btn[BTN_DRIVERS] = RectF(S(48) + half, S(542), half, S(40));
    FillRound(g, g_btn[BTN_DRIVERS], S(12), g_hover == BTN_DRIVERS ? t.hover : t.chip, &t.border);
    Text(g, L"Sürücüler", g_btn[BTN_DRIVERS], 14, FontStyleRegular, t.text);
    g_btn[BTN_SETUP] = RectF(S(40), S(542), half, S(40));
    FillRound(g, g_btn[BTN_SETUP], S(12), g_hover == BTN_SETUP ? t.hover : t.chip, &t.border);
    Text(g, HAS_SETUP ? L"Windows 7 kurulum" : L"Güncellemeler", g_btn[BTN_SETUP], 13, FontStyleRegular, t.text);
    Text(g, L"Mehmet Karadeniz, 2026-2027", RectF(0, S(596), Wd, S(24)), 11, FontStyleRegular,
         t.sub);
}

// ---------- internet uygulamaları bölümü ----------
static Image* LoadPng(const void* data, int size) {
    HGLOBAL m = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!m) return nullptr;
    memcpy(GlobalLock(m), data, size);
    GlobalUnlock(m);
    IStream* st = nullptr;
    if (CreateStreamOnHGlobal(m, TRUE, &st) != S_OK) return nullptr;
    Image* img = Image::FromStream(st);
    st->Release();  // Image kendi başvurusunu tutar
    return img;
}
static void PaintApps(Graphics& g, const Theme& t, REAL Wd) {
    REAL x = S(20);
    if (HAS_BYPASS) {
        g_btn[BTN_BACK] = RectF(S(14), S(58), S(32), S(32));
        if (g_hover == BTN_BACK) FillRound(g, g_btn[BTN_BACK], S(10), t.hover);
        Icon(g, L"\uE72B", g_btn[BTN_BACK], 14, t.text);
        x = S(50);
    }
    Text(g, L"İnternet uygulamaları", RectF(x, S(58), Wd - x, S(32)), 17, FontStyleRegular, t.text,
         StringAlignmentNear, L"Segoe UI Semibold");
    Text(g, L"Chrome'un sık kullanılanlar çubuğuna eklenir",
         RectF(S(20), S(92), Wd - S(30), S(22)), 12, FontStyleRegular, t.sub, StringAlignmentNear);
    REAL row = S(23);
    RectF box(S(20), S(122), Wd - S(40), row * bookmarks::SITE_COUNT + S(10));
    FillRound(g, box, S(12), t.chip, &t.border);
    static Image* icon[bookmarks::SITE_COUNT];
    for (int i = 0; i < bookmarks::SITE_COUNT; i++) {
        REAL y = box.Y + S(5) + row * i;
        const bookmarks::Site& s = bookmarks::SITES[i];
        if (!icon[i]) icon[i] = LoadPng(s.icon, s.iconSize);
        if (icon[i]) g.DrawImage(icon[i], RectF(box.X + S(12), y + row / 2 - S(8), S(16), S(16)));
        std::wstring name = s.name;
        if (s.onBar) name += L" (klasörün yanında)";
        Text(g, name.c_str(), RectF(box.X + S(34), y, box.Width - S(38), row), 13,
             FontStyleRegular, t.text, StringAlignmentNear);
    }
    Text(g, g_appsMsg.c_str(), RectF(S(10), S(406), Wd - S(20), S(24)), 13, FontStyleRegular,
         g_appsOk ? t.accent : t.danger);
    g_btn[BTN_ADDAPPS] = RectF(S(40), S(438), Wd - S(80), S(48));
    Color a = t.accent;
    if (g_hover == BTN_ADDAPPS)
        a = Color(255, (BYTE)max(0, a.GetR() - 18), (BYTE)max(0, a.GetG() - 18),
                  (BYTE)max(0, a.GetB() - 18));
    FillRound(g, g_btn[BTN_ADDAPPS], S(12), a);
    Text(g, L"Chrome'a ekle", g_btn[BTN_ADDAPPS], 15, FontStyleRegular, Color(255, 255, 255, 255),
         StringAlignmentCenter, L"Segoe UI Semibold");
    Footer(g, t, Wd);
}

// ---------- Windows 7 kurulum bölümü ----------
static const REAL ROW_Y = 122, ROW_H = 28;
static void PaintSetup(Graphics& g, const Theme& t, REAL Wd) {
    using namespace setup7;
    g_btn[BTN_BACK] = RectF(S(14), S(58), S(32), S(32));
    if (g_hover == BTN_BACK) FillRound(g, g_btn[BTN_BACK], S(10), t.hover);
    Icon(g, L"\uE72B", g_btn[BTN_BACK], 14, t.text);
    Text(g, L"Windows 7 kurulum", RectF(S(50), S(58), Wd - S(50), S(32)), 17, FontStyleRegular, t.text,
         StringAlignmentNear, L"Segoe UI Semibold");
    Text(g, g_can ? L"İşaretlediklerin sırayla ve sessizce kurulur" : L"Bu PC'de dosyalar indirilir, kurulum Windows 7'de yapılır",
         RectF(S(20), S(92), Wd - S(24), S(22)), 12, FontStyleRegular, t.sub, StringAlignmentNear);
    RectF box(S(20), S(ROW_Y - 4), Wd - S(40), S(ROW_H * COUNT + 8));
    FillRound(g, box, S(12), t.chip, &t.border);
    for (int i = 0; i < COUNT; i++) {
        REAL y = S(ROW_Y + ROW_H * i);
        bool usable = g_can || i < PKG_COUNT, on = usable && (g_sel & (1u << i));
        if (usable) g_btn[BTN_ROW0 + i] = RectF(box.X + S(4), y + S(1), i == HOME ? S(104) : box.Width - S(8), S(ROW_H - 2));
        if (g_hover == BTN_ROW0 + i && !g_work) FillRound(g, g_btn[BTN_ROW0 + i], S(8), t.hover);
        RectF ck(box.X + S(12), y + S(6), S(16), S(16));
        FillRound(g, ck, S(4), on ? t.accent : t.chip, on ? &t.accent : &t.idle);
        if (on) {
            Pen pen(Color(255, 255, 255, 255), S(2));
            PointF p[3] = {PointF(ck.X + S(4), ck.Y + S(8)), PointF(ck.X + S(7), ck.Y + S(11)),
                           PointF(ck.X + S(12), ck.Y + S(5))};
            g.DrawLines(&pen, p, 3);
        }
        Text(g, LABEL[i], RectF(box.X + S(36), y, S(180), S(ROW_H)), 13, FontStyleRegular,
             usable ? t.text : t.sub, StringAlignmentNear);
        if (i == HOME && g_can && g_sh->state[HOME] != FAILED) continue;  // adres kutusu burada
        LONG st = g_sh->state[i];
        Text(g, usable ? g_sh->text[i] : L"Windows 7'de", RectF(box.X + S(130), y, box.Width - S(140), S(ROW_H)), 12,
             FontStyleRegular, st == DONE ? t.accent : st == FAILED ? t.danger : t.sub, StringAlignmentFar);
    }
    Text(g, g_setupMsg.c_str(), RectF(S(6), S(464), Wd - S(12), S(24)), 12, FontStyleRegular,
         g_work ? t.sub : g_setupOk ? t.accent : t.danger);
    bool ready = !g_work && (g_sel & (g_can ? ALL : PACKAGES));
    int main = g_can ? BTN_MAIN : BTN_DOWNLOAD;
    RectF big(S(40), S(494), Wd - S(80), S(48));
    if (ready) g_btn[main] = big;
    Color a = ready ? t.accent : t.idle;
    if (ready && g_hover == main)
        a = Color(255, (BYTE)max(0, a.GetR() - 18), (BYTE)max(0, a.GetG() - 18), (BYTE)max(0, a.GetB() - 18));
    FillRound(g, big, S(12), a);
    Text(g, g_work ? L"Çalışıyor..." : g_can ? L"Kur" : L"Dosyaları indir", big, 15, FontStyleRegular,
         Color(255, 255, 255, 255), StringAlignmentCenter, L"Segoe UI Semibold");
    REAL x = S(40), w = Wd - S(80);
    if (g_can) {
        w = (w - S(8)) / 2;
        RectF dl(x, S(550), w, S(38));
        if (ready) g_btn[BTN_DOWNLOAD] = dl;
        FillRound(g, dl, S(12), ready && g_hover == BTN_DOWNLOAD ? t.hover : t.chip, &t.border);
        Text(g, L"Yalnızca indir", dl, 13, FontStyleRegular, ready ? t.text : t.sub);
        x += w + S(8);
    }
    g_btn[BTN_REPORT] = RectF(x, S(550), w, S(38));
    FillRound(g, g_btn[BTN_REPORT], S(12), g_hover == BTN_REPORT ? t.hover : t.chip, &t.border);
    Text(g, L"PC raporu", g_btn[BTN_REPORT], 13, FontStyleRegular, t.text);
    Text(g, L"Mehmet Karadeniz, 2026-2027", RectF(0, S(596), Wd, S(24)), 11, FontStyleRegular, t.sub);
}

// ---------- sürücü bölümü ----------
static const int DRV_ROWS = 12;
static void PaintDrivers(Graphics& g, const Theme& t, REAL Wd) {
    g_btn[BTN_BACK] = RectF(S(14), S(58), S(32), S(32));
    if (g_hover == BTN_BACK) FillRound(g, g_btn[BTN_BACK], S(10), t.hover);
    Icon(g, L"\uE72B", g_btn[BTN_BACK], 14, t.text);
    Text(g, L"Sürücüler", RectF(S(50), S(58), Wd - S(50), S(32)), 17, FontStyleRegular, t.text, StringAlignmentNear,
         L"Segoe UI Semibold");
    int bad = 0;
    for (const drivers::Device& d : g_devs) bad += d.problem;
    std::wstring sub = g_scanning ? L"Aygıtlar taranıyor..." : bad ? std::to_wstring(bad) + L" aygıtın sürücüsü eksik veya hatalı"
                                                                 : L"Eksik veya hatalı sürücü yok";
    Text(g, sub.c_str(), RectF(S(20), S(92), Wd - S(24), S(22)), 12, FontStyleRegular, bad ? t.danger : t.sub, StringAlignmentNear);
    RectF box(S(20), S(ROW_Y - 4), Wd - S(40), S(ROW_H * DRV_ROWS + 8));
    FillRound(g, box, S(12), t.chip, &t.border);
    int n = (int)g_devs.size(), show = n > DRV_ROWS ? DRV_ROWS - 1 : n;
    for (int i = 0; i < show; i++) {
        REAL y = S(ROW_Y + ROW_H * i);
        Text(g, g_devs[i].name.c_str(), RectF(box.X + S(12), y, box.Width - S(116), S(ROW_H)), 12, FontStyleRegular, t.text,
             StringAlignmentNear);
        Text(g, g_devs[i].status.c_str(), RectF(box.X + box.Width - S(102), y, S(92), S(ROW_H)), 12, FontStyleRegular,
             g_devs[i].problem ? t.danger : t.sub, StringAlignmentFar);
    }
    if (n > show)
        Text(g, (L"ve " + std::to_wstring(n - show) + L" aygıt daha").c_str(),
             RectF(box.X + S(12), S(ROW_Y + ROW_H * show), box.Width - S(24), S(ROW_H)), 12, FontStyleRegular, t.sub, StringAlignmentNear);
    Text(g, g_drvMsg.c_str(), RectF(S(6), S(464), Wd - S(12), S(24)), 12, FontStyleRegular,
         g_work ? t.sub : g_drvOk ? t.accent : t.danger);
    bool ready = !g_work && !g_scanning;
    RectF big(S(40), S(494), Wd - S(80), S(48));
    if (ready) g_btn[BTN_MAIN] = big;
    Color a = ready ? t.accent : t.idle;
    if (ready && g_hover == BTN_MAIN)
        a = Color(255, (BYTE)max(0, a.GetR() - 18), (BYTE)max(0, a.GetG() - 18), (BYTE)max(0, a.GetB() - 18));
    FillRound(g, big, S(12), a);
    Text(g, g_work ? L"Çalışıyor..." : L"Güncel sürücü bul ve kur", big, 15, FontStyleRegular, Color(255, 255, 255, 255),
         StringAlignmentCenter, L"Segoe UI Semibold");
    REAL w = (Wd - S(88)) / 2;
    RectF l(S(40), S(550), w, S(38)), rr(S(48) + w, S(550), w, S(38));
    if (ready) g_btn[BTN_RESCAN] = l;
    FillRound(g, l, S(12), ready && g_hover == BTN_RESCAN ? t.hover : t.chip, &t.border);
    Text(g, L"Yeniden tara", l, 13, FontStyleRegular, ready ? t.text : t.sub);
    g_btn[BTN_DEVMGR] = rr;
    FillRound(g, rr, S(12), g_hover == BTN_DEVMGR ? t.hover : t.chip, &t.border);
    Text(g, L"Aygıt Yöneticisi", rr, 13, FontStyleRegular, t.text);
    Text(g, L"Mehmet Karadeniz, 2026-2027", RectF(0, S(596), Wd, S(24)), 11, FontStyleRegular, t.sub);
}

static void Paint(HDC hdc) {
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    int cw = rc.right, ch = rc.bottom;
    Bitmap bmp(cw, ch, PixelFormat32bppARGB);
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);

    Theme t = g_dark ? Dark() : Light();
    SolidBrush bg(t.bg);
    g.FillRectangle(&bg, 0, 0, cw, ch);
    const REAL Wd = S(W);
    for (RectF& b : g_btn) b = RectF();

    // Başlık: ad + sürüm
    Font titleF(L"Segoe UI Semibold", S(19), FontStyleRegular, UnitPixel);
    RectF tm;
    g.MeasureString(APP_NAME, -1, &titleF, PointF(0, 0), &tm);
    Text(g, APP_NAME, RectF(S(20), S(12), tm.Width + S(4), S(36)), 19, FontStyleRegular, t.text,
         StringAlignmentNear, L"Segoe UI Semibold");
    Text(g, APP_VER, RectF(S(20) + tm.Width + S(2), S(15), S(60), S(36)), 12, FontStyleRegular,
         t.sub, StringAlignmentNear);

    if (g_newVer) {  // yeni sürüm rozeti
        std::wstring n = version::Text(g_newVer) + L" çıktı";
        Font nf(L"Segoe UI", S(12), FontStyleRegular, UnitPixel);
        RectF m;
        g.MeasureString(n.c_str(), -1, &nf, PointF(0, 0), &m);
        g_btn[BTN_NEWVER] = RectF(S(20) + tm.Width + S(44), S(21), m.Width + S(10), S(24));
        FillRound(g, g_btn[BTN_NEWVER], S(12), t.accent);
        Text(g, n.c_str(), g_btn[BTN_NEWVER], 12, FontStyleRegular, Color(255, 255, 255, 255));
    }

    // Başlık düğmeleri: paylaş, gece/gündüz
    g_btn[BTN_THEME] = RectF(Wd - S(20 + 36), S(12), S(36), S(36));
    g_btn[BTN_SHARE] = RectF(Wd - S(20 + 36 + 6 + 36), S(12), S(36), S(36));
    g_btn[BTN_SITES] = RectF(Wd - S(20 + 36 + 6 + 36 + 6 + 36), S(12), S(36), S(36));
    if (g_apps || g_setup || g_drv || SCRATCH_ONLY) g_btn[BTN_SITES] = RectF();
    for (int i : {BTN_SITES, BTN_SHARE, BTN_THEME}) {
        if (g_hover == i) FillRound(g, g_btn[i], S(10), t.hover);
    }
    if (!g_apps && !g_setup && !g_drv && !SCRATCH_ONLY) Icon(g, L"", g_btn[BTN_SITES], 15, t.text);  // artı: site ekle
    Icon(g, L"", g_btn[BTN_SHARE], 15, t.text);
    Icon(g, g_dark ? L"" : L"", g_btn[BTN_THEME], 15, t.text);

    if (g_apps || g_setup || g_drv) {
        if (g_drv)
            PaintDrivers(g, t, Wd);
        else if (g_setup)
            PaintSetup(g, t, Wd);
        else
            PaintApps(g, t, Wd);
        Graphics out(hdc);
        out.DrawImage(&bmp, 0, 0);
        return;
    }

    // Durum dairesi
    REAL cx = Wd / 2, cy = S(150), r = S(56);
    g_btn[BTN_CIRCLE] = RectF(cx - r, cy - r, r * 2, r * 2);
    if (Active()) {
        SolidBrush halo(Color(g_dark ? 40 : 34, t.accent.GetR(), t.accent.GetG(), t.accent.GetB()));
        REAL hr = r + S(16);
        g.FillEllipse(&halo, cx - hr, cy - hr, hr * 2, hr * 2);
    }
    Color circ = Active() ? t.accent : t.idle;
    if (g_hover == BTN_CIRCLE) {
        circ = Color(255, (BYTE)min(255, circ.GetR() + 14), (BYTE)min(255, circ.GetG() + 14),
                     (BYTE)min(255, circ.GetB() + 14));
    }
    SolidBrush cb(circ);
    g.FillEllipse(&cb, g_btn[BTN_CIRCLE]);
    Icon(g, L"", g_btn[BTN_CIRCLE], 40, Color(255, 255, 255, 255));

    // Durum metni
    Text(g, Active() ? L"Açık" : L"Kapalı", RectF(0, S(212), Wd, S(36)), 22, FontStyleRegular,
         t.text, StringAlignmentCenter, L"Segoe UI Semibold");
    const wchar_t* sub = Active() ? L"Seçili sitelere erişim açık"
                                  : L"Başlatmak için düğmeye bas";
    std::wstring limited;
    if (Active() && g_limit > 0) {
        limited = L"Erişim açık, hız en fazla " + g_limText + L" Mbps";
        sub = limited.c_str();
    }
    Color subC = t.sub;
    if (!g_limErr.empty()) {
        sub = g_limErr.c_str();
        subC = t.danger;
    }
    if (!g_err.empty()) {
        sub = g_err.c_str();
        subC = t.danger;
    }
    Text(g, sub, RectF(S(12), S(246), Wd - S(24), S(24)), 13, FontStyleRegular, subC);

    // Site çipleri
    {
        const wchar_t* names[] = {L"Scratch", L"GitHub", L"Steam", L"Epic", L"Xbox"};
        const int nameCount = SCRATCH_ONLY ? 1 : 5;
        Font cf(L"Segoe UI", S(13), FontStyleRegular, UnitPixel);
        REAL ws[5], total = 0, gap = S(5);
        for (int i = 0; i < nameCount; i++) {
            RectF m;
            g.MeasureString(names[i], -1, &cf, PointF(0, 0), &m);
            ws[i] = m.Width + S(22);
            total += ws[i] + (i ? gap : 0);
        }
        REAL x = cx - total / 2;
        for (int i = 0; i < nameCount; i++) {
            Chip(g, t, x + ws[i] / 2, S(286), names[i]);
            x += ws[i] + gap;
        }
    }

    // Hız sınırlayıcı x86 Scratch-only sürümünde etkin değildir.
    if (!SCRATCH_ONLY) {
        Text(g, L"Hız sınırı", RectF(S(40), S(332), S(76), S(36)), 14, FontStyleRegular, t.text,
             StringAlignmentNear);
        FillRound(g, RectF(S(118), S(334), S(72), S(32)), S(8), t.chip, g_limBad ? &t.danger : &t.border);
        Text(g, g_limBad ? L"0,5 - 8000 arası yaz" : g_limit > 0 ? L"Mbps" : L"Mbps (sınırsız)",
             RectF(S(196), S(332), S(156), S(36)), 13, FontStyleRegular, g_limBad ? t.danger : t.sub,
             StringAlignmentNear);
    }

    // Ana düğme
    g_btn[BTN_MAIN] = RectF(S(40), S(388), Wd - S(80), S(48));
    if (Active()) {
        Color f = g_hover == BTN_MAIN ? t.hover : t.chip;
        FillRound(g, g_btn[BTN_MAIN], S(12), f, &t.border);
        Text(g, L"Durdur", g_btn[BTN_MAIN], 15, FontStyleRegular, t.danger, StringAlignmentCenter,
             L"Segoe UI Semibold");
    } else {
        Color a = t.accent;
        if (g_hover == BTN_MAIN)
            a = Color(255, (BYTE)max(0, a.GetR() - 18), (BYTE)max(0, a.GetG() - 18),
                      (BYTE)max(0, a.GetB() - 18));
        FillRound(g, g_btn[BTN_MAIN], S(12), a);
        Text(g, L"Başlat", g_btn[BTN_MAIN], 15, FontStyleRegular, Color(255, 255, 255, 255),
             StringAlignmentCenter, L"Segoe UI Semibold");
    }

    // İnternet uygulamaları bölümüne geçiş
    if (!SCRATCH_ONLY) {
        g_btn[BTN_APPS] = RectF(S(40), S(446), Wd - S(80), S(40));
        FillRound(g, g_btn[BTN_APPS], S(12), g_hover == BTN_APPS ? t.hover : t.chip, &t.border);
        Text(g, L"İnternet uygulamaları", g_btn[BTN_APPS], 14, FontStyleRegular, t.text);
    } else {
        g_btn[BTN_APPS] = RectF();
    }

    Footer(g, t, Wd);

    Graphics out(hdc);
    out.DrawImage(&bmp, 0, 0);
}

// ---------- site yönetim penceresi ----------
enum { ID_EDIT = 2001, ID_ADD, ID_LIST, ID_DEL, ID_OK };
static HFONT g_uiFont = nullptr;

static void ListFromCustom(HWND list) {
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    size_t i = 0;
    while (i < g_custom.size()) {
        size_t j = g_custom.find(L'\n', i);
        if (j == std::wstring::npos) j = g_custom.size();
        std::wstring d = g_custom.substr(i, j - i);
        i = j + 1;
        if (!d.empty()) SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)d.c_str());
    }
}

static void CustomFromList(HWND list) {
    g_custom.clear();
    int n = (int)SendMessageW(list, LB_GETCOUNT, 0, 0);
    for (int k = 0; k < n; k++) {
        wchar_t buf[512];
        SendMessageW(list, LB_GETTEXT, k, (LPARAM)buf);
        if (!g_custom.empty()) g_custom += L'\n';
        g_custom += buf;
    }
}

static void MgrAdd(HWND h) {
    wchar_t buf[512];
    HWND ed = GetDlgItem(h, ID_EDIT);
    int len = GetWindowTextW(ed, buf, 512);
    if (len <= 0) return;
    HWND list = GetDlgItem(h, ID_LIST);
    SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)buf);
    SetWindowTextW(ed, L"");
    SetFocus(ed);
}

static LRESULT CALLBACK MgrProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_ADD) {
                MgrAdd(h);
            } else if (id == ID_DEL) {
                HWND list = GetDlgItem(h, ID_LIST);
                int sel = (int)SendMessageW(list, LB_GETCURSEL, 0, 0);
                if (sel != LB_ERR) SendMessageW(list, LB_DELETESTRING, sel, 0);
            } else if (id == ID_OK) {
                HWND list = GetDlgItem(h, ID_LIST);
                CustomFromList(list);
                SaveCustom();
                bool wasActive = Active();
                if (wasActive) StartBypass();  // yeni listeyle yeniden başlat
                InvalidateRect(g_hwnd, nullptr, FALSE);
                DestroyWindow(h);
            } else if (id == ID_EDIT && HIWORD(wp) == EN_SETFOCUS) {
                // noop
            }
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            g_mgr = nullptr;
            EnableWindow(g_hwnd, TRUE);
            SetForegroundWindow(g_hwnd);
            return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void MakeCtl(HWND parent, const wchar_t* cls, const wchar_t* txt, DWORD style, int x, int y,
                    int w, int ht, int id) {
    HWND c = CreateWindowExW(cls == std::wstring(L"EDIT") || cls == std::wstring(L"LISTBOX")
                                 ? WS_EX_CLIENTEDGE
                                 : 0,
                             cls, txt, WS_CHILD | WS_VISIBLE | style, x, y, w, ht, parent,
                             (HMENU)(INT_PTR)id, (HINSTANCE)GetWindowLongPtrW(parent, GWLP_HINSTANCE),
                             nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
}

static void OpenManager() {
    if (g_mgr) {
        SetForegroundWindow(g_mgr);
        return;
    }
    HINSTANCE hi = (HINSTANCE)GetWindowLongPtrW(g_hwnd, GWLP_HINSTANCE);
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = MgrProc;
        wc.hInstance = hi;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.lpszClassName = L"ErisimMgr";
        wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
        RegisterClassExW(&wc);
        reg = true;
    }
    if (!g_uiFont) {
        g_uiFont = CreateFontW(-(int)S(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                               CLEARTYPE_QUALITY, 0, L"Segoe UI");
    }
    int ww = (int)S(400), wh = (int)S(440);
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    RECT r{0, 0, ww, wh};
    WindowFrame(&r, style);
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    HWND h = CreateWindowExW(0, L"ErisimMgr", L"Site Ekle", style, pr.left + (int)S(20),
                             pr.top + (int)S(20), r.right - r.left, r.bottom - r.top, g_hwnd,
                             nullptr, hi, nullptr);
    g_mgr = h;
    BOOL d = g_dark;
    DwmSetWindowAttribute(h, 20, &d, sizeof(d));

    int pad = (int)S(16), cw = ww - pad * 2;
    MakeCtl(h, L"STATIC", L"Eklemek istediğin sitenin adresini yaz, Ekle'ye bas.", WS_VISIBLE,
            pad, (int)S(12), cw, (int)S(40), -1);
    MakeCtl(h, L"EDIT", L"", ES_AUTOHSCROLL, pad, (int)S(56), cw - (int)S(86), (int)S(30), ID_EDIT);
    MakeCtl(h, L"BUTTON", L"Ekle", BS_PUSHBUTTON, pad + cw - (int)S(78), (int)S(55), (int)S(78),
            (int)S(32), ID_ADD);
    MakeCtl(h, L"STATIC", L"Eklenen siteler:", WS_VISIBLE, pad, (int)S(98), cw, (int)S(20), -1);
    MakeCtl(h, L"LISTBOX", L"", LBS_NOTIFY | WS_VSCROLL, pad, (int)S(120), cw, (int)S(220), ID_LIST);
    MakeCtl(h, L"BUTTON", L"Seçiliyi Sil", BS_PUSHBUTTON, pad, (int)S(350), (int)S(130), (int)S(34),
            ID_DEL);
    MakeCtl(h, L"BUTTON", L"Kaydet ve Uygula", BS_DEFPUSHBUTTON, pad + cw - (int)S(170), (int)S(350),
            (int)S(170), (int)S(34), ID_OK);

    ListFromCustom(GetDlgItem(h, ID_LIST));
    EnableWindow(g_hwnd, FALSE);
    ShowWindow(h, SW_SHOW);
    SetFocus(GetDlgItem(h, ID_EDIT));
}

// ---------- hız sınırı kutusu ----------
enum { ID_LIMIT = 2101, TIMER_LIMIT = 2 };
static WNDPROC g_limOldProc = nullptr;

static void CommitLimit() {
    KillTimer(g_hwnd, TIMER_LIMIT);
    wchar_t buf[32];
    GetWindowTextW(g_limEdit, buf, 32);
    double v = 0;
    g_limBad = !ParseLimit(buf, v);
    if (!g_limBad && (g_limText != buf || !g_limErr.empty())) {
        g_limText = buf;
        g_limit = v;
        SaveLimit();
        ApplyLimit();
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

static LRESULT CALLBACK LimitProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_CHAR) {
        if (wp == VK_RETURN || wp == VK_ESCAPE) {
            SetFocus(g_hwnd);  // odak çıkınca değer uygulanır
            return 0;
        }
        if (wp >= 32 && !wcschr(L"0123456789,.", (wchar_t)wp)) return 0;
    }
    return CallWindowProcW(g_limOldProc, h, m, wp, lp);
}

static void LayoutLimit() {
    HFONT old = g_limFont;
    g_limFont = CreateFontW(-(int)S(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                            CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SendMessageW(g_limEdit, WM_SETFONT, (WPARAM)g_limFont, TRUE);
    if (old) DeleteObject(old);
    MoveWindow(g_limEdit, (int)S(124), (int)S(340), (int)S(60), (int)S(21), TRUE);
}

static void CreateLimit(HWND parent) {
    g_limEdit = CreateWindowExW(0, L"EDIT", g_limText.c_str(),
                                WS_CHILD | WS_VISIBLE | ES_CENTER | ES_AUTOHSCROLL, 0, 0, 0, 0,
                                parent, (HMENU)(INT_PTR)ID_LIMIT,
                                (HINSTANCE)GetWindowLongPtrW(parent, GWLP_HINSTANCE), nullptr);
    SendMessageW(g_limEdit, EM_LIMITTEXT, 6, 0);
    g_limOldProc = (WNDPROC)SetWindowLongPtrW(g_limEdit, GWLP_WNDPROC, (LONG_PTR)LimitProc);
    LayoutLimit();
}

// ---------- pencere ----------
static int HitTest(LPARAM lp) {
    REAL x = (REAL)(short)LOWORD(lp), y = (REAL)(short)HIWORD(lp);
    for (int i = 0; i < BTN_COUNT; i++) {
        if (g_btn[i].Contains(x, y)) return i;
    }
    return -1;
}

static void Toggle() {
    if (Active()) {
        StopBypass();
        g_err.clear();
    } else {
        SetCursor(LoadCursor(nullptr, IDC_WAIT));
        StartBypass();
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

static void ShowApps(bool on) {
    g_apps = on;
    g_hover = -1;
    g_appsMsg.clear();
    if (g_limEdit) ShowWindow(g_limEdit, on ? SW_HIDE : SW_SHOW);
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// ---------- kurulum bölümü denetimi ----------
static LRESULT CALLBACK HomeProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_CHAR && (wp == VK_RETURN || wp == VK_ESCAPE)) {
        SetFocus(g_hwnd);
        return 0;
    }
    return CallWindowProcW(g_homeOld, h, m, wp, lp);
}
static void LayoutHome() {
    if (!g_homeEdit) return;
    HFONT old = g_homeFont;
    g_homeFont = CreateFontW(-(int)S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                             CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SendMessageW(g_homeEdit, WM_SETFONT, (WPARAM)g_homeFont, TRUE);
    if (old) DeleteObject(old);
    MoveWindow(g_homeEdit, (int)S(132), (int)S(ROW_Y + ROW_H * setup7::HOME + 5), (int)S(198), (int)S(19), TRUE);
}
static std::wstring HomeUrl() {
    wchar_t b[260] = L"";
    if (g_homeEdit) GetWindowTextW(g_homeEdit, b, 260);
    std::wstring u = b;
    while (!u.empty() && u.back() == L' ') u.pop_back();
    while (!u.empty() && u[0] == L' ') u.erase(0, 1);
    if (!u.empty() && u.find(L"://") == std::wstring::npos) u = L"https://" + u;
    return u;
}
static void ShowSetup(bool on) {
    using namespace setup7;
    g_setup = on;
    g_hover = -1;
    if (g_limEdit) ShowWindow(g_limEdit, on || g_apps || SCRATCH_ONLY ? SW_HIDE : SW_SHOW);
    if (on && !g_work) {
        g_can = Supported();
        g_setupMsg.clear();
        g_sel = g_can ? ALL : PACKAGES;
        for (int i = 0; i < COUNT; i++) {
            bool have = g_can && Installed(i);
            if (have) g_sel &= ~(1u << i);
            Set(i, have ? DONE : IDLE, have ? (i == SPEED ? L"yapıldı" : L"kurulu") : Downloaded(i, PackDir()) ? L"indirildi" : L"");
        }
        OSVERSIONINFOEXW v = OsVer();
        if (v.dwMajorVersion == 6 && v.dwMinorVersion == 1 && !v.wServicePackMajor) {
            g_setupOk = false;
            g_setupMsg = L"Önce Windows 7 Service Pack 1 kurulmalı";
        }
        if (g_can && !g_homeEdit) {
            wchar_t b[256];
            DWORD n = sizeof(b);
            if (RegGetValueW(HKEY_CURRENT_USER, REG_KEY, L"Home", RRF_RT_REG_SZ, nullptr, b, &n) != ERROR_SUCCESS)
                lstrcpyW(b, DEFAULT_HOME);
            g_homeEdit = CreateWindowExW(0, L"EDIT", b, WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, g_hwnd, (HMENU)2102,
                                         (HINSTANCE)GetWindowLongPtrW(g_hwnd, GWLP_HINSTANCE), nullptr);
            SendMessageW(g_homeEdit, EM_LIMITTEXT, 200, 0);
            g_homeOld = (WNDPROC)SetWindowLongPtrW(g_homeEdit, GWLP_WNDPROC, (LONG_PTR)HomeProc);
            LayoutHome();
        }
    }
    if (g_homeEdit) ShowWindow(g_homeEdit, on ? SW_SHOW : SW_HIDE);
    InvalidateRect(g_hwnd, nullptr, FALSE);
}
struct Job {
    bool install;
    DWORD mask;
    std::wstring url;
};
static DWORD WINAPI SetupThread(void* p) {
    Job* j = (Job*)p;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int res = j->install ? setup7::Install(g_hwnd, j->mask, j->url)
                         : setup7::Download(j->mask, setup7::PackDir()) ? 0 : 1;
    CoUninitialize();
    PostMessageW(g_hwnd, setup7::WM_SETUP, 1 + res, j->install);
    delete j;
    return 0;
}
static void StartSetup(bool install) {
    using namespace setup7;
    if (g_work) return;
    Job* j = new Job{install, g_sel & (install ? ALL : PACKAGES), HomeUrl()};
    std::wstring bad;
    if (!j->mask) bad = L"Önce listeden seçim yap";
    if (install && (j->mask & (1u << HOME)) && !ValidUrl(j->url)) bad = L"Ana sayfa adresi geçersiz";
    if (!bad.empty()) {
        delete j;
        g_setupOk = false;
        g_setupMsg = bad;
        InvalidateRect(g_hwnd, nullptr, FALSE);
        return;
    }
    if (install && ValidUrl(j->url))
        RegSetKeyValueW(HKEY_CURRENT_USER, REG_KEY, L"Home", REG_SZ, j->url.c_str(),
                        (DWORD)((j->url.size() + 1) * sizeof(wchar_t)));
    for (int i = 0; i < COUNT; i++)
        if (j->mask & (1u << i)) Set(i, IDLE, L"sırada");
    g_notify = g_hwnd;
    g_work = 1;
    g_setupMsg = install ? L"Kurulum sürüyor, pencereyi kapatma" : L"İndirme sürüyor, pencereyi kapatma";
    if (g_homeEdit) EnableWindow(g_homeEdit, FALSE);
    HANDLE t = CreateThread(nullptr, 0, SetupThread, j, 0, nullptr);
    if (t) CloseHandle(t);
    InvalidateRect(g_hwnd, nullptr, FALSE);
}
static void SetupDone(int res, bool install) {
    using namespace setup7;
    g_work = 0;
    if (g_homeEdit) EnableWindow(g_homeEdit, TRUE);
    g_setupOk = res == EXIT_OK || res == 3010;
    if (!install)
        g_setupMsg = g_setupOk ? L"İndirildi. Kurulum klasörünü Erisim-32bit.exe ile taşı" : L"Bazı dosyalar indirilemedi, tekrar dene";
    else if (res == 3010)
        g_setupMsg = L"Bitti. Bilgisayarı yeniden başlat";
    else if (res == EXIT_OK)
        g_setupMsg = L"Hepsi tamam";
    else if (res == EXIT_CANCELLED)
        g_setupMsg = L"Yönetici onayı verilmedi, kurulum yapılmadı";
    else
        g_setupMsg = g_sh->reboot ? L"Yeniden başlat, sonra tekrar Kur'a bas" : L"Bazıları kurulamadı, tekrar dene";
    for (int i = 0; i < COUNT; i++)
        if (install && g_sh->state[i] == DONE) g_sel &= ~(1u << i);  // tekrar denemede yalnızca kalanlar
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// Windows 7: eksik veya eski paketleri bulur, onayla kurulum bölümünden günceller.
static const UINT WM_UPDATES = WM_APP + 8;
static DWORD WINAPI UpdateThread(void*) {
    DWORD m = setup7::FindUpdates();
    PostMessageW(g_hwnd, WM_UPDATES, m, 0);
    return 0;
}
static void CheckUpdates7() {
    if (g_work || g_checking) return;
    if (!setup7::Supported()) {
        MessageBoxW(g_hwnd, L"Bu kontrol yalnızca Windows 7 SP1 (32 bit) içindir.", APP_NAME, MB_ICONINFORMATION);
        return;
    }
    HANDLE t = CreateThread(nullptr, 0, UpdateThread, nullptr, 0, nullptr);
    if (!t) return;
    CloseHandle(t);
    g_checking = true;
    InvalidateRect(g_hwnd, nullptr, FALSE);
}
static void OpenWindowsUpdate() {
    ShellExecuteW(g_hwnd, L"open", setup7::Sys(L"control.exe").c_str(), L"/name Microsoft.WindowsUpdate", nullptr, SW_SHOWNORMAL);
}
static void UpdatesFound(DWORD m) {
    using namespace setup7;
    g_checking = false;
    InvalidateRect(g_hwnd, nullptr, FALSE);
    if (g_work) return;
    std::wstring note = g_sh->ffMin ? L"" : L"\n\nFirefox'un son sürümüne bakılamadı, internet bağlantısını kontrol et.";
    if (!m) {
        if (MessageBoxW(g_hwnd, (L"Programlar güncel." + note + L"\n\nWindows Update ekranı açılsın mı?").c_str(), APP_NAME,
                        MB_YESNO | MB_ICONINFORMATION) == IDYES)
            OpenWindowsUpdate();
        return;
    }
    std::wstring q = L"Güncellenecek veya kurulacaklar:\n\n" + UpdateList(m) + note +
                     L"\nEvet: şimdi kur (açık tarayıcıları önce kapat)\nHayır: yalnızca Windows Update ekranını aç";
    int a = MessageBoxW(g_hwnd, q.c_str(), APP_NAME, MB_YESNOCANCEL | MB_ICONQUESTION);
    if (a == IDNO) OpenWindowsUpdate();
    if (a != IDYES) return;
    ShowSetup(true);
    g_sel = m;
    StartSetup(true);
}

// Windows 10/11: Windows Update denetimini açar, kurulu programları winget ile listeler.
// Hiçbir şey sormadan güncellenmez.
static void CheckUpdates() {
    ShellExecuteW(g_hwnd, L"open", L"explorer.exe", L"ms-settings:windowsupdate-action", nullptr, SW_SHOWNORMAL);
    std::wstring cmd =
        L"\"" + setup7::Sys(L"cmd.exe") + L"\" /v:on /c \"title Erişim - Güncellemeler & chcp 65001 >nul & "
        L"where winget >nul 2>nul & if errorlevel 1 ("
        L"echo winget bulunamadı. Microsoft Store'dan Uygulama Yükleyicisi'ni güncelle. & echo. & pause"
        L") else ("
        L"echo Güncellenebilir programlar aranıyor... & echo. & winget upgrade --source winget & echo. & "
        L"set c=& set /p c=Hepsi güncellensin mi? Açık programlar kapanabilir. [E/H]: & "
        L"(if /i !c!.==E. winget upgrade --all --source winget) & echo. & pause)\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr, nullptr, &si, &pi)) {
        MessageBoxW(g_hwnd, L"Güncelleme penceresi açılamadı.", APP_NAME, MB_ICONWARNING);
        return;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

// ---------- sürücü bölümü denetimi ----------
static const UINT WM_SCANNED = WM_APP + 9, WM_DRVMSG = WM_APP + 10;
static DWORD WINAPI ScanThread(void*) {
    PostMessageW(g_hwnd, WM_SCANNED, 0, (LPARAM) new std::vector<drivers::Device>(drivers::Scan()));
    return 0;
}
static void Rescan() {
    if (g_scanning) return;
    HANDLE t = CreateThread(nullptr, 0, ScanThread, nullptr, 0, nullptr);
    if (!t) return;
    CloseHandle(t);
    g_scanning = true;
    InvalidateRect(g_hwnd, nullptr, FALSE);
}
// wp: 0 sürüyor, 1 bitti, 2 hata
static void DrvSay(const std::wstring& m, WPARAM state) {
    PostMessageW(g_hwnd, WM_DRVMSG, state, (LPARAM) new std::wstring(m));
}
static DWORD WINAPI DriverThread(void*) {
    std::wstring exe, err;
    if (!drivers::Ensure(exe, err, [](const std::wstring& m) { DrvSay(m, 0); })) {
        DrvSay(err, 2);
        return 0;
    }
    DrvSay(L"Geri yükleme noktası oluşturuluyor", 0);
    int rp = drivers::RestorePoint(g_hwnd);
    if (rp == 2) {
        DrvSay(L"Yönetici onayı verilmedi, hiçbir şey kurulmadı", 2);
        return 0;
    }
    std::wstring who = setup7::Signer(exe);
    std::wstring q = (rp ? L"UYARI: Geri yükleme noktası oluşturulamadı (Sistem Geri Yükleme kapalı olabilir). "
                           L"Yanlış sürücü kurulursa geri dönmek zor olur.\n\n"
                         : L"Geri yükleme noktası oluşturuldu.\n\n") +
                     std::wstring(L"Snappy Driver Installer Origin açılacak.\nİmza: ") +
                     (who.empty() ? L"yok (geliştiricinin sitesinden indirildi)" : who) +
                     L"\n\n1. İlk açılışta yalnızca dizinleri (indexes) indir.\n"
                     L"2. Kurmak istediğin sürücüleri işaretle.\n"
                     L"3. Kur'a bas. Gereken paketi indirip kurar.\n\nDevam edilsin mi?";
    if (MessageBoxW(g_hwnd, q.c_str(), APP_NAME, MB_YESNO | (rp ? MB_ICONWARNING | MB_DEFBUTTON2 : MB_ICONQUESTION)) != IDYES) {
        DrvSay(L"Vazgeçildi, sürücü kurulmadı", 2);
        return 0;
    }
    std::wstring dir = exe.substr(0, exe.rfind(L'\\'));
    if ((INT_PTR)ShellExecuteW(g_hwnd, L"open", exe.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL) <= 32)
        DrvSay(L"SDIO açılamadı", 2);
    else
        DrvSay(L"SDIO açıldı. Bitince \"Yeniden tara\"ya bas", 1);
    return 0;
}
static void ShowDrivers(bool on) {
    g_drv = on;
    g_hover = -1;
    if (g_limEdit) ShowWindow(g_limEdit, on || g_apps ? SW_HIDE : SW_SHOW);
    if (on && !g_work) {
        g_drvMsg.clear();
        Rescan();
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

static void Click(int id) {
    if (id == BTN_NEWVER) {
        OfferVersion();
        return;
    }
    if (g_drv) {
        switch (id) {
            case BTN_BACK:
                ShowDrivers(false);
                return;
            case BTN_RESCAN:
                g_drvMsg.clear();
                Rescan();
                return;
            case BTN_DEVMGR:
                ShellExecuteW(g_hwnd, L"open", setup7::Sys(L"mmc.exe").c_str(), L"devmgmt.msc", nullptr, SW_SHOWNORMAL);
                return;
            case BTN_MAIN: {
                if (g_work) return;
                HANDLE t = CreateThread(nullptr, 0, DriverThread, nullptr, 0, nullptr);
                if (!t) return;
                CloseHandle(t);
                g_work = 1;
                g_drvMsg = L"Hazırlanıyor";
                InvalidateRect(g_hwnd, nullptr, FALSE);
                return;
            }
        }
    }
    if (g_setup) {
        if (id >= BTN_ROW0) {
            if (!g_work) g_sel ^= 1u << (id - BTN_ROW0);
            InvalidateRect(g_hwnd, nullptr, FALSE);
            return;
        }
        switch (id) {
            case BTN_BACK:
                ShowSetup(false);
                return;
            case BTN_MAIN:
            case BTN_DOWNLOAD:
                StartSetup(id == BTN_MAIN);
                return;
            case BTN_REPORT: {
                std::wstring p = setup7::SaveReport(drivers::ReportText());
                if (p.empty())
                    MessageBoxW(g_hwnd, L"Rapor yazılamadı.", APP_NAME, MB_ICONWARNING);
                else
                    ShellExecuteW(g_hwnd, L"open", L"notepad.exe", (L"\"" + p + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
                return;
            }
        }
    }
    switch (id) {
        case BTN_DRIVERS:
            ShowDrivers(true);
            break;
        case BTN_UPDATE:
            if (OfferVersion()) break;
            CheckVersion(0);
            CheckUpdates7();
            break;
        case BTN_SETUP:
            if (HAS_SETUP) {
                ShowSetup(true);
            } else if (HAS_BYPASS) {
                if (OfferVersion()) break;
                CheckVersion(0);
                CheckUpdates();
            } else {
                ShowSetup(true);
            }
            break;
        case BTN_APPS:
        case BTN_BACK:
            ShowApps(id == BTN_APPS);
            break;
        case BTN_CLOCK: {
            SetCursor(LoadCursor(nullptr, IDC_WAIT));
            int res = clockfix::Run(g_hwnd, g_exe);
            MessageBoxW(g_hwnd, clockfix::Message(res).c_str(), APP_NAME,
                        res == clockfix::OK ? MB_ICONINFORMATION : MB_ICONWARNING);
            break;
        }
        case BTN_ADDAPPS:
            g_appsMsg = bookmarks::Add(g_hwnd, g_appsOk);
            InvalidateRect(g_hwnd, nullptr, FALSE);
            break;
        case BTN_MAIN:
        case BTN_CIRCLE:
            Toggle();
            break;
        case BTN_THEME:
            g_dark = !g_dark;
            SaveTheme();
            ApplyTitleBar();
            InvalidateRect(g_hwnd, nullptr, FALSE);
            if (g_limEdit) InvalidateRect(g_limEdit, nullptr, TRUE);
            if (g_homeEdit) InvalidateRect(g_homeEdit, nullptr, TRUE);
            break;
        case BTN_SHARE:
            Share();
            break;
        case BTN_SITES:
            if (!SCRATCH_ONLY) OpenManager();
            break;
    }
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
        case WM_CREATE:
            g_hwnd = h;
            ApplyTitleBar();
            SetTimer(h, 1, 700, nullptr);
            if (HAS_BYPASS && !SCRATCH_ONLY) CreateLimit(h);
            CheckVersion(0);
            return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == ID_LIMIT && g_limEdit) {
                if (HIWORD(wp) == EN_CHANGE) SetTimer(h, TIMER_LIMIT, 700, nullptr);
                if (HIWORD(wp) == EN_KILLFOCUS) CommitLimit();
            }
            return 0;
        case WM_SCANNED: {
            std::vector<drivers::Device>* v = (std::vector<drivers::Device>*)lp;
            g_devs.swap(*v);
            delete v;
            g_scanning = false;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_DRVMSG: {
            std::wstring* m = (std::wstring*)lp;
            g_drvMsg = *m;
            delete m;
            if (wp) g_work = 0;
            g_drvOk = wp == 1;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_NEWVER:
            g_verBusy = false;
            if ((int)wp > version::Parse(std::string(APP_VER, APP_VER + wcslen(APP_VER)))) g_newVer = (int)wp;
            if (!wp && g_verAgain) CheckVersion(0);
            g_verAgain = false;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_UPDATES:
            UpdatesFound((DWORD)wp);
            return 0;
        case setup7::WM_SETUP:
            if (wp) SetupDone((int)wp - 1, lp != 0);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT: {
            static HBRUSH br = nullptr;
            Theme t = g_dark ? Dark() : Light();
            if (br) DeleteObject(br);
            br = CreateSolidBrush(t.chip.ToCOLORREF());
            SetTextColor((HDC)wp, t.text.ToCOLORREF());
            SetBkColor((HDC)wp, t.chip.ToCOLORREF());
            return (LRESULT)br;
        }
        case WM_TIMER:
            if (wp == TIMER_LIMIT) {
                CommitLimit();
                return 0;
            }
            CheckProcess();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            Paint(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            int hv = HitTest(lp);
            if (hv != g_hover) {
                g_hover = hv;
                InvalidateRect(h, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, h, 0};
            TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            g_hover = -1;
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_SETCURSOR:
            if ((HWND)wp == h && LOWORD(lp) == HTCLIENT && g_hover >= 0) {
                SetCursor(LoadCursor(nullptr, IDC_HAND));
                return TRUE;
            }
            break;
        case WM_LBUTTONDOWN:
            SetFocus(h);
            g_press = HitTest(lp);
            SetCapture(h);
            return 0;
        case WM_LBUTTONUP: {
            ReleaseCapture();
            int id = HitTest(lp);
            if (id >= 0 && id == g_press) Click(id);
            g_press = -1;
            return 0;
        }
        case WM_KEYDOWN:
            if (!g_apps && !g_setup && !g_drv && (wp == VK_SPACE || wp == VK_RETURN)) Toggle();
            return 0;
        case WM_DPICHANGED: {
            g_dpi = HIWORD(wp);
            RECT* r = (RECT*)lp;
            SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            if (g_limEdit) LayoutLimit();
            LayoutHome();
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION:
            if (wp && HAS_BYPASS) StopBypass();
            return 0;
        case WM_CLOSE:
            if (g_work && MessageBoxW(h, L"İşlem sürüyor. Yine de kapatılsın mı?", APP_NAME,
                                      MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
                return 0;
            if (HAS_BYPASS) {
                CommitLimit();
                StopBypass();
            }
            DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR args, int show) {
    if (_wcsicmp(args, L"/ekle") == 0) {  // pencere açmadan ekler, 0 başarı demektir
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        bool ok = false;
        bookmarks::Add(nullptr, ok, false);
        return ok ? 0 : 1;
    }
    if (_wcsicmp(args, L"/saat-uygula") == 0) return clockfix::Apply();
    if (_wcsicmp(args, L"/saat") == 0) {  // pencere açmadan düzeltir, 0 başarı demektir
        GetModuleFileNameW(nullptr, g_exe, MAX_PATH);
        return clockfix::Run(nullptr, g_exe);
    }

    if (HAS_SETUP) {
        // Sessiz çalışma (32 bit sürüm): /indir, /kur [ana sayfa], /rapor,
        // /guncelle, /hizlandir, /hizlandir-geri. 0 başarı, 3010 yeniden başlatma gerekli.
        int n = 0;
        wchar_t** a = CommandLineToArgvW(GetCommandLineW(), &n);
        std::wstring c = n > 1 ? a[1] : L"";
        if (c == L"/kur-yonetici") return setup7::AdminMain(n, a);
        if (c == L"/indir") return setup7::Download(setup7::PACKAGES, setup7::PackDir()) ? 0 : 1;
        if (c == L"/rapor") return setup7::SaveReport(drivers::ReportText()).empty() ? 1 : 0;
        if (c == L"/guncelle") {
            if (!setup7::Supported()) return setup7::EXIT_UNSUPPORTED;
            DWORD m = setup7::FindUpdates();
            if (!setup7::g_sh->ffMin && !m) return setup7::EXIT_FAIL;  // sürüme bakılamadı
            return m ? setup7::Install(nullptr, m, setup7::DEFAULT_HOME) : 0;
        }
        if (c == L"/hizlandir" || c == L"/hizlandir-geri")
            return setup7::Install(nullptr, c == L"/hizlandir" ? 1u << setup7::SPEED : setup7::UNDO, setup7::DEFAULT_HOME);
        if (c == L"/kur") {
            std::wstring u = n > 2 ? a[2] : setup7::DEFAULT_HOME;
            if (!setup7::ValidUrl(u)) return 1;
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            return setup7::Install(nullptr, setup7::ALL, u);
        }
        LocalFree(a);
    }

    HANDLE mtx = CreateMutexW(nullptr, TRUE, L"MehmetKaradeniz.Erisim");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND other = FindWindowW(L"ErisimWnd", nullptr);
        if (other) {
            ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
        }
        return 0;
    }

    GetModuleFileNameW(nullptr, g_exe, MAX_PATH);
    wcscpy(g_dir, g_exe);
    if (wchar_t* s = wcsrchr(g_dir, L'\\')) *s = 0;
    SetCurrentDirectoryW(g_dir);

    GdiplusStartupInput gsi;
    ULONG_PTR tok;
    GdiplusStartup(&tok, &gsi, nullptr);
    LoadTheme();
    LoadCustom();
    LoadLimit();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // Önceki oturumdan kalanları temizle
    if (HAS_BYPASS) {
        KillByName(L"winws2.exe");
        RemoveDriverService();
    }

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"ErisimWnd";
    RegisterClassExW(&wc);

    g_dpi = SystemDpi();
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT r{0, 0, (LONG)S(W), (LONG)S(H)};
    WindowFrame(&r, style);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    HWND h = CreateWindowExW(0, wc.lpszClassName, APP_NAME, style,
                             wa.left + (wa.right - wa.left - ww) / 2,
                             wa.top + (wa.bottom - wa.top - wh) / 2, ww, wh, nullptr, nullptr, hi,
                             nullptr);
    ShowWindow(h, show);
    UpdateWindow(h);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    GdiplusShutdown(tok);
    if (mtx) CloseHandle(mtx);
    return 0;
}
