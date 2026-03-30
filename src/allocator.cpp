#include "gc/allocator.hpp"

#include <sys/mman.h>   // mmap, MAP_ANONYMOUS, MAP_PRIVATE, MAP_FAILED
#include <cassert>
#include <cstring>      // memset

namespace gc {

// ── Constructor ───────────────────────────────────────────────────────────────

Allocator::Allocator() {
    base_.size = 0;
    base_.next = &base_;   // circular: sentinel points to itself
    freep_     = &base_;
    usedp_     = nullptr;
}

// ── Free list management ──────────────────────────────────────────────────────

/**
 * Insert `bp` into the free list at the correct position (sorted by address)
 * and coalesce with its neighbours if they are physically adjacent.
 *
 * The coalescing passes prevent fragmentation and keep the free list short.
 */
void Allocator::add_to_free_list(BlockHeader* bp) noexcept {
    BlockHeader* p = freep_;

    // Walk until we find the right slot: bp sits between p and p->next.
    // The second condition handles the wrap-around case where p->next < p
    // (i.e. p is the highest-addressed free block).
    for (;; p = p->next) {
        if (p >= p->next) {
            // We've wrapped around the end of the list.
            if (bp > p || bp < p->next) break;
        } else {
            if (bp > p && bp < p->next) break;
        }
    }

    // Try to coalesce bp with p->next (the block above bp).
    if (bp + bp->size == p->next) {
        bp->size += p->next->size;
        bp->next  = p->next->next;
    } else {
        bp->next = p->next;
    }

    // Try to coalesce p (the block below bp) with bp.
    if (p + p->size == bp) {
        p->size += bp->size;
        p->next  = bp->next;
    } else {
        p->next = bp;
    }

    freep_ = p;
}

// ── OS memory acquisition ─────────────────────────────────────────────────────

/**
 * Ask the OS for a new region of at least `num_units` header-sized units.
 *
 * We use mmap(MAP_ANONYMOUS) rather than the legacy sbrk(2) because:
 *   • sbrk is deprecated on modern Linux and unavailable on some targets.
 *   • mmap gives us page-aligned memory for free.
 *   • Multiple independent mmap regions work correctly with our
 *     scan_heap() approach (we never scan the heap contiguously).
 */
BlockHeader* Allocator::request_from_os(std::size_t num_units) {
    if (num_units < MIN_ALLOC_UNITS)
        num_units = MIN_ALLOC_UNITS;

    const std::size_t bytes = num_units * sizeof(BlockHeader);

    void* ptr = mmap(
        nullptr,                        // let the kernel choose the address
        bytes,
        PROT_READ | PROT_WRITE,
        MAP_PRIVATE | MAP_ANONYMOUS,
        -1, 0
    );

    if (ptr == MAP_FAILED)
        return nullptr;

    // mmap guarantees zero-initialised memory on Linux, but be explicit.
    std::memset(ptr, 0, bytes);

    auto* up = static_cast<BlockHeader*>(ptr);
    up->size  = num_units;
    up->next  = nullptr;
    add_to_free_list(up);
    return freep_;
}

// ── allocate ──────────────────────────────────────────────────────────────────

/**
 * First-fit allocation: walk the free list and return the first block that
 * is large enough.  If no block exists, request more memory from the OS.
 *
 * `num_units` accounts for the header itself (+1) so the user payload is
 * at least `bytes` bytes.
 */
void* Allocator::allocate(std::size_t bytes) {
    // Convert bytes → header units (rounding up), then add 1 for the header.
    const std::size_t num_units =
        (bytes + sizeof(BlockHeader) - 1u) / sizeof(BlockHeader) + 1u;

    BlockHeader* prevp = freep_;
    BlockHeader* p     = prevp->next;

    for (;;) {
        if (p->size >= num_units) {
            if (p->size == num_units) {
                // Exact fit — unlink p completely.
                prevp->next = p->next;
            } else {
                // Carve num_units off the tail of p.
                p->size -= num_units;
                p        += p->size;        // advance to the carved-off piece
                p->size   = num_units;
            }

            freep_ = prevp;

            // Insert p at the front of the used list (circular).
            if (usedp_ == nullptr) {
                usedp_  = p;
                p->next = p;                // points to itself
            } else {
                p->next      = usedp_->next;
                usedp_->next = p;
                usedp_       = p;
            }

            // Return a pointer to the payload, skipping past the header.
            return static_cast<void*>(p + 1);
        }

        if (p == freep_) {
            // We've lapped the free list without finding a fit.
            p = request_from_os(num_units);
            if (p == nullptr)
                return nullptr;             // OOM
        }

        prevp = p;
        p     = p->next;
    }
}

} // namespace gc
