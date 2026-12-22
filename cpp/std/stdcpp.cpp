#include "stdcpp.hpp"
#include "runtime/envirments.hpp"
#include "../data/SimpleIni.h"
#include "../data/plain.hpp"
#include <cstdio>
#include <fstream>
#include <sstream>

#ifndef USE_COLORS_AS_MACRO
#define USE_COLORS_AS_MACRO 1
#endif

#ifndef RM_ANSI_FROM_COLORNAME
#define RM_ANSI_FROM_COLORNAME 1
#endif

#include "colors.hpp"
#include "../runtime/cxxstd/dllloader.hpp"
#include <unordered_map>

using namespace fling;
using namespace fling::runtime;

namespace fling_colors
{

    void setString(RuntimeVal& object, const std::string& name, const char* value)
    {
        object.properties[name] = std::make_unique<RuntimeVal>(RuntimeVal::String(value));
    }

    RuntimeVal foregroundColors()
    {
        RuntimeVal colors = RuntimeVal::Object();
        setString(colors, "black", ANSI_BLACK);
        setString(colors, "red", ANSI_RED);
        setString(colors, "green", ANSI_GREEN);
        setString(colors, "yellow", ANSI_YELLOW);
        setString(colors, "blue", ANSI_BLUE);
        setString(colors, "purple", ANSI_PURPLE);
        setString(colors, "cyan", ANSI_CYAN);
        setString(colors, "white", ANSI_WHITE);
        return colors;
    }

    RuntimeVal brightForegroundColors()
    {
        RuntimeVal colors = RuntimeVal::Object();
        setString(colors, "black", ANSI_BRIGHT_BLACK);
        setString(colors, "red", ANSI_BRIGHT_RED);
        setString(colors, "green", ANSI_BRIGHT_GREEN);
        setString(colors, "yellow", ANSI_BRIGHT_YELLOW);
        setString(colors, "blue", ANSI_BRIGHT_BLUE);
        setString(colors, "purple", ANSI_BRIGHT_PURPLE);
        setString(colors, "cyan", ANSI_BRIGHT_CYAN);
        setString(colors, "white", ANSI_BRIGHT_WHITE);
        return colors;
    }

    RuntimeVal backgroundColors()
    {
        RuntimeVal colors = RuntimeVal::Object();
        setString(colors, "black", ANSI_BG_BLACK);
        setString(colors, "red", ANSI_BG_RED);
        setString(colors, "green", ANSI_BG_GREEN);
        setString(colors, "yellow", ANSI_BG_YELLOW);
        setString(colors, "blue", ANSI_BG_BLUE);
        setString(colors, "purple", ANSI_BG_PURPLE);
        setString(colors, "cyan", ANSI_BG_CYAN);
        setString(colors, "white", ANSI_BG_WHITE);
        return colors;
    }

    RuntimeVal brightBackgroundColors()
    {
        RuntimeVal colors = RuntimeVal::Object();
        setString(colors, "black", ANSI_BG_BRIGHT_BLACK);
        setString(colors, "red", ANSI_BG_BRIGHT_RED);
        setString(colors, "green", ANSI_BG_BRIGHT_GREEN);
        setString(colors, "yellow", ANSI_BG_BRIGHT_YELLOW);
        setString(colors, "blue", ANSI_BG_BRIGHT_BLUE);
        setString(colors, "purple", ANSI_BG_BRIGHT_PURPLE);
        setString(colors, "cyan", ANSI_BG_BRIGHT_CYAN);
        setString(colors, "white", ANSI_BG_BRIGHT_WHITE);
        return colors;
    }

    void setObject(RuntimeVal& parent, const std::string& name, RuntimeVal value)
    {
        parent.properties[name] = std::make_unique<RuntimeVal>(std::move(value));
    }

} // namespace fling_colors

using namespace fling_colors;

void load_std_color(std::shared_ptr<runtime::envirment::Environment> env)
{
    if (env == nullptr)
    {
        return;
    }

    RuntimeVal ansi = RuntimeVal::Object();

    setString(ansi, "reset", ANSI_END);
    setString(ansi, "bold", ANSI_BOLD);
    setString(ansi, "italic", ANSI_ITALIC);
    setString(ansi, "underlined", ANSI_UNDERLINED);
    setString(ansi, "notUnderlined", ANSI_NOT_UNDERLINED);
    setString(ansi, "reverse", ANSI_REVERSE_TEXT);
    setString(ansi, "positive", ANSI_POSITIVE_TEXT);

    setObject(ansi, "fg", foregroundColors());
    setObject(ansi, "bright", brightForegroundColors());
    setObject(ansi, "bg", backgroundColors());
    setObject(ansi, "bgBright", brightBackgroundColors());

    RuntimeVal fg = foregroundColors();
    setObject(ansi, "black", *fg.properties["black"]);
    setObject(ansi, "red", *fg.properties["red"]);
    setObject(ansi, "green", *fg.properties["green"]);
    setObject(ansi, "yellow", *fg.properties["yellow"]);
    setObject(ansi, "blue", *fg.properties["blue"]);
    setObject(ansi, "purple", *fg.properties["purple"]);
    setObject(ansi, "cyan", *fg.properties["cyan"]);
    setObject(ansi, "white", *fg.properties["white"]);

    env->declareVar("Ansi", std::move(ansi), true);
}

void load_std_license(std::shared_ptr<fling::runtime::envirment::Environment> env) {}

void load_std_base(std::shared_ptr<fling::runtime::envirment::Environment> env)
{
    parser::Parser parser;
    
    ast::Program program = parser.produceAST(R"(
        fn println(text) {
            print(text)
            print("\n")
        }
    )");

    evaluate(program, env);

    // fling version
    env->declareVar("fling_version", fling::runtime::RuntimeVal::String(FLING_PROJECT_VERSION),
                    true);
    env->declareVar("fling_builddate", fling::runtime::RuntimeVal::String(FLING_BUILD_DATE), true);

    env->declareVar("view_imports",
                    RuntimeVal::NativeFN(
                        [](const std::vector<RuntimeVal>& args,
                           std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal
                        {
                            std::string return_val;

                            for (const auto& entry : env->loaded)
                            {
                                return_val += entry + "\n";
                            }

                            return RuntimeVal::String(return_val);
                        }),
                    true);
    
    env->declareVar(
        "__fling_numeric_type",
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal
            {
                if (args.empty())
                {
                    return RuntimeVal::Null();
                }

                switch (args[0].type)
                {
                case RuntimeVal::Type::Integer:
                    return RuntimeVal::String("int");
                case RuntimeVal::Type::Float:
                    return RuntimeVal::String("float");
                case RuntimeVal::Type::Number:
                    return RuntimeVal::String("number");
                default:
                    return RuntimeVal::Null();
                }
            }),
        true);

    // Natives trunc (schneidet Nachkommastellen ab); wird von Math.trunc der std
    // benutzt, weil % jetzt fmod-Semantik hat und nicht mehr abschneidet.
    env->declareVar("native_trunc",
                   RuntimeVal::NativeFN(
                       [](const std::vector<RuntimeVal>& args,
                          std::shared_ptr<runtime::envirment::Environment> env) -> RuntimeVal
                       {
                           if (args.empty() || args[0].type != RuntimeVal::Type::Number)
                           {
                               return RuntimeVal::Null();
                           }
                           return RuntimeVal::Number(std::trunc(args[0].number));
                       }),
                   true);
}

void load_std_file(std::shared_ptr<runtime::envirment::Environment> env)
{
    if (!env)
    {
        return;
    }

    RuntimeVal file = RuntimeVal::Object();

    file.properties["read"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.empty() || args[0].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Null();
                }

                std::ifstream stream(args[0].str);
                if (!stream)
                {
                    return RuntimeVal::Null();
                }

                std::ostringstream buffer;
                buffer << stream.rdbuf();
                return RuntimeVal::String(buffer.str());
            }));

    file.properties["readLines"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.empty() || args[0].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Array({});
                }

                std::ifstream stream(args[0].str);
                if (!stream)
                {
                    return RuntimeVal::Array({});
                }

                std::vector<RuntimeVal> lines;
                std::string line;
                while (std::getline(stream, line))
                {
                    lines.push_back(RuntimeVal::String(line));
                }
                return RuntimeVal::Array(std::move(lines));
            }));

    file.properties["write"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.size() < 2 ||
                    args[0].type != RuntimeVal::Type::String ||
                    args[1].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Boolean(false);
                }

                std::ofstream stream(args[0].str,
                                     std::ios::out | std::ios::trunc);
                if (!stream)
                {
                    return RuntimeVal::Boolean(false);
                }
                stream << args[1].str;
                return RuntimeVal::Boolean(static_cast<bool>(stream));
            }));

    file.properties["append"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.size() < 2 ||
                    args[0].type != RuntimeVal::Type::String ||
                    args[1].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Boolean(false);
                }

                std::ofstream stream(args[0].str,
                                     std::ios::out | std::ios::app);
                if (!stream)
                {
                    return RuntimeVal::Boolean(false);
                }
                stream << args[1].str;
                return RuntimeVal::Boolean(static_cast<bool>(stream));
            }));

    file.properties["exists"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.empty() || args[0].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Boolean(false);
                }
                std::ifstream stream(args[0].str);
                return RuntimeVal::Boolean(static_cast<bool>(stream));
            }));

    file.properties["remove"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.empty() || args[0].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Boolean(false);
                }
                return RuntimeVal::Boolean(
                    std::remove(args[0].str.c_str()) == 0);
            }));

    env->declareVar("File", std::move(file), true);
}

void load_std_ini(std::shared_ptr<runtime::envirment::Environment> env)
{
    if (!env)
    {
        return;
    }

    RuntimeVal ini = RuntimeVal::Object();

    ini.properties["parse"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.empty() || args[0].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Null();
                }

                CSimpleIniA config(true);
                if (config.LoadData(args[0].str) != SI_OK)
                {
                    return RuntimeVal::Null();
                }

                RuntimeVal result = RuntimeVal::Object();
                CSimpleIniA::TNamesDepend sections;
                config.GetAllSections(sections);

                for (const auto& sectionEntry : sections)
                {
                    RuntimeVal sectionObject = RuntimeVal::Object();
                    CSimpleIniA::TNamesDepend keys;
                    config.GetAllKeys(sectionEntry.pItem, keys);

                    for (const auto& keyEntry : keys)
                    {
                        const char* value = config.GetValue(
                            sectionEntry.pItem,
                            keyEntry.pItem,
                            "");
                        sectionObject.properties[keyEntry.pItem] =
                            std::make_unique<RuntimeVal>(
                                RuntimeVal::String(value ? value : ""));
                    }

                    result.properties[sectionEntry.pItem] =
                        std::make_unique<RuntimeVal>(
                            std::move(sectionObject));
                }

                return result;
            }));

    ini.properties["load"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.empty() || args[0].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Null();
                }

                std::ifstream stream(args[0].str);
                if (!stream)
                {
                    return RuntimeVal::Null();
                }

                std::ostringstream buffer;
                buffer << stream.rdbuf();
                CSimpleIniA config(true);
                if (config.LoadData(buffer.str()) != SI_OK)
                {
                    return RuntimeVal::Null();
                }

                RuntimeVal result = RuntimeVal::Object();
                CSimpleIniA::TNamesDepend sections;
                config.GetAllSections(sections);

                for (const auto& sectionEntry : sections)
                {
                    RuntimeVal sectionObject = RuntimeVal::Object();
                    CSimpleIniA::TNamesDepend keys;
                    config.GetAllKeys(sectionEntry.pItem, keys);

                    for (const auto& keyEntry : keys)
                    {
                        const char* value = config.GetValue(
                            sectionEntry.pItem,
                            keyEntry.pItem,
                            "");
                        sectionObject.properties[keyEntry.pItem] =
                            std::make_unique<RuntimeVal>(
                                RuntimeVal::String(value ? value : ""));
                    }

                    result.properties[sectionEntry.pItem] =
                        std::make_unique<RuntimeVal>(
                            std::move(sectionObject));
                }

                return result;
            }));

    ini.properties["get"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.size() < 3 ||
                    args[0].type != RuntimeVal::Type::String ||
                    args[1].type != RuntimeVal::Type::String ||
                    args[2].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Null();
                }

                CSimpleIniA config(true);
                if (config.LoadFile(args[0].str.c_str()) != SI_OK)
                {
                    return RuntimeVal::Null();
                }

                const char* value = config.GetValue(
                    args[1].str.c_str(),
                    args[2].str.c_str(),
                    nullptr);
                return value
                           ? RuntimeVal::String(value)
                           : RuntimeVal::Null();
            }));

    ini.properties["set"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.size() < 4 ||
                    args[0].type != RuntimeVal::Type::String ||
                    args[1].type != RuntimeVal::Type::String ||
                    args[2].type != RuntimeVal::Type::String ||
                    args[3].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Boolean(false);
                }

                CSimpleIniA config(true);
                config.LoadFile(args[0].str.c_str());
                if (config.SetValue(
                        args[1].str.c_str(),
                        args[2].str.c_str(),
                        args[3].str.c_str(),
                        nullptr,
                        true) != SI_OK)
                {
                    return RuntimeVal::Boolean(false);
                }

                return RuntimeVal::Boolean(
                    config.SaveFile(args[0].str.c_str(), false) == SI_OK);
            }));

    ini.properties["sections"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.empty() || args[0].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Array({});
                }

                CSimpleIniA config(true);
                if (config.LoadFile(args[0].str.c_str()) != SI_OK)
                {
                    return RuntimeVal::Array({});
                }

                CSimpleIniA::TNamesDepend sections;
                config.GetAllSections(sections);
                std::vector<RuntimeVal> result;
                result.reserve(sections.size());
                for (const auto& section : sections)
                {
                    result.push_back(RuntimeVal::String(section.pItem));
                }
                return RuntimeVal::Array(std::move(result));
            }));

    ini.properties["keys"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.size() < 2 ||
                    args[0].type != RuntimeVal::Type::String ||
                    args[1].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Array({});
                }

                CSimpleIniA config(true);
                if (config.LoadFile(args[0].str.c_str()) != SI_OK)
                {
                    return RuntimeVal::Array({});
                }

                CSimpleIniA::TNamesDepend keys;
                config.GetAllKeys(args[1].str.c_str(), keys);
                std::vector<RuntimeVal> result;
                result.reserve(keys.size());
                for (const auto& key : keys)
                {
                    result.push_back(RuntimeVal::String(key.pItem));
                }
                return RuntimeVal::Array(std::move(result));
            }));

    ini.properties["remove"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.size() < 3 ||
                    args[0].type != RuntimeVal::Type::String ||
                    args[1].type != RuntimeVal::Type::String ||
                    args[2].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Boolean(false);
                }

                CSimpleIniA config(true);
                if (config.LoadFile(args[0].str.c_str()) != SI_OK)
                {
                    return RuntimeVal::Boolean(false);
                }

                if (!config.Delete(
                        args[1].str.c_str(),
                        args[2].str.c_str(),
                        true))
                {
                    return RuntimeVal::Boolean(false);
                }
                return RuntimeVal::Boolean(
                    config.SaveFile(args[0].str.c_str(), false) == SI_OK);
            }));

    env->declareVar("Ini", std::move(ini), true);
}

void load_std_plain(std::shared_ptr<runtime::envirment::Environment> env)
{
    if (!env)
    {
        return;
    }

    RuntimeVal plain = RuntimeVal::Object();

    auto parseText = [](const RuntimeVal& text) -> RuntimeVal
    {
        if (text.type != RuntimeVal::Type::String)
        {
            return RuntimeVal::Null();
        }

        try
        {
            plain::Document document =
                plain::Document::parse(text.str);

            RuntimeVal result = RuntimeVal::Object();
            result.properties["ok"] =
                std::make_unique<RuntimeVal>(RuntimeVal::Boolean(true));
            result.properties["text"] =
                std::make_unique<RuntimeVal>(
                    RuntimeVal::String(document.to_string()));
            result.properties["json"] =
                std::make_unique<RuntimeVal>(
                    RuntimeVal::String(document.to_json()));
            result.properties["error"] =
                std::make_unique<RuntimeVal>(RuntimeVal::String(""));
            return result;
        }
        catch (const plain::ParseError& error)
        {
            RuntimeVal result = RuntimeVal::Object();
            result.properties["ok"] =
                std::make_unique<RuntimeVal>(RuntimeVal::Boolean(false));
            result.properties["text"] =
                std::make_unique<RuntimeVal>(RuntimeVal::String(""));
            result.properties["json"] =
                std::make_unique<RuntimeVal>(RuntimeVal::String(""));
            result.properties["error"] =
                std::make_unique<RuntimeVal>(
                    RuntimeVal::String(error.what()));
            result.properties["line"] =
                std::make_unique<RuntimeVal>(
                    RuntimeVal::Number(static_cast<float>(error.line)));
            result.properties["column"] =
                std::make_unique<RuntimeVal>(
                    RuntimeVal::Number(static_cast<float>(error.column)));
            return result;
        }
    };

    plain.properties["parse"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [parseText](const std::vector<RuntimeVal>& args,
                        std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                return args.empty()
                           ? RuntimeVal::Null()
                           : parseText(args[0]);
            }));

    plain.properties["toJson"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.empty() || args[0].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Null();
                }
                try
                {
                    return RuntimeVal::String(
                        plain::Document::parse(args[0].str).to_json());
                }
                catch (const plain::ParseError&)
                {
                    return RuntimeVal::Null();
                }
            }));

    plain.properties["get"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.size() < 2 ||
                    args[0].type != RuntimeVal::Type::String ||
                    args[1].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Null();
                }

                try
                {
                    plain::Document document =
                        plain::Document::parse(args[0].str);
                    const plain::Node* node =
                        document.find(args[1].str);
                    if (!node)
                    {
                        return RuntimeVal::Null();
                    }

                    switch (node->kind)
                    {
                    case plain::Node::Kind::Null:
                        return RuntimeVal::Null();
                    case plain::Node::Kind::Bool:
                        return RuntimeVal::Boolean(
                            node->as_bool().value_or(false));
                    case plain::Node::Kind::Number:
                        if (auto integer = node->as_int())
                        {
                            return RuntimeVal::Number(
                                static_cast<float>(*integer));
                        }
                        if (auto floating = node->as_double())
                        {
                            return RuntimeVal::Number(
                                static_cast<float>(*floating));
                        }
                        return RuntimeVal::Null();
                    case plain::Node::Kind::String:
                        return RuntimeVal::String(node->text());
                    case plain::Node::Kind::Object:
                    case plain::Node::Kind::Array:
                    {
                        std::string json;
                        node->to_json(json);
                        return RuntimeVal::String(json);
                    }
                    }
                }
                catch (const plain::ParseError&)
                {
                    return RuntimeVal::Null();
                }
                catch (const std::invalid_argument&)
                {
                    return RuntimeVal::Null();
                }
                return RuntimeVal::Null();
            }));

    plain.properties["set"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.size() < 3 ||
                    args[0].type != RuntimeVal::Type::String ||
                    args[1].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Null();
                }

                try
                {
                    plain::Document document =
                        plain::Document::parse(args[0].str);
                    const RuntimeVal& value = args[2];
                    if (value.type == RuntimeVal::Type::String)
                    {
                        document.set(args[1].str, value.str);
                    }
                    else if (value.type == RuntimeVal::Type::Boolean)
                    {
                        document.set(args[1].str, value.bvalue);
                    }
                    else if (value.type == RuntimeVal::Type::Number)
                    {
                        document.set(args[1].str, value.number);
                    }
                    else
                    {
                        document.set(args[1].str, nullptr);
                    }
                    return RuntimeVal::String(document.to_string());
                }
                catch (const plain::ParseError&)
                {
                    return RuntimeVal::Null();
                }
                catch (const std::exception&)
                {
                    return RuntimeVal::Null();
                }
            }));

    plain.properties["remove"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.size() < 2 ||
                    args[0].type != RuntimeVal::Type::String ||
                    args[1].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Null();
                }

                try
                {
                    plain::Document document =
                        plain::Document::parse(args[0].str);
                    if (!document.remove(args[1].str))
                    {
                        return RuntimeVal::String(document.to_string());
                    }
                    return RuntimeVal::String(document.to_string());
                }
                catch (const plain::ParseError&)
                {
                    return RuntimeVal::Null();
                }
            }));

    env->declareVar("Plain", std::move(plain), true);
}

void load_std_arg(std::shared_ptr<runtime::envirment::Environment> env)
{
    if (!env)
    {
        return;
    }

    RuntimeVal argv = RuntimeVal::Array({});
    argv.elements.reserve(env->arguments.size());
    for (const auto& argument : env->arguments)
    {
        argv.elements.push_back(RuntimeVal::String(argument));
    }

    RuntimeVal arg = RuntimeVal::Object();
    arg.properties["argc"] = std::make_unique<RuntimeVal>(
        RuntimeVal::Number(static_cast<float>(env->arguments.size())));
    arg.properties["argv"] =
        std::make_unique<RuntimeVal>(std::move(argv));

    env->declareVar("Arg", std::move(arg), true);
}

namespace {

std::unordered_map<int, void*> dll_handles;
int next_dll_handle = 1;

bool validDllHandle(const RuntimeVal& handle)
{
    return handle.type == RuntimeVal::Type::Number &&
           handle.number >= 1.0f &&
           handle.number == static_cast<float>(static_cast<int>(handle.number));
}

void* getDllHandle(const RuntimeVal& handle)
{
    if (!validDllHandle(handle))
    {
        return nullptr;
    }

    const int id = static_cast<int>(handle.number);
    auto found = dll_handles.find(id);
    return found == dll_handles.end() ? nullptr : found->second;
}

} // namespace

void load_std_dll(std::shared_ptr<runtime::envirment::Environment> env)
{
    if (!env)
    {
        return;
    }

    RuntimeVal dll = RuntimeVal::Object();

    dll.properties["open"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.empty() || args[0].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Number(0);
                }

                void* library = native_open(args[0].str.c_str());
                if (!library)
                {
                    return RuntimeVal::Number(0);
                }

                int handle = next_dll_handle++;
                dll_handles.emplace(handle, library);
                return RuntimeVal::Number(static_cast<float>(handle));
            }));

    dll.properties["close"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                void* library = getDllHandle(args.empty() ? RuntimeVal() : args[0]);
                if (!library)
                {
                    return RuntimeVal::Boolean(false);
                }

                const int id = static_cast<int>(args[0].number);
                native_close(library);
                dll_handles.erase(id);
                return RuntimeVal::Boolean(true);
            }));

    dll.properties["hasSymbol"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.size() < 2 ||
                    args[1].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Boolean(false);
                }

                void* library = getDllHandle(args[0]);
                if (!library)
                {
                    return RuntimeVal::Boolean(false);
                }

                return RuntimeVal::Boolean(
                    native_symbol(library, args[1].str.c_str()) != nullptr);
            }));

    dll.properties["call"] = std::make_unique<RuntimeVal>(
        RuntimeVal::NativeFN(
            [](const std::vector<RuntimeVal>& args,
               std::shared_ptr<runtime::envirment::Environment>) -> RuntimeVal
            {
                if (args.size() < 2 ||
                    args[1].type != RuntimeVal::Type::String)
                {
                    return RuntimeVal::Boolean(false);
                }

                void* library = getDllHandle(args[0]);
                if (!library)
                {
                    return RuntimeVal::Boolean(false);
                }

                void* symbol = native_symbol(library, args[1].str.c_str());
                if (!symbol)
                {
                    return RuntimeVal::Boolean(false);
                }

                auto function = reinterpret_cast<void (*)()>(symbol);
                function();
                return RuntimeVal::Boolean(true);
            }));

    env->declareVar("Dll", std::move(dll), true);
}
