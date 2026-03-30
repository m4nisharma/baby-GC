#pragma once

#include "allocator.hpp"
#include <cstdint>

namespace gc {

/**
 * Collector — stop-the-world mark-and-sweep garbage collector.
 *
 * Algorithm overview
 * ──────────────────
 *   1. MARK  — Walk three memory regions looking for values that fall inside
 *              any live allocation's payload range and tag those blocks:
 *                a. Initialized-data + BSS segments  (global / static vars)
 *                b. The call stack                   (local vars, spilled regs)
 *                c. The heap itself                  (pointer-chasing)
 *
 *   2. SWEEP — Walk the used list; blocks whose mark bit is clear are
 *              unreachable and are returned to the free list.
 *
 * Limitations (inherited from the conservative approach)
 * ──────────────────────────────────────────────────────
 *   • Conservative: any word that *looks* like a heap pointer keeps its
 *     target alive, so some garbage may be retained.
 *   • Not concurrent: collection pauses all application threads.
 *   • Linux x86-64 only (uses /proc/self/maps for stack_bottom and
 *     GCC/Clang built-ins for the frame pointer).
 */
class Collector {
public:
    explicit Collector(Allocator& alloc) noexcept;

    /**
     * Read /proc/self/stat to find the absolute bottom of the main stack.
     * Must be called once before collect().
     */
    void init();

    /**
     * Perform one full mark-and-sweep cycle.
     * No-op if init() has not been called or the used list is empty.
     */
    void collect();

private:
    Allocator&     alloc_;
    std::uintptr_t stack_bottom_{0};
    bool           initialized_{false};

    /**
     * Scan every word in [start, end) and mark any used block whose
     * payload range contains that word's value.
     */
    void scan_region(std::uintptr_t* start, std::uintptr_t* end) noexcept;

    /**
     * Trace references inside already-marked heap blocks so that
     * pointer-chasing through heap-allocated structures works correctly.
     */
    void scan_heap() noexcept;

    /**
     * Walk the used list, free unmarked blocks, and clear mark bits on
     * survivors.
     */
    void sweep() noexcept;

    void find_stack_bottom();
};

} // namespace gc
