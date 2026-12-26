#pragma once

#include <SDL2/SDL_opengl.h>
#include <SDL2/SDL_opengl_glext.h>
#include <cstddef>
#include <cstdint>
#include <filesystem>

/**
 * @brief Renderizador OpenGL 3.3 Core que aísla la salida de PPSSPP en un FBO dedicado.
 *
 * Mantiene una textura de color (`GL_RGBA8`) y un renderbuffer `GL_DEPTH24_STENCIL8` de al menos
 * `1920x1088`, restaurando el estado global de OpenGL antes de dibujar el *fullscreen quad*
 * con preservación de relación `16:9` y filtro opcional de *scanlines* CRT.
 */
class GLRenderer {
public:
    GLRenderer() = default;
    ~GLRenderer();

    GLRenderer(const GLRenderer&) = delete;
    GLRenderer& operator=(const GLRenderer&) = delete;

    /** @brief Carga símbolos OpenGL 3.3 Core, crea el FBO inicial y compila el shader de presentación. */
    bool init();
    /** @brief Libera FBO, texturas, VAO/VBO y programa GLSL asociados. */
    void shutdown();

    /** @brief Garantiza que el FBO intermedio mida al menos `max(min_w, 1920) x max(min_h, 1088)`. */
    bool ensure_fbo_size(unsigned min_w, unsigned min_h);

    /** @brief Sube al FBO un fotograma renderizado por software (`XRGB8888`, `RGB565` o `0RGB1555`). */
    void upload_software_frame(const void* data, unsigned width, unsigned height,
                               size_t pitch, int pixel_format);

    /** @brief Registra las dimensiones reales entregadas por el renderizado hardware de PPSSPP. */
    void set_hw_frame_dimensions(unsigned width, unsigned height);

    /** @brief Vuelca la textura del FBO al framebuffer `0` respetando aspecto, origen GL y CRT scanlines. */
    void render_to_screen(int drawable_w, int drawable_h, float aspect_ratio,
                          bool bottom_left_origin, bool stretch_to_window,
                          bool crt_scanlines);

    /** @brief Limpia el backbuffer `0` con el fondo oscuro `#111318` cuando no hay juego activo. */
    void clear_screen_only(int drawable_w, int drawable_h);
    /** @brief Exporta el framebuffer final `0` a un archivo `.ppm` binario P6. */
    bool save_screen_ppm(const std::filesystem::path& path, int drawable_w, int drawable_h) const;
    /** @brief Captura el último frame del juego desde el FBO y lo guarda reescalado en PNG para las ranuras. */
    bool save_game_frame_png(const std::filesystem::path& path, bool bottom_left_origin,
                             unsigned target_width = 320) const;

    GLuint fbo_id() const { return fbo_; }               ///< Identificador OpenGL del FBO compartido con Libretro.
    unsigned frame_width() const { return frame_w_; }    ///< Ancho útil del último fotograma del juego.
    unsigned frame_height() const { return frame_h_; }   ///< Alto útil del último fotograma del juego.
    unsigned fbo_width() const { return fbo_w_; }        ///< Ancho asignado al FBO completo.
    unsigned fbo_height() const { return fbo_h_; }       ///< Alto asignado al FBO completo.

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
