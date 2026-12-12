/* Latency-sensitive running statistics.
 *
 * Copyright 2026 Joaquin M Lopez Munoz.
 * Distributed under the Boost Software License, Version 1.0.
 * (See accompanying file LICENSE_1_0.txt or copy at
 * http://www.boost.org/LICENSE_1_0.txt)
 */

#include <boost/accumulators/accumulators.hpp>
#include <boost/accumulators/statistics/stats.hpp>
#include <boost/accumulators/statistics/mean.hpp>
#include <boost/accumulators/statistics/variance.hpp>
#include <boost/container/virtual_vector.hpp>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <random>
#include <vector>

/* Simulated scenario: numeric data are being appended to a vector and
 * their running statistics (mean and variance) calculated in real time
 * with Boost.Accumulators. These statistics must be displayed every 1 ms,
 * ideally without skipping any frames.
 */

template<typename Vector>
void run(Vector& v, std::size_t n)
{
  namespace ba = boost::accumulators;
  using clock = std::chrono::steady_clock;

  const auto period = std::chrono::milliseconds(1);

  ba::accumulator_set<
    double,
    ba::stats<ba::tag::mean, ba::tag::variance>> acc;

  std::minstd_rand rng(42);
  std::size_t      frames = 0, skipped = 0;
  volatile double  display_mean = 0, display_variance = 0;

  auto start = clock::now();
  auto next_frame = start + period;

  for(std::size_t i = 0; i < n; ++i) {
    double x = (double)(rng()) / rng.max();
    v.push_back(x);
    acc(x);

    auto now = clock::now();
    if(now >= next_frame) {
      auto missed = (now - next_frame) / period;
      skipped += (std::size_t)(missed);
      next_frame += (missed + 1) * period;

      // We simulate data display by writing to volatile variables.
      display_mean = ba::mean(acc);
      display_variance = ba::variance(acc);

      ++frames;
    }
  }

  auto elapsed = 
    std::chrono::duration<double, std::milli>(clock::now() - start).count();

  std::cout << "  time: " << elapsed << " ms\n"
            << "  frames displayed: " << frames << "\n"
            << "  frames skipped:   " << skipped << "\n"
            << "  last display: " 
            << display_mean << ", " << display_variance << "\n"
            << "  final stats:  "
            << ba::mean(acc) << ", " << ba::variance(acc) << "\n";
}

int main()
{
  const std::size_t n = 2 * 1000 * 1000;

  {
    std::cout << "std::vector\n";
    std::vector<double> v;
    run(v, n);
  }
  {
    std::cout << "virtual_vector\n";
    boost::container::virtual_vector<double> v(100 * 1000 * 1000);
    run(v, n);
  }
}
