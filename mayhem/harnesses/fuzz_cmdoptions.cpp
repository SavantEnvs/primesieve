// Fuzz the primesieve CLI option parser: parseOptions(argc, argv) from
// src/app/CmdOptions.cpp, which evaluates numeric arguments with
// calculator::eval<T>. The input is split on '\0' / '\n' into argv
// (argv[0] = "primesieve"). Only parsing is run; no sieving.
#include "CmdOptions.hpp"

#include <primesieve/primesieve_error.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <vector>

// help.cpp (not linked) prints usage and calls exit(); the CLI's
// parseOptions() calls help(1) only when argc <= 1. Throw instead so an
// unexpected call is a normal, caught error rather than a process exit.
void help(int exitCode)
{
  throw primesieve::primesieve_error("help(" + std::to_string(exitCode) + ")");
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  const size_t kMaxArgs = 16;
  std::vector<std::string> args;
  args.emplace_back("primesieve");
  std::string cur;
  for (size_t i = 0; i < size; i++)
  {
    char c = static_cast<char>(data[i]);
    if (c == '\0' || c == '\n')
    {
      args.push_back(cur);
      cur.clear();
      if (args.size() > kMaxArgs)
        break;
    }
    else
      cur.push_back(c);
  }
  if (args.size() <= kMaxArgs && !cur.empty())
    args.push_back(cur);

  // parseOptions() requires argc >= 2 (argc <= 1 means "print help and exit").
  if (args.size() < 2)
    return -1;

  std::vector<char*> argv;
  for (auto& a : args)
    argv.push_back(&a[0]);
  argv.push_back(nullptr);

  try
  {
    CmdOptions opts = parseOptions(static_cast<int>(args.size()), argv.data());
    // Touch the results so the parse is not optimized away.
    volatile size_t n = opts.numbers.size();
    volatile int64_t t = opts.timeout;
    (void) n; (void) t;
  }
  catch (const std::exception&)
  {
  }
  return 0;
}
