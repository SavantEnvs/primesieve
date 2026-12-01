// Fuzz the bulk C API of libprimesieve (include/primesieve.h):
// primesieve_generate_primes / generate_n_primes (every type enum, incl.
// invalid ones), count_{primes,twins,...,sextuplets} and nth_prime, with a
// fuzzed sieve size. Cross-checks generate_primes(UINT64) against
// count_primes on the same range, and nth_prime against generate_n_primes.
#include <primesieve.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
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

const uint64_t kMax = std::numeric_limits<uint64_t>::max();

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
    case 1: return v % 70000;           // around the 16-bit type limits
    case 2: return v % 10000000000000ull;
    case 4: return 4294967296ull - (v % 10000000ull); // around 2^32
    default: return v % 1000000000ull;
  }
}

uint64_t addSat(uint64_t a, uint64_t b)
{
  return (a > kMax - b) ? kMax : a + b;
}

void check(bool ok)
{
  if (!ok)
    __builtin_trap();
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  if (size < 4)
    return -1;
  Reader r{data, size};
  // Process-global settings: reset on every input.
  primesieve_set_num_threads(1);
  primesieve_set_sieve_size(r.u8() * 64);

  uint8_t op = r.u8();
  int type = static_cast<int8_t>(r.u8()) % 16; // -15..15, valid 0..13
  uint64_t start = pickStart(r);
  uint64_t dist = r.u64() % 1000001;
  uint64_t stop = addSat(start, dist);
  int64_t n = static_cast<int64_t>(r.u64() % 200001) - 100000; // |n| <= 1e5
  errno = 0;

  switch (op % 10)
  {
    case 0:
    {
      size_t sz = 12345;
      void* primes = primesieve_generate_primes(start, stop, &sz, type);
      if (!primes)
        check(sz == 0);
      primesieve_free(primes);
      break;
    }
    case 1:
    {
      uint64_t cnt = static_cast<uint64_t>(n < 0 ? -n : n) % 20001;
      void* primes = primesieve_generate_n_primes(cnt, start, type);
      primesieve_free(primes);
      break;
    }
    case 2:
    {
      size_t sz = 0;
      uint64_t* primes = static_cast<uint64_t*>(
          primesieve_generate_primes(start, stop, &sz, UINT64_PRIMES));
      uint64_t cnt = primesieve_count_primes(start, stop);
      if (primes && cnt != PRIMESIEVE_ERROR)
      {
        check(sz == cnt);
        for (size_t i = 0; i < sz; i++)
        {
          check(primes[i] >= start && primes[i] <= stop);
          if (i)
            check(primes[i] > primes[i - 1]);
        }
      }
      primesieve_free(primes);
      break;
    }
    case 3: primesieve_count_twins(start, stop); break;
    case 4: primesieve_count_triplets(start, stop); break;
    case 5: primesieve_count_quadruplets(start, stop); break;
    case 6: primesieve_count_quintuplets(start, stop); break;
    case 7: primesieve_count_sextuplets(start, stop); break;
    case 8:
    {
      // nth_prime(n, start): n > 0 -> n-th prime > start,
      // n < 0 -> n-th prime < start, n == 0 -> start if prime else next.
      primesieve_nth_prime(n, start);
      break;
    }
    default:
    {
      uint64_t cnt = 1 + static_cast<uint64_t>(n < 0 ? -n : n) % 5000;
      uint64_t* primes = static_cast<uint64_t*>(
          primesieve_generate_n_primes(cnt, start, UINT64_PRIMES));
      uint64_t nth = primesieve_nth_prime(static_cast<int64_t>(cnt), start == 0 ? 0 : start - 1);
      if (primes && nth != PRIMESIEVE_ERROR)
        check(primes[cnt - 1] == nth);
      primesieve_free(primes);
      break;
    }
  }
  return 0;
}
