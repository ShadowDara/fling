#pragma once

#include "fling.hpp"
#include "std/stdmanager.hpp"

#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace fling::low_level
{
    using VM = std::shared_ptr<runtime::envirment::Environment>;
    using NativeFunction = std::function<runtime::RuntimeVal(
        const std::vector<runtime::RuntimeVal>&,
        std::shared_ptr<runtime::envirment::Environment>)>;

    inline void addStdPart(
        const std::string& name,
        fling::stdlib::StdPartLoader loader)
    {
        fling::stdlib::stdManager().addPart(name, std::move(loader));
    }

    inline void addStdFlingPart(
        const std::string& name,
        const std::string& source)
    {
        fling::stdlib::stdManager().addSourcePart(name, source);
    }

    inline void addStdNativePart(
        const std::string& name,
        std::unordered_map<std::string, NativeFunction> functions)
    {
        addStdPart(name, [functions = std::move(functions)]
            (VM env) mutable {
                for (auto& [functionName, function] : functions)
                {
                    env->declareVar(
                        functionName,
                        runtime::RuntimeVal::NativeFN(std::move(function)),
                        true);
                }
            });
    }

    inline void removeStdPart(const std::string& name)
    {
        fling::stdlib::stdManager().removePart(name);
    }

    inline bool hasStdPart(const std::string& name)
    {
        return fling::stdlib::stdManager().hasPart(name);
    }

    inline void addStdValue(
        VM& vm,
        const std::string& name,
        runtime::RuntimeVal value,
        bool constant = true)
    {
        if (!vm)
        {
            throw std::invalid_argument("Cannot add a std value to a null Fling VM.");
        }
        vm->declareVar(name, std::move(value), constant);
    }

    inline void addStdNative(
        VM& vm,
        const std::string& name,
        std::function<runtime::RuntimeVal(
            const std::vector<runtime::RuntimeVal>&,
            std::shared_ptr<runtime::envirment::Environment>)> call,
        bool constant = true)
    {
        if (!vm)
        {
            throw std::invalid_argument("Cannot add a std native function to a null Fling VM.");
        }
        vm->declareVar(
            name,
            runtime::RuntimeVal::NativeFN(std::move(call)),
            constant);
    }

    inline void setArguments(VM& vm,
                             const std::vector<std::string>& arguments)
    {
        if (!vm)
        {
            throw std::invalid_argument(
                "Cannot set arguments on a null Fling VM.");
        }
        vm->arguments = arguments;
    }

    inline VM createVM()
    {
        return createEnvirment();
    }

    inline runtime::RuntimeVal execute(VM& vm, const std::string& code)
    {
        if (!vm)
        {
            throw std::invalid_argument("Cannot execute code in a null Fling VM.");
        }

        parser::Parser parser;
        auto program = parser.produceAST(code);
        return runtime::evaluate(program, vm);
    }

    inline bool hasValue(const VM& vm, const std::string& name)
    {
        if (!vm)
        {
            throw std::invalid_argument("Cannot inspect a null Fling VM.");
        }

        return vm->hasVar(name);
    }

    inline std::optional<runtime::RuntimeVal> getValue(
        const VM& vm,
        const std::string& name)
    {
        if (!vm)
        {
            throw std::invalid_argument("Cannot inspect a null Fling VM.");
        }

        if (!vm->hasVar(name))
        {
            return std::nullopt;
        }

        return vm->lookupVar(name);
    }
}
