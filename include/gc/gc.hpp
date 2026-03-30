#pragma once

#include <cstddef>

/**
 * gc — minimal conservative mark-and-sweep garbage collector for C++
 *
 * Usage
 * ─────
 *   #include <gc/gc.hpp>
 *
 *   int main() {
 *       gc::init();                          // call once at program start
 *
 *       int* p = static_cast<int*>(gc::malloc(sizeof(int) * 64));
 *       // ... use p ...
 *       // p = nullptr; // drop the reference — block becomes unreachable
 *
 *       gc::collect();                       // free unreachable blocks
 *   }
 *
 * Rules
 * ─────
 *   • Always call gc::init() before gc::malloc() or gc::collect().
 *   • Do NOT mix gc::malloc() with system malloc()/new; the collector
 *     only tracks allocations made through gc::malloc().
 *   • Collection is explicitly triggered by gc::collect().  For automatic
 *     collection, call it on a timer or after N allocations.
 *   • The collector is conservative: a word anywhere in memory that
 *     *looks* like a heap pointer keeps its target alive.
 */
namespace gc {

/// Initialise the collector.  Must be called once before any other gc:: call.
void init();

/**
 * Allocate `size` bytes of garbage-collected memory.
 *
 * The returned pointer is valid until the next collection cycle in which
 * no reachable pointer refers to this block.  Returns nullptr on OOM.
 */
[[nodiscard]] void* malloc(std::size_t size);

/// Trigger a synchronous mark-and-sweep collection cycle.
void collect();

} // namespace gc
