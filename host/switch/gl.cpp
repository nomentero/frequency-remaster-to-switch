// OpenGL 1.1 functions that the loader of extensions does not provide. Each one looks up the
// driver's function on its first call.

extern "C" void *SwitchGetProcAddress(const char *pszName);

#define FORWARD(result, name, parameters, arguments)                                              \
    extern "C" result name parameters {                                                           \
        static result(*s_pfn) parameters;                                                         \
        if (s_pfn == nullptr) {                                                                   \
            s_pfn = reinterpret_cast<result(*) parameters>(SwitchGetProcAddress(#name));          \
        }                                                                                         \
        return s_pfn arguments;                                                                   \
    }

FORWARD(void, glBindTexture, (unsigned target, unsigned texture), (target, texture))
FORWARD(void, glClear, (unsigned mask), (mask))
FORWARD(void,
        glClearColor,
        (float red,
         float green,
         float blue,
         float alpha),
        (red, green, blue, alpha))
FORWARD(void,
        glColorMask,
        (unsigned char red,
         unsigned char green,
         unsigned char blue,
         unsigned char alpha),
        (red, green, blue, alpha))
FORWARD(void, glDeleteTextures, (int count, const unsigned *textures), (count, textures))
FORWARD(void, glDepthFunc, (unsigned function), (function))
FORWARD(void, glDepthMask, (unsigned char enabled), (enabled))
FORWARD(void, glDisable, (unsigned capability), (capability))
FORWARD(void, glDrawArrays, (unsigned mode, int first, int count), (mode, first, count))
FORWARD(void, glEnable, (unsigned capability), (capability))
FORWARD(void, glGenTextures, (int count, unsigned *textures), (count, textures))
FORWARD(void, glGetIntegerv, (unsigned name, int *values), (name, values))
FORWARD(const unsigned char *, glGetString, (unsigned name), (name))
FORWARD(void,
        glGetTexImage,
        (unsigned target,
         int level,
         unsigned format,
         unsigned type,
         void *pixels),
        (target, level, format, type, pixels))
FORWARD(void, glLineWidth, (float width), (width))
FORWARD(void, glPixelStorei, (unsigned name, int value), (name, value))
FORWARD(void, glPointSize, (float size), (size))
FORWARD(void,
        glReadPixels,
        (int x,
         int y,
         int width,
         int height,
         unsigned format,
         unsigned type,
         void *pixels),
        (x, y, width, height, format, type, pixels))
FORWARD(void, glScissor, (int x, int y, int width, int height), (x, y, width, height))
FORWARD(void,
        glTexImage2D,
        (unsigned target,
         int level,
         int internalFormat,
         int width,
         int height,
         int border,
         unsigned format,
         unsigned type,
         const void *pixels),
        (target, level, internalFormat, width, height, border, format, type, pixels))
FORWARD(void, glTexParameterf, (unsigned target, unsigned name, float value), (target, name, value))
FORWARD(void, glTexParameteri, (unsigned target, unsigned name, int value), (target, name, value))
FORWARD(void,
        glTexSubImage2D,
        (unsigned target,
         int level,
         int x,
         int y,
         int width,
         int height,
         unsigned format,
         unsigned type,
         const void *pixels),
        (target, level, x, y, width, height, format, type, pixels))
FORWARD(void, glViewport, (int x, int y, int width, int height), (x, y, width, height))
