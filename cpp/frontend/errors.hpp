#pragma once

#include <stdexcept>

namespace fling {
    struct SyntaxError : std::runtime_error {
        int line, column;
        SyntaxError(const std::string& msg, int l, int c)
            : std::runtime_error(msg), line(l), column(c) {}
    };
}
