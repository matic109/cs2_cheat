// Built by Olivia — https://discord.gg/TuYdwURgMH
#pragma once
#include "Common.h"
#include <cwchar>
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
inline bool processCommandLine(HANDLE process, std::wstring& result) {
    result.clear();
    using Query = LONG(NTAPI*)(HANDLE,ULONG,void*,ULONG,ULONG*);
    const auto address = GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"NtQueryInformationProcess");
    Query query{};
    static_assert(sizeof(query) == sizeof(address),"Windows function-pointer width changed.");
    std::memcpy(&query,&address,sizeof(query));
    if (!query) return false;
    constexpr ULONG CommandLineInformation = 60;
    struct CommandLine { USHORT length, capacity; PWSTR text; };
    ULONG required{};
    query(process,CommandLineInformation,nullptr,0,&required);
    if (required < sizeof(CommandLine) || required > 131072) return false;
    std::vector<std::uint8_t> data(required);
    if (query(process,CommandLineInformation,data.data(),required,&required) < 0) return false;
    CommandLine line{};
    std::memcpy(&line,data.data(),sizeof(line));
    const auto first = reinterpret_cast<std::uintptr_t>(data.data());
    const auto text = reinterpret_cast<std::uintptr_t>(line.text);
    if (!line.length || line.length%sizeof(wchar_t) || line.length > line.capacity ||
        text < first+sizeof(line) || text > first+data.size() || line.length > first+data.size()-text) return false;
    result.assign(line.text,line.length/sizeof(wchar_t));
    return true;
}
inline bool hasLaunchOption(const std::wstring& commandLine, const wchar_t* option) {
    std::wstring token;
    bool quoted = false, executable = true;
    for (std::size_t i = 0; i <= commandLine.size(); ++i) {
        const wchar_t c = i < commandLine.size() ? commandLine[i] : L'\0';
        if (c == L'"') { quoted = !quoted; continue; }
        if (!c || (!quoted && (c == L' ' || c == L'\t'))) {
            if (!token.empty()) {
                if (!executable && _wcsicmp(token.c_str(),option) == 0) return true;
                executable = false; token.clear();
            }
        } else token.push_back(c);
    }
    return false;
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
    error.clear();
    if (dll.empty() || dll.size() >= 32768 || dll.find(L'\0') != std::wstring::npos) {
        error = L"The DLL path is empty or invalid."; return false;
    }
    const DWORD attributes = GetFileAttributesW(dll.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD code = GetLastError();
        error = L"The DLL file is unavailable: "+dll+L"\n"+errorText(code); return false;
    }
    if (attributes&FILE_ATTRIBUTE_DIRECTORY) { error = L"The DLL path names a folder, not a file."; return false; }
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
        error = waited == WAIT_TIMEOUT ?
            L"The DLL loader did not finish in 15 seconds. Its path allocation was retained; do not retry immediately." :
            L"Waiting for the DLL loader failed: "+errorText(GetLastError());
        return false;
    }
    DWORD result{};
    const bool haveResult = GetExitCodeThread(thread.value,&result) != FALSE;
    VirtualFreeEx(process.value,remotePath,0,MEM_RELEASE);
    // Thread exit codes truncate HMODULE on x64; verify the module instead of interpreting that value.
    if (!module(pid,L"CS2Internal.dll",&dll)) {
        std::array<wchar_t,16> code{};
        if (haveResult) std::swprintf(code.data(),code.size(),L"0x%08lX",static_cast<unsigned long>(result));
        error = L"Windows did not load CS2Internal.dll. Loader thread return: "+
            std::wstring(haveResult ? code.data() : L"unavailable")+L".\nDLL: "+dll;
        return false;
    }
    return true;
}
}
