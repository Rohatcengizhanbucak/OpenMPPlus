#pragma once

#include <sstream>
#include <stdexcept>
#include <string>

namespace omp_plus::tests
{
class Failure final : public std::runtime_error
{
  public:
    using std::runtime_error::runtime_error;
};

inline void require(bool condition, const char* expression, const char* file, int line)
{
    if (condition)
        return;

    std::ostringstream message;
    message << file << ':' << line << " requirement failed: " << expression;
    throw Failure(message.str());
}
} // namespace omp_plus::tests

#define OMP_REQUIRE(expression)                                                                    \
    ::omp_plus::tests::require(!!(expression), #expression, __FILE__, __LINE__)
