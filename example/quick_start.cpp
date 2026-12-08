/* Compile and run to check that all dependencies of
 * boost::container::virtual_vector are available.
 *
 * Copyright 2026 Joaquin M Lopez Munoz.
 * Distributed under the Boost Software License, Version 1.0.
 * (See accompanying file LICENSE_1_0.txt or copy at
 * http://www.boost.org/LICENSE_1_0.txt)
 */

#include <boost/container/virtual_vector.hpp>
#include <iostream>

int main()
{
  using boost::container::virtual_vector;

  virtual_vector<int> v(10000);
  for(int i = 0; i < 1000; ++i) v.push_back(i);
  v.insert(v.begin(), -1);
  if(v.size() != 1001) return 1;

#if !defined(BOOST_CONTAINER_VIRTUAL_VECTOR_NO_RANGES)
  virtual_vector<int> v2(20000, boost::container::from_range, v);
  if(v2 != v) return 1;
#endif

  std::cout << "Congrats, boost::container::virtual_vector is working\n";
}
