// OpenGL from the official headers. The renderer sticks to what desktop OpenGL 3.3 and WebGL 2 (OpenGL ES 3.0) share.
#pragma once
#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>  // the browser provides the functions directly
#define GL_TIME_ELAPSED 0x88BF  // from EXT_disjoint_timer_query_webgl2
#else
#if defined(_WIN32) && !defined(APIENTRY)
#define APIENTRY __stdcall  // otherwise the header includes windows.h, whose macros break names like near and std::min
#endif
#include <GL/glcorearb.h>
// Functions loaded from the driver at startup. To use another one, add its name, then the same name in capitals.
#define GL_LIST(X) \
 X(Enable, ENABLE) X(Disable, DISABLE) X(BlendFunc, BLENDFUNC) X(DepthFunc, DEPTHFUNC) X(DepthMask, DEPTHMASK) \
 X(Viewport, VIEWPORT) X(Clear, CLEAR) X(PolygonOffset, POLYGONOFFSET) X(DrawArrays, DRAWARRAYS) X(DrawElements, DRAWELEMENTS) \
 X(DrawArraysInstanced, DRAWARRAYSINSTANCED) X(CreateShader, CREATESHADER) X(ShaderSource, SHADERSOURCE) \
 X(CompileShader, COMPILESHADER) X(GetShaderiv, GETSHADERIV) X(GetShaderInfoLog, GETSHADERINFOLOG) \
 X(CreateProgram, CREATEPROGRAM) X(AttachShader, ATTACHSHADER) X(LinkProgram, LINKPROGRAM) X(GetProgramiv, GETPROGRAMIV) \
 X(GetProgramInfoLog, GETPROGRAMINFOLOG) X(UseProgram, USEPROGRAM) X(GetUniformLocation, GETUNIFORMLOCATION) \
 X(GetUniformBlockIndex, GETUNIFORMBLOCKINDEX) X(UniformBlockBinding, UNIFORMBLOCKBINDING) X(Uniform1i, UNIFORM1I) \
 X(Uniform4f, UNIFORM4F) X(UniformMatrix4fv, UNIFORMMATRIX4FV) X(GenBuffers, GENBUFFERS) X(BindBuffer, BINDBUFFER) \
 X(BufferData, BUFFERDATA) X(BindBufferBase, BINDBUFFERBASE) X(GenVertexArrays, GENVERTEXARRAYS) \
 X(BindVertexArray, BINDVERTEXARRAY) X(EnableVertexAttribArray, ENABLEVERTEXATTRIBARRAY) \
 X(VertexAttribPointer, VERTEXATTRIBPOINTER) X(VertexAttribIPointer, VERTEXATTRIBIPOINTER) \
 X(VertexAttribDivisor, VERTEXATTRIBDIVISOR) X(GenTextures, GENTEXTURES) X(ActiveTexture, ACTIVETEXTURE) \
 X(BindTexture, BINDTEXTURE) X(TexImage2D, TEXIMAGE2D) X(TexParameteri, TEXPARAMETERI) X(GenerateMipmap, GENERATEMIPMAP) \
 X(DeleteTextures, DELETETEXTURES) X(GenRenderbuffers, GENRENDERBUFFERS) X(BindRenderbuffer, BINDRENDERBUFFER) \
 X(RenderbufferStorageMultisample, RENDERBUFFERSTORAGEMULTISAMPLE) X(DeleteRenderbuffers, DELETERENDERBUFFERS) \
 X(GenFramebuffers, GENFRAMEBUFFERS) X(BindFramebuffer, BINDFRAMEBUFFER) X(FramebufferTexture2D, FRAMEBUFFERTEXTURE2D) \
 X(FramebufferRenderbuffer, FRAMEBUFFERRENDERBUFFER) X(DrawBuffers, DRAWBUFFERS) X(ReadBuffer, READBUFFER) \
 X(BlitFramebuffer, BLITFRAMEBUFFER) X(DeleteFramebuffers, DELETEFRAMEBUFFERS) \
 X(CheckFramebufferStatus, CHECKFRAMEBUFFERSTATUS) X(ReadPixels, READPIXELS) X(PixelStorei, PIXELSTOREI) \
 X(GetString, GETSTRING) X(GetStringi, GETSTRINGI) X(GetIntegerv, GETINTEGERV) X(GetError, GETERROR) X(Finish, FINISH) \
 X(GenQueries, GENQUERIES) X(BeginQuery, BEGINQUERY) X(EndQuery, ENDQUERY) X(GetQueryObjectuiv, GETQUERYOBJECTUIV)
#define X(n, N) extern PFNGL##N##PROC gl##n;
GL_LIST(X)
#undef X
#endif
bool loadGL(void* (*get)(const char*));
