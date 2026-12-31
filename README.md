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

```sh
make build
./build/fling-lang script.fling   # run files
```

Das komplette Plain-Config-Beispiel läuft mit:

```sh
make runplain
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

## Android NDK embedding

Fling can be added directly to an Android NDK CMake project with
`add_subdirectory`. Android builds default to a shared `libfling.so`, build
only the library, and disable the optional curl and DLL/FFI modules because
the NDK does not provide curl or libffi by default.

In the app module's `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.16)
project(jni_native LANGUAGES C CXX)

add_subdirectory(path/to/fling fling)

add_library(jni_native SHARED jni_bridge.cpp)
target_link_libraries(jni_native PRIVATE fling)
```

The Android Gradle module should use the CMake file:

```kotlin
android {
    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
        }
    }
}
```

The C API is available from `cpp/fling.h` and exports `runCodeC(const char*)`,
returning `true` on success and `false` for null input or a Fling error.
`jni_bridge.cpp` can call it directly, or use `fling_low_level.hpp` for the
C++ VM API.

To keep the static Android target instead:

```cmake
set(FLING_ANDROID_SHARED OFF CACHE BOOL "" FORCE)
add_subdirectory(path/to/fling fling)
```

To use the optional curl or DLL/FFI modules on Android, provide matching
Android-compatible curl/libffi dependencies and configure:

```cmake
set(FLING_ANDROID_DISABLE_CURL OFF CACHE BOOL "" FORCE)
set(FLING_ANDROID_DISABLE_FFI OFF CACHE BOOL "" FORCE)
add_subdirectory(path/to/fling fling)
```

The complete executable example is at
[`examples/low_level_std.cpp`](examples/low_level_std.cpp).

## TODO

- Index-based parser (currently O(n^2))
- Assignment to array elements and object properties
- Bit shift operators
- Docs
