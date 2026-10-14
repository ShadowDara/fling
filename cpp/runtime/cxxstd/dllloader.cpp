#ifdef _WIN32

#define NOMINMAX
#define WINDOWS_LEAN_AND_MEAN
#include <windows.h>

void* native_open(const char* path) {
    return (void*)LoadLibraryA(path);
}

void* native_symbol(void* lib, const char* name) {
    return (void*)GetProcAddress((HMODULE)lib, name);
}

void native_close(void* lib) {
    if (lib) FreeLibrary((HMODULE)lib);
}

#else

#include <dlfcn.h>

void* native_open(const char* path) {
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

void* native_symbol(void* lib, const char* name) {
    return dlsym(lib, name);
}

void native_close(void* lib) {
    if (lib) dlclose(lib);
}

#endif

