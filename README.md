# gc — Conservative Mark-and-Sweep Garbage Collector in Modern C++

A clean-room C++17 port of Matthew Plant's educational garbage collector,
modernised with `mmap`, proper encapsulation, and 64-bit support.

---

## Directory Layout

```
gc_project/
├── CMakeLists.txt
├── README.md
├── include/
│   └── gc/
│       ├── block_header.hpp   ← Core struct + tagged-pointer helpers
│       ├── allocator.hpp      ← Allocator class declaration
│       ├── collector.hpp      ← Collector class declaration
│       └── gc.hpp             ← Public API (the only header users need)
├── src/
│   ├── allocator.cpp          ← First-fit allocator over mmap'd memory
│   ├── collector.cpp          ← Mark-and-sweep implementation
│   └── gc.cpp                 ← Module-local singletons + public API glue
└── examples/
    └── demo.cpp               ← Usage examples (scalars, lists, globals)
```

---

## How It Works

### Memory layout

Every allocation begins with a hidden `BlockHeader`:

```
┌─────────────────────────────────────────────────────────────┐
│ BlockHeader { size, next* }  │   user payload …             │
└─────────────────────────────────────────────────────────────┘
  ↑ returned to the GC lists    ↑ pointer returned to the caller
```

`size` is in units of `sizeof(BlockHeader)` (not bytes).  
`next` points to the next block in whichever circular list the block lives in,
with the **LSB borrowed as the GC mark bit** (tagged-pointer trick).

### Two circular linked lists

| List     | Contains                           | Modified by           |
|----------|------------------------------------|-----------------------|
| free     | blocks available to allocate from  | `allocate`, `sweep`   |
| used     | live / potentially-live allocations| `allocate`, `sweep`   |

### Collection cycle (`gc::collect`)

```
1. scan_region(&etext, &end)        — initialized data + BSS (globals/statics)
2. scan_region(frame_ptr, stack_bottom) — call stack (locals)
3. scan_heap()                      — trace heap-to-heap pointers
4. sweep()                          — free unmarked, clear marks on survivors
```

### Key improvements over the original article

| Original (C, 32-bit)        | This port (C++17, 64-bit)                          |
|-----------------------------|----------------------------------------------------|
| `sbrk(2)` (deprecated)      | `mmap(MAP_ANONYMOUS)` — portable, page-aligned     |
| Global C variables          | `Allocator` and `Collector` classes (RAII)         |
| 32-bit-only inline asm      | `__builtin_frame_address(0)` — GCC/Clang built-in  |
| `/proc/self/stat` field 28  | `/proc/self/maps [stack]` — container-safe         |
| No const-correctness        | `[[nodiscard]]`, `noexcept`, `const` throughout    |
| `NULL`, C-style casts       | `nullptr`, `reinterpret_cast`, `static_cast`       |
| Single translation unit     | Proper header/source split with `namespace gc`     |
| No coalesce on free         | Adjacent free blocks coalesced to prevent fragmentation |

---

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/bin/demo
```

### With AddressSanitizer

```bash
cmake -S . -B build-asan -DSANITIZE=ON
cmake --build build-asan
./build-asan/bin/demo
```

---

## Caveats (inherited from the conservative approach)

1. **Conservative, not precise** — any integer on the stack that *looks* like a
   heap address keeps its target alive.  Objects may be retained longer than
   necessary.

2. **Linux only** — reads `/proc/self/stat` for stack bounds and depends on
   ELF linker symbols (`etext`, `end`).

3. **Single-threaded** — the allocator and collector are not thread-safe.
   `mmap` itself is thread-safe, but the linked-list manipulation is not.

4. **Explicit collection** — call `gc::collect()` manually or wrap it in a
   periodic timer / allocation-count threshold.

5. **No mixing with system malloc** — only memory obtained through `gc::malloc`
   is tracked.  Pointers to `new`/`malloc` memory will not be collected.
