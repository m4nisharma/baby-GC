#include "gc/gc.hpp"
#include "gc/allocator.hpp"
#include "gc/collector.hpp"

/**
 * Module-local singletons.
 *
 * Defined inside an anonymous namespace so they have internal linkage and
 * cannot be accessed or ODR-violated by other translation units.
 *
 * Initialisation order: g_allocator is constructed first (no dependencies),
 * then g_collector is constructed with a reference to g_allocator.
 * Both are zero-initialised before their constructors run (they are
 * namespace-scope objects with static storage duration), so there are no
 * order-of-initialisation surprises within this TU.
 */
namespace {
    gc::Allocator g_allocator{};
    gc::Collector g_collector{g_allocator};
} // anonymous namespace

namespace gc {

void init() {
    g_collector.init();
}

void* malloc(std::size_t size) {
    return g_allocator.allocate(size);
}

void collect() {
    g_collector.collect();
}

} // namespace gc
