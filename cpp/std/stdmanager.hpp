
#pragma once

#include "runtime/values.hpp"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace fling::runtime::envirment {
class Environment;
}

namespace fling::stdlib {

using EnvironmentPtr =
    std::shared_ptr<fling::runtime::envirment::Environment>;
using StdPartLoader = std::function<void(EnvironmentPtr env)>;

class StdManager {
public:
    void addPart(const std::string& name, StdPartLoader loader);
    void addSourcePart(const std::string& name, std::string source);
    void removePart(const std::string& name);

    bool hasPart(const std::string& name) const;
    bool loadPart(const std::string& name, EnvironmentPtr env) const;
    void loadAll(EnvironmentPtr env) const;

    std::vector<std::string> names() const;

private:
    std::unordered_map<std::string, StdPartLoader> parts_;
};

StdManager& stdManager();

}
