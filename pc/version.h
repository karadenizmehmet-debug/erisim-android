// Sürüm kontrolü: pc-latest içindeki surum.txt ile bu programın sürümünü karşılaştırır.
// GitHub API kullanılmaz: okuldaki bütün PC'ler tek IP'den çıktığı için saatlik sınırı çabuk dolar.
// Mehmet Karadeniz, 2026-2027
#pragma once
#include <windows.h>
#include <wininet.h>
#include <string>

namespace version {

#define ERISIM_RELEASE L"https://github.com/karadenizmehmet-debug/erisim-android/releases/download/pc-latest/"
#ifdef _WIN64
static const wchar_t* const EXE_URL = ERISIM_RELEASE L"Erisim.exe";
#else
static const wchar_t* const EXE_URL = ERISIM_RELEASE L"Erisim-32bit.exe";
#endif

// "1.19" veya "v1.19" için 1019 döner. Başka her içerik (engelleme sayfası, hata metni) 0 sayılır.
static int Parse(const std::string& s) {
    size_t i = !s.empty() && s[0] == 'v' ? 1 : 0;
    int part[2] = {0, 0};
    for (int k = 0; k < 2; k++) {
        size_t start = i;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9' && i - start < 3) part[k] = part[k] * 10 + (s[i++] - '0');
        if (i == start) return 0;
        if (k == 0 && (i >= s.size() || s[i++] != '.')) return 0;
    }
    return s.find_first_not_of(" \r\n", i) == std::string::npos ? part[0] * 1000 + part[1] : 0;
}
static std::wstring Text(int v) {
    return L"v" + std::to_wstring(v / 1000) + L"." + std::to_wstring(v % 1000);
}
// Yayındaki sürüm, bakılamadıysa 0.
static int Latest() {
#ifdef KUR_TEST
    const wchar_t* url = L"http://127.0.0.1:8099/surum.txt";
#else
    const wchar_t* url = ERISIM_RELEASE L"surum.txt";
#endif
    HINTERNET net = InternetOpenW(L"Erisim", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
    if (!net) return 0;
    DWORD ms = 10000, code = 0, n = sizeof(code);
    InternetSetOptionW(net, INTERNET_OPTION_CONNECT_TIMEOUT, &ms, sizeof(ms));
    InternetSetOptionW(net, INTERNET_OPTION_RECEIVE_TIMEOUT, &ms, sizeof(ms));
    HINTERNET h = InternetOpenUrlW(net, url, nullptr, 0,
                                   INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_UI | INTERNET_FLAG_NO_COOKIES, 0);
    std::string s;
    if (h && HttpQueryInfoW(h, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &code, &n, nullptr) && code == 200) {
        char b[64];
        while (s.size() < 64 && InternetReadFile(h, b, sizeof(b), &n) && n) s.append(b, n);
    }
    if (h) InternetCloseHandle(h);
    InternetCloseHandle(net);
    return Parse(s);
}

}  // namespace version
