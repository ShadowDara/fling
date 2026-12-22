#pragma once

#ifndef TEST_HPP
#define TEST_HPP

#include <exception>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "frontend/ast.hpp"
#include "frontend/lexer.hpp"
#include "frontend/parser.hpp"

namespace fling::test
{
    struct TestCase
    {
        std::string name;
        std::function<void()> function;
    };

    inline std::vector<TestCase>& test_cases()
    {
        static std::vector<TestCase> cases;
        return cases;
    }

    inline int register_test(const std::string& name, std::function<void()> function)
    {
        test_cases().push_back({name, std::move(function)});
        return 0;
    }

    inline void expect(bool condition, const char* expression, const char* file, int line)
    {
        if (!condition)
        {
            throw std::runtime_error(std::string(file) + ":" + std::to_string(line) +
                                     ": EXPECT(" + expression + ") failed");
        }
    }

    inline int run_all_tests()
    {
        int failures = 0;

        for (const auto& test : test_cases())
        {
            try
            {
                test.function();
                std::cout << "[OK] " << test.name << '\n';
            }
            catch (const std::exception& error)
            {
                ++failures;
                std::cerr << "[FAIL] " << test.name << ": " << error.what() << '\n';
            }
            catch (...)
            {
                ++failures;
                std::cerr << "[FAIL] " << test.name << ": unknown exception\n";
            }
        }

        std::cout << test_cases().size() - static_cast<std::size_t>(failures)
                  << " passed, " << failures << " failed\n";
        return failures == 0 ? 0 : 1;
    }
} // namespace fling::test

#define TEST(name)                                                        \
    void name();                                                          \
    inline int _test_registration_##name =                                \
        ::fling::test::register_test(#name, [] { name(); });              \
    void name()

#define EXPECT(condition)                                                  \
    ::fling::test::expect((condition), #condition, __FILE__, __LINE__)

#endif // TEST_HPP
