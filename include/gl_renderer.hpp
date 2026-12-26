#pragma once

#include <SDL2/SDL_opengl.h>
#include <SDL2/SDL_opengl_glext.h>
#include <cstddef>
#include <cstdint>
#include <filesystem>

class GLRenderer {
public:
    GLRenderer() = default;
    ~GLRenderer();

    GLRenderer(const GLRenderer&) = delete;
    GLRenderer& operator=(const GLRenderer&) = delete;

    // Must be called after creating an active OpenGL 3.3 Core context.
    bool init();
    void shutdown();

    // Ensures the core FBO is at least `min_w x min_h`.
    bool ensure_fbo_size(unsigned min_w, unsigned min_h);

    // Updates latest software-rendered frame when HW render is inactive.
    void upload_software_frame(const void* data, unsigned width, unsigned height,
                               size_t pitch, int pixel_format);

    // Notifies that the core rendered a new HW frame of size `width x height`.
    void set_hw_frame_dimensions(unsigned width, unsigned height);

    // Blits the latest core frame onto the default framebuffer (FBO 0).
    void render_to_screen(int drawable_w, int drawable_h, float aspect_ratio,
                          bool bottom_left_origin, bool stretch_to_window,
                          bool crt_scanlines);

    void clear_screen_only(int drawable_w, int drawable_h);
    bool save_screen_ppm(const std::filesystem::path& path, int drawable_w, int drawable_h) const;
    bool save_game_frame_png(const std::filesystem::path& path, bool bottom_left_origin,
                             unsigned target_width = 320) const;

    GLuint fbo_id() const { return fbo_; }
    unsigned frame_width() const { return frame_w_; }
    unsigned frame_height() const { return frame_h_; }
    unsigned fbo_width() const { return fbo_w_; }
    unsigned fbo_height() const { return fbo_h_; }

private:
    bool load_gl_procs();
    bool create_quad_pipeline();
    void destroy_fbo();

    bool initialized_ = false;
    GLuint fbo_ = 0;
    GLuint color_tex_ = 0;
    GLuint depth_rbo_ = 0;
    unsigned fbo_w_ = 0;
    unsigned fbo_h_ = 0;
    unsigned frame_w_ = 480;
    unsigned frame_h_ = 272;
    bool has_frame_ = false;

    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    GLuint program_ = 0;
    GLint loc_tex_ = -1;
    GLint loc_uv_scale_ = -1;
    GLint loc_uv_offset_ = -1;
    GLint loc_scanlines_ = -1;
    GLint loc_frame_size_ = -1;
};
