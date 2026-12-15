#pragma once

#include <string>
#include <stdexcept>
#include <fstream>
#include <iostream>

#include "frontend/lexer.hpp"
#include "frontend/parser.hpp"
#include "frontend/ast.hpp"
#include "runtime/interpreter.hpp"
#include "runtime/envirments.hpp"

#include "rust/cxx.h"

// Run the Fling REPL
void runREPL();

// Function to execute a File
void run_file(rust::Str filename, rust::Str arguments);

// Execute the project runner from fling.plain.
void run_project(rust::Str arguments);
