#include "Engine/Common/CoreMinimal.hpp"
#include "Engine/Runtime/Platform/ProcessMemory.hpp"

#if WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef PSAPI_VERSION
#define PSAPI_VERSION 2
#endif
#include <windows.h>
#include <psapi.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <mach/task_info.h>
#elif defined(__linux__) || ANDROID
#include <cstdio>
#include <cstring>
#endif

namespace NextRenderer
{
    FProcessMemoryStats QueryProcessMemoryStats()
    {
        FProcessMemoryStats stats{};

#if WIN32
        PROCESS_MEMORY_COUNTERS_EX pmc{};
        pmc.cb = sizeof(pmc);
        if (K32GetProcessMemoryInfo(GetCurrentProcess(),
                                    reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
                                    sizeof(pmc)))
        {
            stats.workingSetBytes = static_cast<uint64_t>(pmc.WorkingSetSize);
            stats.peakWorkingSetBytes = static_cast<uint64_t>(pmc.PeakWorkingSetSize);
            stats.privateBytes = static_cast<uint64_t>(pmc.PrivateUsage);
            stats.pagefileBytes = static_cast<uint64_t>(pmc.PagefileUsage);
            stats.valid = true;
        }
#elif defined(__APPLE__)
        task_vm_info_data_t vmInfo{};
        mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
        if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&vmInfo), &count) == KERN_SUCCESS)
        {
            stats.workingSetBytes = static_cast<uint64_t>(vmInfo.resident_size);
            stats.peakWorkingSetBytes = static_cast<uint64_t>(vmInfo.resident_size_peak);
            stats.privateBytes = static_cast<uint64_t>(vmInfo.phys_footprint);
            stats.pagefileBytes = static_cast<uint64_t>(vmInfo.virtual_size);
            stats.valid = true;
        }
#elif defined(__linux__) || ANDROID
        if (std::FILE* file = std::fopen("/proc/self/status", "r"))
        {
            char line[256]{};
            uint64_t vmRssKb = 0;
            uint64_t vmHwmKb = 0;
            uint64_t rssAnonKb = 0;
            uint64_t vmDataKb = 0;
            uint64_t vmSizeKb = 0;
            while (std::fgets(line, sizeof(line), file) != nullptr)
            {
                unsigned long long valueKb = 0;
                if (std::sscanf(line, "VmRSS: %llu kB", &valueKb) == 1)
                {
                    vmRssKb = valueKb;
                }
                else if (std::sscanf(line, "VmHWM: %llu kB", &valueKb) == 1)
                {
                    vmHwmKb = valueKb;
                }
                else if (std::sscanf(line, "RssAnon: %llu kB", &valueKb) == 1)
                {
                    rssAnonKb = valueKb;
                }
                else if (std::sscanf(line, "VmData: %llu kB", &valueKb) == 1)
                {
                    vmDataKb = valueKb;
                }
                else if (std::sscanf(line, "VmSize: %llu kB", &valueKb) == 1)
                {
                    vmSizeKb = valueKb;
                }
            }
            std::fclose(file);

            stats.workingSetBytes = vmRssKb * 1024ull;
            stats.peakWorkingSetBytes = vmHwmKb * 1024ull;
            stats.privateBytes = (rssAnonKb > 0 ? rssAnonKb : vmDataKb) * 1024ull;
            stats.pagefileBytes = vmSizeKb * 1024ull;
            stats.valid = (vmRssKb > 0 || stats.privateBytes > 0);
        }
#endif

        return stats;
    }
}
