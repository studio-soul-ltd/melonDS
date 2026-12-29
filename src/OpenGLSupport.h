/*
    Copyright 2016-2025 melonDS team

    This file is part of melonDS.

    melonDS is free software: you can redistribute it and/or modify it under
    the terms of the GNU General Public License as published by the Free
    Software Foundation, either version 3 of the License, or (at your option)
    any later version.

    melonDS is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
    FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with melonDS. If not, see http://www.gnu.org/licenses/.
*/

#ifndef OPENGLSUPPORT_H
#define OPENGLSUPPORT_H

#include <stdio.h>
#include <string.h>

#include "Platform.h"
#include "PlatformOGL.h"

namespace melonDS::OpenGL
{

void LoadShaderCache();
void SaveShaderCache();

struct AttributeTarget
{
    const char* Name;
    u32 Location;
};


bool CompileVertexFragmentProgram(GLuint& result,
    const std::string& vs, const std::string& fs,
    const std::string& name,
    const std::initializer_list<AttributeTarget>& vertexInAttrs,
    const std::initializer_list<AttributeTarget>& fragmentOutAttrs);

#ifdef MELONDS_GLES
// A stage written for desktop GLSL 1.40 as OpenGL ES 3.0's; the functions here do it themselves
std::string ToGLES(const std::string& src, const std::initializer_list<AttributeTarget>& outs);
#endif

bool CompileComputeProgram(GLuint& result, const std::string& source, const std::string& name);

// What was bound, put back at the scope's end: for a stage that is built in the middle of a frame (its first use),
// while the renderer has its own framebuffer, textures and vertices set. Of the textures: the active unit's 2D one.
class KeepBindings
{
public:
    KeepBindings();
    ~KeepBindings();
    KeepBindings(const KeepBindings&) = delete;
    KeepBindings& operator=(const KeepBindings&) = delete;

private:
    GLint Program, Unit, Texture, Array, Buffer, Drawn, Read;
};

}

#endif // OPENGLSUPPORT_H
