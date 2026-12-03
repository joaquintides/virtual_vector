/* Copyright 2026 Joaquin M Lopez Munoz.
 * Distributed under the Boost Software License, Version 1.0.
 * (See accompanying file LICENSE_1_0.txt or copy at
 * http://www.boost.org/LICENSE_1_0.txt)
 */

#include <boost/config.hpp>
#include <boost/config/workaround.hpp>
#include <boost/container/virtual_allocator.hpp>
#include <boost/core/allocator_access.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/core/lightweight_test_trait.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <new>

void test_is_always_equal()
{
  using allocator_type = boost::container::virtual_allocator<int>;

#if !BOOST_WORKAROUND(BOOST_LIBSTDCXX_VERSION, < 60000)
  BOOST_TEST_TRAIT_TRUE((
    std::allocator_traits<allocator_type>::is_always_equal));
#endif

  BOOST_TEST_TRAIT_TRUE((
    boost::allocator_is_always_equal_t<allocator_type>));
}

void test_empty()
{
  using allocator_type = boost::container::virtual_allocator<int>;

  allocator_type                     al;
  allocator_type::reservation_handle h;

  BOOST_TEST(!h);
  BOOST_TEST(al.data(h) == nullptr);
  BOOST_TEST_EQ(al.size(h), 0u);

  h = al.reserve(0);
  BOOST_TEST(!h);
  h = al.resize(h, 0, 0);
  BOOST_TEST(!h);
  BOOST_TEST_EQ(al.size(h), 0u);
  al.release(h, 0);

  h = al.reserve(1);
  BOOST_TEST(h);
  BOOST_TEST_EQ(al.size(h), 0u);
  al.release(h, 1);
}

static const auto retrieved_page_size = 
  boost::container::virtual_allocator_detail::page_size();

void test_rounding()
{
  struct three_bytes
  {
    char bytes[3];
  };
  using allocator_type = boost::container::virtual_allocator<three_bytes>;

  const auto     n = retrieved_page_size / sizeof(three_bytes) + 2;
  allocator_type al;
  auto           h = al.reserve(n);

  BOOST_TEST(h);
  h = al.resize(h, n, 1);
  BOOST_TEST_EQ(al.size(h), retrieved_page_size / sizeof(three_bytes));
  h = al.resize(h, n, n);
  BOOST_TEST_EQ(al.size(h), n);
  al.release(h, n);
}

void test_resize()
{
  using allocator_type = boost::container::virtual_allocator<char>;

  const auto     n = 3 * retrieved_page_size + 17;
  allocator_type al;
  auto           h = al.reserve(n);
  auto           p = al.data(h);

  BOOST_TEST(h);
  BOOST_TEST(p != nullptr);
  BOOST_TEST_EQ(al.size(h), 0u);

  h = al.resize(h, n, 1);
  BOOST_TEST_EQ(al.size(h), retrieved_page_size);
  BOOST_TEST(al.data(h) == p);
  p[0] = 'a';
  p[retrieved_page_size - 1] = 'b';

  h = al.resize(h, n, retrieved_page_size + 1);
  BOOST_TEST_EQ(al.size(h), 2 * retrieved_page_size);
  BOOST_TEST(al.data(h) == p);
  BOOST_TEST_EQ(p[0], 'a');
  BOOST_TEST_EQ(p[retrieved_page_size - 1], 'b');
  p[retrieved_page_size] = 'c';
  p[2 * retrieved_page_size - 1] = 'd';

  h = al.resize(h, n, 3 * retrieved_page_size + 1);
  BOOST_TEST_EQ(al.size(h), n);
  BOOST_TEST(al.data(h) == p);
  p[3 * retrieved_page_size] = 'e';
  p[n - 1] = 'f';

  h = al.resize(h, n, retrieved_page_size + 1);
  BOOST_TEST_EQ(al.size(h), 2 * retrieved_page_size);
  BOOST_TEST_EQ(p[retrieved_page_size], 'c');
  BOOST_TEST_EQ(p[2 * retrieved_page_size - 1], 'd');

  h = al.resize(h, n, 0);
  BOOST_TEST_EQ(al.size(h), 0u);
  BOOST_TEST(al.data(h) == p);

  h = al.resize(h, n, n);
  BOOST_TEST_EQ(al.size(h), n);
  BOOST_TEST(al.data(h) == p);
  p[0] = 'x';
  p[retrieved_page_size] = 'y';
  p[n - 1] = 'z';
  BOOST_TEST_EQ(p[0], 'x');
  BOOST_TEST_EQ(p[retrieved_page_size], 'y');
  BOOST_TEST_EQ(p[n - 1], 'z');

  al.release(h, n);
}

void test_alignment()
{
#if !BOOST_WORKAROUND(BOOST_GCC, < 70000)
  /* GCC <= 6 doesn't support alignments this large */

  struct alignas(8192) over_aligned
  {
    char data[8192];
  };
  using allocator_type = boost::container::virtual_allocator<over_aligned>;

  allocator_type    al;
  const std::size_t n = 3;
  auto              h = al.reserve(n);
  auto              p = al.data(h);

  BOOST_TEST(h);
  BOOST_TEST(p != nullptr);
  BOOST_TEST_EQ(
    reinterpret_cast<std::uintptr_t>(p) % alignof(over_aligned), 0u);

  h = al.resize(h, n, 2);
  BOOST_TEST_GE(al.size(h), 2u);
  BOOST_TEST(al.data(h) == p);
  ::new (static_cast<void*>(p)) over_aligned;
  ::new (static_cast<void*>(p + 1)) over_aligned;
  p[0].data[0] = 'a';
  p[1].data[0] = 'b';
  BOOST_TEST_EQ(p[0].data[0], 'a');
  BOOST_TEST_EQ(p[1].data[0], 'b');

  p[1].~over_aligned();
  h = al.resize(h, n, 1);
  BOOST_TEST_GE(al.size(h), 1u);
  BOOST_TEST_EQ(p[0].data[0], 'a');

  p[0].~over_aligned();
  h = al.resize(h, n, 0);
  BOOST_TEST_EQ(al.size(h), 0u);
  h = al.resize(h, n, n);
  BOOST_TEST_EQ(al.size(h), n);
  BOOST_TEST(al.data(h) == p);
  ::new (static_cast<void*>(p + 2)) over_aligned;
  p[2].data[0] = 'c';
  BOOST_TEST_EQ(p[2].data[0], 'c');
  p[2].~over_aligned();

  al.release(h, n);
#endif
}

void test_large_alignment()
{
  /* Such a large alignment as 128 * 1024 is not even supported by most
   * compilers, so we white-box test it. Exercises internal code branches
   * not visited for smaller alignments.
   */

  namespace detail = boost::container::virtual_allocator_detail;

  const std::size_t alignment = 128 * 1024;
  const auto        bytes = 3 * alignment;
  const auto        p = detail::reserve(bytes, alignment);

  BOOST_TEST(p != nullptr);
  BOOST_TEST_EQ(reinterpret_cast<std::uintptr_t>(p) % alignment, 0u);
  const auto committed = detail::commit(p, alignment);
  BOOST_TEST(committed);
  auto data = static_cast<char*>(p);
  data[0] = 'a';
  data[alignment - 1] = 'b';
  BOOST_TEST_EQ(data[0], 'a');
  BOOST_TEST_EQ(data[alignment - 1], 'b');
  detail::decommit(p, alignment);
  const auto recommitted = detail::commit(p, alignment);
  BOOST_TEST(recommitted);
  data[0] = 'c';
  BOOST_TEST_EQ(data[0], 'c');
  detail::release(p, bytes, alignment);
}

void test_limits()
{
  using allocator_type = boost::container::virtual_allocator<char>;

  allocator_type al;
  BOOST_TEST_THROWS(
    (void)al.reserve((std::numeric_limits<std::size_t>::max)()),
    std::bad_alloc);
}

int main()
{
  test_is_always_equal();
  test_empty();
  test_rounding();
  test_resize();
  test_alignment();
  test_large_alignment();
  test_limits();

  return boost::report_errors();
}
