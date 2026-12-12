/* String pooling.
 *
 * Copyright 2026 Joaquin M Lopez Munoz.
 * Distributed under the Boost Software License, Version 1.0.
 * (See accompanying file LICENSE_1_0.txt or copy at
 * http://www.boost.org/LICENSE_1_0.txt)
 */

#include <algorithm>
#include <boost/container/virtual_vector.hpp>
#include <boost/utility/string_view.hpp>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

/* string_pool stores C strings on demand in contiguous storage with
 * stable addresses, avoiding individual memory allocations for strings.
 * Related data structures are commonly used in compilers and linkers
 * (see for instance llvm::StringSaver or ELF string tables).
 */

class string_pool
{
public:
  explicit string_pool(std::size_t max_bytes): data_(max_bytes) {}

  boost::string_view add(const std::string& s)
  {
    auto offset = data_.size();
    data_.insert(data_.end(), s.c_str(), s.c_str() + s.size() + 1);
    return {data_.data() + offset, s.size()};
  }

  const char* data() const { return data_.data(); }
  std::size_t size() const { return data_.size(); }

private:
  boost::container::virtual_vector<char> data_;
};

int main()
{
  string_pool pool(100 * 1000 * 1000);
  std::vector<boost::string_view> index;

  for(auto x: {"hello", "boost", "container", "virtual_vector"}) {
    index.push_back(pool.add(x));
  }

  std::sort(index.begin(), index.end());
  for(auto x: index) std::cout << x << '\n';
}
