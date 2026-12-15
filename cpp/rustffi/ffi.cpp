#include "ffi.hpp"
#include "fling.hpp"

using namespace fling;
using namespace fling::ast;
using namespace fling::lexer;
using namespace fling::parser;
using namespace fling::runtime;
using namespace fling::runtime::envirment;

using namespace std;

// Fuehrt die Datei aus. Fehler (SyntaxError / RuntimeError / Datei nicht
// lesbar) werden als C++-Exception geworfen; cxx wandelt sie auf der
// Rust-Seite in ein Err(cxx::Exception) um (siehe bridge.rs: -> Result<()>).
void run_file(rust::Str filename)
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

    fling::runCodeThrowing(content);
}

// REPL: faengt Fehler pro Eingabezeile selbst und endet bei EOF.
void runREPL()
{
    std::cout << "REPL for fling:" << std::endl;
    fling::runREPL();
}

void run_project()
{
    Parser parser;
    auto env = std::make_shared<Environment>(nullptr);
    Program program =
        parser.produceAST("import(\"@___intern_runner\")");
    (void)evaluate(program, env);
}
