// Fuzz the arithmetic expression parser in the public header
// <primesieve/calculator.hpp> (calculator::eval<T>), which the primesieve
// CLI uses for every numeric argument. Byte 0 selects the integer type,
// the rest is the expression.
#include <primesieve/calculator.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>

template <typename T>
static void run(const std::string& expr)
{
  try
  {
    volatile T r = calculator::eval<T>(expr);
    (void) r;
  }
  catch (const std::exception&)
  {
  }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  if (size < 1)
    return -1;
  std::string expr(reinterpret_cast<const char*>(data + 1), size - 1);
  switch (data[0] % 6)
  {
    case 0: run<int>(expr); break;
    case 1: run<int64_t>(expr); break;
    case 2: run<uint32_t>(expr); break;
    case 3: run<uint64_t>(expr); break;
#if defined(__SIZEOF_INT128__)
    case 4: run<__int128_t>(expr); break;
    case 5: run<__uint128_t>(expr); break;
#else
    default: run<int64_t>(expr); break;
#endif
  }
  return 0;
}
