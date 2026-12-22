#pragma once
#include <windows.h>
#include <shlobj.h>
#include <string>

namespace xi12::native {
// Use a fresh per-process directory under the current user's LocalAppData.
// No administrator needed. Never reuse an older directory if Windows recycles a PID.
inline std::wstring create_background_trace(const std::wstring &base) {
    FILETIME start{},exit_time{},kernel{},user{};
    if (base.empty() || !GetProcessTimes(GetCurrentProcess(),&start,&exit_time,&kernel,&user)) return {};
    const auto ticks=(static_cast<unsigned long long>(start.dwHighDateTime)<<32)|start.dwLowDateTime;
    const auto dir=base+L"\\XIris-Pilot-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(ticks);
    if (dir.size()+40>=MAX_PATH || !CreateDirectoryW(dir.c_str(),nullptr)) return {};
    return dir;
}
inline std::wstring user_background_trace() {
    wchar_t local[MAX_PATH]{};
    if(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,SHGFP_TYPE_CURRENT,local)!=S_OK) return {};
    return create_background_trace(local);
}
}
