#pragma once

#include <cmath>

#include "runtime/values.hpp"
#include "../runtime/interpreter.hpp"
#include "../frontend/parser.hpp"
#include "../runtime/envirments.hpp"

void load_std_color(std::shared_ptr<fling::runtime::envirment::Environment> env);

void load_std_license(std::shared_ptr<fling::runtime::envirment::Environment> env);

void load_std_base(std::shared_ptr<fling::runtime::envirment::Environment> env);

// Native file-access module exposed by import("@std_file").
void load_std_file(std::shared_ptr<fling::runtime::envirment::Environment> env);

// Native INI parsing module exposed by import("@std_ini").
void load_std_ini(std::shared_ptr<fling::runtime::envirment::Environment> env);

// Native Plain config module exposed by import("@std_plain").
void load_std_plain(std::shared_ptr<fling::runtime::envirment::Environment> env);

// Native process-argument module exposed by import("@std_arg").
void load_std_arg(std::shared_ptr<fling::runtime::envirment::Environment> env);

// Native dynamic-library module exposed by import("@std_dll").
void load_std_dll(std::shared_ptr<fling::runtime::envirment::Environment> env);
