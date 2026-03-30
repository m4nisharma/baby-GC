#include "gc/collector.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Linker-provided symbols (POSIX / ELF): not variables, but their *addresses*
// mark the boundaries between ELF segments.
extern char etext;  // address = first byte of the initialized-data segment
extern char end;    // address = first byte of the heap (end of BSS)

namespace gc {

// ── Constructor ───────────────────────────────────────────────────────────────

Collector::Collector(Allocator& alloc) noexcept : alloc_(alloc) {}

// ── Initialization ────────────────────────────────────────────────────────────

/**
 * Parse /proc/self/stat to find the absolute bottom (highest address) of the
 * main thread's stack.
 *
 * Field 28 of /proc/self/stat is `startstack` — the virtual address at which
 * the stack was placed by the kernel.  The kernel randomises this base address
 * (ASLR), so we cannot hard-code it.
 *
 * We read the entire file into a buffer and tokenise it manually to avoid the
 * `%*l` scanf suppression warnings that GCC emits when mixing assignment-
 * suppression (`*`) with length modifiers (`l`, `ll`) in format strings.
 *
 * This is exactly the technique used by the Boehm-Demers-Weiser GC.
 */
void Collector::find_stack_bottom() {
    // Strategy: parse /proc/self/maps for the "[stack]" region.
    // Each line has the form:
    //   <start_hex>-<end_hex> <perms> <offset> <dev> <inode> [pathname]
    //
    // The stack grows downward on x86-64, so `end_hex` is the bottom
    // (highest virtual address).
    //
    // This is more robust than /proc/self/stat field 28 because:
    //   - stat's field ordering has changed across kernel versions.
    //   - Container runtimes sometimes zero out stat fields.

    FILE* fp = std::fopen("/proc/self/maps", "r");
    assert(fp != nullptr && "Cannot open /proc/self/maps");

    char line[256];
    while (std::fgets(line, sizeof(line), fp) != nullptr) {
        if (std::strstr(line, "[stack]") == nullptr)
            continue;

        char* dash = std::strchr(line, '-');
        if (dash == nullptr) continue;

        const std::uintptr_t end_addr =
            static_cast<std::uintptr_t>(std::strtoul(dash + 1, nullptr, 16));

        if (end_addr != 0) {
            stack_bottom_ = end_addr;
            std::fclose(fp);
            return;
        }
    }

    std::fclose(fp);
    assert(stack_bottom_ != 0 && "Could not locate [stack] in /proc/self/maps");
}

void Collector::init() {
    if (initialized_) return;
    find_stack_bottom();
    initialized_ = true;
}

// ── Mark phase ────────────────────────────────────────────────────────────────

/**
 * Scan every word in the half-open range [start, end) and, for each word
 * whose value falls within a live block's payload, set that block's mark bit.
 *
 * Both pointers must be word-aligned (the allocator guarantees this for heap
 * allocations; ELF segment boundaries on x86-64 are also word-aligned).
 */
void Collector::scan_region(std::uintptr_t* start, std::uintptr_t* end) noexcept {
    BlockHeader* const used = alloc_.used_list();
    if (used == nullptr) return;

    for (auto* sp = start; sp < end; ++sp) {
        const std::uintptr_t candidate = *sp;

        // Walk the entire used list and check if `candidate` points into any block.
        BlockHeader* bp = used;
        do {
            const auto payload_begin =
                reinterpret_cast<std::uintptr_t>(bp + 1);
            const auto payload_end =
                reinterpret_cast<std::uintptr_t>(bp + 1 + bp->size);

            if (candidate >= payload_begin && candidate < payload_end) {
                bp->next = set_mark(bp->next);
                break;
            }
        } while ((bp = untag(bp->next)) != used);
    }
}

/**
 * Trace references *inside* already-marked heap blocks.
 *
 * Without this pass, an object reachable only through another heap-allocated
 * pointer (e.g. a linked-list node pointed to by another node) would be
 * incorrectly freed.
 */
void Collector::scan_heap() noexcept {
    BlockHeader* const used = alloc_.used_list();
    if (used == nullptr) return;

    for (BlockHeader* bp = untag(used->next); bp != used; bp = untag(bp->next)) {
        // Only trace blocks that are already marked.
        if (!is_marked(bp->next))
            continue;

        auto* payload_start = reinterpret_cast<std::uintptr_t*>(bp + 1);
        auto* payload_end   = reinterpret_cast<std::uintptr_t*>(bp + 1 + bp->size);

        for (auto* vp = payload_start; vp < payload_end; ++vp) {
            const std::uintptr_t candidate = *vp;

            BlockHeader* up = untag(used->next);
            do {
                if (up == bp) continue;     // skip self-references

                const auto blk_begin =
                    reinterpret_cast<std::uintptr_t>(up + 1);
                const auto blk_end =
                    reinterpret_cast<std::uintptr_t>(up + 1 + up->size);

                if (candidate >= blk_begin && candidate < blk_end) {
                    up->next = set_mark(up->next);
                    break;
                }
            } while ((up = untag(up->next)) != used);
        }
    }
}

// ── Sweep phase ───────────────────────────────────────────────────────────────

/**
 * Walk the used list.
 *   • Unmarked block → remove from used list, add to free list.
 *   • Marked block   → clear mark bit and keep.
 *
 * The loop is careful to preserve the mark bit of `prevp->next` when
 * relinking after a removal, so that the mark of `prevp` itself is not lost
 * mid-sweep.
 */
void Collector::sweep() noexcept {
    BlockHeader*& usedp = alloc_.used_list_ref();
    if (usedp == nullptr) return;

    BlockHeader* prevp = usedp;
    BlockHeader* p     = untag(usedp->next);

    for (;;) {
        if (!is_marked(p->next)) {
            // ── Unreachable: free this block ──────────────────────────────
            BlockHeader* to_free = p;
            p = untag(p->next);
            alloc_.add_to_free_list(to_free);

            if (usedp == to_free) {
                // The used list just became empty.
                usedp = nullptr;
                break;
            }

            // Relink prevp → p, preserving prevp's own mark bit.
            const std::uintptr_t prevp_mark =
                reinterpret_cast<std::uintptr_t>(prevp->next) & std::uintptr_t{1u};
            prevp->next = reinterpret_cast<BlockHeader*>(
                reinterpret_cast<std::uintptr_t>(p) | prevp_mark
            );
            // Do NOT advance prevp here — p might also be unmarked.
        } else {
            // ── Reachable: clear mark and keep ────────────────────────────
            p->next = clear_mark(p->next);

            if (p == usedp) break;   // completed a full lap of the list

            prevp = p;
            p     = untag(p->next);
        }
    }
}

// ── Public entry point ────────────────────────────────────────────────────────

void Collector::collect() {
    if (!initialized_) return;
    if (alloc_.used_list() == nullptr) return;

    // 1. Mark from global / static variables (initialized data + BSS).
    scan_region(
        reinterpret_cast<std::uintptr_t*>(&etext),
        reinterpret_cast<std::uintptr_t*>(&end)
    );

    // 2. Mark from the call stack.
    //    __builtin_frame_address(0) gives us the current frame pointer, which
    //    is the topmost (lowest-address) word we need to scan.
    //    stack_bottom_ (from /proc/self/stat) is the highest address.
    void* const frame_ptr = __builtin_frame_address(0);
    scan_region(
        reinterpret_cast<std::uintptr_t*>(frame_ptr),
        reinterpret_cast<std::uintptr_t*>(stack_bottom_)
    );

    // 3. Trace pointer-chains through already-marked heap blocks.
    scan_heap();

    // 4. Free everything that wasn't marked.
    sweep();
}

} // namespace gc
