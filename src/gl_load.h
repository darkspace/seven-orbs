// OpenGL 4.6 from the official header, plus the functions this game loads from the driver at startup.
// To use another one, add it here: its name, then the same name in capitals.
#pragma once
#if defined(_WIN32) && !defined(APIENTRY)
#define APIENTRY __stdcall  // otherwise the header includes windows.h, whose macros break names like near and std::min
#endif
#include <GL/glcorearb.h>
#define GL_LIST(X) \
 X(Enable, ENABLE) X(Disable, DISABLE) X(BlendFunc, BLENDFUNC) X(DepthFunc, DEPTHFUNC) X(DepthMask, DEPTHMASK) \
 X(ColorMask, COLORMASK) X(Viewport, VIEWPORT) X(Clear, CLEAR) X(ClearColor, CLEARCOLOR) X(CullFace, CULLFACE) \
 X(PolygonOffset, POLYGONOFFSET) X(DrawArrays, DRAWARRAYS) X(DrawArraysInstanced, DRAWARRAYSINSTANCED) \
 X(CreateShader, CREATESHADER) X(ShaderSource, SHADERSOURCE) X(CompileShader, COMPILESHADER) X(GetShaderiv, GETSHADERIV) \
 X(GetShaderInfoLog, GETSHADERINFOLOG) X(CreateProgram, CREATEPROGRAM) X(AttachShader, ATTACHSHADER) \
 X(LinkProgram, LINKPROGRAM) X(GetProgramiv, GETPROGRAMIV) X(GetProgramInfoLog, GETPROGRAMINFOLOG) X(UseProgram, USEPROGRAM) \
 X(GetUniformLocation, GETUNIFORMLOCATION) X(Uniform1i, UNIFORM1I) X(Uniform1f, UNIFORM1F) X(Uniform2f, UNIFORM2F) \
 X(Uniform4f, UNIFORM4F) X(UniformMatrix4fv, UNIFORMMATRIX4FV) X(CreateBuffers, CREATEBUFFERS) \
 X(NamedBufferData, NAMEDBUFFERDATA) X(BindBufferBase, BINDBUFFERBASE) X(CreateVertexArrays, CREATEVERTEXARRAYS) \
 X(BindVertexArray, BINDVERTEXARRAY) X(CreateTextures, CREATETEXTURES) X(TextureStorage2D, TEXTURESTORAGE2D) \
 X(TextureStorage2DMultisample, TEXTURESTORAGE2DMULTISAMPLE) X(TextureSubImage2D, TEXTURESUBIMAGE2D) \
 X(TextureParameteri, TEXTUREPARAMETERI) X(TextureParameterfv, TEXTUREPARAMETERFV) \
 X(GenerateTextureMipmap, GENERATETEXTUREMIPMAP) X(BindTextureUnit, BINDTEXTUREUNIT) X(DeleteTextures, DELETETEXTURES) \
 X(CreateFramebuffers, CREATEFRAMEBUFFERS) X(NamedFramebufferTexture, NAMEDFRAMEBUFFERTEXTURE) \
 X(NamedFramebufferDrawBuffer, NAMEDFRAMEBUFFERDRAWBUFFER) X(BlitNamedFramebuffer, BLITNAMEDFRAMEBUFFER) \
 X(BindFramebuffer, BINDFRAMEBUFFER) X(DeleteFramebuffers, DELETEFRAMEBUFFERS) \
 X(CheckNamedFramebufferStatus, CHECKNAMEDFRAMEBUFFERSTATUS) X(ReadPixels, READPIXELS) X(PixelStorei, PIXELSTOREI) \
 X(GetString, GETSTRING) X(GetError, GETERROR) X(Finish, FINISH) X(CreateQueries, CREATEQUERIES) X(BeginQuery, BEGINQUERY) \
 X(EndQuery, ENDQUERY) X(GetQueryObjectuiv, GETQUERYOBJECTUIV)
#define X(n, N) extern PFNGL##N##PROC gl##n;
GL_LIST(X)
#undef X
bool loadGL(void* (*get)(const char*));
