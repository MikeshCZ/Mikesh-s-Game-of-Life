#include "gpu_info.hpp"

// The OpenGL headers stay in this file: they do not mix well with raylib's
#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#if defined(_WIN32)
#include <windows.h> // APIENTRY and WINGDIAPI for GL/gl.h
#endif
#include <GL/gl.h>
#endif

std::string
GpuName ()
{
  const GLubyte *renderer = glGetString (GL_RENDERER);
  if (renderer == nullptr)
    return "UNKNOWN";
  std::string name = reinterpret_cast<const char *> (renderer);
  // NVIDIA adds the bus and the CPU features: "... GPU/PCIe/SSE2"
  const size_t slash = name.find ('/');
  if (slash != std::string::npos)
    name.erase (slash);
  return name;
}
