#pragma once

#include "fling.hpp"

#include <optional>
#include <stdexcept>
#include <string>

namespace fling::low_level
{
    using VM = std::shared_ptr<runtime::envirment::Environment>;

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
