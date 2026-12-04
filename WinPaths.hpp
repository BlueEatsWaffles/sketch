#pragma once
#include <string>

// Windows folders (UTF-8 paths).
namespace winpaths {
std::string downloads();  // the user's Downloads folder
std::string machineId();  // Windows' own id for this PC (empty if it can't be read)
}
