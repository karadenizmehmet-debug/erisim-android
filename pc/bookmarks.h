// İnternet uygulamalarını Chrome'un sık kullanılanlar çubuğuna klasör olarak ekler.
// Mehmet Karadeniz, 2026-2027
#pragma once
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <string>
#include <utility>
#include <vector>

#include "icons.h"
#include "sqlite/sqlite3.h"

namespace bookmarks {

struct Site {
    const wchar_t* name;
    const char* url;
    bool onBar;  // true: klasörün içine değil, çubukta klasörün yanına
    const unsigned char* icon;  // 16x16 PNG
    int iconSize;
};
static const wchar_t* FOLDER = L"İnternet Uygulamaları";
#define ICON(n) icons::n, sizeof(icons::n)
static const Site SITES[] = {
    {L"Toy Theater", "https://toytheater.com/", false,
     ICON(toytheater)},
    {L"Ücretsiz Çevrimiçi Yapbozlar", "https://www.jigsawplanet.com/?lang=tr", false,
     ICON(jigsawplanet)},
    {L"Quick, Draw!", "https://quickdraw.withgoogle.com/", false,
     ICON(quickdraw)},
    {L"AutoDraw", "https://www.autodraw.com/", false,
     ICON(autodraw)},
    {L"Güvenli Çocuk", "https://www.guvenlicocuk.org.tr/", false,
     ICON(guvenlicocuk)},
    {L"Silk – Interactive Generative Art", "http://weavesilk.com/", false,
     ICON(weavesilk)},
    {L"MapCrunch - Random Street View", "https://www.mapcrunch.com/", false,
     ICON(mapcrunch)},
    {L"Thisissand", "https://thisissand.com/", false,
     ICON(thisissand)},
    {L"Checkbox Race!", "https://checkboxrace.com/", false,
     ICON(checkboxrace)},
    {L"Wayground", 
     "https://wayground.com/join?source=marketing_page_nav_btn&pageSource=marketing"
     "&cta_id=nav-enter_code", true,
     ICON(wayground)},
    {L"Kahoot!", "https://kahoot.it/", true,
     ICON(kahoot)},
    {L"EBA", "https://www.eba.gov.tr/", true,
     ICON(eba)},
};
#undef ICON
static const int SITE_COUNT = sizeof(SITES) / sizeof(SITES[0]);

// ---------- JSON ----------
// Metin ve sayılar dosyadaki haliyle saklanır, dokunulmayan yerler aynen geri yazılır.
struct Json {
    char type = 0;  // '{', '[', '"' veya 'v' (sayı, true, false, null)
    std::string raw;
    std::vector<std::pair<std::string, Json>> kids;  // dizide anahtar boştur

    Json* Get(const char* key) {
        if (type != '{') return nullptr;
        for (auto& k : kids)
            if (k.first == key) return &k.second;
        return nullptr;
    }
    std::string Str(const char* key) {
        Json* j = Get(key);
        return j && j->type == '"' ? j->raw : std::string();
    }
    void Set(const char* key, Json v) {
        if (Json* j = Get(key))
            *j = std::move(v);
        else
            kids.emplace_back(key, std::move(v));
    }
};
static Json Node(char type, const std::string& raw = "") {
    Json j;
    j.type = type;
    j.raw = raw;
    return j;
}

struct Parser {
    const std::string& s;
    size_t i = 0;
    void Ws() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) i++;
    }
    bool String(std::string& out) {
        if (i >= s.size() || s[i] != '"') return false;
        size_t a = ++i;
        while (i < s.size() && s[i] != '"') i += s[i] == '\\' ? 2 : 1;
        if (i >= s.size()) return false;
        out = s.substr(a, i++ - a);
        return true;
    }
    bool Value(Json& j, int depth = 0) {
        Ws();
        if (i >= s.size() || depth > 200) return false;
        char c = s[i];
        if (c == '"') {
            j.type = '"';
            return String(j.raw);
        }
        if (c != '{' && c != '[') {
            size_t a = i;
            while (i < s.size() && !strchr(",]} \r\n\t", s[i])) i++;
            j.type = 'v';
            j.raw = s.substr(a, i - a);
            return i > a;
        }
        j.type = c;
        char end = c == '{' ? '}' : ']';
        i++;
        Ws();
        if (i < s.size() && s[i] == end) {
            i++;
            return true;
        }
        for (;;) {
            std::string key;
            Ws();
            if (c == '{') {
                if (!String(key)) return false;
                Ws();
                if (i >= s.size() || s[i++] != ':') return false;
            }
            j.kids.emplace_back(std::move(key), Json());
            if (!Value(j.kids.back().second, depth + 1)) return false;
            Ws();
            if (i >= s.size()) return false;
            char n = s[i++];
            if (n == end) return true;
            if (n != ',') return false;
        }
    }
};
static bool Parse(const std::string& s, Json& j) {
    Parser p{s};
    if (!p.Value(j)) return false;
    p.Ws();
    return p.i == s.size() && j.type == '{';
}
static void Dump(const Json& j, std::string& o, int ind = 0) {
    if (j.type == '"') {
        o += '"' + j.raw + '"';
    } else if (j.type == 'v') {
        o += j.raw;
    } else {
        o += j.type;
        std::string pad(ind + 3, ' ');
        for (size_t k = 0; k < j.kids.size(); k++) {
            o += (k ? ",\n" : "\n") + pad;
            if (j.type == '{') o += '"' + j.kids[k].first + "\": ";
            Dump(j.kids[k].second, o, ind + 3);
        }
        if (!j.kids.empty()) o += "\n" + std::string(ind, ' ');
        o += j.type == '{' ? '}' : ']';
    }
}

// ---------- sık kullanılanlar ağacı ----------
static std::string Utf8(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    s.resize(n - 1);
    return s;
}
static long long MaxId(Json& j) {
    long long m = atoll(j.Str("id").c_str());
    for (auto& k : j.kids)
        if (k.second.type == '{' || k.second.type == '[') {
            long long v = MaxId(k.second);
            if (v > m) m = v;
        }
    return m;
}
static std::string Guid() {
    GUID g;
    if (FAILED(CoCreateGuid(&g))) return "";
    char b[40];
    snprintf(b, sizeof(b), "%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             (unsigned long)g.Data1, g.Data2, g.Data3, g.Data4[0], g.Data4[1], g.Data4[2],
             g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
    return b;
}
static std::string ChromeTime() {  // 1601'den beri mikrosaniye
    FILETIME f;
    GetSystemTimeAsFileTime(&f);
    return std::to_string((((unsigned long long)f.dwHighDateTime << 32) | f.dwLowDateTime) / 10);
}
static Json MakeNode(long long id, const std::string& name, const char* type, const char* url) {
    Json n = Node('{');
    std::string t = ChromeTime();
    if (!url) n.Set("children", Node('['));
    n.Set("date_added", Node('"', t));
    n.Set("date_last_used", Node('"', "0"));
    if (!url) n.Set("date_modified", Node('"', t));
    n.Set("guid", Node('"', Guid()));
    n.Set("id", Node('"', std::to_string(id)));
    n.Set("name", Node('"', name));
    n.Set("type", Node('"', type));
    if (url) n.Set("url", Node('"', url));
    return n;
}

// Eksik siteleri ekler. Eklenen sayıyı, yapı beklenmedikse -1 döndürür.
static int Merge(Json& root) {
    Json* roots = root.Get("roots");
    Json* bar = roots ? roots->Get("bookmark_bar") : nullptr;
    Json* items = bar ? bar->Get("children") : nullptr;
    if (!items || items->type != '[') return -1;
    long long id = MaxId(*roots);
    std::string fname = Utf8(FOLDER);
    size_t at = 0;
    while (at < items->kids.size() && !(items->kids[at].second.Str("type") == "folder" &&
                                        items->kids[at].second.Str("name") == fname))
        at++;
    if (at == items->kids.size())
        items->kids.emplace_back("", MakeNode(++id, fname, "folder", nullptr));
    Json* list = items->kids[at].second.Get("children");
    if (!list || list->type != '[') return -1;
    int added = 0;
    for (const Site& s : SITES) {
        if (s.onBar) continue;
        bool have = false;
        for (auto& k : list->kids) have = have || k.second.Str("url") == s.url;
        if (have) continue;
        list->kids.emplace_back("", MakeNode(++id, Utf8(s.name), "url", s.url));
        added++;
    }
    // Buradan sonra list geçersizdir, çubuğa ekleme diziyi yeniden yerleştirir.
    for (const Site& s : SITES) {
        if (!s.onBar) continue;
        size_t f = 0;
        while (f < items->kids.size() && items->kids[f].second.Str("url") != s.url) f++;
        if (f < items->kids.size()) {
            if (f == at + 1) at = f;  // zaten yanında, sonraki bunun arkasına gelsin
            continue;
        }
        items->kids.emplace(items->kids.begin() + ++at, "",
                            MakeNode(++id, Utf8(s.name), "url", s.url));
        added++;
    }
    // Sağlama toplamı artık eski içeriğe ait. Chrome yoksa yeniden hesaplar.
    for (size_t k = 0; added && k < root.kids.size(); k++)
        if (root.kids[k].first == "checksum") {
            root.kids.erase(root.kids.begin() + k);
            break;
        }
    return added;
}

static const char* EMPTY_FILE =
    "{\"roots\":{"
    "\"bookmark_bar\":{\"children\":[],\"date_added\":\"0\",\"date_modified\":\"0\","
    "\"id\":\"1\",\"name\":\"Bookmarks bar\",\"type\":\"folder\"},"
    "\"other\":{\"children\":[],\"date_added\":\"0\",\"date_modified\":\"0\","
    "\"id\":\"2\",\"name\":\"Other bookmarks\",\"type\":\"folder\"},"
    "\"synced\":{\"children\":[],\"date_added\":\"0\",\"date_modified\":\"0\","
    "\"id\":\"3\",\"name\":\"Mobile bookmarks\",\"type\":\"folder\"}},\"version\":1}";

// ---------- dosya ----------
static bool ReadAll(const std::wstring& p, std::string& out) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    out.resize(GetFileSize(f, nullptr));
    DWORD n = 0;
    BOOL ok = out.empty() || (ReadFile(f, &out[0], (DWORD)out.size(), &n, nullptr) && n == out.size());
    CloseHandle(f);
    return ok;
}
static bool WriteAll(const std::wstring& p, const std::string& s) {
    std::wstring tmp = p + L".erisim-tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0;
    BOOL ok = WriteFile(f, s.data(), (DWORD)s.size(), &n, nullptr) && n == s.size();
    ok = FlushFileBuffers(f) && ok;
    CloseHandle(f);
    if (ok && MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
    DeleteFileW(tmp.c_str());
    return false;
}
static bool Exists(const std::wstring& p) {
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Yönetici olarak çalışırken bile oturumu açan kullanıcının klasörünü bulur.
static std::wstring UserData() {
    HANDLE tok = nullptr;
    DWORD pid = 0;
    if (HWND sh = GetShellWindow()) GetWindowThreadProcessId(sh, &pid);
    if (HANDLE p = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr) {
        OpenProcessToken(p, TOKEN_QUERY | TOKEN_IMPERSONATE | TOKEN_DUPLICATE, &tok);
        CloseHandle(p);
    }
    static const GUID LOCAL = {0xF1B32785, 0x6FBA, 0x4FCF,
                               {0x9D, 0x55, 0x7B, 0x8E, 0x7F, 0x15, 0x70, 0x91}};
    PWSTR w = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(LOCAL, 0, tok, &w)) ||
        SUCCEEDED(SHGetKnownFolderPath(LOCAL, 0, nullptr, &w)))
        out = std::wstring(w) + L"\\Google\\Chrome\\User Data";
    CoTaskMemFree(w);
    if (tok) CloseHandle(tok);
    return out;
}
static std::wstring ProfileDir(const std::wstring& ud) {  // en son kullanılan profil
    std::string s;
    Json j;
    if (ReadAll(ud + L"\\Local State", s) && Parse(s, j))
        if (Json* p = j.Get("profile")) {
            std::string last = p->Str("last_used");
            wchar_t w[260] = L"";
            MultiByteToWideChar(CP_UTF8, 0, last.c_str(), -1, w, 260);
            if (w[0] && !wcspbrk(w, L"\\/") && Exists(ud + L"\\" + w)) return ud + L"\\" + w;
        }
    return ud + L"\\Default";
}

// ---------- site simgeleri ----------
// Chrome simgeleri profildeki Favicons adlı SQLite dosyasında tutar.
static sqlite3_int64 Lookup(sqlite3* db, const char* sql, const std::string& arg) {
    sqlite3_stmt* st = nullptr;
    sqlite3_int64 v = -1;  // -1 hata, 0 kayıt yok
    if (sqlite3_prepare_v2(db, sql, -1, &st, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(st, 1, arg.c_str(), -1, SQLITE_TRANSIENT);
        int r = sqlite3_step(st);
        v = r == SQLITE_ROW ? sqlite3_column_int64(st, 0) : r == SQLITE_DONE ? 0 : -1;
    }
    sqlite3_finalize(st);
    return v;
}
static const char* FIND_PAGE =
    "SELECT m.icon_id FROM icon_mapping m JOIN favicon_bitmaps b ON b.icon_id=m.icon_id "
    "WHERE m.page_url=? AND length(b.image_data)>0";

// Chrome açıkken de okunabilsin diye kilit kullanmadan bakar. Okunamazsa eksik saymaz.
static bool IconsMissing(const std::wstring& dir) {
    sqlite3* db = nullptr;
    bool missing = false;
    if (sqlite3_open_v2(Utf8((dir + L"\\Favicons").c_str()).c_str(), &db, SQLITE_OPEN_READONLY,
                        "win32-none") == SQLITE_OK)
        for (const Site& s : SITES) missing = missing || Lookup(db, FIND_PAGE, s.url) == 0;
    sqlite3_close(db);
    return missing;
}
static bool AddIcon(sqlite3* db, const Site& s) {
    std::string page = s.url;
    std::string icon = page.substr(0, page.find('/', page.find("://") + 3)) + "/favicon.ico";
    sqlite3_int64 id = Lookup(db,
                              "SELECT f.id FROM favicons f JOIN favicon_bitmaps b ON "
                              "b.icon_id=f.id WHERE f.url=? AND length(b.image_data)>0",
                              icon);
    if (id < 0) return false;
    sqlite3_stmt* st = nullptr;
    bool ok = true;
    if (id == 0) {
        ok = sqlite3_prepare_v2(db, "INSERT INTO favicons(url,icon_type) VALUES(?,1)", -1, &st,
                                nullptr) == SQLITE_OK;
        sqlite3_bind_text(st, 1, icon.c_str(), -1, SQLITE_TRANSIENT);
        ok = ok && sqlite3_step(st) == SQLITE_DONE;
        sqlite3_finalize(st);
        id = sqlite3_last_insert_rowid(db);
        st = nullptr;
        ok = ok && sqlite3_prepare_v2(db,
                                      "INSERT INTO favicon_bitmaps(icon_id,last_updated,image_data,"
                                      "width,height) VALUES(?,?,?,16,16)",
                                      -1, &st, nullptr) == SQLITE_OK;
        sqlite3_bind_int64(st, 1, id);
        sqlite3_bind_int64(st, 2, _atoi64(ChromeTime().c_str()));
        sqlite3_bind_blob(st, 3, s.icon, s.iconSize, SQLITE_STATIC);
        ok = ok && sqlite3_step(st) == SQLITE_DONE;
        sqlite3_finalize(st);
        st = nullptr;
    }
    ok = ok && sqlite3_prepare_v2(db, "INSERT INTO icon_mapping(page_url,icon_id) VALUES(?,?)", -1,
                                  &st, nullptr) == SQLITE_OK;
    sqlite3_bind_text(st, 1, page.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 2, id);
    ok = ok && sqlite3_step(st) == SQLITE_DONE;
    sqlite3_finalize(st);
    return ok;
}
// Eksik simgeleri yazar. Eklenen sayıyı, hata olursa -1 döndürür ve dosyayı eski haline getirir.
static int AddIcons(const std::wstring& dir) {
    sqlite3* db = nullptr;
    int added = 0;
    bool ok = sqlite3_open_v2(Utf8((dir + L"\\Favicons").c_str()).c_str(), &db,
                              SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK;
    if (ok) sqlite3_busy_timeout(db, 3000);
    ok = ok && sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) == SQLITE_OK;
    for (int i = 0; ok && i < SITE_COUNT; i++) {
        sqlite3_int64 have = Lookup(db, FIND_PAGE, SITES[i].url);
        if (have > 0) continue;
        ok = have == 0 && AddIcon(db, SITES[i]);
        added++;
    }
    ok = ok && sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr) == SQLITE_OK;
    sqlite3_close(db);  // tamamlanmamış işlem kapanırken geri alınır
    return ok ? added : -1;
}

// ---------- Chrome süreçleri ----------
static std::vector<DWORD> ChromePids(std::wstring* path) {
    std::vector<DWORD> out;
    DWORD mine = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &mine);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return out;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        DWORD ses = 0;
        if (_wcsicmp(pe.szExeFile, L"chrome.exe") != 0 ||
            !ProcessIdToSessionId(pe.th32ProcessID, &ses) || ses != mine)
            continue;
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
        if (!p) continue;
        wchar_t b[MAX_PATH];
        DWORD n = MAX_PATH;
        if (QueryFullProcessImageNameW(p, 0, b, &n) && wcsstr(b, L"\\Google\\Chrome\\")) {
            out.push_back(pe.th32ProcessID);
            if (path) *path = b;
        }
        CloseHandle(p);
    }
    CloseHandle(snap);
    return out;
}
struct WinScan {
    const std::vector<DWORD>* pids;
    bool close;
    int count;
};
static BOOL CALLBACK ScanProc(HWND h, LPARAM lp) {
    WinScan* s = (WinScan*)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    wchar_t cls[64] = L"";
    GetClassNameW(h, cls, 64);
    if (!IsWindowVisible(h) || wcsncmp(cls, L"Chrome_WidgetWin_", 17) != 0) return TRUE;
    for (DWORD p : *s->pids)
        if (p == pid) {
            s->count++;
            if (s->close) PostMessageW(h, WM_CLOSE, 0, 0);
            break;
        }
    return TRUE;
}
static int ChromeWindows(const std::vector<DWORD>& pids, bool close) {
    WinScan s{&pids, close, 0};
    EnumWindows(ScanProc, (LPARAM)&s);
    return s.count;
}
// Pencereleri normal yoldan kapatır. Penceresi kalmayan arka plan süreçlerini sonlandırır.
static bool CloseChrome() {
    std::vector<DWORD> pids = ChromePids(nullptr);
    for (int i = 0; i < 40; i++) {
        if (i % 10 == 0) ChromeWindows(pids, true);  // yeni açılan pencere de yakalansın
        Sleep(200);
        pids = ChromePids(nullptr);
        if (pids.empty()) return true;
    }
    if (ChromeWindows(pids, false)) return false;  // sayfa çıkış onayı soruyor olabilir
    for (DWORD id : pids)
        if (HANDLE p = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, id)) {
            TerminateProcess(p, 0);
            WaitForSingleObject(p, 2000);
            CloseHandle(p);
        }
    return ChromePids(nullptr).empty();
}

// Sonuç metnini döndürür. ok başarı durumudur. Kullanıcı vazgeçerse metin boştur.
// ask false ise Chrome sormadan kapatılır (/ekle ile sessiz çalışma).
static std::wstring Add(HWND owner, bool& ok, bool ask = true) {
    ok = false;
    std::wstring ud = UserData();
    if (ud.empty() || !Exists(ud)) return L"Chrome bulunamadı, bir kez açıp tekrar dene";
    std::wstring dir = ProfileDir(ud), file = dir + L"\\Bookmarks";
    {
        // Eklenecek bir şey yoksa Chrome'a hiç dokunma.
        std::string cur;
        Json c;
        if (ReadAll(file, cur) && Parse(cur, c) && Merge(c) == 0 && !IconsMissing(dir)) {
            ok = true;
            return L"Hepsi zaten ekli";
        }
    }
    std::wstring exe;
    bool running = !ChromePids(&exe).empty();
    if (running) {
        if (ask &&
            MessageBoxW(owner,
                        L"Eklemek için Chrome'un kapanması gerekiyor.\n"
                        L"Açık sekmeler kapanacak, ardından Chrome yeniden açılacak.\n\n"
                        L"Devam edilsin mi?",
                        L"Erişim", MB_YESNO | MB_ICONQUESTION) != IDYES)
            return L"";
        SetCursor(LoadCursor(nullptr, IDC_WAIT));
        if (!CloseChrome()) return L"Chrome kapanmadı, elle kapatıp tekrar dene";
    }
    std::wstring res;
    std::string s = EMPTY_FILE;
    Json j;
    int added = -1;
    bool had = Exists(file);
    if (!Exists(dir))
        res = L"Chrome profili bulunamadı, bir kez açıp tekrar dene";
    else if ((had && !ReadAll(file, s)) || !Parse(s, j) || (added = Merge(j)) < 0)
        res = L"Sık kullanılanlar okunamadı, değişiklik yapılmadı";
    else if (added == 0) {
        ok = true;
    } else {
        std::string o;
        Dump(j, o);
        o += "\n";
        if (had && !CopyFileW(file.c_str(), (file + L".erisim-yedek").c_str(), FALSE))
            res = L"Yedek alınamadı, değişiklik yapılmadı";
        else if (!WriteAll(file, o))
            res = L"Yazılamadı (hata " + std::to_wstring(GetLastError()) + L")";
        else {
            ok = true;
            res = std::to_wstring(added) + L" site Chrome'a eklendi";
        }
    }
    if (ok) {
        int icons = AddIcons(dir);
        if (icons < 0)
            res += added ? L", simgeler eklenemedi" : L"Simgeler eklenemedi";
        else if (!added)
            res = icons ? L"Simgeler eklendi" : L"Hepsi zaten ekli";
    }
    // Explorer üzerinden açılır ki Chrome yönetici yetkisiyle çalışmasın.
    if (running)
        ShellExecuteW(owner, L"open", L"explorer.exe", (L"\"" + exe + L"\"").c_str(), nullptr,
                      SW_SHOWNORMAL);
    return res;
}

}  // namespace bookmarks
