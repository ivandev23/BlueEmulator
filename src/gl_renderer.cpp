#include "gl_renderer.hpp"
#include "libretro.h"
#include "psp_iso_reader.hpp"

#include <SDL2/SDL.h>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <vector>

namespace {

struct GLProcs {
    PFNGLACTIVETEXTUREPROC ActiveTexture = nullptr;
    PFNGLATTACHSHADERPROC AttachShader = nullptr;
    PFNGLBINDBUFFERPROC BindBuffer = nullptr;
    PFNGLBINDFRAMEBUFFERPROC BindFramebuffer = nullptr;
    PFNGLBINDRENDERBUFFERPROC BindRenderbuffer = nullptr;
    PFNGLBINDSAMPLERPROC BindSampler = nullptr;
    PFNGLBINDVERTEXARRAYPROC BindVertexArray = nullptr;
    PFNGLBUFFERDATAPROC BufferData = nullptr;
    PFNGLCHECKFRAMEBUFFERSTATUSPROC CheckFramebufferStatus = nullptr;
    PFNGLCOMPILESHADERPROC CompileShader = nullptr;
    PFNGLCREATEPROGRAMPROC CreateProgram = nullptr;
    PFNGLCREATESHADERPROC CreateShader = nullptr;
    PFNGLDELETEBUFFERSPROC DeleteBuffers = nullptr;
    PFNGLDELETEFRAMEBUFFERSPROC DeleteFramebuffers = nullptr;
    PFNGLDELETEPROGRAMPROC DeleteProgram = nullptr;
    PFNGLDELETERENDERBUFFERSPROC DeleteRenderbuffers = nullptr;
    PFNGLDELETESHADERPROC DeleteShader = nullptr;
    PFNGLDELETEVERTEXARRAYSPROC DeleteVertexArrays = nullptr;
    PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray = nullptr;
    PFNGLFRAMEBUFFERRENDERBUFFERPROC FramebufferRenderbuffer = nullptr;
    PFNGLFRAMEBUFFERTEXTURE2DPROC FramebufferTexture2D = nullptr;
    PFNGLGENBUFFERSPROC GenBuffers = nullptr;
    PFNGLGENFRAMEBUFFERSPROC GenFramebuffers = nullptr;
    PFNGLGENRENDERBUFFERSPROC GenRenderbuffers = nullptr;
    PFNGLGENVERTEXARRAYSPROC GenVertexArrays = nullptr;
    PFNGLGETPROGRAMINFOLOGPROC GetProgramInfoLog = nullptr;
    PFNGLGETPROGRAMIVPROC GetProgramiv = nullptr;
    PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog = nullptr;
    PFNGLGETSHADERIVPROC GetShaderiv = nullptr;
    PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation = nullptr;
    PFNGLLINKPROGRAMPROC LinkProgram = nullptr;
    PFNGLRENDERBUFFERSTORAGEPROC RenderbufferStorage = nullptr;
    PFNGLSHADERSOURCEPROC ShaderSource = nullptr;
    PFNGLUNIFORM1FPROC Uniform1f = nullptr;
    PFNGLUNIFORM1IPROC Uniform1i = nullptr;
    PFNGLUNIFORM2FPROC Uniform2f = nullptr;
    PFNGLUSEPROGRAMPROC UseProgram = nullptr;
    PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer = nullptr;
} glp;

template <typename T>
bool load_proc(T& fn, const char* name) {
    fn = reinterpret_cast<T>(SDL_GL_GetProcAddress(name));
    if (!fn) {
        std::fprintf(stderr, "[GL] Missing required OpenGL symbol: %s\n", name);
        return false;
    }
    return true;
}

const char* kVertexShaderSrc = R"(#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aUV;

uniform vec2 uUVScale;
uniform vec2 uUVOffset;

out vec2 vUV;

void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
    vUV = aUV * uUVScale + uUVOffset;
}
)";

const char* kFragmentShaderSrc = R"(#version 330 core
in vec2 vUV;

uniform sampler2D uTex;
uniform int uScanlines;
uniform vec2 uFrameSize;

out vec4 FragColor;

void main() {
    vec4 color = texture(uTex, vUV);
    if (uScanlines != 0) {
        float y = vUV.y * uFrameSize.y;
        float wave = 0.90 + 0.10 * sin(y * 3.14159265 * 2.0);
        color.rgb *= wave;
    }
    FragColor = vec4(color.rgb, 1.0);
}
)";

GLuint compile_shader(GLenum type, const char* src) {
    GLuint shader = glp.CreateShader(type);
    glp.ShaderSource(shader, 1, &src, nullptr);
    glp.CompileShader(shader);
    GLint ok = 0;
    glp.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glp.GetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[GL] Shader compile error: %s\n", log);
        glp.DeleteShader(shader);
        return 0;
    }
    return shader;
}

} // namespace

GLRenderer::~GLRenderer() {
    shutdown();
}

bool GLRenderer::load_gl_procs() {
    bool ok = true;
    ok &= load_proc(glp.ActiveTexture, "glActiveTexture");
    ok &= load_proc(glp.AttachShader, "glAttachShader");
    ok &= load_proc(glp.BindBuffer, "glBindBuffer");
    ok &= load_proc(glp.BindFramebuffer, "glBindFramebuffer");
    ok &= load_proc(glp.BindRenderbuffer, "glBindRenderbuffer");
    ok &= load_proc(glp.BindVertexArray, "glBindVertexArray");
    ok &= load_proc(glp.BufferData, "glBufferData");
    ok &= load_proc(glp.CheckFramebufferStatus, "glCheckFramebufferStatus");
    ok &= load_proc(glp.CompileShader, "glCompileShader");
    ok &= load_proc(glp.CreateProgram, "glCreateProgram");
    ok &= load_proc(glp.CreateShader, "glCreateShader");
    ok &= load_proc(glp.DeleteBuffers, "glDeleteBuffers");
    ok &= load_proc(glp.DeleteFramebuffers, "glDeleteFramebuffers");
    ok &= load_proc(glp.DeleteProgram, "glDeleteProgram");
    ok &= load_proc(glp.DeleteRenderbuffers, "glDeleteRenderbuffers");
    ok &= load_proc(glp.DeleteShader, "glDeleteShader");
    ok &= load_proc(glp.DeleteVertexArrays, "glDeleteVertexArrays");
    ok &= load_proc(glp.EnableVertexAttribArray, "glEnableVertexAttribArray");
    ok &= load_proc(glp.FramebufferRenderbuffer, "glFramebufferRenderbuffer");
    ok &= load_proc(glp.FramebufferTexture2D, "glFramebufferTexture2D");
    ok &= load_proc(glp.GenBuffers, "glGenBuffers");
    ok &= load_proc(glp.GenFramebuffers, "glGenFramebuffers");
    ok &= load_proc(glp.GenRenderbuffers, "glGenRenderbuffers");
    ok &= load_proc(glp.GenVertexArrays, "glGenVertexArrays");
    ok &= load_proc(glp.GetProgramInfoLog, "glGetProgramInfoLog");
    ok &= load_proc(glp.GetProgramiv, "glGetProgramiv");
    ok &= load_proc(glp.GetShaderInfoLog, "glGetShaderInfoLog");
    ok &= load_proc(glp.GetShaderiv, "glGetShaderiv");
    ok &= load_proc(glp.GetUniformLocation, "glGetUniformLocation");
    ok &= load_proc(glp.LinkProgram, "glLinkProgram");
    ok &= load_proc(glp.RenderbufferStorage, "glRenderbufferStorage");
    ok &= load_proc(glp.ShaderSource, "glShaderSource");
    ok &= load_proc(glp.Uniform1f, "glUniform1f");
    ok &= load_proc(glp.Uniform1i, "glUniform1i");
    ok &= load_proc(glp.Uniform2f, "glUniform2f");
    ok &= load_proc(glp.UseProgram, "glUseProgram");
    ok &= load_proc(glp.VertexAttribPointer, "glVertexAttribPointer");
    // Optional in GL 3.2, standard in GL 3.3+
    glp.BindSampler = reinterpret_cast<PFNGLBINDSAMPLERPROC>(SDL_GL_GetProcAddress("glBindSampler"));
    return ok;
}

bool GLRenderer::create_quad_pipeline() {
    GLuint vs = compile_shader(GL_VERTEX_SHADER, kVertexShaderSrc);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, kFragmentShaderSrc);
    if (!vs || !fs) {
        if (vs) glp.DeleteShader(vs);
        if (fs) glp.DeleteShader(fs);
        return false;
    }

    program_ = glp.CreateProgram();
    glp.AttachShader(program_, vs);
    glp.AttachShader(program_, fs);
    glp.LinkProgram(program_);
    glp.DeleteShader(vs);
    glp.DeleteShader(fs);

    GLint linked = 0;
    glp.GetProgramiv(program_, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[1024];
        glp.GetProgramInfoLog(program_, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[GL] Program link error: %s\n", log);
        glp.DeleteProgram(program_);
        program_ = 0;
        return false;
    }

    loc_tex_ = glp.GetUniformLocation(program_, "uTex");
    loc_uv_scale_ = glp.GetUniformLocation(program_, "uUVScale");
    loc_uv_offset_ = glp.GetUniformLocation(program_, "uUVOffset");
    loc_scanlines_ = glp.GetUniformLocation(program_, "uScanlines");
    loc_frame_size_ = glp.GetUniformLocation(program_, "uFrameSize");

    // Fullscreen quad: (x, y, u, v), where v=0 is bottom, v=1 is top.
    const float vertices[] = {
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f,
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 1.0f,
    };

    glp.GenVertexArrays(1, &vao_);
    glp.GenBuffers(1, &vbo_);
    glp.BindVertexArray(vao_);
    glp.BindBuffer(GL_ARRAY_BUFFER, vbo_);
    glp.BufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glp.EnableVertexAttribArray(0);
    glp.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glp.EnableVertexAttribArray(1);
    glp.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                            reinterpret_cast<void*>(2 * sizeof(float)));
    glp.BindVertexArray(0);
    glp.BindBuffer(GL_ARRAY_BUFFER, 0);
    return true;
}

bool GLRenderer::init() {
    if (initialized_) return true;
    if (!load_gl_procs()) return false;
    if (!create_quad_pipeline()) return false;
    if (!ensure_fbo_size(1920, 1088)) return false;
    initialized_ = true;
    return true;
}

void GLRenderer::destroy_fbo() {
    if (depth_rbo_) {
        glp.DeleteRenderbuffers(1, &depth_rbo_);
        depth_rbo_ = 0;
    }
    if (color_tex_) {
        glDeleteTextures(1, &color_tex_);
        color_tex_ = 0;
    }
    if (fbo_) {
        glp.DeleteFramebuffers(1, &fbo_);
        fbo_ = 0;
    }
    fbo_w_ = 0;
    fbo_h_ = 0;
}

void GLRenderer::shutdown() {
    if (!initialized_) return;
    destroy_fbo();
    if (vbo_) {
        glp.DeleteBuffers(1, &vbo_);
        vbo_ = 0;
    }
    if (vao_) {
        glp.DeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }
    if (program_) {
        glp.DeleteProgram(program_);
        program_ = 0;
    }
    initialized_ = false;
}

bool GLRenderer::ensure_fbo_size(unsigned min_w, unsigned min_h) {
    unsigned target_w = std::max(min_w, 1920u);
    unsigned target_h = std::max(min_h, 1088u);
    if (fbo_ != 0 && fbo_w_ >= target_w && fbo_h_ >= target_h) {
        return true;
    }

    target_w = std::max(target_w, fbo_w_);
    target_h = std::max(target_h, fbo_h_);
    destroy_fbo();

    glp.GenFramebuffers(1, &fbo_);
    glp.BindFramebuffer(GL_FRAMEBUFFER, fbo_);

    glGenTextures(1, &color_tex_);
    glBindTexture(GL_TEXTURE_2D, color_tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(target_w),
                 static_cast<GLsizei>(target_h), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glp.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_tex_, 0);

    glp.GenRenderbuffers(1, &depth_rbo_);
    glp.BindRenderbuffer(GL_RENDERBUFFER, depth_rbo_);
    glp.RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8,
                            static_cast<GLsizei>(target_w), static_cast<GLsizei>(target_h));
    glp.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                GL_RENDERBUFFER, depth_rbo_);

    GLenum status = glp.CheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindTexture(GL_TEXTURE_2D, 0);
    glp.BindRenderbuffer(GL_RENDERBUFFER, 0);
    glp.BindFramebuffer(GL_FRAMEBUFFER, 0);

    if (status != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "[GL] Incomplete FBO status: 0x%x\n", status);
        destroy_fbo();
        return false;
    }

    fbo_w_ = target_w;
    fbo_h_ = target_h;
    return true;
}

void GLRenderer::set_hw_frame_dimensions(unsigned width, unsigned height) {
    if (width == 0 || height == 0) return;
    if (width > fbo_w_ || height > fbo_h_) {
        ensure_fbo_size(width, height);
    }
    frame_w_ = width;
    frame_h_ = height;
    has_frame_ = true;
}

void GLRenderer::upload_software_frame(const void* data, unsigned width, unsigned height,
                                       size_t pitch, int pixel_format) {
    if (!data || width == 0 || height == 0) return;
    if (width > fbo_w_ || height > fbo_h_) {
        ensure_fbo_size(width, height);
    }

    std::vector<uint8_t> rgba(static_cast<size_t>(width) * height * 4);
    const auto* src_bytes = static_cast<const uint8_t*>(data);

    for (unsigned y = 0; y < height; ++y) {
        const uint8_t* row = src_bytes + static_cast<size_t>(y) * pitch;
        uint8_t* dst = rgba.data() + static_cast<size_t>(y) * width * 4;
        if (pixel_format == RETRO_PIXEL_FORMAT_XRGB8888) {
            const auto* px = reinterpret_cast<const uint32_t*>(row);
            for (unsigned x = 0; x < width; ++x) {
                uint32_t c = px[x];
                dst[x * 4 + 0] = static_cast<uint8_t>((c >> 16) & 0xFF);
                dst[x * 4 + 1] = static_cast<uint8_t>((c >> 8) & 0xFF);
                dst[x * 4 + 2] = static_cast<uint8_t>(c & 0xFF);
                dst[x * 4 + 3] = 0xFF;
            }
        } else if (pixel_format == RETRO_PIXEL_FORMAT_RGB565) {
            const auto* px = reinterpret_cast<const uint16_t*>(row);
            for (unsigned x = 0; x < width; ++x) {
                uint16_t c = px[x];
                uint8_t r = static_cast<uint8_t>(((c >> 11) & 0x1F) * 255 / 31);
                uint8_t g = static_cast<uint8_t>(((c >> 5) & 0x3F) * 255 / 63);
                uint8_t b = static_cast<uint8_t>((c & 0x1F) * 255 / 31);
                dst[x * 4 + 0] = r;
                dst[x * 4 + 1] = g;
                dst[x * 4 + 2] = b;
                dst[x * 4 + 3] = 0xFF;
            }
        } else {
            const auto* px = reinterpret_cast<const uint16_t*>(row);
            for (unsigned x = 0; x < width; ++x) {
                uint16_t c = px[x];
                uint8_t r = static_cast<uint8_t>(((c >> 10) & 0x1F) * 255 / 31);
                uint8_t g = static_cast<uint8_t>(((c >> 5) & 0x1F) * 255 / 31);
                uint8_t b = static_cast<uint8_t>((c & 0x1F) * 255 / 31);
                dst[x * 4 + 0] = r;
                dst[x * 4 + 1] = g;
                dst[x * 4 + 2] = b;
                dst[x * 4 + 3] = 0xFF;
            }
        }
    }

    glBindTexture(GL_TEXTURE_2D, color_tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(width),
                    static_cast<GLsizei>(height), GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glBindTexture(GL_TEXTURE_2D, 0);

    frame_w_ = width;
    frame_h_ = height;
    has_frame_ = true;
}

void GLRenderer::clear_screen_only(int drawable_w, int drawable_h) {
    glp.BindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glViewport(0, 0, drawable_w, drawable_h);
    glClearColor(0.067f, 0.075f, 0.094f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

void GLRenderer::render_to_screen(int drawable_w, int drawable_h, float aspect_ratio,
                                  bool bottom_left_origin, bool stretch_to_window,
                                  bool crt_scanlines) {
    clear_screen_only(drawable_w, drawable_h);
    if (!has_frame_ || drawable_w <= 0 || drawable_h <= 0 || fbo_w_ == 0 || fbo_h_ == 0) {
        return;
    }

    int vp_x = 0;
    int vp_y = 0;
    int vp_w = drawable_w;
    int vp_h = drawable_h;

    if (!stretch_to_window) {
        float target = aspect_ratio > 0.0f ? aspect_ratio : (16.0f / 9.0f);
        float win_aspect = static_cast<float>(drawable_w) / static_cast<float>(drawable_h);
        if (win_aspect > target) {
            vp_w = static_cast<int>(static_cast<float>(drawable_h) * target + 0.5f);
            vp_x = (drawable_w - vp_w) / 2;
        } else {
            vp_h = static_cast<int>(static_cast<float>(drawable_w) / target + 0.5f);
            vp_y = (drawable_h - vp_h) / 2;
        }
    }

    glViewport(vp_x, vp_y, vp_w, vp_h);
    glDisable(GL_BLEND);

    float u_max = static_cast<float>(frame_w_) / static_cast<float>(fbo_w_);
    float v_max = static_cast<float>(frame_h_) / static_cast<float>(fbo_h_);
    u_max = std::clamp(u_max, 0.001f, 1.0f);
    v_max = std::clamp(v_max, 0.001f, 1.0f);

    glp.UseProgram(program_);
    glp.ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, color_tex_);
    if (glp.BindSampler) {
        glp.BindSampler(0, 0);
    }
    glp.Uniform1i(loc_tex_, 0);
    glp.Uniform1i(loc_scanlines_, crt_scanlines ? 1 : 0);
    glp.Uniform2f(loc_frame_size_, static_cast<float>(fbo_w_), static_cast<float>(fbo_h_));

    if (bottom_left_origin) {
        glp.Uniform2f(loc_uv_scale_, u_max, v_max);
        glp.Uniform2f(loc_uv_offset_, 0.0f, 0.0f);
    } else {
        glp.Uniform2f(loc_uv_scale_, u_max, -v_max);
        glp.Uniform2f(loc_uv_offset_, 0.0f, v_max);
    }

    glp.BindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glp.BindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glp.UseProgram(0);
}

bool GLRenderer::save_screen_ppm(const std::filesystem::path& path, int drawable_w, int drawable_h) const {
    if (drawable_w <= 0 || drawable_h <= 0) return false;
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }

    std::vector<uint8_t> rgb(static_cast<size_t>(drawable_w) * drawable_h * 3);
    glp.BindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, drawable_w, drawable_h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    out << "P6\n" << drawable_w << " " << drawable_h << "\n255\n";
    // Flip vertically because glReadPixels starts at bottom-left.
    const size_t stride = static_cast<size_t>(drawable_w) * 3;
    for (int y = drawable_h - 1; y >= 0; --y) {
        out.write(reinterpret_cast<const char*>(rgb.data() + static_cast<size_t>(y) * stride),
                  static_cast<std::streamsize>(stride));
    }
    return out.good();
}

bool GLRenderer::save_game_frame_png(const std::filesystem::path& path, bool bottom_left_origin,
                                     unsigned target_width) const {
    if (!has_frame_ || fbo_ == 0 || frame_w_ == 0 || frame_h_ == 0) return false;

    std::vector<uint8_t> src(static_cast<size_t>(frame_w_) * frame_h_ * 4);
    glp.BindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, static_cast<GLsizei>(frame_w_), static_cast<GLsizei>(frame_h_),
                 GL_RGBA, GL_UNSIGNED_BYTE, src.data());
    glp.BindFramebuffer(GL_FRAMEBUFFER, 0);

    unsigned dst_w = (target_width > 0 && target_width < frame_w_) ? target_width : frame_w_;
    unsigned dst_h = std::max(1u, (frame_h_ * dst_w) / frame_w_);
    std::vector<uint8_t> dst(static_cast<size_t>(dst_w) * dst_h * 4);

    for (unsigned y = 0; y < dst_h; ++y) {
        float sy_f = (static_cast<float>(y) + 0.5f) * static_cast<float>(frame_h_) /
                     static_cast<float>(dst_h) - 0.5f;
        int sy0 = std::clamp(static_cast<int>(sy_f), 0, static_cast<int>(frame_h_) - 1);
        int sy1 = std::min(sy0 + 1, static_cast<int>(frame_h_) - 1);
        float fy = std::clamp(sy_f - static_cast<float>(sy0), 0.0f, 1.0f);

        int r0 = bottom_left_origin ? (static_cast<int>(frame_h_) - 1 - sy0) : sy0;
        int r1 = bottom_left_origin ? (static_cast<int>(frame_h_) - 1 - sy1) : sy1;

        for (unsigned x = 0; x < dst_w; ++x) {
            float sx_f = (static_cast<float>(x) + 0.5f) * static_cast<float>(frame_w_) /
                         static_cast<float>(dst_w) - 0.5f;
            int sx0 = std::clamp(static_cast<int>(sx_f), 0, static_cast<int>(frame_w_) - 1);
            int sx1 = std::min(sx0 + 1, static_cast<int>(frame_w_) - 1);
            float fx = std::clamp(sx_f - static_cast<float>(sx0), 0.0f, 1.0f);

            const uint8_t* p00 = &src[(static_cast<size_t>(r0) * frame_w_ + sx0) * 4];
            const uint8_t* p10 = &src[(static_cast<size_t>(r0) * frame_w_ + sx1) * 4];
            const uint8_t* p01 = &src[(static_cast<size_t>(r1) * frame_w_ + sx0) * 4];
            const uint8_t* p11 = &src[(static_cast<size_t>(r1) * frame_w_ + sx1) * 4];

            uint8_t* out = &dst[(static_cast<size_t>(y) * dst_w + x) * 4];
            for (int c = 0; c < 3; ++c) {
                float top = p00[c] * (1.0f - fx) + p10[c] * fx;
                float bot = p01[c] * (1.0f - fx) + p11[c] * fx;
                out[c] = static_cast<uint8_t>(std::clamp(top * (1.0f - fy) + bot * fy + 0.5f, 0.0f, 255.0f));
            }
            out[3] = 255;
        }
    }

    return save_rgba_to_png_file(path, dst.data(), static_cast<int>(dst_w), static_cast<int>(dst_h));
}
