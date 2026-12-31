// settings for fling with macros

#pragma once

// to remove the std add
#define FLING_NOSTD

#ifndef FLING_DISABLE_CURL
    #define FLING_CURL
#endif

#ifndef FLING_DISABLE_FFI
    #define FLING_FFI
#endif

#define FLING_BUILD_DATE __DATE__ " " __TIME__
