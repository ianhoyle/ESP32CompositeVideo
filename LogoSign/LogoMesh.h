#pragma once
// Your logo: put custom.h (from Image2Mesh, name "custom") in this folder.
// Without it, bitluni's logo is used.
#if __has_include("custom.h")
#include "custom.h"
#define LOGO_MESH custom
#define LOGO_NAME "CUSTOM"
#else
#include "logo3d.h"
#define LOGO_MESH logo3d
#define LOGO_NAME "LOGO3D"
#endif
