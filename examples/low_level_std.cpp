#include "fling_low_level.hpp"

#include <cctype>
#include <iostream>
#include <vector>

int main()
{
    auto vm = fling::low_level::createVM();

    fling::low_level::addStdNativePart("host", {
        {
            "hostGreeting",
            [](const std::vector<fling::runtime::RuntimeVal>& args,
               std::shared_ptr<fling::runtime::envirment::Environment>)
                -> fling::runtime::RuntimeVal {
                if (args.empty())
                {
                    return fling::runtime::RuntimeVal::String("hello");
                }
                return fling::runtime::RuntimeVal::String(
                    "hello " + args[0].str);
            }
        },
        {
            "hostUpper",
            [](const std::vector<fling::runtime::RuntimeVal>& args,
               std::shared_ptr<fling::runtime::envirment::Environment>)
                -> fling::runtime::RuntimeVal {
                if (args.empty() || args[0].type !=
                    fling::runtime::RuntimeVal::Type::String)
                {
                    return fling::runtime::RuntimeVal::String("");
                }
                std::string value = args[0].str;
                for (char& ch : value)
                {
                    ch = static_cast<char>(std::toupper(
                        static_cast<unsigned char>(ch)));
                }
                return fling::runtime::RuntimeVal::String(value);
            }
        }
    });

    fling::low_level::execute(vm, R"(
        import("@host")
        print(hostGreeting("from C++"))
        print(hostUpper("multiple functions"))
    )");

    fling::low_level::addStdFlingPart("fling_helpers", R"(
        fn doubleNumber(x) {
            x * 2
        }

        fn doubleNumberr(x) {
            x * 2
        }
    )");

    fling::low_level::execute(vm, R"(
        import("@fling_helpers")
        print(doubleNumber(21))
        print(doubleNumberr(21))
    )");

    fling::low_level::addStdValue(
        vm,
        "hostName",
        fling::runtime::RuntimeVal::String("example-host"));

    auto hostName = fling::low_level::getValue(vm, "hostName");
    if (hostName)
    {
        std::cout << "C++ read hostName: " << hostName->str << '\n';
    }

    return 0;
}
