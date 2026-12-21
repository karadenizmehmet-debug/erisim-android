// Saati internetten alıp düzeltir, saat dilimi yanlışsa UTC+3 yapar.
// Mehmet Karadeniz, 2026-2027
#pragma once
#include <windows.h>
#include <shellapi.h>
#include <wininet.h>
#include <string>

namespace clockfix {

enum Result { OK = 0, NO_NET = 2, NO_RIGHT = 3, CANCELLED = 4 };

// Saat yanlışken HTTPS sertifikaları geçersiz sayılır, bu yüzden düz HTTP kullanılır.
// Her sunucu yanıtında güncel UTC saatini "Date" başlığında gönderir.
static bool HttpDate(HINTERNET net, const wchar_t* url, ULONGLONG& out) {
    HINTERNET h = InternetOpenUrlW(net, url, nullptr, 0,
                                   INTERNET_FLAG_RELOAD | INTERNET_FLAG_PRAGMA_NOCACHE |
                                       INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_AUTO_REDIRECT |
                                       INTERNET_FLAG_NO_COOKIES | INTERNET_FLAG_NO_UI,
                                   0);
    if (!h) return false;
    SYSTEMTIME st{};
    DWORD n = sizeof(st);
    FILETIME ft;
    bool ok = HttpQueryInfoW(h, HTTP_QUERY_DATE | HTTP_QUERY_FLAG_SYSTEMTIME, &st, &n, nullptr) &&
              st.wYear >= 2026 && st.wYear < 2100 && SystemTimeToFileTime(&st, &ft);
    if (ok) out = ((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    InternetCloseHandle(h);
    return ok;
}

// Önbellekten gelen yanıt geride kalmış olabilir, bu yüzden en ileri saat alınır.
static bool NetTime(ULONGLONG& best, DWORD& tick) {
    HINTERNET net = InternetOpenW(L"Erisim", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
    if (!net) return false;
    DWORD ms = 4000;
    InternetSetOptionW(net, INTERNET_OPTION_CONNECT_TIMEOUT, &ms, sizeof(ms));
    InternetSetOptionW(net, INTERNET_OPTION_RECEIVE_TIMEOUT, &ms, sizeof(ms));
    const wchar_t* urls[] = {L"http://www.msftconnecttest.com/connecttest.txt",
                             L"http://www.google.com/generate_204", L"http://www.eba.gov.tr/"};
    best = 0;
    for (const wchar_t* u : urls) {
        ULONGLONG t = 0;
        if (!HttpDate(net, u, t)) continue;
        DWORD now = GetTickCount();
        if (!best || t > best + (ULONGLONG)(now - tick) * 10000) {
            best = t;
            tick = now;
        }
    }
    InternetCloseHandle(net);
    return best != 0;
}

static bool Privilege(const wchar_t* name) {
    HANDLE t = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &t)) return false;
    TOKEN_PRIVILEGES p{};
    p.PrivilegeCount = 1;
    p.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    bool ok = LookupPrivilegeValueW(nullptr, name, &p.Privileges[0].Luid) &&
              AdjustTokenPrivileges(t, FALSE, &p, 0, nullptr, nullptr) && GetLastError() == ERROR_SUCCESS;
    CloseHandle(t);
    return ok;
}

// Türkiye 2016'dan beri sürekli UTC+3. Güncellenmemiş Windows 7 bunu bilmez ve 1 saat geri kalır.
static bool ZoneIsPlus3() {
    TIME_ZONE_INFORMATION z{};
    return GetTimeZoneInformation(&z) != TIME_ZONE_ID_INVALID && z.Bias == -180 &&
           z.StandardDate.wMonth == 0;
}
static void FixZone() {
    if (ZoneIsPlus3()) return;
    struct {
        LONG bias, stdBias, dayBias;
        SYSTEMTIME stdDate, dayDate;
    } tzi{};
    DWORD n = sizeof(tzi);
    bool tr = RegGetValueW(HKEY_LOCAL_MACHINE,
                           L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Time Zones\\"
                           L"Turkey Standard Time",
                           L"TZI", RRF_RT_REG_BINARY, nullptr, &tzi, &n) == ERROR_SUCCESS &&
              tzi.bias == -180 && tzi.stdDate.wMonth == 0;
    // Türkiye kaydı eskiyse aynı saati veren, yaz saati olmayan Arabistan dilimi kullanılır.
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(sys) + L"\\tzutil.exe\" /s \"" +
                       (tr ? L"Turkey Standard Time" : L"Arab Standard Time") + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr,
                        &si, &pi))
        return;
    WaitForSingleObject(pi.hProcess, 10000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

// Yönetici yetkisiyle çalışan asıl işlem.
static int Apply() {
    if (!Privilege(L"SeSystemtimePrivilege")) return NO_RIGHT;
    ULONGLONG t = 0;
    DWORD tick = 0;
    if (!NetTime(t, tick)) return NO_NET;
    FixZone();
    t += (ULONGLONG)(GetTickCount() - tick) * 10000;
    FILETIME ft = {(DWORD)t, (DWORD)(t >> 32)};
    SYSTEMTIME st;
    FileTimeToSystemTime(&ft, &st);
#ifdef CLOCK_TEST
    printf("SetSystemTime %04d-%02d-%02d %02d:%02d:%02d UTC\n", st.wYear, st.wMonth, st.wDay,
           st.wHour, st.wMinute, st.wSecond);
    return OK;
#else
    if (!SetSystemTime(&st)) return NO_RIGHT;
    return ZoneIsPlus3() ? OK : NO_RIGHT;
#endif
}

// Yetki yoksa kendini yönetici olarak yeniden başlatır, Windows onay sorar.
static int Run(HWND owner, const wchar_t* exe) {
    if (Privilege(L"SeSystemtimePrivilege")) return Apply();
    SHELLEXECUTEINFOW s{};
    s.cbSize = sizeof(s);
    s.fMask = SEE_MASK_NOCLOSEPROCESS;
    s.hwnd = owner;
    s.lpVerb = L"runas";
    s.lpFile = exe;
    s.lpParameters = L"/saat-uygula";
    s.nShow = SW_HIDE;
    if (!ShellExecuteExW(&s) || !s.hProcess) return CANCELLED;
    WaitForSingleObject(s.hProcess, 60000);
    DWORD code = NO_RIGHT;
    GetExitCodeProcess(s.hProcess, &code);
    CloseHandle(s.hProcess);
    return (int)code;
}

static std::wstring Message(int r) {
    if (r == OK) {
        SYSTEMTIME l;
        GetLocalTime(&l);
        wchar_t b[80];
        wsprintfW(b, L"Saat düzeltildi: %02d.%02d.%d %02d:%02d", l.wDay, l.wMonth, l.wYear, l.wHour,
                  l.wMinute);
        return b;
    }
    if (r == NO_NET) return L"İnternetten saat alınamadı. Bağlantıyı kontrol edip tekrar dene.";
    if (r == CANCELLED) return L"Yönetici onayı verilmedi, saat değişmedi.";
    return L"Windows saati değiştirmeye izin vermedi.";
}

}  // namespace clockfix
