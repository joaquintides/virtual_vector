/* Benchmark of boost::container::virtual_vector::push_back against
 * std::vector::push_back.
 * 
 * Copyright 2026 Joaquin M Lopez Munoz.
 * Distributed under the Boost Software License, Version 1.0.
 * (See accompanying file LICENSE_1_0.txt or copy at
 * http://www.boost.org/LICENSE_1_0.txt)
 */

#include <algorithm>
#include <boost/config.hpp>
#include <boost/container/virtual_vector.hpp>
#include <boost/type_index.hpp>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <numeric>
#include <vector>

#if defined(BOOST_CONTAINER_VIRTUAL_ALLOCATOR_POSIX)
#include <sys/mman.h>
#include <unistd.h>
#elif defined(BOOST_CONTAINER_VIRTUAL_ALLOCATOR_WINDOWS)
#include <windows.h>
#endif

using clock_type = std::chrono::steady_clock;
using samples = std::vector<double>; /* ms */

template<typename Duration>
double to_millis(Duration d)
{
  using millis = std::chrono::duration<double, std::milli>;
  return std::chrono::duration_cast<millis>(d).count();
}

double median(samples s)
{
  std::sort(s.begin(), s.end());
  const auto pos = (s.size() - 1) / 2;
  return s[pos];
}

double minimum(const samples& s)
{
  return *std::min_element(s.begin(), s.end());
}

template<typename T>
auto make(std::vector<T>*) 
{
  return std::vector<T>{}; 
}

template<typename T>
auto make(boost::container::virtual_vector<T>*)
{
  return boost::container::virtual_vector<T>{100'000'000}; 
}

template<typename Vector>
auto make() { return make((Vector*)nullptr); }

void make_cold(void* p, std::size_t n)
{
#if defined(BOOST_CONTAINER_VIRTUAL_ALLOCATOR_POSIX)
  const auto page = std::size_t(sysconf(_SC_PAGESIZE));
  const auto first = reinterpret_cast<std::uintptr_t>(p);
  const auto last = first + n;
  const auto b = ((first + page - 1) / page) * page;
  const auto e = (last / page) * page;
#if defined(__APPLE__) && defined(__MACH__)
  if(b < e && mmap(
    reinterpret_cast<void*>(b), e - b, PROT_READ | PROT_WRITE,
    MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0) == MAP_FAILED) {
    std::abort();
  }
#else
  if(b < e && madvise(
    reinterpret_cast<void*>(b), e - b, MADV_DONTNEED) != 0) {
    std::abort();
  }
#endif
#elif defined(BOOST_CONTAINER_VIRTUAL_ALLOCATOR_WINDOWS)
  SYSTEM_INFO si;
  GetSystemInfo(&si);
  const auto page = std::size_t(si.dwPageSize);
  const auto first = reinterpret_cast<std::uintptr_t>(p);
  const auto last = first + n;
  const auto b = ((first + page - 1) / page) * page;
  const auto e = (last / page) * page;
  if(b < e && DiscardVirtualMemory(
    reinterpret_cast<void*>(b), e - b) != ERROR_SUCCESS) {
    std::abort();
  }
#endif
}

template<typename Vector>
void make_cold(Vector& v, std::size_t n)
{
  make_cold(v.data(), n * sizeof(typename Vector::value_type));
}

template<typename Vector>
void touch(Vector& v)
{
  volatile auto a =
    std::accumulate(v.begin(), v.end(), std::uint64_t{0});
  (void)a;
}

template<typename Vector>
void push_n(Vector& v, std::size_t n)
{
  for(std::size_t i = 0; i < n; ++i) v.push_back(static_cast<int>(i));
}

template<typename Vector>
struct cold_growth
{
  BOOST_NOINLINE auto operator()(std::size_t n) const
  {
    auto v = make<Vector>();
    const auto t0 = clock_type::now();
    push_n(v, n);
    const auto t1 = clock_type::now();
    touch(v);
    v.clear();
    make_cold(v, n);
    return t1 - t0;
  }
};

template<typename Vector>
struct warm_growth
{
  BOOST_NOINLINE auto operator()(std::size_t n) const
  {
    auto v = make<Vector>();
    const auto t0 = clock_type::now();
    push_n(v, n);
    const auto t1 = clock_type::now();
    touch(v);
    return t1 - t0;
  }
};

template<typename Vector>
struct cold_reserve
{
  BOOST_NOINLINE auto operator()(std::size_t n) const
  {
    auto v = make<Vector>();
    const auto t0 = clock_type::now();
    v.reserve(n);
    const auto t1 = clock_type::now();
    make_cold(v, n);
    const auto t2 = clock_type::now();
    push_n(v, n);
    const auto t3 = clock_type::now();
    touch(v);
    return (t1 - t0) + (t3 - t2);
  }
};

template<typename Vector>
struct warm_reserve
{
  BOOST_NOINLINE auto operator()(std::size_t n) const
  {
    auto v = make<Vector>();
    const auto t0 = clock_type::now();
    v.reserve(n);
    push_n(v, n);
    const auto t1 = clock_type::now();
    touch(v);
    return t1 - t0;
  }
};

template<typename Vector>
clock_type::duration push_n_max_latency(Vector& v, std::size_t n)
{
  clock_type::duration max_latency{};
  for(std::size_t i = 0; i < n; ++i) {
    const auto t0 = clock_type::now();
    v.push_back(static_cast<int>(i));
    const auto latency = clock_type::now() - t0;
    if(latency > max_latency) max_latency = latency;
  }
  return max_latency;
}

template<typename Vector>
struct cold_growth_max_latency
{
  BOOST_NOINLINE auto operator()(std::size_t n) const
  {
    auto v = make<Vector>();
    const auto latency = push_n_max_latency(v, n);
    touch(v);
    v.clear();
    make_cold(v, n);
    return latency;
  }
};

template<template<typename...> class Op, typename T, typename Stat>
void row(std::size_t n, std::size_t tries, Stat stat)
{
  using std_vector = std::vector<T>;
  using vrt_vector = boost::container::virtual_vector<T>;

  samples s1, s2;
  for(std::size_t i = 0; i < tries; ++i) {
    if(i % 2) {
      s1.push_back(to_millis(Op<std_vector>{}(n)));
      s2.push_back(to_millis(Op<vrt_vector>{}(n)));
    }
    else {
      s2.push_back(to_millis(Op<vrt_vector>{}(n)));
      s1.push_back(to_millis(Op<std_vector>{}(n)));
    }
  }
  auto m1 = stat(s1), m2 = stat(s2);
  std::cout << n << ";" << m1 << ";" << m2 << ";" << m2 / m1 << std::endl;
}

template<template<typename...> class Op, typename T, typename Stat>
void table(const char* label, Stat stat)
{
  std::cout << label << "\n";
  std::cout << "n; std::vector; virtual_vector; vrt/std\n";
  std::size_t tries = 41;
  for(const std::size_t n: {10'000, 100'000, 1'000'000, 10'000'000}) {
    row<Op, T>(n, tries, stat);
    tries -= 10;
  }
}

template<typename T>
void benchmark()
{
  constexpr std::size_t tries = 11;

  std::cout << "value_type = " 
            << boost::typeindex::type_id<T>().pretty_name() << "\n";
  table<cold_growth,  T>("cold growth",  median);
  table<warm_growth,  T>("warm growth",  median);
  table<cold_reserve, T>("cold reserve", median);
  table<warm_reserve, T>("warm reserve", median);

  table<cold_growth_max_latency, T>("cold growth, max latency", minimum);

  std::cout << "\n";
}

struct big_object
{
  big_object(int n):
    data{double(n), double(n + 1), double(n + 2), double(n + 3)} {}

  operator int() const { return (int)data[0]; }

  double data[4];
};

int main()
{
  benchmark<int>();
  benchmark<big_object>();
}
