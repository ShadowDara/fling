#include "fling.hpp"

// fling c++


using namespace fling;
using namespace fling::ast;
using namespace fling::lexer;
using namespace fling::parser;
using namespace fling::runtime;
using namespace fling::runtime::envirment;

using namespace std;

void fling::reportError(const std::exception& e)
{
    if (auto se = dynamic_cast<const SyntaxError*>(&e))
    {
        std::cerr << "SyntaxError";
        if (se->line > 0)
        {
            std::cerr << " (Zeile " << se->line << ", Spalte " << se->column << ")";
        }
        std::cerr << ": " << se->what() << std::endl;
    }
    else if (auto re = dynamic_cast<const RuntimeError*>(&e))
    {
        std::cerr << "RuntimeError: " << re->what() << std::endl;
    }
    else
    {
        std::cerr << "Error: " << e.what() << std::endl;
    }
}

// Function to run a File
bool fling::runFile(const std::string& filename)
{
    std::ifstream file{ filename };
    if (!file)
    {
        std::cerr << "Could not open file: " << filename << "\n";
        return false;
    }

    std::string content(
        (std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>()
    );

    try
    {
        runCodeThrowing(content);
    }
    catch (const std::exception& e)
    {
        reportError(e);
        return false;
    }
    return true;
}


void fling::runREPL()
{
    // Variable for the Source Code
    std::string source;

    // Parser for the source
    Parser parser;

    // Define the Envirment for the Language
    auto env = std::make_shared<Environment>(nullptr);
    // envirment::setupStandardEnvironment(*env);

    // Bei EOF (oder Lesefehler) beenden statt endlos zu laufen
    while (std::getline(std::cin, source))
    {
        try
        {
            // Produce AST from source Code
            Program program = parser.produceAST(source);

            RuntimeVal result = evaluate(program, env);
            cout << result.toString() << endl;
        }
        catch (const std::exception& e)
        {
            reportError(e);
            continue;
        }
    }
}


// Function to run Code (throws on SyntaxError / RuntimeError)
void fling::runCodeThrowing(const std::string& code)
{
    Parser parser;
    auto env = std::make_shared<Environment>(nullptr);
    // envirment::setupStandardEnvironment(*env);

    Program program = parser.produceAST(code);
    auto result = evaluate(program, env);
    (void)result;
}

// Function to run Code (catches errors)
bool fling::runCode(const std::string& code)
{
    try
    {
        runCodeThrowing(code);
    }
    catch (const std::exception& e)
    {
        reportError(e);
        return false;
    }
    return true;
}

std::shared_ptr<Environment> fling::createEnvirment()
{
    auto env = std::make_shared<Environment>(nullptr);
    
    return std::move(env);
}

void fling::runCodeInEnvirment(const std::string& code, std::shared_ptr<Environment> env)
{
    Parser parser;
    Program program = parser.produceAST(code);
    //std::cout << "Print Program: " << program.toString() << "\n";
    auto result = evaluate(program, env);
    //std::cout << result.toString() << "\n";
}
