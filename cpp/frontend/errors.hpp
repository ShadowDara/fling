#pragma once

#include <stdexcept>
#include <string>

namespace fling {
    struct SyntaxError : std::runtime_error {
        int line, column;
        SyntaxError(const std::string& msg, int l, int c)
            : std::runtime_error(msg), line(l), column(c) {}
    };

    // Fehler zur Laufzeit (Interpreter), z.B. Aufruf eines Nicht-Funktionswerts
    // oder zu tiefe Rekursion.
    struct RuntimeError : std::runtime_error {
        explicit RuntimeError(const std::string& msg)
            : std::runtime_error(msg) {}
    };
}
