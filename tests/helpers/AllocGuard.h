#pragma once

// Counts heap allocations made by the current thread while a ScopedAllocCounter
// is alive. Global operator new/delete are replaced in AllocGuard.cpp; on glibc
// malloc/calloc/realloc are interposed too (JUCE's HeapBlock uses malloc).

#include <atomic>
#include <cstddef>

namespace sunwave::test
{

struct AllocStats
{
    static std::atomic<long>& count() noexcept;
    static bool& countingOnThisThread() noexcept;
    static bool mallocIsTracked() noexcept;
};

class ScopedAllocCounter
{
public:
    ScopedAllocCounter() noexcept
    {
        start = AllocStats::count().load();
        AllocStats::countingOnThisThread() = true;
    }
    ~ScopedAllocCounter() noexcept { AllocStats::countingOnThisThread() = false; }

    [[nodiscard]] long allocations() const noexcept { return AllocStats::count().load() - start; }

private:
    long start = 0;
};

} // namespace sunwave::test
