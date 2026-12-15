#include "stdcpp.hpp"
#include "runtime/envirments.hpp"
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
