#pragma once

#include <cstddef>
#include <cstdint>

namespace gc {

/**
 * BlockHeader — embedded metadata for every heap allocation.
 *
 * Lives immediately before each user allocation.  The `next` pointer doubles
 * as a mark bit (LSB = 1 means the block is reachable during the current
 * collection cycle) using the "tagged pointer" trick: because every header is
 * at least sizeof(BlockHeader)-aligned, the two lowest bits of any valid
 * pointer are always zero and are free to borrow.
 *
 * `size` is measured in units of sizeof(BlockHeader), not in bytes.
 */
struct BlockHeader {
    std::size_t  size;  ///< block size in header-sized units (inclusive of this header)
    BlockHeader* next;  ///< next block in circular list; LSB used as GC mark bit
};

// ── Tagged-pointer helpers ────────────────────────────────────────────────────

/// Strip the mark bit and return a clean pointer.
[[nodiscard]] inline BlockHeader* untag(BlockHeader* p) noexcept {
    return reinterpret_cast<BlockHeader*>(
        reinterpret_cast<std::uintptr_t>(p) & ~std::uintptr_t{1u}
    );
}

/// Return true if the block's mark bit is set.
[[nodiscard]] inline bool is_marked(BlockHeader* p) noexcept {
    return (reinterpret_cast<std::uintptr_t>(p) & 1u) != 0;
}

/// Return p with its mark bit set.
[[nodiscard]] inline BlockHeader* set_mark(BlockHeader* p) noexcept {
    return reinterpret_cast<BlockHeader*>(
        reinterpret_cast<std::uintptr_t>(p) | std::uintptr_t{1u}
    );
}

/// Return p with its mark bit cleared.
[[nodiscard]] inline BlockHeader* clear_mark(BlockHeader* p) noexcept {
    return untag(p);
}

} // namespace gc
