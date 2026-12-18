// On Linux, the Windows headers src/core includes resolve to DDM's own stand-in. Added to the include path
// by build-linux.sh only; the Windows build never sees this directory. See src/platform/winapi.hpp.
#pragma once
#include "../../winapi.hpp"
