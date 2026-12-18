# Virtual vector

> [!NOTE]
> `boost::container::virtual_vector` is not an official part of Boost.Container. It will be proposed for inclusion through a formal review process.

[![CI](https://github.com/joaquintides/virtual_vector/actions/workflows/ci.yml/badge.svg?branch=develop)](https://github.com/joaquintides/virtual_vector/actions/workflows/ci.yml)
[![BSL 1.0](https://img.shields.io/badge/license-BSL_1.0-blue.svg)](https://www.boost.org/users/license.html) <img alt="C++11 required" src="https://img.shields.io/badge/standard-C%2b%2b11-blue.svg"> <img alt="Header-only library" src="https://img.shields.io/badge/build-header--only-blue.svg">

`boost::container::virtual_vector` is a `std::vector`-like container
that grows its buffer dynamically without changing its base address or relocating existing elements.
To achieve this, `virtual_vector` relies on a so-called _virtual allocator_ that encapsulates
the underlying operating system's virtual memory facilities. For large numbers of elements, 
`virtual_vector` can grow significantly faster than `std::vector`, while greatly reducing the latency 
spikes associated with reallocation.

* [Introduction](#introduction)
* [Getting started](#getting-started)
  * [Try it in Compiler Explorer](#try-it-in-compiler-explorer)
* [Virtual memory 101](#virtual-memory-101)
* [Tutorial](#tutorial)
  * [Construction](#construction)
  * [Capacity operations](#capacity-operations)
  * [How to choose the maximum capacity](#how-to-choose-the-maximum-capacity)
  * [Debugging](#debugging)
    * [Visual Studio Natvis](#visual-studio-natvis)
    * [GDB Pretty-Printer](#gdb-pretty-printer) 
* [Benchmarks](#benchmarks)
* [Prior work](#prior-work)
* [Reference](#reference)
  * [Virtual allocator requirements](#virtual-allocator-requirements)
  * [`<boost/container/virtual_allocator.hpp>`](#boostcontainervirtual_allocatorhpp)
  * [Class template `boost::container::virtual_allocator`](#class-template-boostcontainervirtual_allocator)
    * [Synopsis](#synopsis)
    * [Description](#description)
    * [Members](#members)
  * [`<boost/container/virtual_vector.hpp>`](#boostcontainervirtual_vectorhpp)
  * [Class template `boost::container::virtual_vector`](#class-template-boostcontainervirtual_vector)
    * [Synopsis](#synopsis-1)
    * [Description](#description-1)
    * [Constructors, copy and assignment](#constructors-copy-and-assignment)
    * [Iterators](#iterators)
    * [Capacity](#capacity)
    * [Element access](#element-access)
    * [Data access](#data-access)
    * [Modifiers](#modifiers)
    * [Swap](#swap)
    * [Erasure](#erasure)
    * [Comparison](#comparison)
* [Bibliography](#bibliography)
 
## Introduction

Suppose we want to store a large incoming stream of data of unknown size, efficiently
and without wasting memory. The obvious solution, namely using a `std::vector` where
data is pushed back as it comes, has the penalty that dynamic growth incurs
relocation of existing elements as capacity is exhausted: this cost is amortized across
the entire operation, but induces very large latency spikes; moreover, references and
iterators to existing elements are not stable during population.

By contrast, this is what dynamic growth looks like with `boost::container::virtual_vector`:

```cpp
#include <boost/container/virtual_vector.hpp>
#include <iostream>
#include <random>

struct non_moveable
{
  non_moveable(int n): n_{n} {}
  non_moveable(non_moveable&&) = delete;
  int n_;
};

int main()
{
  std::default_random_engine                     rng{42};
  std::uniform_int_distribution<int>             uniform_dist{0, 99'999'999};
  boost::container::virtual_vector<non_moveable> v{10'000'000'000};

  // keep pushing elements till a zero turns out (one in 100 million chance)
  while(auto n = uniform_dist(rng)) v.emplace_back(n);
  std::cout << v.size() << "\n"; // prints 255715525 in this environment
}
```

In the example, we've made the elements non-moveable to demonstrate that growing the
container never requires relocating existing elements.
This line will immediately catch the attention of the observant reader:

```cpp
boost::container::virtual_vector<non_moveable> v{10'000'000'000};
```

Here, we're _not_ allocating memory space for 10 billion elements, which
would be hugely wasteful if not outright impossible on most machines, but merely
establishing an upper bound on the capacity of the `virtual_vector`. 
Under the hood, a contiguous region of _virtual address space_ large enough to hold 
10 billion elements (40 GB in this example) is reserved, but memory is committed 
incrementally as elements are inserted.

## Getting started

`boost::container::virtual_vector` uses the operating system's virtual memory facilities.
Supported platforms: Windows, Linux, macOS and Cygwin; more POSIX-compliant operating systems may be added in the future.

`boost::container::virtual_vector` depends on Boost. Consult the website [section](https://www.boost.org/doc/user-guide/getting-started.html) on how
to install the entire Boost project or only the exact dependencies of `boost::container::virtual_vector`
(`assert`, `config`, `container`, `core`, `intrusive`, `move`, `throw_exception`, `type_traits`).

This is a header-only library, so no additional build phase is needed. C++11 or later required.
The library has been verified to work with GCC 4.8, Clang 3.5 and Visual Studio 2022/MSVC 14.3 
(and later versions of those). You can check that your environment is correctly set up by
compiling and running [`example/quick_start.cpp`](example/quick_start.cpp).

### Try it in Compiler Explorer

You can play with `boost::container::virtual_vector` in Compiler Explorer by selecting
the latest Boost version available in the Libraries section and including the source code
via these URL-based `#include`s.

```cpp
#include <https://raw.githubusercontent.com/joaquintides/virtual_vector/develop/include/boost/container/virtual_allocator.hpp>
#include <https://raw.githubusercontent.com/joaquintides/virtual_vector/develop/include/boost/container/virtual_vector.hpp>
```

See this [running example](https://godbolt.org/z/haGEYs1qz).

## Virtual memory 101

The _address space_ of a modern operating system's user process, that is, 
the range of memory addresses the process can potentially refer to, is typically 
between 2 and 4 GiB for 32-bit processes, and can be several orders of magnitude 
larger for 64-bit processes, with 128 TiB being a common size on mainstream systems.
This address space is _virtual_, meaning that a particular
memory position as seen by the process is mapped by the OS/HW to a different position 
in the machine's actual RAM space. Virtual memory schemes work with memory chunks called _pages_, 
with typical sizes of 4 to 64 KiB. 
Virtual memory provides each process with its own address space, independently of
other processes and of the physical layout of RAM. In particular, contiguous regions
of virtual memory need not correspond to contiguous regions of physical memory,
which greatly reduces physical memory fragmentation.

To use dynamic memory, a process follows a multi-step protocol with the underlying OS:

* _Reserve_ a virtual address range:
the OS locates an unused region of the process's virtual address space.
No physical storage is allocated for the range.
* _Commit_ one or more pages within the address range: the pages become available for use
by the process. Physical memory is typically allocated and mapped on first access,
transparently to the process.
* _Decommit_ pages within the virtual address range when no longer needed: their contents
are discarded and the associated storage can be reclaimed, but the virtual address range
remains reserved.
* _Release_ the virtual address range, making it available for subsequent reservations.

In C and C++, `malloc` and `free` manage these mechanisms transparently to handle
the virtual memory needed by their in-process allocation algorithms.
But the underlying OS facilities (`VirtualAlloc` on Windows, `mmap` on POSIX systems) can be
accessed directly by the user's code.

See the [bibliography](#bibliography) for further reading on virtual memory.

## Tutorial

`boost::container::virtual_vector` behaves like a `std::vector` and has nearly the same
interface. The two most important differences are:

* On construction, `virtual_vector` accepts a _maximum capacity_ argument indicating the
maximum size the container could potentially attain. The container reserves a
contiguous virtual address range fit for the maximum capacity,
where the actual physical memory will be mapped
as needed; this reservation mechanism in itself does not allocate storage memory.
* When the capacity needs to grow, `virtual_vector` allocates more memory just as
`std::vector` does, but this gets mapped next to the preexisting buffer, so that
elements are not relocated in the process. More precisely, `virtual_vector::data()`
stays the same no matter what the `virtual_vector`'s capacity is (except, of course,
if the container is reassigned or swapped). Populating a `virtual_vector` with
`push_back` does not invalidate pointers, references or iterators to preexisting elements;
erasing from the tail does not invalidate pointers, references or iterators
to remaining elements, either.

### Construction

All the constructors of `virtual_vector` (except copy/move) require a first
argument that specifies the container's maximum capacity:

```cpp
  using virtual_vector = boost::container::virtual_vector<int>;

  // max capacity = 1M, capacity = 0, empty
  virtual_vector v0(1'000'000);        

  // max capacity = 1M, 1,000 zero-initialized ints
  virtual_vector v1(1'000'000, 1'000); 

  // max capacity = 1M, populated with content from data
  virtual_vector v2(1'000'000, data.begin(), data.end());

  // 2'000 elements go beyond the maximum capacity --> throws at construction
  virtual_vector v3(1'000, 2'000, 42); 

  // max capacity = 0 --> any attempt to insert an element will throw
  virtual_vector v4(0); 
```

`v4` deserves some commentary: a `virtual_vector` constructed with a maximum capacity
of zero has very little use, as it can't hold any element; on the other hand,
this particular construction call is guaranteed not to throw, which can be convenient
when we need a `virtual_vector` built as part of some data structure
before we know which maximum capacity to assign it:

```cpp
  virtual_vector v4(0); // doesn't throw

  //...

  v4 = virtual_vector(10'000'000); // now its maximum capacity is 10M
```

### Capacity operations

`virtual_vector` provides the usual member functions `max_size` (returning the assigned
maximum capacity), `capacity`, `resize`, `reserve` and `shrink_to_fit`. Compared with
`std::vector`, `virtual_vector` provides extra guarantees:

* `resize`, `reserve` and `shrink_to_fit` never relocate existing elements and
maintain the validity of pointers, references and iterators to surviving elements.
* `reserve` can be used to _reduce_ the capacity (`std::vector::reserve` only increases it). `reserve(0)`
on an empty `virtual_vector` effectively deallocates all its element storage without
releasing the virtual address reservation.
* `shrink_to_fit` is `noexcept` and reduces the capacity (if possible) without any extra allocation.
In fact, `v.shrink_to_fit()` is entirely equivalent to calling `v.reserve(v.size())`.

As the default virtual allocator works internally with whole virtual memory pages, the minimum
non-zero capacity of a `virtual_vector` may be higher than you might expect:

```cpp
boost::container::virtual_vector<int> v{10'000'000'000};
v.push_back(0);
std::cout << v.capacity() << "\n"; // 1024 elements (4 KiB) in this environment
```
Take this into account when dealing with `virtual_vector`s with very few elements
(a scenario for which this container is not optimized).

### How to choose the maximum capacity

A basic rule of thumb is: put the maximum capacity above, but not way above,
the limits that your program's logic or the underlying machine dictate.

Consider a machine with 128 TiB of 64-bit virtual address space (Windows and most Linux setups)
and 32 GiB of RAM: a `virtual_vector<int32_t>` with a maximum capacity of 9 billion elements
will reserve $\frac{1}{3,900}$ of the virtual space and would only hit its
maximum capacity at about the time it is taking the machine's entire physical memory for itself,
making the maximum capacity unlikely to be the limiting factor in practice.
This is perfectly reasonable if you're using a handful of such `virtual_vector`s, but
not if it is thousands of them (and impossible beyond ~3,900): in this case you may want 
to rely on a tighter estimation of an upper bound for your acceptable input size. In general,
`virtual_vector` may not be an appropriate choice when you have many of them in the same
program, where "many" means "their combined maximum capacity takes a significant
portion of the process's virtual address space".

In 32-bit mode, the situation is more complicated: with a virtual address space of around
2-4 GiB, it is typically this space that is at a premium rather than physical memory.
If we decide to dedicate 10 % of the available virtual address space to
a `virtual_vector<int32_t>`, that would yield a maximum capacity of 50-100 million elements.

### Debugging

#### Visual Studio Natvis

Add the [`boost_virtual_vector.natvis`](extra/boost_virtual_vector.natvis) visualizer to your project to allow
for user-friendly inspection of `boost::container::virtual_vector`s.

<p align="center"><img src="doc/img/natvis.png" alt="Natvis window" /></p>

#### GDB Pretty-Printer

`boost::container::virtual_vector` comes with a dedicated 
[pretty-printer](https://sourceware.org/gdb/current/onlinedocs/gdb.html/Pretty-Printing.html#Pretty-Printing)
for visual inspection when debugging with GDB:

```
(gdb) print v
$1 = boost::container::virtual_vector with {size = 5, capacity = 1024, max capacity = 10000} = {
  10, 11, 12, 13, 14}
(gdb) print v[3]
$2 = 13
```

Load the [`boost_virtual_vector_printers.py`](extra/boost_virtual_vector_printers.py) script before variable inspection:

```
(gdb) source <path-to-virtual_vector-repo>/extra/boost_virtual_vector_printers.py
```

## Benchmarks

Performance-wise, the most interesting operation is growing a `virtual_vector` from 0 to `n`
elements via `push_back`. We measure this scenario for `boost::container::virtual_vector<value_type>`
against `std::vector<value_type>` for `n` = 10K, 100K, 1M and 10M and two different `value_type`s:

* `int`,
* `big_object`, a 32-byte trivially copyable type with four `double`s.

Environments tested:

* GCC 14.2 (Ubuntu, x86-64, libstdc++),
* Clang 18.1 (Ubuntu, x86-64, libstdc++),
* Visual Studio 2026 (Windows, x64, Microsoft STL),
* Apple clang 21 (macOS, ARM64, libc++).

Setups:

* Cold growth: storage is evicted from memory between runs. This is the most realistic
  case, as vector population is usually done against cold memory.
* Cold growth, max latency: the longest time taken by a single `push_back` during cold growth.
* Warm growth: no memory cooling between runs.
* Cold reserve: `reserve(n)` is issued before population, and storage is evicted between runs.
* Warm reserve: `reserve(n)`, no memory cooling.

Timings include the calls to `reserve` when present and exclude container construction/destruction
everywhere. Results are given as the ratio of `virtual_vector` to `std::vector` execution times
(lower is better for `virtual_vector`). Times are medians over 41, 31, 21 and 11 runs for
increasing `n`; for max latency, instead of the median, the minimum of the per-run maxima is taken.
The benchmarks are executed on GitHub Actions runners, so absolute figures can vary
considerably between runs (relative ones less so, except at `n` = 10K) depending on
virtualization noise and the exact machines selected for a particular run: use the
following charts as an indication of general trends.

Source code in [`benchmark/benchmark_push_back.cpp`](benchmark/benchmark_push_back.cpp).
Full results in a [dedicated repo](https://github.com/joaquintides/virtual_vector_benchmarks).

**`value_type` = `int`**

<p>
<img src="https://raw.githubusercontent.com/joaquintides/virtual_vector_benchmarks/main/img/push_back_int/cold_growth.png" width="600" alt="cold growth, int">
<img src="https://raw.githubusercontent.com/joaquintides/virtual_vector_benchmarks/main/img/push_back_int/cold_growth_max_latency.png" width="600" alt="cold growth, max latency, int">
<img src="https://raw.githubusercontent.com/joaquintides/virtual_vector_benchmarks/main/img/push_back_int/warm_growth.png" width="600" alt="warm growth, int">
<img src="https://raw.githubusercontent.com/joaquintides/virtual_vector_benchmarks/main/img/push_back_int/cold_reserve.png" width="600" alt="cold reserve, int">
<img src="https://raw.githubusercontent.com/joaquintides/virtual_vector_benchmarks/main/img/push_back_int/warm_reserve.png" width="600" alt="warm reserve, int">
</p>

**`value_type` = `big_object`**

<p>
<img src="https://raw.githubusercontent.com/joaquintides/virtual_vector_benchmarks/main/img/push_back_big_object/cold_growth.png" width="600" alt="cold growth, big_object">
<img src="https://raw.githubusercontent.com/joaquintides/virtual_vector_benchmarks/main/img/push_back_big_object/cold_growth_max_latency.png" width="600" alt="cold growth, max latency, big_object">
<img src="https://raw.githubusercontent.com/joaquintides/virtual_vector_benchmarks/main/img/push_back_big_object/warm_growth.png" width="600" alt="warm growth, big_object">
<img src="https://raw.githubusercontent.com/joaquintides/virtual_vector_benchmarks/main/img/push_back_big_object/cold_reserve.png" width="600" alt="cold reserve, big_object">
<img src="https://raw.githubusercontent.com/joaquintides/virtual_vector_benchmarks/main/img/push_back_big_object/warm_reserve.png" width="600" alt="warm reserve, big_object">
</p>

**Discussion**

* Cold growth results show that `virtual_vector` outperforms `std::vector` at large `n` due to its lack
of element relocation at capacity growth points; in some environments (Visual Studio, macOS)
the advantage is more notable for larger elements (`big_object` vs. `int`). For `n` = 10K the
advantage is less obvious or nonexistent (except on Windows): for small allocations `std::allocator`/`malloc` typically does not call the OS for
new memory but rather draws from its preexisting memory pool, whereas `virtual_vector` pays a
small fixed cost for committing memory via a system call; also, the benchmark's cooling
mechanism (based on `DiscardVirtualMemory` on Windows, `madvise(..., MADV_DONTNEED)` on Linux,
`mmap` remapping on macOS) only affects the _last_ buffer used by `std::vector` during growth.
* Cold growth, max latency: in the case of `std::vector`, the maximum latency is dominated
by element relocation, which grows linearly with `n`, whereas `virtual_vector` never
relocates and its latency spikes stay roughly constant or grow much more slowly. As a consequence, `virtual_vector`
latency spikes are up to ~10x smaller for `n` = 10K and, for `n` = 10M, around 1,000-6,000x
smaller on Linux, 100-150x on Windows and 20-50x on macOS.
The advantage is less prominent on macOS, and to a lesser extent on Windows, because
memory commitment time seems to grow with the number of pages committed, whereas on
Linux committing cost is approximately constant.
The dramatic reduction of maximum latencies is arguably the most salient feature of `virtual_vector`.
* Warm growth: in this less common scenario, the results basically show the different
memory reuse policies of `std::allocator`/`malloc` and `boost::container::virtual_allocator`:
Usual implementations of `malloc` draw from a preallocated pool for small allocations and only call the system
for larger, typically cold memory chunks, whereas `virtual_allocator` _always_ allocates
cold memory chunks. On Linux, this explains why the break-even point is reached at a lower
`n` the larger the size of `value_type`. On Windows `virtual_vector` wins
at all sizes, whereas on macOS it never breaks even, as its `malloc` caches even large
freed blocks for reuse.
* Cold reserve: this scenario is not the intended use case for `virtual_vector`, whose main feature
is the ability to grow without relocation when the input size is not known; we provide
it only as a reference point. The population code itself is basically equivalent in both containers
(including page faulting), so differences come from the reserve mechanisms. For small
`n`, `std::vector`'s reserve (a heap allocation) tends to be faster than `virtual_vector`'s
(a memory commit system call); from `n` = 1M on, both perform about the same.
* Warm reserve: as in warm growth, differences are well explained by the different
reuse policies of `std::allocator` and `boost::container::virtual_allocator`.

## Prior work

Back in 2006, [Dries Kimpe et al.](https://onlinelibrary.wiley.com/doi/10.1155/2006/690694)
explore the notion of using virtual memory for stable buffer growth. Some libraries
provide implementations of this core idea. The following list is not exhaustive:

* [`pinned_vector`](https://github.com/mknejp/vmcontainer) (Jakob Schweißhelm and Miro Knejp, 2018).
* [`virtual_vec`](https://github.com/kkuehlz/virtual_vec) (Kevin Kuehler, 2021).
* [`VirtualMemoryContainer`](https://www.scitepress.org/Papers/2021/105571/105571.pdf) (Blaž Rojc and Matjaž Depolli, 2021).
* [`virtual_buffer::vec`](https://github.com/vulkano-rs/virtual-buffer) (@marc0246, 2024) (Rust).

`pinned_vector` encapsulates virtual memory management within a `vm::page_stack`
component. `VirtualMemoryContainer` accesses virtual memory facilities directly,
though the associated paper mentions the possibility of encapsulation without 
developing it further.
`virtual_vec` and `virtual_buffer::vec` rely on components
`Memory` and `virtual_buffer::Allocation`, respectively.
In all cases, the virtual memory management abstractions used do not follow the
C++ allocator framework.

WG21 papers [N1953](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2006/n1953.html) (Howard Hinnant, 2006)
and [N2045](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2006/n2045.html) (Ion Gaztañaga, 2006) explore extensions 
to the classical C++ allocator interface to support opportunistic `realloc`-style buffer growth, and
[Boost.Container extended allocators](https://www.boost.org/doc/libs/latest/doc/html/container/extended_allocators.html)
implement an evolution of these proposals.
Domagoj Šarić's [`psi::vm`](https://github.com/psiha/vm) (2016) offers a catalog of extended allocators following this design 
and provides virtual memory-based containers without guarantees of address stability.

Arguably, the main conceptual innovation presented by 
`boost::container::virtual_vector` is the introduction of a C++ model
for _virtual allocators_ that extends naturally the classical C++ allocator framework.

## Reference

### Virtual allocator requirements

_Virtual allocators_ are class-type objects modelling
[Allocator](https://en.cppreference.com/cpp/named_req/Allocator) and providing
extra capabilities for the creation, resizing and destruction of _memory reservations_.
A memory reservation for a type `T` is characterized by its _base address_, _size_ and 
_maximum size_, where _base address_ points to contiguous storage suitable for
constructing up to _size_ objects of type `T`.

In what follows, 

 - `T` denotes any cv-unqualified object type,
 - `X` denotes a virtual allocator class for type `T`,
 - `XX` denotes the type `std::allocator_traits<X>`,
 - `a` denotes an lvalue of type `X`,
 - `a1` and `a2` denote values of (possibly `const`) type `X`,
 - `n` and `m` denote values of type `XX​::​size_type`,
 - `h` denotes a value of type `X::reservation_handle`.

`typename X::reservation_handle`

_Result_: A default-constructible and copyable type describing a memory reservation for `T`.<br/>
_Remarks_: Default construction and copy operations on this type shall not exit via an exception.
Reservation handles become invalid when the size of the memory reservation they describe changes.
A copy of a valid reservation handle is valid and describes the
same memory reservation. A default-constructed reservation handle is always valid and describes
an empty memory reservation with size and maximum size equal to zero.

`a.reserve(n)`

_Result_: `X::reservation_handle`<br/>
_Effects_: If `n > 0`, a memory reservation is created with initial size zero and maximum size `n`.<br/>
_Returns_: If `n > 0`, a reservation handle describing the memory reservation; otherwise, a default-constructed reservation handle.<br/>
_Throws_: `reserve` may throw an appropriate exception if `n > 0`, and throws nothing otherwise.<br/>

`a1.data(h)`

_Result_: `XX::pointer`<br/>
_Preconditions_: `h` is valid.<br/>
_Returns_: The base address of the memory reservation described by `h`.<br/>
_Throws_: Nothing.

`a1.size(h)`

_Result_: `XX::size_type`<br/>
_Preconditions_: `h` is valid.<br/>
_Returns_: The size of the memory reservation described by `h`.<br/>
_Throws_: Nothing.

`a.resize(h, n, m)`

_Result_: `X::reservation_handle`<br/>
_Preconditions_: `h` is valid. `n` is the same value used for `reserve` when creating the memory reservation described by `h`,
or zero if `h` is default-constructed. `m <= n`. <br/>
_Effects_: Allocates or deallocates memory so that the size of the memory reservation is at least `m` 
(or exactly `m` if `m == 0`) and not greater than `n`. If `m` is less than or equal to the current size, the size 
does not increase. If the size changes, preexisting handles to the memory reservation
become invalid. The memory reservation's base address does not change.
The contents of the storage common to the original and modified reservations are preserved.<br/>
_Returns_: A reservation handle describing the modified memory reservation.<br/>
_Throws_: `resize` may throw an appropriate exception if `m` is greater than the memory reservation's size before the call,
and throws nothing otherwise. If an exception is thrown, the memory reservation is not modified.<br/>

`a.release(h, n)`

_Result_:  (not used)<br/>
_Preconditions_: `h` is valid. `n` is the same value used for `reserve` when creating the memory reservation described by `h`,
or zero if `h` is default-constructed. <br/>
_Effects_: Deallocates all the memory and additional internal resources associated with the memory reservation.
If `n > 0`, handles to the memory reservation become invalid.<br/>
_Throws_: Nothing.<br/>

`a1 == a2`

_Result_: `bool`<br/>
_Returns_: `true` only if storage allocated from each can be deallocated via the other and
memory reservations created by each can be handled via the other.<br/>
_Throws_: Nothing.<br/>
_Remarks_: `operator==` shall be reflexive, symmetric, and transitive.

### `<boost/container/virtual_allocator.hpp>`

Defines [`boost::container::virtual_allocator`](#class-template-boostcontainervirtual_allocator).

```cpp
namespace boost {
namespace container {

template<typename T>
  class virtual_allocator;

} // namespace container
} // namespace boost
```

### Class template `boost::container::virtual_allocator`

`boost::container::virtual_allocator` — A virtual allocator relying on the
operating system's virtual memory capabilities. `boost::container::virtual_allocator<T>` is a 
model of [VirtualAllocator](#virtual-allocator-requirements).

#### Synopsis

```cpp
// #include <boost/container/virtual_allocator.hpp>

namespace boost {
namespace container {

template<typename T>
class virtual_allocator
{
public:
  using value_type = T;
  using pointer = T*;
  using const_pointer = const T*;
  using size_type = std::size_t;
  using difference_type = std::ptrdiff_t;
  using propagate_on_container_move_assignment = std::true_type;
  using reservation_handle = /* implementation-defined */;

  virtual_allocator() noexcept;
  template<typename U>
    virtual_allocator(const virtual_allocator<U>&) noexcept;

  pointer allocate(size_type n);
  void deallocate(pointer p, size_type n);

  reservation_handle reserve(size_type n);
  pointer data(const reservation_handle& h) const;
  size_type size(const reservation_handle& h) const;
  reservation_handle resize(reservation_handle h, size_type n, size_type m);
  void release(reservation_handle h, size_type n);

  bool operator==(const virtual_allocator&) const noexcept;
  bool operator!=(const virtual_allocator&) const noexcept;
};

} // namespace container
} // namespace boost
```
`std::allocator_traits<virtual_allocator<T>>​::​is_always_equal​::​value` is `true` for any `T`.

Implementation notes:

* Supported platforms: Windows, Linux, macOS and Cygwin. More POSIX-compliant operating
systems may be added in the future.

#### Description

##### Concurrency guarantees

Concurrent calls to `allocate` and `deallocate` do not introduce data races. 
Calls to these functions that allocate or deallocate a particular unit of storage occur
in a single total order, and each such deallocation happens before the next
allocation (if any) in this order.

Concurrent calls to `reserve`, `data`, `size`, `resize` and `release` do not introduce
data races, provided no two calls access the same memory reservation if at least one
of them modifies it. These operations do not guarantee inter-thread synchronization.

#### Members

`virtual_allocator<T>` meets the 
[VirtualAllocator](#virtual-allocator-requirements) requirements. This section only 
describes semantics additional to those requirements.

`pointer allocate(size_type n);`

_Mandates_: `T` is not an incomplete type.<br/>
_Throws_: `std::bad_alloc` if the storage cannot be obtained.<br/>
_Remarks_: Supports over-aligned types.

`reservation_handle reserve(size_type n);`

_Mandates_: `T` is not an incomplete type.<br/>
_Throws_: `std::bad_alloc` if the reservation cannot be made.<br/>
_Remarks_: Supports over-aligned types.

`reservation_handle resize(reservation_handle h, size_type n, size_type m);`

_Throws_: `std::bad_alloc` if `m` is greater than the reservation's current size and
storage cannot be obtained. Throws nothing otherwise.

`bool operator==(const virtual_allocator&) const noexcept;`

_Returns_: `true`.

`bool operator!=(const virtual_allocator&) const noexcept;`

_Returns_: `false`.

### `<boost/container/virtual_vector.hpp>`

Defines [`boost::container::virtual_vector`](#class-template-boostcontainervirtual_vector)
and associated functions.

```cpp
namespace boost {
namespace container {

template<typename T, typename VirtualAllocator = virtual_allocator<T>>
  class virtual_vector;

template<typename T, typename VirtualAllocator>
  void swap(
    virtual_vector<T, VirtualAllocator>& x,
    virtual_vector<T, VirtualAllocator>& y)
    noexcept(noexcept(x.swap(y)));

template<typename T, typename VirtualAllocator, typename U = T>
  typename virtual_vector<T, VirtualAllocator>::size_type
    erase(virtual_vector<T, VirtualAllocator>& x, const U& value);

template<typename T, typename VirtualAllocator, typename Pred>
  typename virtual_vector<T, VirtualAllocator>::size_type
    erase_if(virtual_vector<T, VirtualAllocator>& x, Pred pred);

template<typename T, typename VirtualAllocator>
  bool operator==(
    const virtual_vector<T, VirtualAllocator>& x,
    const virtual_vector<T, VirtualAllocator>& y);

// available only if the standard library does not provide <compare>

template<typename T, typename VirtualAllocator>
  bool operator!=(
    const virtual_vector<T, VirtualAllocator>& x,
    const virtual_vector<T, VirtualAllocator>& y);

template<typename T, typename VirtualAllocator>
  bool operator<(
    const virtual_vector<T, VirtualAllocator>& x,
    const virtual_vector<T, VirtualAllocator>& y);

template<typename T, typename VirtualAllocator>
  bool operator>(
    const virtual_vector<T, VirtualAllocator>& x,
    const virtual_vector<T, VirtualAllocator>& y);

template<typename T, typename VirtualAllocator>
  bool operator<=(
    const virtual_vector<T, VirtualAllocator>& x,
    const virtual_vector<T, VirtualAllocator>& y);

template<typename T, typename VirtualAllocator>
  bool operator>=(
    const virtual_vector<T, VirtualAllocator>& x,
    const virtual_vector<T, VirtualAllocator>& y);

// available only if the standard library provides <compare>

template<typename T, typename VirtualAllocator>
  auto operator<=>(
    const virtual_vector<T, VirtualAllocator>& x,
    const virtual_vector<T, VirtualAllocator>& y);

} // namespace container
} // namespace boost
```

Implementation notes:

* `operator!=`, `operator<`, `operator>`, `operator<=` and `operator>=` are only available if the standard library does not provide `<compare>`.
* `operator<=>` is only provided if the standard library provides `<compare>`.

### Class template `boost::container::virtual_vector`

`boost::container::virtual_vector` — A `std::vector`-like container providing stable
growth without relocation of preexisting elements.
`boost::container::virtual_vector<T, VirtualAllocator>` meets the requirements of
[Container](https://en.cppreference.com/w/cpp/named_req/Container.html),
[ReversibleContainer](https://en.cppreference.com/w/cpp/named_req/ReversibleContainer.html),
[AllocatorAwareContainer](https://en.cppreference.com/w/cpp/named_req/AllocatorAwareContainer.html) and
[SequenceContainer](https://en.cppreference.com/w/cpp/named_req/SequenceContainer.html),
with the following exception:

* Other than copy/move constructors with or without an allocator argument,
all the mandated constructors receive an additional maximum capacity argument
in their first position (this also implies that no default constructor is provided).

All the extra operations of a SequenceContainer are provided except `push_front`, 
`prepend_range`, `pop_front` and `emplace_front`.

The iterators of `virtual_vector` are models of
[LegacyRandomAccessIterator](https://en.cppreference.com/cpp/named_req/RandomAccessIterator).

At construction time, `virtual_vector` is specified the maximum capacity it can potentially
attain and reserves a suitable virtual address range. Actual memory allocations and deallocations
are mapped to that address range, keeping iterator and reference stability
for end insertion and end erasure operations. The maximum capacity of a constructed `virtual_vector`
can only be subsequently changed through assignment or swapping.

#### Synopsis

```cpp
// #include <boost/container/virtual_vector.hpp>

namespace boost {
namespace container {

template<typename T, typename VirtualAllocator = virtual_allocator<T>>
class virtual_vector
{
public:
  // types
  using value_type = T;
  using allocator_type = VirtualAllocator;
  using pointer = std::allocator_traits<VirtualAllocator>::pointer;
  using const_pointer = std::allocator_traits<VirtualAllocator>::const_pointer;
  using reference = T&;
  using const_reference = const T&;
  using size_type = /* implementation-defined */;
  using difference_type = /* implementation-defined */;
  using iterator = /* implementation-defined */;  
  using const_iterator = /* implementation-defined */;
  using reverse_iterator = std::reverse_iterator<iterator>;
  using const_reverse_iterator = std::reverse_iterator<const_iterator>;

  // construct/copy/destroy
  explicit virtual_vector(
    size_type mc, const VirtualAllocator& al = VirtualAllocator());
  virtual_vector(
    size_type mc, size_type n, 
    const VirtualAllocator& al = VirtualAllocator());
  virtual_vector(
    size_type mc, size_type n, const T& x,
    const VirtualAllocator& al = VirtualAllocator());
  template<typename InputIterator>
    virtual_vector(
      size_type mc, InputIterator first, InputIterator last,
      const VirtualAllocator& al = VirtualAllocator());
  template<container-compatible-range<T> R>
    virtual_vector(
      size_type mc, from_range_t, R&& rg,
      const VirtualAllocator& al = VirtualAllocator());
  virtual_vector(const virtual_vector& x);
  virtual_vector(virtual_vector&& x) noexcept;
  virtual_vector(
    const virtual_vector& x, const std::type_identity_t<VirtualAllocator>& al);
  virtual_vector(
    virtual_vector&& x, const std::type_identity_t<VirtualAllocator>& al);
  virtual_vector(
    size_type mc, std::initializer_list<T> il,
    const VirtualAllocator& al = VirtualAllocator());
  ~virtual_vector();

  virtual_vector& operator=(const virtual_vector& x);
  virtual_vector& operator=(virtual_vector&& x)
    noexcept(
      std::allocator_traits<VirtualAllocator>::
        propagate_on_container_move_assignment::value ||
      std::allocator_traits<VirtualAllocator>::is_always_equal::value);
  virtual_vector& operator=(std::initializer_list<T> il);
  template<typename InputIterator>
    void assign(InputIterator first, InputIterator last);
  template<container-compatible-range<T> R>
    void assign_range(R&& rg);
  void assign(size_type n, const T& x);
  void assign(std::initializer_list<T> il);
  allocator_type get_allocator() const noexcept;

  // iterators
  iterator               begin() noexcept;
  const_iterator         begin() const noexcept;
  iterator               end() noexcept;
  const_iterator         end() const noexcept;
  reverse_iterator       rbegin() noexcept;
  const_reverse_iterator rbegin() const noexcept;
  reverse_iterator       rend() noexcept;
  const_reverse_iterator rend() const noexcept;
  const_iterator         cbegin() const noexcept;
  const_iterator         cend() const noexcept;
  const_reverse_iterator crbegin() const noexcept;
  const_reverse_iterator crend() const noexcept;

  // capacity
  bool      empty() const noexcept;
  size_type size() const noexcept;
  size_type max_size() const noexcept;
  size_type capacity() const noexcept;
  void      resize(size_type n);
  void      resize(size_type n, const T& x);
  void      reserve(size_type n);
  void      shrink_to_fit() noexcept;

  // element access
  reference       operator[](size_type n);
  const_reference operator[](size_type n) const;
  reference       at(size_type n);
  const_reference at(size_type n) const;
  reference       front();
  const_reference front() const;
  reference       back();
  const_reference back() const;

  // data access
  T*       data() noexcept;
  const T* data() const noexcept;

  // modifiers
  template<typename... Args>
    reference emplace_back(Args&&... args);
  void push_back(const T& x);
  void push_back(T&& x);
  template<container-compatible-range<T> R>
    void append_range(R&& rg);
  void pop_back();

  template<typename... Args> 
    iterator emplace(const_iterator pos, Args&&... args);
  iterator insert(const_iterator pos, const T& x);
  iterator insert(const_iterator pos, T&& x);
  iterator insert(const_iterator pos, size_type n, const T& x);
  template<typename InputIterator>
    iterator insert(
      const_iterator pos, InputIterator first, InputIterator last);
  template<container-compatible-range<T> R>
    iterator insert_range(const_iterator pos, R&& rg);
  iterator insert(const_iterator pos, std::initializer_list<T> il);
  iterator erase(const_iterator pos);
  iterator erase(const_iterator first, const_iterator last);
  void swap(virtual_vector& x)
    noexcept(
      std::allocator_traits<VirtualAllocator>::
        propagate_on_container_swap::value ||
      std::allocator_traits<VirtualAllocator>::is_always_equal::value);
  void clear() noexcept;
};

template<typename Size, typename InputIterator>
  virtual_vector(Size, InputIterator, InputIterator)
    -> virtual_vector<
      typename std::iterator_traits<InputIterator>::value_type>;

template<typename Size, typename InputIterator, typename VirtualAllocator>
  virtual_vector(Size, InputIterator, InputIterator, VirtualAllocator)
    -> virtual_vector<
      typename std::iterator_traits<InputIterator>::value_type,
      VirtualAllocator>;

template<typename Size, typename T, typename VirtualAllocator>
  virtual_vector(Size, std::initializer_list<T>, VirtualAllocator)
    -> virtual_vector<T, VirtualAllocator>;

template<typename Size, std::ranges::input_range R>
  virtual_vector(Size, from_range_t, R&&)
    -> virtual_vector<std::ranges::range_value_t<R>>;

template<
  typename Size, std::ranges::input_range R, typename VirtualAllocator>
  virtual_vector(Size, from_range_t, R&&, VirtualAllocator)
    -> virtual_vector<std::ranges::range_value_t<R>, VirtualAllocator>;

} // namespace container
} // namespace boost
```

<a href="https://en.cppreference.com/cpp/ranges/to#:~:text=container-compatible-range"><code class="language-cpp"><i>container-compatible-range</i></code></a>
is exposition only.

Implementation notes:

* User-defined deduction guides are only available if the compiler supports CTAD.
* Ranges-related operations are only available if the standard library provides `<ranges>` and `<concepts>`.

#### Description

##### Template parameters

| Parameter | Description |
|--|--|
| `T` | The cv-unqualified object type of the elements inserted into the container. |
| `VirtualAllocator` | A [VirtualAllocator](#virtual-allocator-requirements) whose value type is `T`. |

##### Exception safety guarantees

Except when explicitly noted, all non-const member functions and associated functions taking
`boost::container::virtual_vector` by non-const reference provide the
[basic exception guarantee](https://en.cppreference.com/w/cpp/language/exceptions#Exception_safety),
whereas all const member functions and associated functions taking
`boost::container::virtual_vector` by const reference provide the
[strong exception guarantee](https://en.cppreference.com/w/cpp/language/exceptions#Exception_safety).

#### Constructors, copy and assignment

`explicit virtual_vector(`<br/>
` size_type mc, const VirtualAllocator& al = VirtualAllocator());`

_Effects_: Constructs an empty `virtual_vector`, using the specified maximum capacity and virtual allocator.<br/>
_Throws_: Nothing if `mc == 0`.<br/>
_Complexity_: Constant.

`virtual_vector(`<br/>
`  size_type mc, size_type n,`<br/>
`  const VirtualAllocator& al = VirtualAllocator());`

_Preconditions_: `T` is [DefaultInsertable](https://en.cppreference.com/w/cpp/named_req/DefaultInsertable.html) into `virtual_vector`.<br/>
_Effects_: Constructs a `virtual_vector` with `n` default-inserted elements, using the specified maximum capacity and virtual allocator.<br/>
_Complexity_: Linear in `n`.

`virtual_vector(`<br/>
`  size_type mc, size_type n, const T& x,`<br/>
`  const VirtualAllocator& al = VirtualAllocator());`

_Preconditions_: `T` is [CopyInsertable](https://en.cppreference.com/w/cpp/named_req/CopyInsertable.html) into `virtual_vector`.<br/>
_Effects_: Constructs a `virtual_vector` with `n` copies of `x`, using the specified maximum capacity and virtual allocator.<br/>
_Complexity_: Linear in `n`.

`template<typename InputIterator>`<br/>
`  virtual_vector(`<br/>
`    size_type mc, InputIterator first, InputIterator last,`<br/>
`    const VirtualAllocator& al = VirtualAllocator());`

_Preconditions_: `T` is 
[EmplaceConstructible](https://en.cppreference.com/cpp/named_req/EmplaceConstructible) into `virtual_vector`
from `*first`.<br/>
_Effects_: Constructs a `virtual_vector` equal to the range `[first, last)`, using the specified maximum capacity and virtual allocator.<br/>
_Complexity_: Linear in `std::distance(first, last)`.

`template<container-compatible-range<T> R>`<br/>
`  virtual_vector(`<br/>
`    size_type mc, from_range_t, R&& rg,`<br/>
`    const VirtualAllocator& al = VirtualAllocator());`

_Preconditions_: `T` is 
[EmplaceConstructible](https://en.cppreference.com/cpp/named_req/EmplaceConstructible) into `virtual_vector`
from `*std::ranges::begin(rg)`.<br/>
_Effects_: Constructs a `virtual_vector` equal to the range `rg`, using the specified maximum capacity and virtual allocator.<br/>
_Complexity_: Linear in `std::ranges::distance(rg)`.

`virtual_vector(const virtual_vector& x);`<br/>
`virtual_vector(`<br/>
`  const virtual_vector& x, const std::type_identity_t<VirtualAllocator>& al);`

_Preconditions_: `T` is [CopyInsertable](https://en.cppreference.com/w/cpp/named_req/CopyInsertable.html) into `virtual_vector`.<br/>
_Effects_: Constructs a `virtual_vector` equal to `x` and with the same maximum capacity. If the second overload is called, uses `al`.<br/>
_Complexity_: Linear in `x.size()`.

`virtual_vector(virtual_vector&& x) noexcept;`<br/>
`virtual_vector(`<br/>
` virtual_vector&& x, const std::type_identity_t<VirtualAllocator>& al);`

_Preconditions_: For the second overload, when `std::allocator_traits<VirtualAllocator>::is_always_equal::value` is `false`, `T` is
[MoveInsertable](https://en.cppreference.com/w/cpp/named_req/MoveInsertable) into `virtual_vector`.<br/>
_Effects_: Constructs a `virtual_vector` using the same maximum capacity as `x`, and an allocator move-constructed from that of `x` (first overload) or `al` (second overload).<br/>
When the first overload is called, or the second overload is called and `al == x.get_allocator()` is true,
the internal storage of `x` is moved into `*this`.
Pointers and references to the elements of `x` now refer to those same elements but as members of `*this`.
Iterators into `x` will continue to be valid, but they now behave as iterators into `*this`. <br/>
If the second overload is called and `al == x.get_allocator()` is `false`, each element in `x` is moved into `*this` in their original order.
Pointers and references to the elements of `x` and iterators into `x` are invalidated. <br/>
_Postconditions_: `x.empty()` is `true`. If the internal storage of `x` is moved as a result of the operation, `x.max_size()` is zero.<br/>
_Complexity_: If the second overload is called and `al == x.get_allocator()` is `false`, linear in `x.size()`.
Otherwise constant.

`virtual_vector(`<br/>
`  size_type mc, std::initializer_list<T> il,`<br/>
`  const VirtualAllocator& al = VirtualAllocator());`<br/>

_Preconditions_: `T` is [CopyInsertable](https://en.cppreference.com/w/cpp/named_req/CopyInsertable.html) into `virtual_vector`.<br/>
_Effects_: Constructs a `virtual_vector` equal to `il`, using the specified maximum capacity and virtual allocator.<br/>
_Complexity_: Linear in `il.size()`.

`virtual_vector& operator=(const virtual_vector& x);`

_Preconditions_: `T` is [CopyInsertable](https://en.cppreference.com/w/cpp/named_req/CopyInsertable.html) into `virtual_vector`
and [CopyAssignable](https://en.cppreference.com/w/cpp/named_req/CopyAssignable).<br/>
_Effects_: Does nothing if `this == &x`. Otherwise:
* `*this` is assigned the same maximum capacity as `x`.
* If `std::allocator_traits<VirtualAllocator>::propagate_on_container_copy_assignment::value` is `true`,
the allocator of `*this` is copy-assigned the allocator of `x`.
* All elements in `*this` are either copy-assigned to, or destroyed.
* All elements in `x` are copied into `*this`, maintaining their relative order.
* Invalidates all references and pointers to elements of `*this`
and all iterators into `*this`, including the past-the-end iterator.

_Returns_: `*this`.<br/>
_Complexity_: Linear in `size() + x.size()`.

`virtual_vector& operator=(virtual_vector&& x)`<br/>
`  noexcept(`<br/>
`    std::allocator_traits<VirtualAllocator>::`<br/>
`      propagate_on_container_move_assignment::value ||`<br/>
`    std::allocator_traits<VirtualAllocator>::is_always_equal::value);`
      
_Preconditions_: When `(std::allocator_traits<VirtualAllocator>::propagate_on_container_move_assignment::value ||
 std::allocator_traits<VirtualAllocator>::is_always_equal::value)`
is `false`, `T` is [MoveInsertable](https://en.cppreference.com/w/cpp/named_req/MoveInsertable) into `virtual_vector`
and [MoveAssignable](https://en.cppreference.com/w/cpp/named_req/MoveAssignable). <br/>
_Effects_: Does nothing if `this == &x`. Otherwise: 
* `*this` is assigned the same maximum capacity as `x`.
* If `std::allocator_traits<VirtualAllocator>::propagate_on_container_move_assignment::value` is `true`,
the allocator of `*this` is move-assigned the allocator of `x`.
* All elements in `*this` are either move-assigned to, or destroyed.
* If `(std::allocator_traits<VirtualAllocator>::propagate_on_container_move_assignment::value ||
 get_allocator() == x.get_allocator())` is `true`, the internal storage of `x` is moved into `*this`.
Invalidates all references and pointers to elements of `*this`
and all iterators into `*this`, including the past-the-end iterator.
Pointers and references to the elements of `x` now refer to those same elements but as members of `*this`.
Iterators into `x` will continue to be valid, but they now behave as iterators into `*this`.
* If `(std::allocator_traits<VirtualAllocator>::propagate_on_container_move_assignment::value ||
 get_allocator() == x.get_allocator())` is `false`, all elements in `x` are moved into `*this`, maintaining their relative order.
Invalidates all references and pointers to elements of `*this` or `x`
and all iterators into `*this` or `x`, including the past-the-end iterators.

_Postconditions_: If `this != &x`, `x.empty()` is `true`. If the internal storage of `x` is moved as a result of the operation, `x.max_size()` is zero.<br/>
_Returns_: `*this`.<br/>
_Throws_: Nothing if `this == &x` or `(std::allocator_traits<VirtualAllocator>::propagate_on_container_move_assignment::value ||
 get_allocator() == x.get_allocator())` is `true`.<br/>
_Complexity_: Linear in `size()`.
If `(std::allocator_traits<VirtualAllocator>::propagate_on_container_move_assignment::value ||
 get_allocator() == x.get_allocator())`
is `false`, also linear in `x.size()`.

`virtual_vector& operator=(std::initializer_list<T> il);`

_Effects_: Equivalent to:
```cpp
assign(il.begin(), il.end());
```
_Returns_: `*this`.

`template<typename InputIterator>`<br/>
`  void assign(InputIterator first, InputIterator last);`

_Preconditions_: `T` is 
[EmplaceConstructible](https://en.cppreference.com/cpp/named_req/EmplaceConstructible) into `virtual_vector`
from `*first` and assignable from `*first`. 
The traversal of `[first, last)` and the values obtained from it are unaffected by modifications to `*this`.<br/>
_Effects_: Replaces elements in `*this` with elements constructed from the values spanned by `[first, last)`.
Pointers and references to the elements of `*this` and iterators into `*this` are invalidated.
Each iterator in the range `[first, last)` is dereferenced exactly once.<br/>
_Complexity_: Linear in `size() + std::distance(first, last)`.

`template<container-compatible-range<T> R>`<br/>
`  void assign_range(R&& rg);`

_Preconditions_: `T` is 
[EmplaceConstructible](https://en.cppreference.com/cpp/named_req/EmplaceConstructible) into `virtual_vector`
from `*std::ranges::begin(rg)` and assignable from `*std::ranges::begin(rg)`. 
The traversal of `rg` and the values obtained from it are unaffected by modifications to `*this`.<br/>
_Effects_: Replaces elements in `*this` with elements constructed from the values spanned by `rg`.
Pointers and references to the elements of `*this` and iterators into `*this` are invalidated.
Each iterator in the range `rg` is dereferenced exactly once.<br/>
_Complexity_: Linear in `size() + std::ranges::distance(rg)`.

`void assign(size_type n, const T& x);`

_Preconditions_: `T` is [CopyInsertable](https://en.cppreference.com/w/cpp/named_req/CopyInsertable.html) into `virtual_vector`
and [CopyAssignable](https://en.cppreference.com/cpp/named_req/CopyAssignable).
`x` is not a reference into `*this`.<br/>
_Effects_: Replaces elements in `*this` with `n` copies of `x`.
Pointers and references to the elements of `*this` and iterators into `*this` are invalidated.<br/>
_Complexity_: Linear in `size() + n`.

`void assign(std::initializer_list<T> il);`

_Effects_: Equivalent to:
```cpp
assign(il.begin(), il.end());
```

`allocator_type get_allocator() const noexcept;`

_Returns_: A copy of the internal virtual allocator used by `*this`.<br/>
_Complexity_: Constant.

#### Iterators

`iterator       begin() noexcept;`<br/>
`const_iterator begin() const noexcept;`<br/>
`const_iterator cbegin() const noexcept;`

_Returns_: An iterator to the first element of `*this` if such an element exists, the past-the-end iterator for `*this` otherwise.<br/>
_Complexity_: Constant.

`iterator       end() noexcept;`<br/>
`const_iterator end() const noexcept;`<br/>
`const_iterator cend() const noexcept;`

_Returns_: The past-the-end iterator for `*this`.<br/>
_Complexity_: Constant.

`reverse_iterator       rbegin() noexcept;`<br/>
`const_reverse_iterator rbegin() const noexcept;`<br/>
`const_reverse_iterator crbegin() const noexcept;`

_Returns_: `reverse_iterator(end())` (first function). `const_reverse_iterator(end())` (second and third functions).<br/>
_Complexity_: Constant.

`reverse_iterator       rend() noexcept;`<br/>
`const_reverse_iterator rend() const noexcept;`<br/>
`const_reverse_iterator crend() const noexcept;`

_Returns_: `reverse_iterator(begin())` (first function). `const_reverse_iterator(begin())` (second and third functions).<br/>
_Complexity_: Constant.

#### Capacity

`bool empty() const noexcept;`

_Returns_: `begin() == end()`.<br/>
_Complexity_: Constant.

`size_type size() const noexcept;`

_Returns_: `std::distance(begin(), end())`.<br/>
_Complexity_: Constant.

`size_type max_size() const noexcept;`

_Returns_: The maximum capacity assigned to `*this`.<br/>
_Complexity_: Constant.<br/>
_Remarks_: Any `virtual_vector` operation that would cause `size()` to exceed `max_size()`
without changing the latter is guaranteed to throw.

`size_type capacity() const noexcept;`

_Returns_: The total number of elements that `*this` can hold without acquiring additional storage.<br/>
_Complexity_: Constant.

`void resize(size_type n);`

_Preconditions_: `T` is [DefaultInsertable](https://en.cppreference.com/cpp/named_req/DefaultInsertable) into `virtual_vector`.<br/>
_Effects_: If `n < size()`, erases the last `size() - n` elements from `*this`.
Otherwise, appends `n - size()` default-inserted elements to `*this`.
If elements are erased, invalidates pointers, references and iterators to the erased elements and the past-the-end iterator. 
If elements are appended, invalidates the past-the-end iterator.
If an exception is thrown, there are no effects other than a possible increase in `capacity()`.<br/>
_Complexity_: Linear in the number of elements inserted or erased.

`void resize(size_type n, const T& x);`

_Preconditions_: `T` is [CopyInsertable](https://en.cppreference.com/cpp/named_req/CopyInsertable) into `virtual_vector`.<br/>
_Effects_: If `n < size()`, erases the last `size() - n` elements from `*this`.
Otherwise, appends `n - size()` copies of `x` to `*this`.
If elements are erased, invalidates pointers, references and iterators to the erased elements and the past-the-end iterator. 
If elements are appended, invalidates the past-the-end iterator.
If an exception is thrown, there are no effects other than a possible increase in `capacity()`.<br/>
_Complexity_: Linear in the number of elements inserted or erased.

`void reserve(size_type n);`

_Effects_: Let `m` be `std::max(n, size())`:
* If `m == 0`, reduces `capacity()` to zero.
* If `0 < m && m <= capacity()`, tries to reduce `capacity()` to a value not less than `m`.
* If `m > capacity()`, increases `capacity()` to a value not less than `m`.<br/>

 No pointers, references or iterators are invalidated. If an exception is thrown, there are no effects.<br/>
_Throws_: `std::length_error` if `n > max_size()`. Nothing if `capacity()` is preserved or reduced.<br/>
_Complexity_: Constant.<br/>

`void shrink_to_fit() noexcept;`

_Effects_: Equivalent to:
```cpp
reserve(size());
```

#### Element access

`reference       operator[](size_type n);`<br/>
`const_reference operator[](size_type n) const;`

_Preconditions_: `n < size()`.<br/>
_Returns_: `*(begin() + n)`.<br/>
_Complexity_: Constant.

`reference       at(size_type n);`<br/>
`const_reference at(size_type n) const;`

_Returns_: `*(begin() + n)` if `n < size()`.<br/>
_Throws_: `std::out_of_range` if `n >= size()`.<br/>
_Complexity_: Constant.<br/>

`reference       front();`<br/>
`const_reference front() const;`

_Preconditions_: `empty()` is `false`.<br/>
_Returns_: `*begin()`.<br/>
_Complexity_: Constant.

`reference       back();`<br/>
`const_reference back() const;`

_Preconditions_: `empty()` is `false`.<br/>
_Returns_: `*(end() - 1)`.<br/>
_Complexity_: Constant.

#### Data access

`T*       data() noexcept;`<br/>
`const T* data() const noexcept;`

_Returns_: A pointer `p` such that the range `[p, p + size())` has the same span as `[begin(), end())`. <br/>
_Complexity_: Constant.

#### Modifiers

`template<typename... Args>`<br/>
`  reference emplace_back(Args&&... args);`

_Preconditions_: `T` is [EmplaceConstructible](https://en.cppreference.com/w/cpp/named_req/EmplaceConstructible) into `virtual_vector` from `args`. <br/>
_Effects_: Appends an object of type `T` constructed with `std::forward<Args>(args)...`.
If an exception is thrown, there are no effects other than a possible increase in `capacity()`.
Invalidates the past-the-end iterator.<br/>
(Note: `args` can directly or indirectly refer to a value in `*this`.)<br/>
_Returns_: `back()`.<br/>
_Complexity_: Constant. Exactly one object of type `T` is constructed.

`void push_back(const T& x);`<br/>

_Effects_: Equivalent to:
```cpp
emplace_back(x);
```

`void push_back(T&& x);`<br/>

_Effects_: Equivalent to:
```cpp
emplace_back(std::move(x));
```

`template<container-compatible-range<T> R>`<br/>
`  void append_range(R&& rg);`

_Preconditions_: `T` is 
[EmplaceConstructible](https://en.cppreference.com/cpp/named_req/EmplaceConstructible) into `virtual_vector`
from `*std::ranges::begin(rg)`. 
The traversal of `rg` and the values obtained from it are unaffected by modifications to `*this`.<br/>
_Effects_: Appends elements constructed from the values spanned by `rg`.
Each iterator in the range `rg` is dereferenced exactly once.
If `rg` is not empty, invalidates the past-the-end iterator.<br/>
_Complexity_: Linear in `std::ranges::distance(rg)`.

`void pop_back();`

_Preconditions_: `empty()` is `false`.<br/>
_Effects_: Erases the last element. Invalidates pointers, references and iterators to the last element, as well as the past-the-end iterator.<br/>
_Throws_: Nothing.<br/>
_Complexity_: Constant.

`template<typename... Args>`<br/>
`  iterator emplace(const_iterator pos, Args&&... args);`

_Preconditions_: `T` is [EmplaceConstructible](https://en.cppreference.com/w/cpp/named_req/EmplaceConstructible) into `virtual_vector` from `args`,
[MoveInsertable](https://en.cppreference.com/w/cpp/named_req/MoveInsertable) into `virtual_vector`
and [MoveAssignable](https://en.cppreference.com/w/cpp/named_req/MoveAssignable). <br/>
_Effects_: Inserts an object of type `T` constructed with `std::forward<Args>(args)...` before `pos`.
Invalidates pointers, references and iterators at or after the insertion point, including the past-the-end iterator.<br/> 
(Note: `args` can directly or indirectly refer to a value in `*this`.)<br/>
_Returns_: An iterator that points to the new element.<br/>
_Complexity_: Linear in `std::distance(pos, end())`.

`iterator insert(const_iterator pos, const T& x);`

_Effects_: Equivalent to:
```cpp
emplace(pos, x);
```
_Returns_: An iterator that points to the new element.

`iterator insert(const_iterator pos, T&& x);`

_Effects_: Equivalent to:
```cpp
emplace(pos, std::move(x));
```
_Returns_: An iterator that points to the new element.

`iterator insert(const_iterator pos, size_type n, const T& x);`

_Preconditions_: `T` is [CopyInsertable](https://en.cppreference.com/w/cpp/named_req/CopyInsertable) into `virtual_vector`
and [CopyAssignable](https://en.cppreference.com/w/cpp/named_req/CopyAssignable). <br/>
_Effects_: Inserts `n` copies of `x` before `pos`. 
If `n != 0`, invalidates pointers, references and iterators at or after the insertion point, including the past-the-end iterator.<br/> 
(Note: `x` can be a reference to an element of `*this`.)<br/>
_Returns_: An iterator that points to the first element inserted into `*this`, or `pos` if `n == 0`.<br/>
_Complexity_: Linear in `std::distance(pos, end()) + n`.

`template<typename InputIterator>`<br/>
`  iterator insert(`<br/>
`    const_iterator pos, InputIterator first, InputIterator last);`

_Preconditions_: `T` is 
[EmplaceConstructible](https://en.cppreference.com/cpp/named_req/EmplaceConstructible) into `virtual_vector`
from `*first`, assignable from `*first`,
[MoveInsertable](https://en.cppreference.com/w/cpp/named_req/MoveInsertable) into `virtual_vector`,
[MoveConstructible](https://en.cppreference.com/w/cpp/named_req/MoveConstructible),
[MoveAssignable](https://en.cppreference.com/w/cpp/named_req/MoveAssignable),
and [Swappable](https://en.cppreference.com/cpp/named_req/Swappable).
The traversal of `[first, last)` and the values obtained from it are unaffected by modifications to `*this`.<br/>
_Effects_: Inserts elements constructed from the values spanned by `[first, last)` before `pos`.
Each iterator in the range `[first, last)` is dereferenced exactly once.
If `first != last`, invalidates pointers, references and iterators at or after the insertion point, including the past-the-end iterator.<br/>
_Returns_: An iterator that points to the first element inserted into `*this`, or `pos` if `first == last`.<br/>
_Complexity_: Linear in `std::distance(pos, end()) + std::distance(first, last)`.

`template<container-compatible-range<T> R>`<br/>
`  iterator insert_range(const_iterator pos, R&& rg);`

_Preconditions_: `T` is 
[EmplaceConstructible](https://en.cppreference.com/cpp/named_req/EmplaceConstructible) into `virtual_vector`
from `*std::ranges::begin(rg)`, assignable from `*std::ranges::begin(rg)`,
[MoveInsertable](https://en.cppreference.com/w/cpp/named_req/MoveInsertable) into `virtual_vector`,
[MoveConstructible](https://en.cppreference.com/w/cpp/named_req/MoveConstructible),
[MoveAssignable](https://en.cppreference.com/w/cpp/named_req/MoveAssignable),
and [Swappable](https://en.cppreference.com/cpp/named_req/Swappable).
The traversal of `rg` and the values obtained from it are unaffected by modifications to `*this`.<br/>
_Effects_: Inserts elements constructed from the values spanned by `rg` before `pos`.
Each iterator in the range `rg` is dereferenced exactly once.
If `rg` is not empty, invalidates pointers, references and iterators at or after the insertion point, including the past-the-end iterator.<br/>
_Returns_: An iterator that points to the first element inserted into `*this`, or `pos` if `rg` is empty.<br/>
_Complexity_: Linear in `std::distance(pos, end()) + std::ranges::distance(rg)`.

`iterator insert(const_iterator pos, std::initializer_list<T> il);`

_Effects_: Equivalent to:
```cpp
insert(pos, il.begin(), il.end());
```
_Returns_: An iterator that points to the first element inserted into `*this`, or `pos` if `il` is empty.

`iterator erase(const_iterator pos);`

_Preconditions_: `T` is [MoveAssignable](https://en.cppreference.com/w/cpp/named_req/MoveAssignable).
`pos` is a valid and dereferenceable iterator to `*this`.<br/>
_Effects_: Erases the element pointed to by `pos`.
Invalidates pointers, references and iterators at or after `pos`, including the past-the-end iterator.<br/>
_Returns_: An iterator that points to the element immediately following `pos` prior to the erasure, 
or `end()` if such element does not exist.<br/>
_Throws_: Nothing unless an exception is thrown by the assignment operator of `T`.<br/>
_Complexity_: Linear in `std::distance(pos, end())`.

`iterator erase(const_iterator first, const_iterator last);`

_Preconditions_: `T` is [MoveAssignable](https://en.cppreference.com/w/cpp/named_req/MoveAssignable).
`[first, last)` is a valid range in `*this`.<br/>
_Effects_: Erases the elements in the range `[first, last)`.
If `first != last`, invalidates pointers, references and iterators at or after `first`, including the past-the-end iterator.<br/>
_Returns_: An iterator that points to the element pointed to by `last` prior to the erasure, 
or `end()` if such element does not exist.<br/>
_Throws_: Nothing unless an exception is thrown by the assignment operator of `T`.<br/>
_Complexity_: Linear in `std::distance(first, end())`.


`void swap(virtual_vector& x)`<br/>
`  noexcept(`<br/>
`    std::allocator_traits<VirtualAllocator>::`<br/>
`      propagate_on_container_swap::value ||`<br/>
`    std::allocator_traits<VirtualAllocator>::is_always_equal::value);`

_Preconditions_: `std::allocator_traits<VirtualAllocator>::propagate_on_container_swap::value` is `true`
or `get_allocator() == x.get_allocator()`.<br/>
_Effects_: Exchanges the contents, maximum capacity and capacity of `*this` with those of `x`.
If `std::allocator_traits<VirtualAllocator>::propagate_on_container_swap::value` is `true`, swaps the allocators of `*this` and `x`.<br/>
_Throws_: Nothing.<br/>
_Complexity_: Constant.<br/>
_Remarks_: Pointers and references to elements of either container continue to refer to the same elements,
but as members of the other container. Iterators into either container, including past-the-end iterators,
remain valid and now behave as iterators into the other container.

`void clear() noexcept;`

_Effects_: Destroys all elements in `*this`.
If `empty()` is `false`, invalidates all references and pointers to elements of `*this`
and all iterators into `*this`, including the past-the-end iterator.<br/>
_Complexity_: Linear in `size()`.

#### Swap

`template<typename T, typename VirtualAllocator>`<br/>
`  void swap(`<br/>
`    virtual_vector<T, VirtualAllocator>& x,`<br/>
`    virtual_vector<T, VirtualAllocator>& y)`<br/>
`    noexcept(noexcept(x.swap(y)));`

_Effects_: Equivalent to:
```cpp
x.swap(y);
```

#### Erasure

`template<typename T, typename VirtualAllocator, typename U = T>`<br/>
`  typename virtual_vector<T, VirtualAllocator>::size_type`<br/>
`    erase(virtual_vector<T, VirtualAllocator>& x, const U& value);`

_Effects_: Equivalent to:
```cpp
const auto old_size = x.size();
x.erase(std::remove(x.begin(), x.end(), value), x.end());
return old_size - x.size();
```

`template<typename T, typename VirtualAllocator, typename Pred>`<br/>
`  typename virtual_vector<T, VirtualAllocator>::size_type`<br/>
`    erase_if(virtual_vector<T, VirtualAllocator>& x, Pred pred);`

_Effects_: Equivalent to:
```cpp
const auto old_size = x.size();
x.erase(std::remove_if(x.begin(), x.end(), pred), x.end());
return old_size - x.size();
```

#### Comparison

`template<typename T, typename VirtualAllocator>`<br/>
`  bool operator==(`<br/>
`    const virtual_vector<T, VirtualAllocator>& x,`<br/>
`    const virtual_vector<T, VirtualAllocator>& y);`

_Preconditions_: `T` is [EqualityComparable](https://en.cppreference.com/cpp/named_req/EqualityComparable).<br/>
_Returns_: `std::equal(x.begin(), x.end(), y.begin(), y.end())`.<br/>
_Complexity_: Constant if `x.size() != y.size()`, linear in `x.size()` otherwise.

`template<typename T, typename VirtualAllocator>`<br/>
`  bool operator!=(`<br/>
`    const virtual_vector<T, VirtualAllocator>& x,`<br/>
`    const virtual_vector<T, VirtualAllocator>& y);`

_Effects_: Equivalent to:
```cpp
return !(x == y);
```

`template<typename T, typename VirtualAllocator>`<br/>
`  bool operator<(`<br/>
`    const virtual_vector<T, VirtualAllocator>& x,`<br/>
`    const virtual_vector<T, VirtualAllocator>& y);`

_Preconditions_: `T` is [LessThanComparable](https://en.cppreference.com/cpp/named_req/LessThanComparable).<br/>
_Returns_: `std::lexicographical_compare(x.begin(), x.end(), y.begin(), y.end())`.<br/>
_Complexity_: Linear in `std::min(x.size(), y.size())`.

`template<typename T, typename VirtualAllocator>`<br/>
`  bool operator>(`<br/>
`    const virtual_vector<T, VirtualAllocator>& x,`<br/>
`    const virtual_vector<T, VirtualAllocator>& y);`

_Effects_: Equivalent to:
```cpp
return y < x;
```

`template<typename T, typename VirtualAllocator>`<br/>
`  bool operator<=(`<br/>
`    const virtual_vector<T, VirtualAllocator>& x,`<br/>
`    const virtual_vector<T, VirtualAllocator>& y);`

_Effects_: Equivalent to:
```cpp
return !(y < x);
```

`template<typename T, typename VirtualAllocator>`<br/>
`  bool operator>=(`<br/>
`    const virtual_vector<T, VirtualAllocator>& x,`<br/>
`    const virtual_vector<T, VirtualAllocator>& y);`

_Effects_: Equivalent to:
```cpp
return !(x < y);
```

`template<typename T, typename VirtualAllocator>`<br/>
`  auto operator<=>(`<br/>
`    const virtual_vector<T, VirtualAllocator>& x,`<br/>
`    const virtual_vector<T, VirtualAllocator>& y);`

_Preconditions_: Either `T` models
[`std::three_way_comparable`](https://en.cppreference.com/cpp/utility/compare/three_way_comparable),
or `operator<` is defined for values of type `const T` and establishes a total ordering.<br/>
_Returns_: <code class="language-cpp">std::lexicographical_compare_three_way(x.begin(), x.end(), y.begin(), y.end(), <a href="https://en.cppreference.com/cpp/standard_library/synth-three-way"><i>synth-three-way</i></a>)</code>.<br/>
_Complexity_: Linear in `std::min(x.size(), y.size())`.

## Bibliography

* Howard E. Hinnant, [Upgrading the Interface of Allocators using API Versioning](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2006/n1953.html), WG21 paper N1953 (2006).
* Dries Kimpe, Stefan Vandewalle and Stefaan Poedts, [EVector: An efficient vector implementation – Using virtual memory for improving memory](https://doi.org/10.1155/2006/690694), Scientific Programming, vol. 14, no. 2, pp. 45–59 (2006).
* Ion Gaztañaga, [Improving STL Allocators](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2006/n2045.html), WG21 paper N2045 (2006).
* Blaž Rojc and Matjaž Depolli, [A Resizable C++ Container using Virtual Memory](https://doi.org/10.5220/0010557104810488), Proceedings of the 16th International Conference on Software Technologies (ICSOFT), pp. 481–488 (2021).
* Ginger Bill, [Virtual Memory](https://www.gingerbill.org/article/2026/12/11/memory-allocation-strategies-007/), Memory Allocation Strategies, part 7 (2026).
* Wikipedia, [Virtual memory](https://en.wikipedia.org/wiki/Virtual_memory).
* Microsoft Learn, [Virtual Address Space](https://learn.microsoft.com/en-us/windows/win32/memory/virtual-address-space).
* Microsoft Learn, [`VirtualAlloc`](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualalloc) and [`VirtualFree`](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualfree).
* Linux manual pages, [`mmap` and `munmap`](https://man7.org/linux/man-pages/man2/mmap.2.html), [`mprotect`](https://man7.org/linux/man-pages/man2/mprotect.2.html) and [`madvise`](https://man7.org/linux/man-pages/man2/madvise.2.html).
