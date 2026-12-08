/* Introductory example to boost::container::virtual_vector.
 *
 * Copyright 2026 Joaquin M Lopez Munoz.
 * Distributed under the Boost Software License, Version 1.0.
 * (See accompanying file LICENSE_1_0.txt or copy at
 * http://www.boost.org/LICENSE_1_0.txt)
 */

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
