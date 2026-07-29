/**************************************************************************/
/*  platform_gl.h                                                         */
/**************************************************************************/
/*                    wasmcart platform for Godot Engine                   */
/**************************************************************************/

#ifndef PLATFORM_GL_H
#define PLATFORM_GL_H

#ifndef GLES_API_ENABLED
#define GLES_API_ENABLED
#endif

// GL functions are provided via WASM imports from the "gl" module.
// No glGetProcAddress needed — all functions are linked at compile time.
// Return NULL so runtime code gracefully skips optional extensions.
#define glGetProcAddress(n) (NULL)
#define eglGetProcAddress(n) (NULL)

// GLES3 headers from emscripten — gl32.h for GLES 3.2 defines
// (GL_TEXTURE_2D_MULTISAMPLE_ARRAY etc. needed by the GLES3 driver)
#include <GLES3/gl32.h>

// OVR multiview extension constants (wasmcart won't support VR multiview,
// but the GLES3 driver references these)
#define GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_NUM_VIEWS_OVR 0x9630
#define GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_BASE_VIEW_INDEX_OVR 0x9632
#define GL_MAX_VIEWS_OVR 0x9631
#define GL_FRAMEBUFFER_INCOMPLETE_VIEW_TARGETS_OVR 0x9633

#ifdef __cplusplus
extern "C" {
#endif

// Stub declarations for WebGL2/OVR extension functions referenced by
// the GLES3 driver. These are no-ops — wasmcart doesn't support multiview
// or WebGL-specific buffer readback.
// glTexImage3DMultisample is GL 3.2+ / not in GLES3. Godot uses it for
// MSAA multiview which we don't support. No-op stub.
static inline void glTexImage3DMultisample(GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height, GLsizei depth, GLboolean fixedsamplelocations) {}

// Multiview stubs
static inline void godot_webgl2_glFramebufferTextureMultiviewOVR(GLenum target, GLenum attachment, GLuint texture, GLint level, GLint baseViewIndex, GLsizei numViews) {}
static inline void godot_webgl2_glFramebufferTextureMultisampleMultiviewOVR(GLenum target, GLenum attachment, GLuint texture, GLint level, GLsizei samples, GLint baseViewIndex, GLsizei numViews) {}
static inline void godot_webgl2_glGetBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, GLvoid *data) {}

#define glFramebufferTextureMultiviewOVR godot_webgl2_glFramebufferTextureMultiviewOVR
#define glFramebufferTextureMultisampleMultiviewOVR godot_webgl2_glFramebufferTextureMultisampleMultiviewOVR

#ifdef __cplusplus
}
#endif

#endif // PLATFORM_GL_H
