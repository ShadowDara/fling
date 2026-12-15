#pragma once

// Libary Header for fling
// fling c++

#include "frontend/lexer.hpp"
#include "frontend/parser.hpp"
#include "frontend/ast.hpp"
#include "frontend/errors.hpp"
#include "runtime/interpreter.hpp"
#include "runtime/envirments.hpp"

#include <iostream>
#include <string>
#include <cassert> // F�r assert()
#include <fstream>
#include <memory> // F�r std::shared_ptr
#include <chrono>
#include <vector>

namespace fling
{
    // Gibt einen Fehler (SyntaxError / RuntimeError / std::exception)
    // lesbar auf std::cerr aus.
    void reportError(const std::exception& e);

    // Function to run a File.
    // Faengt SyntaxError / RuntimeError, gibt sie auf cerr aus und
    // liefert false; true bei Erfolg.
    bool runFile(const std::string& filename);

    // Function to run a File with the process arguments available to `@std_arg`.
    bool runFile(const std::string& filename,
                 const std::vector<std::string>& arguments);

    // REPL: beendet sich bei EOF (Ctrl-D / Ctrl-Z).
    void runREPL();

    // Function to run Code (faengt Fehler wie runFile, true bei Erfolg)
    bool runCode(const std::string& code);

    // Wie runCode, aber Fehler werden geworfen (fuer Einbettungen wie WASM,
    // die Fehler selbst weitergeben wollen).
    void runCodeThrowing(const std::string& code);

    // Function to create a new Envirment
    std::shared_ptr<fling::runtime::envirment::Environment> createEnvirment();

    // Function to run fling in this envirment
    void runCodeInEnvirment(const std::string& code,
        std::shared_ptr<fling::runtime::envirment::Environment> env);
}
