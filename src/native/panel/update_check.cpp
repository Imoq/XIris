// update_check.hpp. No answer (offline, a firewall, GitHub away) leaves the panel as it was: only the log says so.
#include "update_check.hpp"
#include "panel_rows.hpp"
#include "xi.hpp"
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <winhttp.h>
#include <mutex>
#include <thread>

namespace xi12::panel {
namespace {
std::mutex mutex;
std::string newer_one;

// GitHub sends /releases/latest on to the newest release's page, .../releases/tag/v1.0.16: its last part is that tag.
std::string latest_tag() {
    std::string tag;
    HINTERNET s = WinHttpOpen(L"XIris", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET c = s ? WinHttpConnect(s, L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
    HINTERNET r = c ? WinHttpOpenRequest(c, L"HEAD", L"/KraturLabs/XIris/releases/latest", nullptr, WINHTTP_NO_REFERER,
                                         WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    if (r && WinHttpSetTimeouts(r, 5000, 5000, 5000, 5000) &&
        WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
        wchar_t url[512]{};
        DWORD size = sizeof url - sizeof *url;   // (room for its end)
        if (WinHttpQueryOption(r, WINHTTP_OPTION_URL, url, &size)) {
            const std::wstring u = url, mark = L"/releases/tag/";
            if (const size_t at = u.find(mark); at != std::wstring::npos)
                for (wchar_t ch : u.substr(at + mark.size())) tag += ch < 128 ? char(ch) : '?';
        }
    }
    for (HINTERNET h : { r, c, s })
        if (h) WinHttpCloseHandle(h);
    return tag;
}
}

std::string this_version() {
    static const std::string mine = xi12::dll_version();
    return mine;
}

// Work on a thread of its own. The 32-bit game can have no room left for one: it is then not done.
template<class F> static void on_thread(F &&work) {
    try { std::thread(std::forward<F>(work)).detach(); }
    catch (const std::exception &) { xi12::log("native: panel: no thread to be had"); }
}

void check_for_update() {
    static std::once_flag once;
    std::call_once(once, [] {
        // XIris VR's download (its program beside d3d8.dll) carries XIris's number, not its own: no note there.
        if (GetFileAttributesW((xi12::dll_dir() + L"\\xiris-vr-host.exe").c_str()) != INVALID_FILE_ATTRIBUTES) return;
        on_thread([] {
            const std::string tag = latest_tag(), mine = this_version();
            const bool is_newer = newer(tag, mine);
            xi12::log("native: panel: update check: %s (this is %s)", tag.empty() ? "no answer from GitHub" : (tag + (is_newer ? " is out" : " is the newest")).c_str(), mine.c_str());
            if (is_newer) {
                std::lock_guard<std::mutex> hold(mutex);
                newer_one = tag.substr(1);
            }
        });
    });
}

std::string newer_release() {
    std::lock_guard<std::mutex> hold(mutex);
    return newer_one;
}

// On a thread of its own: while Windows opens a page it hands out the calling thread's waiting messages. On the game's, in the
// middle of the panel, that drew the panel inside itself and crashed the game.
static void open_page(const wchar_t *url) {
    on_thread([url] {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        SHELLEXECUTEINFOW s{ sizeof s };
        s.fMask = SEE_MASK_NOASYNC, s.lpVerb = L"open", s.lpFile = url, s.nShow = SW_SHOWNORMAL;
        if (!ShellExecuteExW(&s)) xi12::log("native: panel: %ls could not be opened (error %lu)", url, GetLastError());
        if (SUCCEEDED(com)) CoUninitialize();
    });
}
void open_download() { open_page(L"https://github.com/KraturLabs/XIris/releases/latest"); }
}
