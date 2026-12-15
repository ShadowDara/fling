#include "ffi.hpp"
#include "fling.hpp"

using namespace fling;
using namespace fling::ast;
using namespace fling::lexer;
using namespace fling::parser;
using namespace fling::runtime;
using namespace fling::runtime::envirment;

using namespace std;

namespace {

std::vector<std::string> splitArguments(rust::Str serialized)
{
    const std::string value(serialized);
    std::vector<std::string> arguments;
    std::size_t start = 0;
    while (start <= value.size())
    {
        std::size_t end = value.find('\0', start);
        if (end == std::string::npos)
        {
            arguments.emplace_back(value.substr(start));
            break;
        }
        arguments.emplace_back(value.substr(start, end - start));
        start = end + 1;
    }
    return arguments;
}

}

// Fuehrt die Datei aus. Fehler (SyntaxError / RuntimeError / Datei nicht
// lesbar) werden als C++-Exception geworfen; cxx wandelt sie auf der
// Rust-Seite in ein Err(cxx::Exception) um (siehe bridge.rs: -> Result<()>).
void run_file(rust::Str filename, rust::Str arguments)
{
    std::string file_str(filename);

    std::ifstream file{ file_str };
    if (!file)
    {
        throw std::runtime_error("Could not open file: " + file_str);
    }

    std::string content(
        (std::istreambuf_iterator<char>(file)),
        std::istreambuf_iterator<char>()
    );

    auto env = std::make_shared<Environment>(nullptr);
    env->arguments = splitArguments(arguments);
    Parser parser;
    Program program = parser.produceAST(content);
    (void)evaluate(program, env);
}

// REPL: faengt Fehler pro Eingabezeile selbst und endet bei EOF.
void runREPL()
{
    std::cout << "REPL for fling:" << std::endl;
    fling::runREPL();
}

void run_project(rust::Str arguments)
{
    Parser parser;
    auto env = std::make_shared<Environment>(nullptr);
    env->arguments = splitArguments(arguments);
    Program program =
        parser.produceAST("import(\"@___intern_runner\")");
    (void)evaluate(program, env);
}
