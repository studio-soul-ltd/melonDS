/*
    Duotone: where the renderer's OpenGL functions are found (GPL-3.0, same as melonDS), for a library that draws in its
    context: `find(name, user)`, as the engine library's DuoGlLoader wants it. EmuInstance::glFunctions() has them.
*/
#ifndef GLFUNCTIONS_H
#define GLFUNCTIONS_H

struct GlFunctions
{
    const void* (*find)(const char* name, void* user) = nullptr;    // null: no OpenGL renderer
    void* user = nullptr;
};

#endif
