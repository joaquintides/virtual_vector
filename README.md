# Virtual vector

> [!NOTE]
> `boost::container::vector` is not an official part of Boost.Container. It will we proposed for inclusion through a formal review process.

[![CI](https://github.com/joaquintides/virtual_vector/actions/workflows/ci.yml/badge.svg?branch=develop)](https://github.com/joaquintides/virtual_vector/actions/workflows/ci.yml)
[![BSL 1.0](https://img.shields.io/badge/license-BSL_1.0-blue.svg)](https://www.boost.org/users/license.html) <img alt="C++11 required" src="https://img.shields.io/badge/standard-C%2b%2b11-blue.svg"> <img alt="Header-only library" src="https://img.shields.io/badge/build-header--only-blue.svg">

`boost::container::virtual_vector` is a `std::vector`-like container
that grows its buffer dynamically without changing its base address or relocating existing elements.
To achieve this, `virtual_vector` relies on a so-called _virtual allocator_ that encapsulates
the underlying operating system's virtual memory facilities. For large numbers of elements, 
`virtual_vector` can grow significantly faster than `std::vector`, while greatly reducing the latency 
spikes associated with reallocation.

## Introduction

Suppose we want to store a large incoming stream of data of unknown size, efficiently
and without wasting memory. The obvious solution, namely using a `std::vector` where
data is pushed back as it comes, has the penalty that dynamic growth incurs
relocation of existing elements as capacity is exhausted: this cost is amortized across
the entire operation, but induces very large latency spikes; moreover, references and
iterators to existing elements are not stable during population.

By contrast, this is how dynamic growth looks like with `boost::container::virtual_vector`:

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
would be hugely wasteful if not outright impossible in most machines, but merely
establishing an upper bound on the capacity of the `virtual_vector`. 
Under the hood, a contiguous region of _virtual address space_ large enough to hold 
10 billion elements (40 GB in this example) is reserved, but memory is committed 
incrementally as elements are inserted.
