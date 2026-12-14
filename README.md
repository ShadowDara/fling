# Fling

<!--

zig c++ .\src\main.cpp .\src\frontend\ast.cpp .\src\frontend\lexer.cpp .\src\frontend\parser.cpp -o fling.exe
.\fling

zig c++ test/test_parser.cpp src/*.cpp -o tests
.\tests

zig c++ test.cpp -o wintest.exe
.\wintest

-->

fling is my first attempt at writing a programming language.
It is a work in progress, and is not yet ready for use.
The language is designed to be simple and easy to learn,
while still being powerful enough to be used for a wide
range of applications, but mainly be used for file
manipulation and scripting.

**BUT The language is still in the early stages of development.**

## Quick start

> **Note:** the current source does not compile (see `Fling – Fehleranalyse.md`, K1).

```sh
make build
./build/fling-lang script.fling   # run files
```

```fling
import("@base")

fn double(x) { x * 2 }
println(double(21))
```

See `Features.md` for an overview and `fling-language-spec.md` for details.

## C++ embedding

Include `cpp/fling_low_level.hpp` to manage a VM directly, execute Fling code in
it, and read values back:

```cpp
#include "fling_low_level.hpp"

auto vm = fling::low_level::createVM();
fling::low_level::execute(vm, R"(
    let host = "localhost";
    let port = 8080;
)");

auto host = fling::low_level::getValue(vm, "host");
if (host && host->type == fling::runtime::RuntimeVal::Type::String)
{
    // host->str contains the Fling string value.
}
```

Pure Fling code can be registered as a std part as well:

```cpp
fling::low_level::addStdFlingPart("fling_helpers", R"(
    fn doubleNumber(x) {
        x * 2
    }
)");

fling::low_level::execute(vm, R"(
    import("@fling_helpers");
    print(doubleNumber(21));
)");
```

`getValue` returns `std::nullopt` when the variable does not exist. Otherwise,
it returns a copy of the low-level `RuntimeVal`, whose `type` and corresponding
value field can be inspected.

Additional C++ functions can be registered together under one Fling
standard-library import name:

```cpp
#include "fling_low_level.hpp"

auto vm = fling::low_level::createVM();

fling::low_level::addStdNativePart("host", {
    {
        "hostGreeting",
        [](const std::vector<fling::runtime::RuntimeVal>& args,
           std::shared_ptr<fling::runtime::envirment::Environment>) {
            return fling::runtime::RuntimeVal::String(
                args.empty() ? "hello" : "hello " + args[0].str);
        }
    },
    {
        "hostName",
        [](const std::vector<fling::runtime::RuntimeVal>&,
           std::shared_ptr<fling::runtime::envirment::Environment>) {
            return fling::runtime::RuntimeVal::String("example-host");
        }
    }
});

fling::low_level::execute(vm, R"(
    import("@host");
    print(hostGreeting("from C++"));
    print(hostName());
)");
```

The complete executable example is at
[`examples/low_level_std.cpp`](examples/low_level_std.cpp).

## TODO

- Fix the build and the critical bugs K1-K5
- Index-based parser (currently O(n^2))
- Assignment to array elements and object properties
- Bit shift operators
- Docs
