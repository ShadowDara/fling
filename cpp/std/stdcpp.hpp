#pragma once

#include <cmath>

#include "runtime/values.hpp"
#include "../runtime/interpreter.hpp"
#include "../frontend/parser.hpp"
#include "../runtime/envirments.hpp"

void load_std_color(std::shared_ptr<fling::runtime::envirment::Environment> env);

void load_std_license(std::shared_ptr<fling::runtime::envirment::Environment> env);

void load_std_base(std::shared_ptr<fling::runtime::envirment::Environment> env);
