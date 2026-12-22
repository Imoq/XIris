// The game's DLL loaded and let go of by Windows itself, as often as a test wants: the PlayOnline viewer does so when the game is
// started from it again. Given a saved client (its code unpacked), written out as FFXiMain.dll in a folder of its own.
#pragma once
#include <windows.h>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

struct GameCopy {
    std::wstring folder, file;
    explicit GameCopy(std::vector<char> raw) {
        // The addresses in the game's own code are moved by its packer, from a table in front of the one Windows is told of.
        // The code here is unpacked, so Windows is told of both.
        const auto nt = reinterpret_cast<IMAGE_NT_HEADERS32 *>(raw.data() + reinterpret_cast<const IMAGE_DOS_HEADER *>(raw.data())->e_lfanew);
        auto &table = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
        const auto section = IMAGE_FIRST_SECTION(nt);
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i)
            if (!memcmp(section[i].Name, ".reloc", 7)) {
                table.Size += table.VirtualAddress - section[i].VirtualAddress;
                table.VirtualAddress = section[i].VirtualAddress;
            }
        wchar_t temp[MAX_PATH], name[40];
        GetTempPathW(MAX_PATH, temp);
        swprintf_s(name, L"xiris-test-%lu", GetCurrentProcessId());
        folder = std::wstring(temp) + name;
        file = folder + L"\\FFXiMain.dll";
        CreateDirectoryW(folder.c_str(), nullptr);
        std::ofstream(file.c_str(), std::ios::binary).write(raw.data(), std::streamsize(raw.size()));
    }
    GameCopy(const GameCopy &) = delete;
    ~GameCopy() { DeleteFileW(file.c_str()); RemoveDirectoryW(folder.c_str()); }
    HMODULE load() const { return LoadLibraryExW(file.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES); }
};
