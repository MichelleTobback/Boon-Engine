#pragma once

#if defined(BOON_PLATFORM_WEB)
	#include <GLES3/gl3.h>
#elif defined(BOON_PLATFORM_ANDROID) // later
	#include <GLES3/gl3.h>
#else
	#include <glad/glad.h>
#endif

#include "OpenGLHeaders.h"