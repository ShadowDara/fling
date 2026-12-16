#include "envirments.hpp"
#include "../frontend/parser.hpp"
#include "frontend/errors.hpp"
#include "interpreter.hpp"
#include "values.hpp"

#include <fstream>
#include <sstream>

using namespace fling;
using namespace fling::runtime;
using namespace fling::runtime::envirment;

namespace {

void printRuntimeValue(std::ostream& output, const RuntimeVal& value);

std::string escapePrintString(const std::string& value)
{
    std::string escaped;
    escaped.reserve(value.size());

    for (char ch : value)
    {
        switch (ch)
        {
        case '\\': escaped += "\\\\"; break;
        case '"': escaped += "\\\""; break;
        case '\n': escaped += "\\n"; break;
        case '\r': escaped += "\\r"; break;
        case '\t': escaped += "\\t"; break;
        default: escaped += ch; break;
        }
    }
    return escaped;
}

void printRuntimeValue(std::ostream& output, const RuntimeVal& value)
{
    switch (value.type)
    {
    case RuntimeVal::Type::Number:
        output << value.number;
        break;
    case RuntimeVal::Type::String:
        output << '"' << escapePrintString(value.str) << '"';
        break;
    case RuntimeVal::Type::Boolean:
        output << (value.bvalue ? "true" : "false");
        break;
    case RuntimeVal::Type::Null:
        output << "null";
        break;
    case RuntimeVal::Type::Object:
        output << '{';
        for (auto it = value.properties.begin(); it != value.properties.end(); ++it)
        {
            if (it != value.properties.begin())
            {
                output << ", ";
            }
            output << '"' << escapePrintString(it->first) << "\": ";
            if (it->second)
            {
                printRuntimeValue(output, *it->second);
            }
            else
            {
                output << "null";
            }
        }
        output << '}';
        break;
    case RuntimeVal::Type::Array:
        output << '[';
        for (std::size_t i = 0; i < value.elements.size(); ++i)
        {
            if (i != 0)
            {
                output << ", ";
            }
            printRuntimeValue(output, value.elements[i]);
        }
        output << ']';
        break;
    case RuntimeVal::Type::Native_FnValue:
    case RuntimeVal::Type::FnValue:
        output << "<function>";
        break;
    }
}

}

// Function to setup the Standard Envirment for the Language
void envirment::setupStandardEnvironment(Environment& env)
{
    env.declareVar("true", RuntimeVal::Boolean(true), true);
    env.declareVar("false", RuntimeVal::Boolean(false), true);
    env.declareVar("null", RuntimeVal::Null(), true);

    // Define Print Function
    env.declareVar("print",
                   RuntimeVal::NativeFN(
                       [](const std::vector<RuntimeVal>& args,
                          std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal
                       {
                           bool first = true;
                           for (const auto& arg : args)
                           {
                               if (!first)
                               {
                                   std::cout << ' ';
                               }
                               first = false;
                               // Top-Level-Strings roh ausgeben, verschachtelte
                               // Strings (in Arrays/Objekten) in Anfuehrungszeichen.
                               if (arg.type == RuntimeVal::Type::String)
                               {
                                   std::cout << arg.str;
                               }
                               else
                               {
                                   printRuntimeValue(std::cout, arg);
                               }
                           }
                           return RuntimeVal::Null();
                       }),
                   true);

    // import("pfad/datei.fling"): fuehrt eine Fling-Datei im Scope des
    // Aufrufers aus (auf oberster Ebene also global). Jede Datei wird nur
    // einmal geladen; ein zweiter import derselben Datei tut nichts.
    env.declareVar(
        "import",
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal
            {
                if (args.empty() || args[0].type != RuntimeVal::Type::String)
                {
                    throw fling::RuntimeError(
                        "import erwartet einen Dateipfad als String oder einen standardlib Name");
                }
                const std::string& path = args[0].str;
                
                // already loaded
                if (env->loaded.count(path))
                {
                    return RuntimeVal::Boolean(false);
                }

                // blocked
                if (env->blocked.count(path))
                {
                    throw fling::RuntimeError("This part is blocked for importing");
                }

                // load intern stdlib
                if (path.size() > 1 && path[0] == '@')
                {
                    // check for std
                    if (path == "@std")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load json lib
                    else if (path == "@std_json")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_JSON);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load color lib
                    else if (path == "@std_color")
                    {
                        env->loaded.insert(path);
                        load_std_color(env);
                        return RuntimeVal::Boolean(true);
                    }

                    // base lib
                    else if (path == "@base")
                    {
                        env->loaded.insert(path);
                        load_std_base(env);
                        return RuntimeVal::Boolean(true);
                    }

                    // native file-access module
                    else if (path == "@std_file")
                    {
                        env->loaded.insert(path);
                        load_std_file(env);
                        return RuntimeVal::Boolean(true);
                    }

                    // native INI parsing module
                    else if (path == "@std_ini")
                    {
                        env->loaded.insert(path);
                        load_std_ini(env);
                        return RuntimeVal::Boolean(true);
                    }

                    // native Plain config module
                    else if (path == "@std_plain")
                    {
                        env->loaded.insert(path);
                        load_std_plain(env);
                        return RuntimeVal::Boolean(true);
                    }

                    // native process-argument module
                    else if (path == "@std_arg")
                    {
                        env->loaded.insert(path);
                        load_std_arg(env);
                        return RuntimeVal::Boolean(true);
                    }

                    // native dynamic-library module
                    else if (path == "@std_dll")
                    {
                        env->loaded.insert(path);
                        load_std_dll(env);
                        return RuntimeVal::Boolean(true);
                    }

                    // fling toml lib
                    else if (path == "@std_toml")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(flingstdtoml);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // fling yaml lib
                    else if (path == "@std_toml")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(flingstdyaml);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // intern lib
                    else if (path == "@___intern_runner")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(___intern_runner);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // Low-level C++ code and embedders can register additional
                    // @std-* modules through fling::stdlib::stdManager().
                    else if (fling::stdlib::stdManager().loadPart(path, env))
                    {
                        env->loaded.insert(path);
                        return RuntimeVal::Boolean(true);
                    }

                    // error
                    else
                    {
                        throw fling::RuntimeError("import: Standard lib part not found: " + path);
                    }
                }

                // load file for lib
                std::ifstream file{path};
                if (!file)
                {
                    throw fling::RuntimeError("import: Datei nicht gefunden: " + path);
                }

                std::stringstream buffer;
                buffer << file.rdbuf();
                env->loaded.insert(path);

                parser::Parser parser;

                ast::Program program = parser.produceAST(buffer.str());

                // evaluat the code into the envirment
                evaluate(program, env);

                return RuntimeVal::Boolean(true);
            }),
        true);

#ifndef FLING_NOSTD

    // C++ Coded Fling STD
    //

    env.declareVar("loadlib",
                   fling::runtime::RuntimeVal::NativeFN(
                       [](const std::vector<RuntimeVal>& args,
                          std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal
                       {
                           native_open(args[0].toString().c_str());
                           return RuntimeVal::Null();
                       }),
                   true);

    env.declareVar("runlibfunc",
                   fling::runtime::RuntimeVal::NativeFN(
                       [](const std::vector<RuntimeVal>& args,
                          std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal
                       {
                           native_symbol(args[0].toString().c_str(), args[1].toString().c_str());
                           return RuntimeVal::Null();
                       }),
                   true);

    env.declareVar("testarg",
                   fling::runtime::RuntimeVal::NativeFN(
                       [](const std::vector<RuntimeVal>& args,
                          std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal
                       {
                           std::cout << args[0].toString() << "\n";
                           return RuntimeVal::Null();
                       }),
                   true);

#endif
}

// Function to declare a New Variable
RuntimeVal Environment::declareVar(std::string varName, RuntimeVal value, bool constant)
{
    // Check if variable already exists in THIS environment
    if (variables.find(varName) != variables.end())
    {
        std::string error_msg =
            "Can not redeclare Variable! Variable is already declared: " + varName;

        throw std::runtime_error("Variable already declared: " + varName);

        std::cout << error_msg << std::endl;

        return RuntimeVal();
    }

    variables[varName] = std::move(value);

    // Add to the set of constants if this variable is
    // declared as constant
    if (constant)
    {
        constants.insert(varName);
    }

    return value;
}

// Function to assign a Variable
RuntimeVal Environment::assignVar(std::string varName, RuntimeVal value)
{
    auto env = this->resolve(varName);
    if (!env)
    {
        std::cout << "Variable not found: " << varName << std::endl;
        return RuntimeVal();
    }

    // Can not assign to a variable that is declared as constant
    if (env->constants.find(varName) != env->constants.end())
    {
        std::string error_msg = "Cannot assign to constant variable: " + varName;
        // throw std::runtime_error("Cannot assign to constant variable: " + varName);
        std::cout << error_msg << std::endl;
        return RuntimeVal();
    }

    env->variables[varName] = value;
    return value;
}

// Function to get the Content of a Variable
RuntimeVal Environment::lookupVar(std::string varName)
{
    auto env = this->resolve(varName);

    if (!env)
    {
        std::cout << "Variable not found: " << varName << std::endl;
        return RuntimeVal();
    }

    return env->variables[varName];
}

// Function to check if the Variable exists in the current scope
Environment* Environment::resolve(const std::string& varName)
{
    if (this->variables.find(varName) != this->variables.end())
    {
        return this;
    }

    if (this->parent == nullptr)
    {
        std::string error_msg = "Cannot resolve '" + varName + "' as it does not exist.";

        // throw std::runtime_error(error_msg);

        std::cout << error_msg << std::endl;

        // Return Null
        return nullptr;
    }

    auto var = this->parent->resolve(varName);

    if (!var)
    {
        std::cout << "Variable not found: " << varName << std::endl;
        return nullptr;
    }

    return var;
}

bool Environment::hasVar(const std::string& varName) const
{
    if (this->variables.find(varName) != this->variables.end())
    {
        return true;
    }

    if (this->parent == nullptr)
    {
        return false;
    }

    return this->parent->hasVar(varName);
}
