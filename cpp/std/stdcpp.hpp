#pragma once

#include "../settings.hpp"

#include <cassert>
#include <cmath>
#include <memory>
#include <string>
#include <iostream>

#ifdef FLING_CURL
    #include <curl/curl.h>
#endif

#include "../frontend/parser.hpp"
#include "../runtime/envirments.hpp"
#include "../runtime/interpreter.hpp"
#include "runtime/values.hpp"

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

#ifdef FLING_FFI
// Native dynamic-library module exposed by import("@std_dll").
void load_std_dll(std::shared_ptr<fling::runtime::envirment::Environment> env);
#endif

#ifdef FLING_CURL
size_t WriteCallback(char* contents, size_t size, size_t nmemb, void* userp);

std::string httpGet(const std::string& url);

// Native curl lib exposed by import("@std_curl")
void load_std_curl(std::shared_ptr<fling::runtime::envirment::Environment> env);

void load_std_curl_init();

void load_std_curl_deinit();
#endif

// cleaup std
void deinit_std(std::shared_ptr<fling::runtime::envirment::Environment> env);
