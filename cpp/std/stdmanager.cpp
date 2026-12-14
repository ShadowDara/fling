#include "stdmanager.hpp"

#include "runtime/envirments.hpp"
#include "runtime/interpreter.hpp"
#include "frontend/parser.hpp"

#include <stdexcept>
#include <utility>

namespace fling::stdlib {

namespace {
std::string normalizeName(const std::string& name)
{
    if (!name.empty() && name.front() == '@')
    {
        return name;
    }
    return '@' + name;
}
}

void StdManager::addPart(const std::string& name, StdPartLoader loader)
{
    if (name.empty())
    {
        throw std::invalid_argument("Cannot register a std part with an empty name");
    }
    if (!loader)
    {
        throw std::invalid_argument("Cannot register a std part without a loader");
    }

    parts_[normalizeName(name)] = std::move(loader);
}

void StdManager::addSourcePart(
    const std::string& name,
    std::string source)
{
    if (name.empty())
    {
        throw std::invalid_argument(
            "Cannot register a Fling std part with an empty name");
    }

    addPart(name, [source = std::move(source)]
        (EnvironmentPtr env) {
            fling::parser::Parser parser;
            fling::ast::Program program = parser.produceAST(source);
            fling::runtime::evaluate(program, env);
        });
}

void StdManager::removePart(const std::string& name)
{
    parts_.erase(normalizeName(name));
}

bool StdManager::hasPart(const std::string& name) const
{
    return parts_.find(normalizeName(name)) != parts_.end();
}

bool StdManager::loadPart(const std::string& name, EnvironmentPtr env) const
{
    if (!env)
    {
        throw std::invalid_argument("Cannot load a std part into a null environment");
    }

    auto found = parts_.find(normalizeName(name));
    if (found == parts_.end())
    {
        return false;
    }

    found->second(env);
    return true;
}

void StdManager::loadAll(EnvironmentPtr env) const
{
    if (!env)
    {
        throw std::invalid_argument("Cannot load std parts into a null environment");
    }

    for (const auto& [name, loader] : parts_)
    {
        (void)name;
        loader(env);
    }
}

std::vector<std::string> StdManager::names() const
{
    std::vector<std::string> result;
    result.reserve(parts_.size());
    for (const auto& [name, loader] : parts_)
    {
        (void)loader;
        result.push_back(name);
    }
    return result;
}

StdManager& stdManager()
{
    static StdManager manager;
    return manager;
}

}
