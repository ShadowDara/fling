#include "fling.h"

// fling C

#include <string>

#include "fling.hpp"

// run Fling Code from C
bool runCodeC(const char* code)
{
	if (code == nullptr)
	{
		return false;
	}

	return fling::runCode(std::string(code));
}
