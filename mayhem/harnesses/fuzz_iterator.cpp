// Fuzz the prime iterators: primesieve::iterator (C++) and
// primesieve_iterator (C API). The input selects a start number, a stop_hint
// and a sieve size, then a stream of operations: next_prime, prev_prime,
// jump_to, clear. Checks that the returned primes move in the requested
// direction.
#include <primesieve.hpp>
#include <primesieve.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <limits>

namespace {

struct Reader
{
  const uint8_t* p;
  size_t n;
  uint8_t u8() { if (!n) return 0; n--; return *p++; }
  uint64_t u64()
  {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++)
      v = (v << 8) | u8();
    return v;
  }
};

// Keep executions fast: the sieving cost grows with sqrt(start), so starts
// stay below ~1e13. Starts near 2^64 need every sieving prime up to 2^32,
// several seconds per input under ASan, so they are not generated.
uint64_t pickStart(Reader& r)
{
  uint8_t mode = r.u8();
  uint64_t v = r.u64();
  switch (mode % 8)
  {
    case 0: return v % 1000;
    case 1: return v % 100000000ull;
    case 2: return v % 10000000000000ull;
    default: return v % 1000000000ull;
  }
}

uint64_t pickStopHint(Reader& r, uint64_t start)
{
  uint8_t mode = r.u8();
  uint64_t v = r.u64();
  switch (mode % 4)
  {
    case 0: return std::numeric_limits<uint64_t>::max();
    case 1: return v;
    default:
    {
      uint64_t d = v % 10000000ull;
      return (start > std::numeric_limits<uint64_t>::max() - d) ?
        std::numeric_limits<uint64_t>::max() : start + d;
    }
  }
}

void check(bool ok)
{
  if (!ok)
    __builtin_trap();
}

const int kMaxOps = 2000;

void runCpp(Reader& r)
{
  primesieve::iterator it;
  uint64_t start = pickStart(r);
  it.jump_to(start, pickStopHint(r, start));
  // last returned prime (0 = none since the last jump/clear)
  uint64_t last = 0;
  uint64_t lowBound = start;
  try
  {
    for (int i = 0; i < kMaxOps && r.n; i++)
    {
      uint8_t op = r.u8();
      unsigned reps = 1 + (op >> 3);
      switch (op & 7)
      {
        case 0: case 1: case 2:
          for (unsigned k = 0; k < reps; k++)
          {
            uint64_t p = it.next_prime();
            check(last ? p > last : p >= lowBound);
            last = p;
          }
          break;
        case 3: case 4:
          for (unsigned k = 0; k < reps; k++)
          {
            uint64_t p = it.prev_prime();
            if (p == 0)
            {
              // prev_prime() returns 0 for n <= 2 and the next
              // next_prime() returns 2 again: restart the ordering.
              last = 0;
              lowBound = 0;
              break;
            }
            check(last ? p < last : p <= lowBound);
            last = p;
          }
          break;
        case 5:
          start = pickStart(r);
          it.jump_to(start, pickStopHint(r, start));
          last = 0;
          lowBound = start;
          break;
        case 6:
          it.clear();
          last = 0;
          lowBound = 0;
          break;
        default:
          primesieve::set_sieve_size(r.u8() * 64);
          break;
      }
    }
  }
  catch (const std::exception&)
  {
    // primesieve_error: e.g. next_prime() beyond 2^64
  }
}

void runC(Reader& r)
{
  primesieve_iterator it;
  primesieve_init(&it);
  uint64_t start = pickStart(r);
  primesieve_jump_to(&it, start, pickStopHint(r, start));
  uint64_t last = 0;
  uint64_t lowBound = start;
  for (int i = 0; i < kMaxOps && r.n; i++)
  {
    uint8_t op = r.u8();
    unsigned reps = 1 + (op >> 3);
    bool error = false;
    switch (op & 7)
    {
      case 0: case 1: case 2:
        for (unsigned k = 0; k < reps; k++)
        {
          uint64_t p = primesieve_next_prime(&it);
          if (p == PRIMESIEVE_ERROR) { error = true; break; }
          check(last ? p > last : p >= lowBound);
          last = p;
        }
        break;
      case 3: case 4:
        for (unsigned k = 0; k < reps; k++)
        {
          uint64_t p = primesieve_prev_prime(&it);
          if (p == PRIMESIEVE_ERROR) { error = true; break; }
          if (p == 0)
          {
            // see runCpp(): 0 below 2, then next_prime() returns 2 again
            last = 0;
            lowBound = 0;
            break;
          }
          check(last ? p < last : p <= lowBound);
          last = p;
        }
        break;
      case 5:
        start = pickStart(r);
        primesieve_jump_to(&it, start, pickStopHint(r, start));
        last = 0;
        lowBound = start;
        break;
      case 6:
        primesieve_clear(&it);
        last = 0;
        lowBound = 0;
        break;
      default:
        primesieve_set_sieve_size(r.u8() * 64);
        break;
    }
    if (error)
      break;
  }
  primesieve_free_iterator(&it);
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  if (size < 2)
    return -1;
  Reader r{data, size};
  // Process-global settings: reset on every input.
  primesieve::set_num_threads(1);
  primesieve::set_sieve_size(r.u8() * 64);
  errno = 0;
  if (r.u8() & 1)
    runC(r);
  else
    runCpp(r);
  return 0;
}
