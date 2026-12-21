// Hız sınırı: internet paketlerini WinDivert ile kuyruğa alır, belirlenen hızda geri bırakır.
// İndirme ve yükleme için ayrı kuyruk vardır, ikisi de aynı sınırı kullanır.
// Mehmet Karadeniz, 2026-2027
#pragma once
#include <windows.h>
#include <deque>
#include <string>
#include <vector>

namespace limiter {

// WINDIVERT_ADDRESS (2.x) 80 bayttır. İçeriği okunmaz, paketle birlikte aynen geri verilir.
struct alignas(8) Addr {
    BYTE raw[80];
};
struct Packet {
    Addr addr;
    std::vector<BYTE> data;
};

typedef HANDLE (*OpenFn)(const char*, int, INT16, UINT64);
typedef BOOL (*RecvFn)(HANDLE, void*, UINT, UINT*, Addr*);
typedef BOOL (*SendFn)(HANDLE, const void*, UINT, UINT*, const Addr*);
typedef BOOL (*ShutdownFn)(HANDLE, int);
typedef BOOL (*CloseFn)(HANDLE);
typedef BOOL (*SetParamFn)(HANDLE, int, UINT64);

static OpenFn pOpen;
static RecvFn pRecv;
static SendFn pSend;
static ShutdownFn pShutdown;
static CloseFn pClose;
static SetParamFn pSetParam;

static const UINT MAX_PACKET = 40 + 0xFFFF;
// winws2 0 önceliğini kullanır. Sınırlayıcı önce çalışır, böylece winws2'nin
// art arda gönderdiği paketler geciktirilmez.
static const INT16 PRIORITY = 100;

// Yalnızca genel internet adresleri. Yerel ağ, loopback ve multicast sınırlanmaz.
#define ERISIM_PUBLIC(F)                                                       \
    "((ip." F " < 10.0.0.0 or ip." F " > 10.255.255.255) and "                 \
    "(ip." F " < 172.16.0.0 or ip." F " > 172.31.255.255) and "                \
    "(ip." F " < 192.168.0.0 or ip." F " > 192.168.255.255) and "              \
    "(ip." F " < 169.254.0.0 or ip." F " > 169.254.255.255) and "              \
    "ip." F " < 224.0.0.0) or "                                                \
    "(ipv6." F " >= 2000:: and ipv6." F " <= 3fff:ffff:ffff:ffff:ffff:ffff:ffff:ffff)"
static const char* FILTER_IN = "inbound and !loopback and (" ERISIM_PUBLIC("SrcAddr") ")";
static const char* FILTER_OUT = "outbound and !loopback and (" ERISIM_PUBLIC("DstAddr") ")";

static volatile LONG64 g_rate = 0;  // bayt/sn

static double Now() {
    static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)f.QuadPart;
}

struct Channel {
    HANDLE h = INVALID_HANDLE_VALUE;
    HANDLE rx = nullptr, tx = nullptr;
    SRWLOCK lock = SRWLOCK_INIT;
    CONDITION_VARIABLE cv = CONDITION_VARIABLE_INIT;
    std::deque<Packet> q;
    size_t bytes = 0;
    bool stop = false;

    static DWORD WINAPI RxMain(void* p) { ((Channel*)p)->Rx(); return 0; }
    static DWORD WINAPI TxMain(void* p) { ((Channel*)p)->Tx(); return 0; }

    void Rx() {
        std::vector<BYTE> buf(MAX_PACKET);
        for (;;) {
            Packet p;
            UINT n = 0;
            if (!pRecv(h, buf.data(), MAX_PACKET, &n, &p.addr)) {
                DWORD e = GetLastError();
                if (e == ERROR_NO_DATA || e == ERROR_INVALID_HANDLE || e == ERROR_OPERATION_ABORTED)
                    return;
                Sleep(1);
                continue;
            }
            // Kuyruk en çok 200 ms'lik veri tutar. Fazlası atılır, TCP kendini yavaşlatır.
            size_t cap = (size_t)(InterlockedCompareExchange64(&g_rate, 0, 0) / 5);
            if (cap < 48 * 1024) cap = 48 * 1024;
            AcquireSRWLockExclusive(&lock);
            bool room = q.empty() || bytes + n <= cap;
            if (room) {
                p.data.assign(buf.begin(), buf.begin() + n);
                bytes += n;
                q.push_back(std::move(p));
            }
            ReleaseSRWLockExclusive(&lock);
            if (room) WakeConditionVariable(&cv);
        }
    }

    void Tx() {
        double tokens = 0, last = Now();
        for (;;) {
            AcquireSRWLockExclusive(&lock);
            while (q.empty() && !stop) SleepConditionVariableSRW(&cv, &lock, INFINITE, 0);
            if (q.empty()) {
                ReleaseSRWLockExclusive(&lock);
                return;
            }
            bool flush = stop;
            Packet p = std::move(q.front());
            q.pop_front();
            bytes -= p.data.size();
            ReleaseSRWLockExclusive(&lock);

            // Hak birikimi en çok 50 ms'dir. Durdurulunca kalan paketler beklemeden gider.
            while (!flush) {
                double rate = (double)InterlockedCompareExchange64(&g_rate, 0, 0);
                double now = Now();
                tokens += (now - last) * rate;
                last = now;
                if (tokens > rate * 0.05) tokens = rate * 0.05;
                if (tokens > 0) break;
                Sleep(1);
                AcquireSRWLockShared(&lock);
                flush = stop;
                ReleaseSRWLockShared(&lock);
            }
            tokens -= (double)p.data.size();
            pSend(h, p.data.data(), (UINT)p.data.size(), nullptr, &p.addr);
        }
    }

    bool Start(const char* filter) {
        // Sürücü yeni kaldırılmışsa ilk açılış başarısız olabilir, kısa süre yeniden dene.
        for (int i = 0; i < 8; i++) {
            h = pOpen(filter, 0 /*NETWORK*/, PRIORITY, 0);
            if (h != INVALID_HANDLE_VALUE) break;
            DWORD e = GetLastError();
            if (e == ERROR_ACCESS_DENIED || e == ERROR_INVALID_PARAMETER) return false;
            Sleep(150);
            SetLastError(e);
        }
        if (h == INVALID_HANDLE_VALUE) return false;
        pSetParam(h, 0 /*QUEUE_LENGTH*/, 16384);
        pSetParam(h, 2 /*QUEUE_SIZE*/, 33554432);
        stop = false;
        rx = CreateThread(nullptr, 0, RxMain, this, 0, nullptr);
        tx = CreateThread(nullptr, 0, TxMain, this, 0, nullptr);
        return rx && tx;
    }

    void Stop() {
        if (h == INVALID_HANDLE_VALUE) return;
        pShutdown(h, 1 /*RECV*/);
        if (rx) {
            WaitForSingleObject(rx, INFINITE);
            CloseHandle(rx);
        }
        AcquireSRWLockExclusive(&lock);
        stop = true;
        ReleaseSRWLockExclusive(&lock);
        WakeAllConditionVariable(&cv);
        if (tx) {
            WaitForSingleObject(tx, INFINITE);
            CloseHandle(tx);
        }
        pClose(h);
        h = INVALID_HANDLE_VALUE;
        rx = tx = nullptr;
        q.clear();
        bytes = 0;
    }
};

static Channel g_in, g_out;
static bool g_on = false;

static bool LoadDll(const std::wstring& dir) {
    if (pOpen) return true;
    HMODULE m = LoadLibraryExW((dir + L"\\WinDivert.dll").c_str(), nullptr,
                               LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!m) return false;
    pRecv = (RecvFn)(void*)GetProcAddress(m, "WinDivertRecv");
    pSend = (SendFn)(void*)GetProcAddress(m, "WinDivertSend");
    pShutdown = (ShutdownFn)(void*)GetProcAddress(m, "WinDivertShutdown");
    pClose = (CloseFn)(void*)GetProcAddress(m, "WinDivertClose");
    pSetParam = (SetParamFn)(void*)GetProcAddress(m, "WinDivertSetParam");
    if (!pRecv || !pSend || !pShutdown || !pClose || !pSetParam) return false;
    pOpen = (OpenFn)(void*)GetProcAddress(m, "WinDivertOpen");
    return pOpen != nullptr;
}

static void Stop() {
    g_in.Stop();
    g_out.Stop();
    g_on = false;
}

// mb: MB/sn (1 MB = 1.000.000 bayt), 0 = sınırsız. Hata olursa Windows hata kodunu döndürür.
static DWORD Apply(const std::wstring& dir, double mb) {
    if (mb <= 0) {
        Stop();
        return 0;
    }
    InterlockedExchange64(&g_rate, (LONG64)(mb * 1000000.0));
    if (g_on) return 0;
    if (!LoadDll(dir) || !g_in.Start(FILTER_IN) || !g_out.Start(FILTER_OUT)) {
        DWORD e = GetLastError();
        Stop();
        return e ? e : ERROR_GEN_FAILURE;
    }
    g_on = true;
    return 0;
}

}  // namespace limiter
