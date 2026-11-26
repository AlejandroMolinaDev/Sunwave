#include "helpers/AllocGuard.h"

#include <cstdlib>
#include <new>

#if defined(_MSC_VER)
 #include <malloc.h>
#endif

namespace sunwave::test
{

std::atomic<long>& AllocStats::count() noexcept
{
    static std::atomic<long> c { 0 };
    return c;
}

bool& AllocStats::countingOnThisThread() noexcept
{
    static thread_local bool counting = false;
    return counting;
}

namespace
{
    inline void noteAllocation() noexcept
    {
        if (AllocStats::countingOnThisThread())
            AllocStats::count().fetch_add (1, std::memory_order_relaxed);
    }

    void* allocOrThrow (std::size_t n)
    {
        noteAllocation();
        if (void* p = std::malloc (n == 0 ? 1 : n))
            return p;
        throw std::bad_alloc();
    }

    void* alignedAllocOrThrow (std::size_t n, std::size_t alignment)
    {
        noteAllocation();
        if (n == 0)
            n = 1;
#if defined(_MSC_VER)
        void* p = _aligned_malloc (n, alignment);
#else
        void* p = nullptr;
        if (posix_memalign (&p, alignment < sizeof (void*) ? sizeof (void*) : alignment, n) != 0)
            p = nullptr;
#endif
        if (p == nullptr)
            throw std::bad_alloc();
        return p;
    }

    void alignedFree (void* p) noexcept
    {
#if defined(_MSC_VER)
        _aligned_free (p);
#else
        std::free (p);
#endif
    }
} // namespace

} // namespace sunwave::test

// ---------------------------------------------------------------------------
// glibc: interpose malloc & friends (forward to the real implementation).
// ---------------------------------------------------------------------------
#if defined(__GLIBC__)
extern "C"
{
    void* __libc_malloc (std::size_t);
    void* __libc_calloc (std::size_t, std::size_t);
    void* __libc_realloc (void*, std::size_t);

    void* malloc (std::size_t n)
    {
        sunwave::test::noteAllocation();
        return __libc_malloc (n);
    }
    void* calloc (std::size_t a, std::size_t b)
    {
        sunwave::test::noteAllocation();
        return __libc_calloc (a, b);
    }
    void* realloc (void* p, std::size_t n)
    {
        sunwave::test::noteAllocation();
        return __libc_realloc (p, n);
    }
}
bool sunwave::test::AllocStats::mallocIsTracked() noexcept { return true; }
#else
bool sunwave::test::AllocStats::mallocIsTracked() noexcept { return false; }
#endif

// ---------------------------------------------------------------------------
// Global operator new / delete replacements.
// ---------------------------------------------------------------------------
using sunwave::test::allocOrThrow;
using sunwave::test::alignedAllocOrThrow;
using sunwave::test::alignedFree;

void* operator new (std::size_t n) { return allocOrThrow (n); }
void* operator new[] (std::size_t n) { return allocOrThrow (n); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept
{
    try { return allocOrThrow (n); } catch (...) { return nullptr; }
}
void* operator new[] (std::size_t n, const std::nothrow_t&) noexcept
{
    try { return allocOrThrow (n); } catch (...) { return nullptr; }
}
void* operator new (std::size_t n, std::align_val_t a) { return alignedAllocOrThrow (n, static_cast<std::size_t> (a)); }
void* operator new[] (std::size_t n, std::align_val_t a) { return alignedAllocOrThrow (n, static_cast<std::size_t> (a)); }

void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete (void* p, std::align_val_t) noexcept { alignedFree (p); }
void operator delete[] (void* p, std::align_val_t) noexcept { alignedFree (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept { alignedFree (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept { alignedFree (p); }
