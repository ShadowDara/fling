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

class ModuleNameGuard
{
public:
    ModuleNameGuard(Environment& env, const std::string& moduleName)
        : env(env), previousName(env.lookupVar("__name__"))
    {
        env.assignVar("__name__", RuntimeVal::String(moduleName));
    }

    ~ModuleNameGuard()
    {
        env.assignVar("__name__", previousName);
    }

private:
    Environment& env;
    RuntimeVal previousName;
};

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
    case RuntimeVal::Type::Integer:
    {
        output << value.number;
        break;
    }
    case RuntimeVal::Type::Float:
    {
        output << value.number;
        break;
    }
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
    env.declareVar("__name__", RuntimeVal::String("__main__"), false);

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
                    return RuntimeVal::Boolean(true);
                }

                // blocked
                if (env->blocked.count(path))
                {
                    return RuntimeVal::Boolean(false);
                    //throw fling::RuntimeError("This part is blocked for importing");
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

                    // load jsonc lib
                    else if (path == "@std_jsonc")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_JSONC);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load csv lib
                    else if (path == "@std_csv")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_CSV);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load env lib
                    else if (path == "@std_env")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_ENV);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load url lib
                    else if (path == "@std_url")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_URL);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load semver lib
                    else if (path == "@std_semver")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_SEMVER);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load test lib
                    else if (path == "@std_test")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_TEST);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load log lib
                    else if (path == "@std_log")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_LOG);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load set lib
                    else if (path == "@std_set")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_SET);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load stack lib
                    else if (path == "@std_stack")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_STACK);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load queue lib
                    else if (path == "@std_queue")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_QUEUE);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load json stringify lib
                    else if (path == "@std_json_stringify")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_JSON_STRINGIFY);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load result lib
                    else if (path == "@std_result")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_RESULT);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load template lib
                    else if (path == "@std_template")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_TEMPLATE);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load vdf lib
                    else if (path == "@std_vdf")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_VDF);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load xml lib
                    else if (path == "@std_xml")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_XML);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load regex lib
                    else if (path == "@std_regex")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_REGEX);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load format lib
                    else if (path == "@std_format")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_FORMAT);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // load args lib
                    else if (path == "@std_args")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(FLING_STD_ARGS);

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
#ifdef FLING_FFI
                    else if (path == "@std_dll")
                    {
                        env->loaded.insert(path);
                        load_std_dll(env);
                        return RuntimeVal::Boolean(true);
                    }
#endif

#ifdef FLING_CURL
                    // native curl module
                    else if (path == "@std_curl")
                    {
                        env->loaded.insert(path);
                        load_std_curl(env);
                        return RuntimeVal::Boolean(true);
                    }
#endif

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
                    else if (path == "@std_yaml")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(flingstdyaml);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // gitignore lib
                    else if (path == "@std_gitignore")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(flingstdgitignore);

                        evaluate(program, env);
                        return RuntimeVal::Boolean(true);
                    }

                    // tsv lib
                    else if (path == "@std_tsv")
                    {
                        env->loaded.insert(path);
                        parser::Parser parser;
                        ast::Program program = parser.produceAST(flingstdtsv);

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
                ModuleNameGuard moduleNameGuard(*env, path);
                evaluate(program, env);

                return RuntimeVal::Boolean(true);
            }),
        true);
}

// Function to declare a New Variable
RuntimeVal Environment::declareVar(std::string varName, RuntimeVal value, bool constant)
{
    // Check if variable already exists in THIS environment
    if (variables.find(varName) != variables.end())
    {
        throw RuntimeError("Variable already declared: " + varName);
    }

    variables[varName] = std::move(value);

    // Add to the set of constants if this variable is
    // declared as constant
    if (constant)
    {
        constants.insert(varName);
    }

    return variables.at(varName);
}

// Function to assign a Variable
RuntimeVal Environment::assignVar(std::string varName, RuntimeVal value)
{
    auto env = this->resolve(varName);
    if (!env)
    {
        throw RuntimeError("Variable not found: " + varName);
    }

    // Can not assign to a variable that is declared as constant
    if (env->constants.find(varName) != env->constants.end())
    {
        throw RuntimeError("Cannot assign to constant variable: " + varName);
    }

    env->variables[varName] = std::move(value);
    return env->variables.at(varName);
}

// Function to get the Content of a Variable
RuntimeVal& Environment::lookupVar(const std::string& varName)
{
    auto env = this->resolve(varName);

    if (!env)
    {
        throw RuntimeError("Variable not found: " + varName);
    }

    return env->variables.at(varName);
}

const RuntimeVal& Environment::lookupVar(const std::string& varName) const
{
    auto env = this->resolve(varName);

    if (!env)
    {
        throw RuntimeError("Variable not found: " + varName);
    }

    return env->variables.at(varName);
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
        return nullptr;
    }

    auto var = this->parent->resolve(varName);

    return var;
}

const Environment* Environment::resolve(const std::string& varName) const
{
    if (this->variables.find(varName) != this->variables.end())
    {
        return this;
    }

    if (this->parent == nullptr)
    {
        return nullptr;
    }

    return this->parent->resolve(varName);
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
