// Duotone: Qt's OpenGL functions with every name of OpenGL ES 3. Android's Qt header stops at ES 2's.
#pragma once

#include <QOpenGLExtraFunctions>
#ifdef __ANDROID__
#include <GLES3/gl3.h>
#endif
