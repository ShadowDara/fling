// main.cpp

#include "cpp/frontend/lexer.hpp"
#include "cpp/frontend/parser.hpp"
#include "cpp/frontend/ast.hpp"
#include "cpp/runtime/interpreter.hpp"
#include "cpp/runtime/envirments.hpp"
#include "cpp/fling.hpp"

#include <iostream>
#include <string>
#include <cassert> // Für assert()
#include <fstream>
#include <vector>

using namespace fling;
using namespace fling::ast;
using namespace fling::lexer;
using namespace fling::parser;
using namespace fling::runtime;
using namespace fling::runtime::envirment;

using namespace std;


// Hilfsfunktion zum Testen von Tokens
void assertToken(const lexer::Token &token,
    const std::string &expectedValue, lexer::TokenType expectedType)
{
    if (token.type != expectedType || token.value != expectedValue)
    {
        std::cerr << "Token mismatch: got " << token.value 
            << ", expected " << expectedValue << std::endl;
        // edwina war hier und ist nicht geil 
        std::exit(1);
    }
}


// Function to run Tests
void runTests()
{
    {
        std::vector<Token> tokens = tokenize("let y = 100 + 23");
        assert(tokens.size() == 7); // 6 Tokens + Eof
        assertToken(tokens[0], "let", TokenType::Let);
        assertToken(tokens[5], "23", TokenType::Integer);
    }

    {
        std::vector<Token> tokens = tokenize("foo = (5 + 3)");
        assert(tokens.size() == 8); // 7 Tokens + Eof
        assertToken(tokens[0], "foo", TokenType::Identifier);
        assertToken(tokens[1], "=", TokenType::Equals);
        assertToken(tokens[2], "(", TokenType::OpenParen);
    }

    {
        std::vector<Token> tokens = tokenize("print(fling_version)");
        assert(tokens.size() == 5); // print, (, fling_version, ), Eof
        assertToken(tokens[2], "fling_version", TokenType::Identifier);
    }

    std::cout << "Tests 1\n";
}


// Main function
int main(int argc, char** argv)
{
    // Dateien direkt ausfuehren: fling-lang datei1 [datei2 ...]
    // (Syntax-/Laufzeitfehler werden von runFile gefangen und gemeldet.)
    if (argc > 1)
    {
        if (std::string(argv[1]) == "run")
        {
            try
            {
                Parser parser;
                auto env = std::make_shared<Environment>(nullptr);
                env->arguments.reserve(static_cast<std::size_t>(argc));
                for (int i = 0; i < argc; ++i)
                {
                    env->arguments.emplace_back(argv[i]);
                }
                Program program =
                    parser.produceAST("import(\"@___intern_runner\")");
                (void)evaluate(program, env);
                return 0;
            }
            catch (const std::exception& e)
            {
                fling::reportError(e);
                return 1;
            }
        }

        bool ok = true;
        std::vector<std::string> arguments;
        arguments.reserve(static_cast<std::size_t>(argc));
        for (int i = 0; i < argc; ++i)
        {
            arguments.emplace_back(argv[i]);
        }
        for (int i = 1; i < argc; ++i)
        {
            // alles nach "--" sind Argumente fuer das Skript (Arg.argv)
            if (std::string(argv[i]) == "--")
            {
                break;
            }
            ok = runFile(argv[i], arguments) && ok;
        }
        return ok ? 0 : 1;
    }

#if DEBUG_MODE

    std::cout << "Running Fling Tests...\n"
              << std::endl;

    std::vector<Token> tokens = tokenize("let x = 45");

    // Erwartet: 5 Tokens -> 4 + Eof Token at the end of the file
    assert(tokens.size() == 5 && "Expected 5 tokens");

    // Einzelne Tokens überprüfen
    assertToken(tokens[0], "let", TokenType::Let);
    assertToken(tokens[1], "x", TokenType::Identifier);
    assertToken(tokens[2], "=", TokenType::Equals);
    assertToken(tokens[3], "45", TokenType::Integer);

    std::cout << "tests passed" << std::endl;

    runTests();

    std::string testthis = "let x = 90 * 90";
    std::cout << testthis << std::endl;
    tokenize(testthis);

    std::cout << "\nAll tests passed!\n"
              << std::endl;

    runFile("../../../testcode.txt");
    runFile("../../../while.test");
    runFile("../../../prime.txt");

#endif

	runREPL();

    return 0;
}
