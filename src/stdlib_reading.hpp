// The module std:reading and its parts (src/stdlib_reading.cpp), which src/stdlib.cpp lists with the others.
#pragma once

#include <vector>

#include "synaptic/ast.hpp"

namespace synaptic {

const std::vector<LibraryModule>& reading_modules();

}  // namespace synaptic
