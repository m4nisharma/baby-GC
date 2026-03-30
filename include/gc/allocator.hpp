#pragma once

#include "block_header.hpp"
#include <cstddef>

namespace gc {

/**
 * Allocator — manages two circular linked lists of BlockHeaders:
 *
 *   free list  — blocks available for allocation
 *   used list  — blocks currently handed to the caller
 *
 * Memory is obtained from the OS in page-aligned chunks via mmap(2).
 * Adjacent free blocks are coalesced on return to prevent fragmentation.
 *
 * Block sizes are always expressed in units of sizeof(BlockHeader).
 */
class Allocator {
public:
    Allocator();

    // Non-copyable, non-movable (owns OS memory mappings)
    Allocator(const Allocator&)            = delete;
    Allocator& operator=(const Allocator&) = delete;

    /**
     * Allocate at least `bytes` of zeroed memory.
     * Returns nullptr on failure.
     */
    [[nodiscard]] void* allocate(std::size_t bytes);

    /**
     * Return a block to the free list and coalesce neighbours.
     * Called by the collector's sweep phase.
     */
    void add_to_free_list(BlockHeader* bp) noexcept;

    // ── Accessors used by the collector ──────────────────────────────────────

    [[nodiscard]] BlockHeader*  used_list()     const noexcept { return usedp_; }
    [[nodiscard]] BlockHeader*& used_list_ref()       noexcept { return usedp_; }

private:
    /// Sentinel zero-sized block that anchors the free list.
    BlockHeader  base_{};
    /// Roving pointer into the free list (first-fit optimisation).
    BlockHeader* freep_{&base_};
    /// Head of the used (live-allocation) list.
    BlockHeader* usedp_{nullptr};

    /// Minimum allocation from the OS (one 4 KiB page worth of headers).
    static constexpr std::size_t PAGE_SIZE       = 4096u;
    static constexpr std::size_t MIN_ALLOC_UNITS = PAGE_SIZE / sizeof(BlockHeader);

    /**
     * Ask the OS for at least `num_units` header-sized units via mmap.
     * Adds the new region to the free list and returns the updated freep_.
     */
    BlockHeader* request_from_os(std::size_t num_units);
};

} // namespace gc
