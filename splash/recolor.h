// Changes the palette of a running Discord.
#pragma once
#include <windows.h>
#include <algorithm>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include "palette.h"

namespace recolor {
const DWORD access = PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION;

/** The launcher writes this next to Discord's program: the colors of the theme in each of `palettes`. */
const wchar_t fileName[] = L"p3r-colors.bin";

inline std::string readTables(const std::wstring &program) {
    std::ifstream file((program.substr(0, program.rfind(L'\\') + 1) + fileName).c_str(), std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

/** Discord reads its colors from one table in the data of its program whenever it draws. Returns whether that table now has `wanted`. */
inline bool apply(HANDLE process, const std::string &tables, int wanted) {
    const size_t size = tables.size() / paletteCount;
    if (size < 1024 || tables.size() % paletteCount) {
        return false;
    }
    const char *target = tables.data() + wanted * size;
    bool done = false;
    std::string memory;
    char *start = nullptr;
    auto replace = [&] {
        for (int index = 0; index < paletteCount; index++) {
            const char *table = tables.data() + index * size;
            auto found = std::search(memory.begin(), memory.end(), std::boyer_moore_horspool_searcher(table, table + size));
            SIZE_T written = 0;
            if (found != memory.end()) {
                done |= WriteProcessMemory(process, start + (found - memory.begin()), target, size, &written) && written == size;
                return;
            }
        }
    };
    MEMORY_BASIC_INFORMATION area;
    for (char *at = nullptr; VirtualQueryEx(process, at, &area, sizeof(area)); at = (char *)area.BaseAddress + area.RegionSize) {
        if (area.State != MEM_COMMIT || area.Type != MEM_IMAGE || !(area.Protect == PAGE_READWRITE || area.Protect == PAGE_WRITECOPY)) {
            continue;
        }
        // The table can lie across two areas.
        if (start + memory.size() != area.BaseAddress) {
            replace();
            memory.clear();
            start = (char *)area.BaseAddress;
        }
        size_t before = memory.size();
        SIZE_T read = 0;
        memory.resize(before + area.RegionSize);
        ReadProcessMemory(process, area.BaseAddress, &memory[before], area.RegionSize, &read);
        memory.resize(before + read);
    }
    replace();
    return done;
}
} // namespace recolor
