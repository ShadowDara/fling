#pragma once

void* native_open(const char* path);

void* native_symbol(void* lib, const char* name);

void  native_close(void* lib);

