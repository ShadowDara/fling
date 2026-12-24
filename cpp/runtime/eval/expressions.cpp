#include "expressions.hpp"
#include "../../frontend/errors.hpp"

namespace
{
    // Maximale Aufruftiefe, bevor ein RuntimeError geworfen wird
    constexpr int kMaxCallDepth = 1000;
    thread_local int g_callDepth = 0;

    struct CallDepthGuard
    {
        CallDepthGuard()
        {
            if (g_callDepth >= kMaxCallDepth)
            {
                throw fling::RuntimeError("Maximale Rekursionstiefe ueberschritten");
            }
            ++g_callDepth;
        }
        ~CallDepthGuard()
        {
            --g_callDepth;
        }
    };
} // namespace

using namespace fling;
using namespace fling::runtime;
using namespace fling::util;

namespace
{
    RuntimeVal* resolve_assignment_target(
        const ast::Expr& target,
        std::shared_ptr<runtime::envirment::Environment> env)
    {
        if (target.kind == ast::NodeType::Identifier)
        {
            const auto& identifier = static_cast<const ast::Identifier&>(target);
            return &env->lookupVar(identifier.symbol);
        }

        if (target.kind != ast::NodeType::MemberExpr)
        {
            throw RuntimeError("Left-hand side of assignment is not assignable");
        }

        const auto& member = static_cast<const ast::MemberExpr&>(target);
        RuntimeVal* object = resolve_assignment_target(*member.object, env);

        if (object->type == RuntimeVal::Type::Object)
        {
            if (!member.property)
            {
                throw RuntimeError("Object assignment requires a property");
            }

            std::string key;
            if (member.computed)
            {
                auto property = evaluate(*member.property, env);
                if (property.type != RuntimeVal::Type::String)
                {
                    throw RuntimeError("Object property must be a string");
                }
                key = property.str;
            }
            else
            {
                if (member.property->kind != ast::NodeType::Identifier)
                {
                    throw RuntimeError("Object property must be an identifier");
                }
                key = static_cast<const ast::Identifier&>(*member.property).symbol;
            }

            auto property = object->properties.find(key);
            if (property == object->properties.end())
            {
                property = object->properties.emplace(
                    key, std::make_unique<RuntimeVal>(RuntimeVal::Null())).first;
            }
            return property->second.get();
        }

        if (object->type == RuntimeVal::Type::Array && member.computed)
        {
            if (!member.property)
            {
                throw RuntimeError("Array assignment requires an index");
            }

            auto indexValue = evaluate(*member.property, env);
            if (!indexValue.isNumber())
            {
                throw RuntimeError("Array index must be a number");
            }

            const int index = static_cast<int>(indexValue.number);
            if (index < 0 || index >= static_cast<int>(object->elements.size()))
            {
                throw RuntimeError("Array index out of bounds");
            }
            return &object->elements[index];
        }

        throw RuntimeError("Assignment target is not an object property or array element");
    }

    bool values_equal(const RuntimeVal& lhs, const RuntimeVal& rhs)
    {
        if (lhs.isNumber() && rhs.isNumber())
        {
            return lhs.number == rhs.number;
        }

        if (lhs.type != rhs.type)
        {
            return false;
        }

        switch (lhs.type)
        {
        case RuntimeVal::Type::Null:
            return true;
        case RuntimeVal::Type::String:
            return lhs.str == rhs.str;
        case RuntimeVal::Type::Boolean:
            return lhs.bvalue == rhs.bvalue;
        case RuntimeVal::Type::Array:
            if (lhs.elements.size() != rhs.elements.size())
            {
                return false;
            }
            for (size_t i = 0; i < lhs.elements.size(); ++i)
            {
                if (!values_equal(lhs.elements[i], rhs.elements[i]))
                {
                    return false;
                }
            }
            return true;
        case RuntimeVal::Type::Object:
            if (lhs.properties.size() != rhs.properties.size())
            {
                return false;
            }
            for (const auto& [key, lhsValue] : lhs.properties)
            {
                auto rhsIt = rhs.properties.find(key);
                if (rhsIt == rhs.properties.end() || !lhsValue || !rhsIt->second ||
                    !values_equal(*lhsValue, *rhsIt->second))
                {
                    return false;
                }
            }
            return true;
        default:
            return false;
        }
    }

    RuntimeVal evaluate_arithmetic_values(const RuntimeVal& lhs, const RuntimeVal& rhs,
                                          const std::string& calculation_operator)
    {
        if (lhs.isNumber() && rhs.isNumber())
        {
            float result = 0.0f;

            if (calculation_operator == "+")
            {
                result = lhs.number + rhs.number;
            }
            else if (calculation_operator == "-")
            {
                result = lhs.number - rhs.number;
            }
            else if (calculation_operator == "*")
            {
                result = lhs.number * rhs.number;
            }
            else if (calculation_operator == "/")
            {
                if (rhs.number == 0)
                {
                    throw RuntimeError("Can not divide by zero");
                }

                result = lhs.number / rhs.number;
            }
            else if (calculation_operator == "%")
            {
                if (rhs.number == 0.0f)
                {
                    throw RuntimeError("Can not calculate modulo by zero");
                }

                result = std::fmod(lhs.number, rhs.number);
            }

            return RuntimeVal(result);
        }

        if (calculation_operator == "+" && lhs.type == RuntimeVal::Type::String &&
            rhs.type == RuntimeVal::Type::String)
        {
            return RuntimeVal::String(lhs.str + rhs.str);
        }

        return RuntimeVal::Null();
    }
} // namespace

// Function to Evaluate / Calculate the 2 Numbers
runtime::RuntimeVal fling::runtime::eval::evaluate_numeric_binary_expr(
    const RuntimeVal& lhs, const RuntimeVal& rhs, std::string callculation_operator,
    std::shared_ptr<runtime::envirment::Environment> env)
{
    return evaluate_arithmetic_values(lhs, rhs, callculation_operator);
}

// Function to evaluate a Binary Expression
runtime::RuntimeVal
fling::runtime::eval::evaluate_binary_expr(const ast::BinaryExpr& binop,
                                           std::shared_ptr<runtime::envirment::Environment> env)
{
    // They should not be null
    assert(binop.right != nullptr);
    assert(binop.left != nullptr);

    // Referrencing them!
    auto lhs = evaluate(*binop.left, env);

    // Logical operators must not evaluate their right-hand side when the
    // left-hand side already determines the result.
    if (binop.callculation_operator == "&&")
    {
        if (!lhs.isTruthy())
        {
            return RuntimeVal::Boolean(false);
        }

        auto rhs = evaluate(*binop.right, env);
        return RuntimeVal::Boolean(rhs.isTruthy());
    }

    if (binop.callculation_operator == "||")
    {
        if (lhs.isTruthy())
        {
            return RuntimeVal::Boolean(true);
        }

        auto rhs = evaluate(*binop.right, env);
        return RuntimeVal::Boolean(rhs.isTruthy());
    }

    auto rhs = evaluate(*binop.right, env);

    // Handle comparison operators
    if (binop.callculation_operator == "==")
    {
        return RuntimeVal::Boolean(values_equal(lhs, rhs));
    }

    if (binop.callculation_operator == "!=")
    {
        return RuntimeVal::Boolean(!values_equal(lhs, rhs));
    }

    if (binop.callculation_operator == "<")
    {
        return RuntimeVal::Boolean(lhs.number < rhs.number);
    }

    if (binop.callculation_operator == ">")
    {
        return RuntimeVal::Boolean(lhs.number > rhs.number);
    }

    if (binop.callculation_operator == "<=")
    {
        return RuntimeVal::Boolean(lhs.number <= rhs.number);
    }

    if (binop.callculation_operator == ">=")
    {
        return RuntimeVal::Boolean(lhs.number >= rhs.number);
    }

    if (binop.callculation_operator == "=<")
    {
        return RuntimeVal::Boolean(lhs.number <= rhs.number);
    }

    if (binop.callculation_operator == "=>")
    {
        return RuntimeVal::Boolean(lhs.number >= rhs.number);
    }

    return evaluate_arithmetic_values(lhs, rhs, binop.callculation_operator);
}

// Function to evaluate an Identifier
runtime::RuntimeVal
fling::runtime::eval::evaluate_identifier(const ast::Identifier& ident,
                                          std::shared_ptr<runtime::envirment::Environment> env)
{
    return env->lookupVar(ident.symbol);
}

// Function to evaluate an Assignment Expression
runtime::RuntimeVal
fling::runtime::eval::evaluate_assignment_expr(const ast::AssignmentExpr& node,
                                               std::shared_ptr<runtime::envirment::Environment> env)
{
    if (!node.assignme || !node.value)
    {
        throw RuntimeError("Assignment requires a target and a value");
    }

    RuntimeVal* target = nullptr;
    std::string variableName;
    if (node.assignme->kind == ast::NodeType::Identifier)
    {
        variableName = static_cast<const ast::Identifier&>(*node.assignme).symbol;
        target = &env->lookupVar(variableName);
    }
    else if (node.assignme->kind == ast::NodeType::MemberExpr)
    {
        target = resolve_assignment_target(*node.assignme, env);
    }
    else
    {
        throw RuntimeError("Left-hand side of assignment is not assignable");
    }

    RuntimeVal value;
    if (node.op == ast::AssignmentOperator::Equals)
    {
        value = evaluate(*node.value, env);
    }
    else
    {
        std::string calculation_operator;
        switch (node.op)
        {
        case ast::AssignmentOperator::PlusEquals:
            calculation_operator = "+";
            break;
        case ast::AssignmentOperator::MinusEquals:
            calculation_operator = "-";
            break;
        case ast::AssignmentOperator::MultiplyEquals:
            calculation_operator = "*";
            break;
        case ast::AssignmentOperator::DivideEquals:
            calculation_operator = "/";
            break;
        case ast::AssignmentOperator::ModuloEquals:
            calculation_operator = "%";
            break;
        case ast::AssignmentOperator::Equals:
            break;
        }

        const auto& current_value = *target;
        auto right_value = evaluate(*node.value, env);
        value = evaluate_arithmetic_values(current_value, right_value, calculation_operator);
    }

    if (!variableName.empty())
    {
        return env->assignVar(variableName, std::move(value));
    }

    *target = std::move(value);
    return *target;
}

// Function to evaluate an Object Literal
runtime::RuntimeVal
fling::runtime::eval::evaluate_object_expr(const ast::ObjectLiteral& node,
                                           std::shared_ptr<runtime::envirment::Environment> env)
{
    auto objectValue = runtime::RuntimeVal::Object();

    for (const auto& prop : node.properties)
    {
        auto key = prop->key;
        auto value = prop->value ? evaluate(*prop->value, env) : env->lookupVar(key);

        objectValue.properties[key] = std::make_unique<RuntimeVal>(std::move(value));
    }

    return objectValue;
}

runtime::RuntimeVal
fling::runtime::eval::evaluate_call_expr(const ast::CallExpr& expr,
                                         std::shared_ptr<runtime::envirment::Environment> env)
{
    std::vector<RuntimeVal> evaluatedArgs;
    evaluatedArgs.reserve(expr.agrs.size()); // optional, spart Reallocs

    for (const auto& arg : expr.agrs)
    {
        evaluatedArgs.push_back(evaluate(*arg, env)); // *arg, weil unique_ptr
    }

    auto fn = evaluate(*expr.caller, env);

    if (fn.type == RuntimeVal::Type::Native_FnValue)
    {
        auto result = fn.call(evaluatedArgs, env);
        return result;
    }

    if (fn.type == RuntimeVal::Type::FnValue)
    {
        CallDepthGuard depthGuard;
        auto func = std::move(fn);
        auto scope = std::make_shared<envirment::Environment>(func.declaration);
        // Create a new scope for the function call

        // Create the Variables for the Parameters
        for (size_t i = 0; i < func.parameters.size(); ++i)
        {
            auto paramName = func.parameters[i];
            RuntimeVal argValue =
                (i < evaluatedArgs.size()) ? std::move(evaluatedArgs[i]) : RuntimeVal::Null();
            scope->declareVar(paramName, std::move(argValue), false);
        }

        RuntimeVal returnValue = RuntimeVal::Null();
        for (const auto& stmt : func.body)
        {
            returnValue = evaluate(*stmt, scope);
        }

        if (returnValue.type == RuntimeVal::Type::Null && scope->hasVar("result"))
        {
            return scope->lookupVar("result");
        }

        return returnValue;
    }

    throw fling::RuntimeError("Wert ist keine Funktion und kann nicht aufgerufen werden: " +
                              fn.toString());
}
