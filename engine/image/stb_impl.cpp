// Single translation unit hosting the stb implementations to keep compile times low.
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG

#include <stb_image.h>
#include <stb_image_write.h>
