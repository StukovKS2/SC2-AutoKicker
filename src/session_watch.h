#pragma once
#include <windows.h>
#include <winhttp.h>
#include <atomic>
#include <string>
#include "session.h"

// Asks SC2's own local endpoint which screen is showing, on a background thread.
// The request goes to 127.0.0.1 only; nothing leaves this PC.
namespace sc2 {
class SessionWatch {
public:
    void Start() {
        stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (stop) worker = CreateThread(nullptr, 0, &SessionWatch::Run, this, 0, nullptr);
    }
    // Call before the DLL is freed.
    void Stop() {
        if (stop) SetEvent(stop);
        if (worker) { WaitForSingleObject(worker, INFINITE); CloseHandle(worker); worker = nullptr; }
        if (stop) { CloseHandle(stop); stop = nullptr; }
    }
    sc2ui::Phase Phase() const {
        return GetTickCount64() - tick.load() < 5000 ? phase.load() : sc2ui::Phase::Unknown;
    }
private:
    static DWORD WINAPI Run(void* self) { static_cast<SessionWatch*>(self)->Loop(); return 0; }
    static bool Ask(HINTERNET connection, std::string& body) {
        HINTERNET request = WinHttpOpenRequest(connection, L"GET", L"/ui", nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
        if (!request) return false;
        bool ok = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                  WinHttpReceiveResponse(request, nullptr);
        char buffer[2048];
        DWORD count = 0;
        while (ok && (ok = WinHttpReadData(request, buffer, sizeof(buffer), &count) != FALSE) && count) {
            body.append(buffer, count);
            if (body.size() > 65536) ok = false;
        }
        WinHttpCloseHandle(request);
        return ok;
    }
    void Loop() {
        HINTERNET session = WinHttpOpen(L"SC2AutoKicker", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (session) WinHttpSetTimeouts(session, 2000, 2000, 2000, 2000);
        HINTERNET connection = session ? WinHttpConnect(session, L"127.0.0.1", 6119, 0) : nullptr;
        auto candidate = sc2ui::Phase::Unknown;
        do {
            std::string body;
            const auto now = connection && Ask(connection, body) ? sc2ui::ClassifyScreens(body) : sc2ui::Phase::Unknown;
            if (now == candidate) { phase = now; tick = GetTickCount64(); }   // Two matching samples in a row.
            candidate = now;
        } while (WaitForSingleObject(stop, 250) == WAIT_TIMEOUT);
        if (connection) WinHttpCloseHandle(connection);
        if (session) WinHttpCloseHandle(session);
    }
    HANDLE worker = nullptr, stop = nullptr;
    std::atomic<sc2ui::Phase> phase{sc2ui::Phase::Unknown};
    std::atomic<ULONGLONG> tick{0};
};
}
