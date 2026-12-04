// Built by Olivia — https://discord.gg/TuYdwURgMH
#pragma once
#include "Common.h"
#include <tlhelp32.h>

namespace cs2::loader {
struct Handle {
    HANDLE value{};
    explicit Handle(HANDLE value = nullptr) : value(value) {}
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    explicit operator bool() const { return value && value != INVALID_HANDLE_VALUE; }
};
inline std::wstring errorText(DWORD code) {
    wchar_t* text{};
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER|FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,code,0,reinterpret_cast<wchar_t*>(&text),0,nullptr);
    const std::wstring result = text ? text : L"Unknown Windows error.";
    if (text) LocalFree(text);
    return result;
}
inline std::uintptr_t module(DWORD pid, const wchar_t* basename, const std::wstring* exactPath = nullptr) {
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid));
    if (!snapshot) return 0;
    MODULEENTRY32W entry{}; entry.dwSize = sizeof(entry);
    if (!Module32FirstW(snapshot.value,&entry)) return 0;
    do {
        if (_wcsicmp(entry.szModule,basename) == 0 && (!exactPath || _wcsicmp(entry.szExePath,exactPath->c_str()) == 0))
            return reinterpret_cast<std::uintptr_t>(entry.modBaseAddr);
    } while (Module32NextW(snapshot.value,&entry));
    return 0;
}
inline std::wstring eventName(const wchar_t* kind, DWORD pid) {
    return L"Local\\CS2Internal.Olivia."+std::wstring(kind)+L"."+std::to_wstring(pid);
}
inline bool load(DWORD pid, const std::wstring& dll, std::wstring& error) {
    Handle process(OpenProcess(PROCESS_CREATE_THREAD|PROCESS_QUERY_INFORMATION|PROCESS_VM_OPERATION|
        PROCESS_VM_WRITE|PROCESS_VM_READ|SYNCHRONIZE,FALSE,pid));
    if (!process) { error = L"Opening the target failed: "+errorText(GetLastError()); return false; }
    BOOL wow{};
    if (!IsWow64Process(process.value,&wow) || wow) { error = L"The target must be a 64-bit process."; return false; }
    auto* function = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW"));
    MEMORY_BASIC_INFORMATION region{};
    if (!function || !VirtualQuery(function,&region,sizeof(region))) { error = L"LoadLibraryW could not be resolved."; return false; }
    std::array<wchar_t,32768> localPath{};
    GetModuleFileNameW(static_cast<HMODULE>(region.AllocationBase),localPath.data(),static_cast<DWORD>(localPath.size()));
    const std::wstring source = localPath.data();
    const auto slash = source.find_last_of(L"\\/");
    const std::wstring basename = source.substr(slash == std::wstring::npos ? 0 : slash+1);
    const auto remoteModule = module(pid,basename.c_str());
    if (!remoteModule) { error = L"The target's Windows loader module is unavailable."; return false; }
    const auto remoteLoad = remoteModule+reinterpret_cast<std::uintptr_t>(function)-reinterpret_cast<std::uintptr_t>(region.AllocationBase);
    const SIZE_T bytes = (dll.size()+1)*sizeof(wchar_t);
    void* remotePath = VirtualAllocEx(process.value,nullptr,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if (!remotePath) { error = L"DLL path allocation failed: "+errorText(GetLastError()); return false; }
    SIZE_T written{};
    if (!WriteProcessMemory(process.value,remotePath,dll.c_str(),bytes,&written) || written != bytes) {
        error = L"Writing the DLL path failed: "+errorText(GetLastError());
        VirtualFreeEx(process.value,remotePath,0,MEM_RELEASE); return false;
    }
    Handle thread(CreateRemoteThread(process.value,nullptr,0,reinterpret_cast<LPTHREAD_START_ROUTINE>(remoteLoad),remotePath,0,nullptr));
    if (!thread) {
        error = L"Starting the Windows DLL loader failed: "+errorText(GetLastError());
        VirtualFreeEx(process.value,remotePath,0,MEM_RELEASE); return false;
    }
    const DWORD waited = WaitForSingleObject(thread.value,15000);
    if (waited != WAIT_OBJECT_0) {
        // The thread may still dereference its argument. Leave this small allocation until process exit.
        error = L"The DLL loader did not finish in 15 seconds. Its path allocation was retained; do not retry immediately.";
        return false;
    }
    VirtualFreeEx(process.value,remotePath,0,MEM_RELEASE);
    // Thread exit codes truncate HMODULE on x64; verify the module instead of interpreting that value.
    if (!module(pid,L"CS2Internal.dll",&dll)) { error = L"Windows did not load CS2Internal.dll. Check internal.log and DLL dependencies."; return false; }
    return true;
}
}
