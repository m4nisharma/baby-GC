#include "gc/gc.hpp"

#include <cstdio>
#include <cstring>
#include <cstdint>

// ── Simple linked-list node allocated on the GC heap ─────────────────────────

struct Node {
    int   value;
    Node* next;
};

static Node* make_node(int value, Node* next = nullptr) {
    auto* n = static_cast<Node*>(gc::malloc(sizeof(Node)));
    if (n) {
        n->value = value;
        n->next  = next;
    }
    return n;
}

// ── Helper: print a list ──────────────────────────────────────────────────────

static void print_list(const Node* head, const char* label) {
    std::printf("%s: ", label);
    for (const Node* n = head; n != nullptr; n = n->next)
        std::printf("%d -> ", n->value);
    std::puts("null");
}

// ── Demo 1: simple scalars ────────────────────────────────────────────────────

static void demo_scalars() {
    std::puts("\n=== Demo 1: scalars ===");

    int* a = static_cast<int*>(gc::malloc(sizeof(int)));
    int* b = static_cast<int*>(gc::malloc(sizeof(int)));
    int* c = static_cast<int*>(gc::malloc(sizeof(int)));

    *a = 10; *b = 20; *c = 30;
    std::printf("Allocated: a=%d  b=%d  c=%d\n", *a, *b, *c);

    // Drop b — it is now unreachable.
    b = nullptr;

    gc::collect();
    std::puts("After collect (b dropped): a and c should still be live.");

    // a and c are still reachable via the stack so they must not be freed.
    std::printf("a=%d  c=%d  (still alive)\n", *a, *c);
}

// ── Demo 2: linked list (heap-to-heap pointers) ───────────────────────────────

static void demo_linked_list() {
    std::puts("\n=== Demo 2: linked list ===");

    // Build: head -> 1 -> 2 -> 3 -> null
    Node* head = make_node(1, make_node(2, make_node(3)));
    print_list(head, "before collect");

    // Drop the middle and tail by not holding references to them — the list
    // head still keeps the whole chain alive via heap-to-heap pointers.
    gc::collect();
    print_list(head, "after collect (head alive)");

    // Now drop the list entirely.
    head = nullptr;
    gc::collect();
    std::puts("after collect (head dropped) — all three nodes should be freed");
}

// ── Demo 3: large buffer ──────────────────────────────────────────────────────

static void demo_large_buffer() {
    std::puts("\n=== Demo 3: large buffer ===");

    constexpr std::size_t N = 1024u * 64u; // 64 KiB
    auto* buf = static_cast<char*>(gc::malloc(N));
    std::memset(buf, 0xAB, N);
    std::printf("Allocated %zu bytes, first byte = 0x%02X\n", N,
                static_cast<unsigned char>(buf[0]));

    buf = nullptr;
    gc::collect();
    std::puts("Buffer dropped and collected.");
}

// ── Demo 4: global pointer keeps object alive ─────────────────────────────────

static int* g_global_int = nullptr;  // lives in BSS — scanned by the collector

static void demo_global() {
    std::puts("\n=== Demo 4: global pointer ===");

    g_global_int  = static_cast<int*>(gc::malloc(sizeof(int)));
    *g_global_int = 42;

    // Collect while only a *global* (not a local) keeps the object alive.
    gc::collect();
    std::printf("g_global_int=%d (should still be 42)\n", *g_global_int);

    g_global_int = nullptr;
    gc::collect();
    std::puts("Global cleared and collected.");
}

// ── Entry point ───────────────────────────────────────────────────────────────

int main() {
    gc::init();

    demo_scalars();
    demo_linked_list();
    demo_large_buffer();
    demo_global();

    std::puts("\nAll demos complete.");
    return 0;
}
