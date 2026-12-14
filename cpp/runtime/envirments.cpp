#include "envirments.hpp"
#include "values.hpp"
#include "interpreter.hpp"
#include "../frontend/parser.hpp"

#include <fstream>
#include <sstream>

using namespace fling;
using namespace fling::runtime;
using namespace fling::runtime::envirment;

static std::set<std::string> loaded;

// Function to setup the Standard Envirment for the Language
void envirment::setupStandardEnvironment(Environment& env)
{
    env.declareVar("true", RuntimeVal::Boolean(true), true);
    env.declareVar("false", RuntimeVal::Boolean(false), true);
    env.declareVar("null", RuntimeVal::Null(), true);

    // fling version
    env.declareVar("fling_version", fling::runtime::RuntimeVal::String(FLING_PROJECT_VERSION), true);
    env.declareVar("fling_builddate", fling::runtime::RuntimeVal::String(FLING_BUILD_DATE), true);

    // Define Print Function
    env.declareVar(
        "print",
        RuntimeVal::NativeFN([](const std::vector<RuntimeVal>& args,
            std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal {
            for (const auto& arg : args) {
                switch (arg.type) {
                    case RuntimeVal::Type::Number:
                        std::cout << arg.number << " ";
                        break;
                    case RuntimeVal::Type::String:
                        std::cout << arg.str << " ";
                        break;
                    case RuntimeVal::Type::Boolean:
                        std::cout << (arg.bvalue ? "true" : "false") << " ";
                        break;
                    case RuntimeVal::Type::Null:
                        std::cout << "null ";
                        break;
                    case RuntimeVal::Type::Object:
                        std::cout << "<object> ";
                        break;
                    case RuntimeVal::Type::Array:
                        std::cout << "Can not print <array>";
                        break;
                    default:
                        std::cout << "<unknown> ";
                        break;
                }
            }
            std::cout << std::endl;
            return RuntimeVal::Null();
        }),
        true
    );

    // import("pfad/datei.fling"): fuehrt eine Fling-Datei im Scope des
    // Aufrufers aus (auf oberster Ebene also global). Jede Datei wird nur
    // einmal geladen; ein zweiter import derselben Datei tut nichts.
    env.declareVar(
        "import",
        RuntimeVal::NativeFN([](const std::vector<RuntimeVal>& args,
            std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal {
            if (args.empty() || args[0].type != RuntimeVal::Type::String)
            {
                throw fling::RuntimeError("import erwartet einen Dateipfad als String oder einen standardlib Name");
            }
            const std::string& path = args[0].str;
            if (loaded.count(path))
            {
                return RuntimeVal::Boolean(false);
            }
            
            // load intern stdlib
            if(path.size() > 1 && path[0] == '@')
            {
                // check for std
                if (path == "@std")
                {
                    loaded.insert(path);
                    parser::Parser parser;
                    ast::Program program = parser.produceAST(FLING_STD);

                    evaluate(program, env);
                    return RuntimeVal::Boolean(true);
                }
                
                // load json lib
                else if (path == "@std_json")
                {
                    loaded.insert(path);
                    parser::Parser parser;
                    ast::Program program = parser.produceAST(FLING_STD_JSON);

                    evaluate(program, env);
                    return RuntimeVal::Boolean(true);
                }

                // load color lib
                else if (path == "@std_color")
                {
                    loaded.insert(path);
                    load_std_color(env);
                    return RuntimeVal::Boolean(true);
                }

                // Low-level C++ code and embedders can register additional
                // @std-* modules through fling::stdlib::stdManager().
                else if (fling::stdlib::stdManager().loadPart(path, env))
                {
                    loaded.insert(path);
                    return RuntimeVal::Boolean(true);
                }

                // error
                else
                {
                    throw fling::RuntimeError("import: Standard lib part not found: " + path);
                }
            }

            // load file for lib
            std::ifstream file{ path };
            if (!file)
            {
                throw fling::RuntimeError("import: Datei nicht gefunden: " + path);
            }

            std::stringstream buffer;
            buffer << file.rdbuf();
            loaded.insert(path);
            
            parser::Parser parser;
            
            ast::Program program = parser.produceAST(buffer.str());
            
            // evaluat the code into the envirment
            evaluate(program, env);
            
            return RuntimeVal::Boolean(true);
        }),
        true
    );

    // see all imports split by line
    env.declareVar(
        "view_imports",
        RuntimeVal::NativeFN([](const std::vector<RuntimeVal>& args,
            std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal {
                std::string return_val;
                
                for (auto entry : loaded)
                {
                    return_val += entry + "\n";
                }

                return RuntimeVal::String(return_val);
            }), true);

#ifndef FLING_NOSTD
  
    // C++ Coded Fling STD
    //
    
    env.declareVar("loadlib", fling::runtime::RuntimeVal::NativeFN(
          [](const std::vector<RuntimeVal>& args,
            std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal {
             native_open(args[0].toString().c_str());
             return RuntimeVal::Null();
          }),
        true
    );

    env.declareVar("runlibfunc", fling::runtime::RuntimeVal::NativeFN(
          [](const std::vector<RuntimeVal>& args,
            std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal {
             native_symbol(args[0].toString().c_str(), args[1].toString().c_str());
              return RuntimeVal::Null();
          }),
        true
    );


    env.declareVar("testarg", fling::runtime::RuntimeVal::NativeFN(
          [](const std::vector<RuntimeVal>& args,
            std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal {
          std::cout << args[0].toString() << "\n";
           return RuntimeVal::Null();
          }),
        true
    );


#endif
}

// Function to declare a New Variable
RuntimeVal Environment::declareVar(
	std::string varName, RuntimeVal value, bool constant)
{
    // Check if variable already exists in THIS environment
    if (variables.find(varName) != variables.end())
    {
        std::string error_msg = "Can not redeclare Variable! Variable is already declared: " + varName;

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
RuntimeVal Environment::assignVar(
    std::string varName, RuntimeVal value)
{
    auto env = this->resolve(varName);
    if (!env) {
        std::cout << "Variable not found: " << varName << std::endl;
        return RuntimeVal();
    }

	// Can not assign to a variable that is declared as constant
	if (env->constants.find(varName) != env->constants.end())
    {
        std::string error_msg = "Cannot assign to constant variable: " + varName;
        //throw std::runtime_error("Cannot assign to constant variable: " + varName);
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

    if (!env) {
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
        
        //throw std::runtime_error(error_msg);
        
        std::cout << error_msg << std::endl;

        // Return Null
        return nullptr;
    }

    auto var = this->parent->resolve(varName);

    if (!var) {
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
