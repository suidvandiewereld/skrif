#include "claude.h"
#include <windows.h>
#include <winhttp.h>

namespace skrif {

namespace {

std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

std::string antToken() {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE readEnd = nullptr, writeEnd = nullptr;
    if (!CreatePipe(&readEnd, &writeEnd, &sa, 0)) return {};
    SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = writeEnd;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION pi{};
    wchar_t command[] = L"cmd.exe /c ant auth print-credentials --access-token";
    std::string out;
    if (CreateProcessW(nullptr, command, nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(writeEnd);
        writeEnd = nullptr;
        char buf[512];
        DWORD got = 0;
        while (ReadFile(readEnd, buf, sizeof(buf), &got, nullptr) && got) out.append(buf, got);
        WaitForSingleObject(pi.hProcess, 15000);
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        if (code != 0) out.clear();
    }
    if (writeEnd) CloseHandle(writeEnd);
    CloseHandle(readEnd);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
    if (out.find_first_of(" \r\n\t{") != std::string::npos) out.clear();
    return out;
}

}

void ClaudeCall::cancel() {
    cancel_ = true;
    if (void* h = handle_.exchange(nullptr)) WinHttpCloseHandle(HINTERNET(h));
    if (thread_.joinable()) thread_.join();
    std::lock_guard<std::mutex> lock(m_);
    queue_.clear();
}

void ClaudeCall::run(ClaudeRequest request) {
    ClaudeCredential cred = claudeQuickCredential(request.keyFile);
    if (!cred.found()) {
        std::string token = antToken();
        if (!token.empty()) cred = ClaudeCredential{"Authorization", "Bearer " + token, "ant"};
    }
    if (!cred.found()) {
        push(ClaudeEvent{ClaudeEvent::Error, "No Claude sign-in was found. Run ant auth login in a terminal, or set ANTHROPIC_API_KEY, or put an API key on the first line of user\\claude.key."});
        return;
    }
    std::string body = claudeBody(request);
    HINTERNET session = WinHttpOpen(L"Skrif", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET connect = session ? WinHttpConnect(session, L"api.anthropic.com", INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
    HINTERNET req = connect ? WinHttpOpenRequest(connect, L"POST", L"/v1/messages", nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    auto fail = [&](const char* what) {
        if (!cancel_) push(ClaudeEvent{ClaudeEvent::Error, std::string(what) + " (" + std::to_string(GetLastError()) + "). Check the network connection and send again."});
    };
    if (!req) fail("Could not reach api.anthropic.com");
    else {
        handle_ = req;
        WinHttpSetTimeouts(req, 15000, 15000, 30000, 300000);
        std::wstring headers = L"content-type: application/json\r\nanthropic-version: 2026-10-21\r\nanthropic-beta: server-side-fallback-2026-07-01\r\n" + wide(cred.header) + L": " + wide(cred.value) + L"\r\n";
        bool ok = WinHttpSendRequest(req, headers.c_str(), DWORD(headers.size()), (LPVOID)body.data(), DWORD(body.size()), DWORD(body.size()), 0) && WinHttpReceiveResponse(req, nullptr);
        if (!ok) fail("The request to the Claude API failed");
        else {
            DWORD status = 0, size = sizeof(status);
            WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
            ClaudeStream stream;
            std::string raw;
            char buf[4096];
            DWORD got = 0;
            bool broken = false;
            while (!cancel_) {
                if (!WinHttpReadData(req, buf, sizeof(buf), &got)) {
                    broken = true;
                    break;
                }
                if (!got) break;
                if (status == 200) {
                    std::vector<ClaudeEvent> events;
                    stream.feed(buf, got, events);
                    for (ClaudeEvent& e : events) push(std::move(e));
                } else if (raw.size() < 65536) raw.append(buf, got);
            }
            if (status != 200) push(ClaudeEvent{ClaudeEvent::Error, claudeErrorText(int(status), raw)});
            else if (!stream.finished() && !cancel_) push(ClaudeEvent{ClaudeEvent::Error, broken ? "The connection to the Claude API dropped mid reply. Send again." : "The reply ended early. Send again."});
        }
    }
    if (void* h = handle_.exchange(nullptr)) WinHttpCloseHandle(HINTERNET(h));
    if (connect) WinHttpCloseHandle(connect);
    if (session) WinHttpCloseHandle(session);
}

}
