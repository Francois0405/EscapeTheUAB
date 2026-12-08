#pragma once

#include "src/app/AppIncludes.h"

GLuint materialTexture(const SceneMaterial& material);
GLuint materialNormalTexture(const SceneMaterial& material);
unsigned int editorTexture(const std::filesystem::path& ruta);
