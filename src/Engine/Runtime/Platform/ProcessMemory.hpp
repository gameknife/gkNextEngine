#pragma once

#include <cstdint>

namespace NextRenderer
{
    struct FProcessMemoryStats
    {
        uint64_t workingSetBytes = 0;      // Physical resident memory (RSS / Working Set)
        uint64_t peakWorkingSetBytes = 0;  // Peak physical resident memory
        uint64_t privateBytes = 0;         // Private committed bytes (best indicator for leaks)
        uint64_t pagefileBytes = 0;        // Total commit charge (Windows) / VmSize fallback
        bool valid = false;
    };

    FProcessMemoryStats QueryProcessMemoryStats();
}
