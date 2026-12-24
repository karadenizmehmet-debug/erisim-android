// Sürücü bölümü: aygıtları tarar, eksik ve eski sürücüler için SDIO'yu indirip açar.
// Mehmet Karadeniz, 2026-2027
#pragma once
#include "setup7.h"
#include "unzip.h"
#include <setupapi.h>
#include <cfgmgr32.h>
#include <algorithm>

namespace drivers {

struct Device {
    std::wstring name, status, id;
    bool problem;
};

static std::wstring Prop(HDEVINFO h, SP_DEVINFO_DATA& d, DWORD prop) {
    wchar_t b[1024] = L"";
    if (!SetupDiGetDeviceRegistryPropertyW(h, &d, prop, nullptr, (BYTE*)b, sizeof(b) - 4, nullptr)) return L"";
    return b;  // çoklu değerde ilk satır
}
// Sorunlu aygıtlar önce gelir, ardından ekran, ağ ve ses sürücülerinin tarihi.
static std::vector<Device> Scan() {
    std::vector<Device> v;
    HDEVINFO h = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES | DIGCF_PRESENT);
    if (h == INVALID_HANDLE_VALUE) return v;
    SP_DEVINFO_DATA d{};
    d.cbSize = sizeof(d);
    for (DWORD i = 0; SetupDiEnumDeviceInfo(h, i, &d); i++) {
        Device x{Prop(h, d, SPDRP_FRIENDLYNAME), L"", Prop(h, d, SPDRP_HARDWAREID), false};
        if (x.name.empty()) x.name = Prop(h, d, SPDRP_DEVICEDESC);
        if (x.name.empty()) x.name = x.id.empty() ? L"Bilinmeyen aygıt" : x.id;
        std::wstring cls = Prop(h, d, SPDRP_CLASS), drv = Prop(h, d, SPDRP_DRIVER);
        ULONG st = 0, code = 0;
        if (CM_Get_DevNode_Status(&st, &code, d.DevInst, 0) == CR_SUCCESS && (st & DN_HAS_PROBLEM) &&
            code != CM_PROB_DISABLED && code != CM_PROB_PHANTOM) {
            x.problem = true;
            x.status = code == CM_PROB_FAILED_INSTALL || code == CM_PROB_NOT_CONFIGURED ? L"sürücü yok"
                                                                                       : L"hata kodu " + std::to_wstring(code);
            v.push_back(x);
            continue;
        }
        bool main = cls == L"Display" || cls == L"Net" || cls == L"MEDIA";
        // Sanal ağ bağdaştırıcıları ve yazılım aygıtları listeyi doldurmasın.
        bool real = x.id.compare(0, 4, L"PCI\\") == 0 || x.id.compare(0, 4, L"USB\\") == 0 || x.id.compare(0, 8, L"HDAUDIO\\") == 0;
        if (!main || !real || drv.empty()) continue;
        std::wstring key = L"SYSTEM\\CurrentControlSet\\Control\\Class\\" + drv;
        std::wstring inf = setup7::RegStr(HKEY_LOCAL_MACHINE, key.c_str(), L"InfPath");
        std::wstring date = setup7::RegStr(HKEY_LOCAL_MACHINE, key.c_str(), L"DriverDate");
        if (_wcsicmp(inf.c_str(), L"display.inf") == 0) {
            x.problem = true;  // Standart VGA: ekran kartının kendi sürücüsü kurulu değil
            x.status = L"genel sürücü";
        } else {
            size_t p = date.rfind(L'-');  // AA-GG-YYYY
            x.status = p == std::wstring::npos ? L"kurulu" : L"sürücü " + date.substr(p + 1);
        }
        v.push_back(x);
    }
    SetupDiDestroyDeviceInfoList(h);
    std::stable_sort(v.begin(), v.end(), [](const Device& a, const Device& b) { return a.problem > b.problem; });
    return v;
}
static std::wstring ReportText() {
    std::wstring r = L"\r\nSÜRÜCÜLER\r\n";
    int bad = 0;
    for (const Device& d : Scan()) {
        bad += d.problem;
        r += (d.problem ? L"! " : L"") + d.name + L": " + d.status + (d.problem ? L"  [" + d.id + L"]" : L"") + L"\r\n";
    }
    return r + (bad ? L"" : L"Sorunlu aygıt yok\r\n");
}

// ---------- SDIO ----------
static const wchar_t* const SDIO_URL = L"https://www.glenn.delahoy.com/downloads/sdio/SDIO_2.0.10.898.zip";
// Ağdan açıldıysa SDIO bu PC'ye konur, yoksa programın yanına: indirilen sürücü paketleri USB ile taşınabilir.
static std::wstring Dir() {
    std::wstring d = setup7::ExeDir();
    wchar_t root[4] = {d[0], L':', L'\\', 0}, b[MAX_PATH];
    if ((d.compare(0, 2, L"\\\\") == 0 || GetDriveTypeW(root) == DRIVE_REMOTE) &&
        SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, b) == S_OK) {
        d = std::wstring(b) + L"\\Erisim";
        CreateDirectoryW(d.c_str(), nullptr);
    }
    return d + L"\\Surucu";
}
static std::wstring FindExe() {
    std::wstring dir = Dir(), best;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\SDIO_*.exe").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return L"";
    do {
        std::wstring n = fd.cFileName;
        bool x64 = n.find(L"x64") != std::wstring::npos, xp = n.find(L"XP") != std::wstring::npos;
        if (!xp && x64 == setup7::Is64() && n > best) best = n;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return best.empty() ? L"" : dir + L"\\" + best;
}
static bool Get(std::vector<BYTE>& out, std::wstring& err, const std::function<void(const std::wstring&)>& say) {
#ifdef KUR_TEST
    const wchar_t* url = L"http://127.0.0.1:8099/sdio.zip";
#else
    const wchar_t* url = SDIO_URL;
#endif
    setup7::UserTls();
    HINTERNET net = InternetOpenW(L"Erisim", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
    HINTERNET h = net ? InternetOpenUrlW(net, url, nullptr, 0, INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_UI | INTERNET_FLAG_NO_COOKIES, 0)
                      : nullptr;
    DWORD code = 0, n = sizeof(code), len = 0;
    bool ok = false;
    if (!h) {
        err = L"SDIO sitesine bağlanılamadı (" + std::to_wstring(GetLastError()) + L")";
    } else if (!HttpQueryInfoW(h, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &code, &n, nullptr) || code != 200) {
        err = L"SDIO sitesi hata verdi: " + std::to_wstring(code);
    } else {
        n = sizeof(len);
        if (!HttpQueryInfoW(h, HTTP_QUERY_CONTENT_LENGTH | HTTP_QUERY_FLAG_NUMBER, &len, &n, nullptr)) len = 0;
        std::vector<BYTE> b(1 << 16);
        ok = true;
        while ((ok = InternetReadFile(h, b.data(), (DWORD)b.size(), &n) != 0) && n && out.size() < (200u << 20)) {
            out.insert(out.end(), b.begin(), b.begin() + n);
            say(len ? L"SDIO iniyor %" + std::to_wstring((int)(out.size() * 100.0 / len)) : L"SDIO iniyor");
        }
        if (!ok || out.empty() || (len && out.size() != len)) {
            ok = false;
            err = L"SDIO eksik indi, tekrar dene";
        }
    }
    if (h) InternetCloseHandle(h);
    if (net) InternetCloseHandle(net);
    return ok;
}
static bool Ensure(std::wstring& exe, std::wstring& err, const std::function<void(const std::wstring&)>& say) {
    if (!(exe = FindExe()).empty()) return true;
    std::vector<BYTE> z;
    if (!Get(z, err, say)) return false;
    say(L"Açılıyor");
    CreateDirectoryW(Dir().c_str(), nullptr);
    if (!unzip::Extract(z, Dir())) {
        err = L"SDIO dosyası açılamadı";
        return false;
    }
    if ((exe = FindExe()).empty()) err = L"SDIO programı bulunamadı";
    return !exe.empty();
}
// 0 başarılı, 1 oluşturulamadı, 2 yönetici onayı verilmedi
static int RestorePoint(HWND owner) {
    SHELLEXECUTEINFOW s{};
    s.cbSize = sizeof(s);
    s.fMask = SEE_MASK_NOCLOSEPROCESS;
    s.hwnd = owner;
    s.lpVerb = L"runas";
    std::wstring ps = setup7::Sys(L"WindowsPowerShell\\v1.0\\powershell.exe");
    s.lpFile = ps.c_str();
    s.lpParameters = L"-NoProfile -NonInteractive -Command \"try { Checkpoint-Computer -Description 'Erisim surucu oncesi' "
                     L"-RestorePointType DEVICE_DRIVER_INSTALL -ErrorAction Stop; exit 0 } catch { exit 1 }\"";
    s.nShow = SW_HIDE;
    if (!ShellExecuteExW(&s)) return GetLastError() == ERROR_CANCELLED ? 2 : 1;
    if (!s.hProcess) return 1;
    DWORD code = 1;
    if (WaitForSingleObject(s.hProcess, 10 * 60000) == WAIT_OBJECT_0) GetExitCodeProcess(s.hProcess, &code);
    CloseHandle(s.hProcess);
    return code ? 1 : 0;
}

}  // namespace drivers
