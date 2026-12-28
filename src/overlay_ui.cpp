#include "overlay_ui.hpp"
#include "gl_renderer.hpp"
#include "input_audio.hpp"
#include "libretro_host.hpp"

#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl2.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <vector>

namespace fs = std::filesystem;

namespace {

inline ImVec4 rgba(const float c[4]) {
    return ImVec4(c[0], c[1], c[2], c[3]);
}

float smooth_toward(float current, float target, float speed, float dt) {
    float t = 1.0f - std::exp(-speed * std::clamp(dt, 0.0f, 0.1f));
    return current + (target - current) * t;
}

UiSfx sfx_for_core_option_value(const std::string& raw_val) {
    std::string val = raw_val;
    std::transform(val.begin(), val.end(), val.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (val == "enabled" || val == "true" || val == "on" || val == "yes") {
        return UiSfx::ToggleOn;
    }
    if (val == "disabled" || val == "false" || val == "off" || val == "no" || val == "none") {
        return UiSfx::ToggleOff;
    }
    return UiSfx::Confirm;
}

struct CharacterMoves {
    const char* name;
    const char* style;
    struct Move {
        const char* title;
        const char* input;
        const char* note;
    };
    const Move* moves;
    size_t count;
};

constexpr CharacterMoves::Move kSolMoves[] = {
    {"Gun Flame", "236 + P", "Proyectil terrestre de fuego (FRC)"},
    {"Gun Flame (Feint)", "214 + P", "Finta sin proyectil"},
    {"Volcanic Viper", "623 + S o HS", "Anti-aereo invencible (funciona en aire)"},
    {"Bandit Revolver", "236 + K", "Patada giratoria hacia adelante (aerea)"},
    {"Bandit Bringer", "214 + K", "Salto con golpe descendente (aereo)"},
    {"Riot Stamp", "214 + K (cerca pared)", "Rebote en pared tras golpe"},
    {"Wild Throw", "623 + K", "Agarre de comando cercano"},
    {"Grand Viper", "214 + S (mantener S)", "Deslizamiento rapido con multi-golpes"},
    {"Tyrant Rave ver. Beta", "632146 + HS", "Overdrive (50% Tension)"},
    {"Dragon Install", "214214 + S", "Transformacion temporal (50% Tension)"},
};

constexpr CharacterMoves::Move kKyMoves[] = {
    {"Stun Edge", "236 + S o HS", "Proyectil electrico rapido / potente"},
    {"Charged Stun Edge", "236 + D", "Proyectil multi-golpe"},
    {"Aerial Stun Edge", "j.236 + S o HS", "Proyectil en el aire"},
    {"Vapor Thrust", "623 + S o HS", "Anti-aereo invencible"},
    {"Stun Dipper", "236 + K", "Deslizamiento bajo en dos golpes"},
    {"Greed Sever", "214 + K", "Overhead que rompe guardia baja"},
    {"Ride the Lightning", "632146 + HS", "Overdrive veloz (tambien en aire)"},
    {"Sacred Edge", "236236 + P", "Gran proyectil Overdrive (50% Tension)"},
};

constexpr CharacterMoves::Move kMayMoves[] = {
    {"Mr. Dolphin (Horizontal)", "[4]6 + S o HS", "Cargar atras y adelante (invoca delfin)"},
    {"Mr. Dolphin (Vertical)", "[2]8 + S o HS", "Cargar abajo y arriba"},
    {"Restive Rolling", "236 + P o K", "Ataque giratorio con ancla"},
    {"Overhead Kiss", "623 + K", "Agarre de comando"},
    {"Applause for the Victim", "214 + P/K/S/HS", "Invoca anillo/proyectil segun boton"},
    {"Great Yamada Attack", "236236 + S", "Overdrive ballena gigante (50% Tension)"},
};

constexpr CharacterMoves::Move kMilliaMoves[] = {
    {"Tandem Top", "236 + S o HS", "Proyectil disco de oki (controla al caer)"},
    {"Iron Savior", "214 + P", "Deslizamiento bajo rapido"},
    {"Bad Moon", "j.236 + P", "Giro descendente rapido en aire"},
    {"Turbo Fall", "j.214 + K", "Caida rapida para mixups"},
    {"Secret Garden", "214 + HS (mantener)", "Orbe teledirigido controlable"},
    {"Winger", "2141236 + HS", "Overdrive con invencibilidad"},
};

constexpr CharacterMoves::Move kChippMoves[] = {
    {"Alpha Blade", "236 + P", "Corte teletransportado (tambien aereo)"},
    {"Beta Blade", "623 + S", "Anti-aereo invencible"},
    {"Gamma Blade", "236 + HS", "Clon que avanza atacando"},
    {"Genrouzan", "63214 + K", "Agarre teletransportado"},
    {"Tsuyoshi-shiki Ten'i", "22 + P/K/S/HS", "Teletransporte en distintas alturas"},
    {"Zansei Rouga", "632146 + HS", "Overdrive combo rapido"},
};

constexpr CharacterMoves::Move kPotemkinMoves[] = {
    {"Potemkin Buster", "632146 + P", "Agarre de comando de altisimo dano"},
    {"Heat Knuckle", "623 + HS", "Agarre anti-aereo de fuego"},
    {"Mega Fist (Forward/Back)", "236 + P / 214 + P", "Salto corto con golpe overhead"},
    {"Slide Head", "236 + S", "Golpe al suelo imbloqueable a distancia"},
    {"Hammer Fall", "[4]6 + HS", "Carga con armadura (cancela con P)"},
    {"F.D.B.", "214 + K", "Refleja proyectiles o crea bomba"},
    {"Heavenly Potemkin Buster", "236236 + S", "Overdrive anti-aereo espectacular"},
};

constexpr CharacterMoves::Move kBaikenMoves[] = {
    {"Tatami Gaeshi", "236 + K", "Levanta tatami (tambien en el aire)"},
    {"Youzansen", "j.623 + S", "Overhead aereo rapidisimo"},
    {"Kabari", "41236 + S o HS", "Lanza gancho con seguimiento"},
    {"Suzuran", "41236 + K", "Paso con auto-guardia hacia adelante"},
    {"Guard Cancel (Azami/Counters)", "En bloqueo: S / HS / K / P", "Contraataques unicos desde guardia"},
    {"Baku", "632146 + S", "Overdrive con estados alterados"},
};

constexpr CharacterMoves::Move kDizzyMoves[] = {
    {"Fish (Spear)", "236 + P/K", "Invoca lanza de hielo"},
    {"Bubble", "214 + P/K", "Invoca burbuja flotante"},
    {"Grim Reaper", "236 + S/HS", "Invoca guadana oscura/luz"},
    {"Michael Sword", "214 + S", "Rayo vertical frente a ti"},
    {"Imperial Ray", "632146 + S", "Overdrive multiproyectil"},
    {"Gamma Ray", "632146 + HS (con 100% / condiciones)", "Laser masivo de pantalla completa"},
};

constexpr CharacterMoves kCharacters[] = {
    {"Sol Badguy", "Rushdown / Presion", kSolMoves, sizeof(kSolMoves) / sizeof(kSolMoves[0])},
    {"Ky Kiske", "All-Rounder / Neutral", kKyMoves, sizeof(kKyMoves) / sizeof(kKyMoves[0])},
    {"May", "Carga / Mixup", kMayMoves, sizeof(kMayMoves) / sizeof(kMayMoves[0])},
    {"Millia Rage", "Setplay / Movilidad", kMilliaMoves, sizeof(kMilliaMoves) / sizeof(kMilliaMoves[0])},
    {"Chipp Zanuff", "Velocidad extrema", kChippMoves, sizeof(kChippMoves) / sizeof(kChippMoves[0])},
    {"Potemkin", "Grappler / Fuerza bruta", kPotemkinMoves, sizeof(kPotemkinMoves) / sizeof(kPotemkinMoves[0])},
    {"Baiken", "Defensa / Contraataque", kBaikenMoves, sizeof(kBaikenMoves) / sizeof(kBaikenMoves[0])},
    {"Dizzy", "Zoner / Invocaciones", kDizzyMoves, sizeof(kDizzyMoves) / sizeof(kDizzyMoves[0])},
};

bool contains_icase(const std::string& haystack, const char* needle) {
    if (!needle || needle[0] == '\0') return true;
    std::string h = haystack;
    std::string n = needle;
    std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return h.find(n) != std::string::npos;
}

void draw_gg_direction_glyph(int dir, bool held) {
    constexpr float kBox = 19.0f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(kBox, kBox));
    ImVec2 p1(p0.x + kBox, p0.y + kBox);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    const ImU32 bg = held ? IM_COL32(46, 36, 20, 235) : IM_COL32(20, 25, 34, 235);
    const ImU32 border = held ? IM_COL32(255, 198, 88, 230) : IM_COL32(191, 234, 255, 110);
    const ImU32 arrow_col = held ? IM_COL32(255, 214, 120, 255) : IM_COL32(191, 234, 255, 255);
    dl->AddRectFilled(p0, p1, bg, 0.0f);
    dl->AddRect(p0, p1, border, 0.0f, 0, held ? 1.4f : 1.0f);

    constexpr float kDiag = 0.7071f;
    static constexpr float kDirs[10][2] = {
        {0.0f, 0.0f},     // 0 unused
        {-kDiag, kDiag},  // 1 down-left
        {0.0f, 1.0f},     // 2 down
        {kDiag, kDiag},   // 3 down-right
        {-1.0f, 0.0f},    // 4 left
        {0.0f, 0.0f},     // 5 neutral
        {1.0f, 0.0f},     // 6 right
        {-kDiag, -kDiag}, // 7 up-left
        {0.0f, -1.0f},    // 8 up
        {kDiag, -kDiag},  // 9 up-right
    };
    if (dir < 1 || dir > 9 || dir == 5) return;

    const float dx = kDirs[dir][0];
    const float dy = kDirs[dir][1];
    const float cx = (p0.x + p1.x) * 0.5f;
    const float cy = (p0.y + p1.y) * 0.5f;

    ImVec2 p_tail(cx - dx * 5.2f, cy - dy * 5.2f);
    ImVec2 p_neck(cx + dx * 1.4f, cy + dy * 1.4f);
    ImVec2 p_tip(cx + dx * 5.6f, cy + dy * 5.6f);
    ImVec2 p_left(cx + dx * 0.3f - dy * 3.8f, cy + dy * 0.3f + dx * 3.8f);
    ImVec2 p_right(cx + dx * 0.3f + dy * 3.8f, cy + dy * 0.3f - dx * 3.8f);

    dl->AddLine(p_tail, p_neck, arrow_col, 2.0f);
    dl->AddTriangleFilled(p_tip, p_left, p_right, arrow_col);
}

void draw_gg_badge(const char* label, ImU32 fill_col, ImU32 border_col,
                   ImU32 text_col = IM_COL32(255, 255, 255, 255),
                   float min_width = 20.0f) {
    ImVec2 txt_sz = ImGui::CalcTextSize(label);
    const float w = std::max(min_width, txt_sz.x + 10.0f);
    const float h = 19.0f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(w, h));
    ImVec2 p1(p0.x + w, p0.y + h);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, p1, fill_col, 0.0f);
    dl->AddRect(p0, p1, border_col, 0.0f, 0, 1.0f);
    ImVec2 tpos(p0.x + (w - txt_sz.x) * 0.5f, p0.y + (h - txt_sz.y) * 0.5f - 0.5f);
    dl->AddText(tpos, text_col, label);
}

bool draw_gg_attack_token(const std::string& tok) {
    if (tok == "P") {
        draw_gg_badge("P", IM_COL32(219, 68, 148, 255), IM_COL32(255, 174, 218, 255));
        return true;
    }
    if (tok == "K") {
        draw_gg_badge("K", IM_COL32(44, 126, 232, 255), IM_COL32(158, 208, 255, 255));
        return true;
    }
    if (tok == "S") {
        draw_gg_badge("S", IM_COL32(34, 162, 82, 255), IM_COL32(142, 238, 178, 255));
        return true;
    }
    if (tok == "HS") {
        draw_gg_badge("HS", IM_COL32(212, 52, 52, 255), IM_COL32(255, 160, 160, 255),
                      IM_COL32(255, 255, 255, 255), 26.0f);
        return true;
    }
    if (tok == "D") {
        draw_gg_badge("D", IM_COL32(226, 122, 24, 255), IM_COL32(255, 205, 146, 255));
        return true;
    }
    return false;
}

void draw_gg_inline_text(const char* text, ImU32 col) {
    ImVec2 sz = ImGui::CalcTextSize(text);
    const float h = 19.0f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(sz.x, h));
    ImVec2 tpos(p0.x, p0.y + (h - sz.y) * 0.5f - 0.5f);
    ImGui::GetWindowDrawList()->AddText(tpos, col, text);
}

void render_gg_command_line(const std::string& cmd, ImFont* badge_font, ImFont* small_font) {
    bool first = true;
    auto advance = [&](float gap = 3.0f) {
        if (!first) ImGui::SameLine(0.0f, gap);
        first = false;
    };

    size_t i = 0;
    const size_t n = cmd.size();
    while (i < n) {
        if (cmd[i] == ' ') {
            ++i;
            continue;
        }
        if (cmd.compare(i, 11, "En bloqueo:") == 0) {
            advance(4.0f);
            if (small_font) ImGui::PushFont(small_font, small_font->LegacySize);
            draw_gg_inline_text("En bloqueo:", IM_COL32(191, 217, 240, 255));
            if (small_font) ImGui::PopFont();
            i += 11;
            continue;
        }
        if (cmd.compare(i, 2, "j.") == 0) {
            advance(4.0f);
            if (small_font) ImGui::PushFont(small_font, 12.5f);
            draw_gg_badge("AIRE", IM_COL32(30, 74, 104, 245), IM_COL32(191, 234, 255, 180),
                          IM_COL32(191, 234, 255, 255), 34.0f);
            if (small_font) ImGui::PopFont();
            i += 2;
            continue;
        }
        if (cmd[i] == '[' && i + 2 < n && cmd[i + 1] >= '1' && cmd[i + 1] <= '9' &&
            cmd[i + 1] != '5' && cmd[i + 2] == ']') {
            advance(3.0f);
            draw_gg_direction_glyph(cmd[i + 1] - '0', true);
            i += 3;
            continue;
        }
        if (cmd[i] >= '1' && cmd[i] <= '9' && cmd[i] != '5') {
            advance(2.5f);
            draw_gg_direction_glyph(cmd[i] - '0', false);
            ++i;
            continue;
        }
        if (cmd[i] == '+') {
            advance(5.0f);
            if (small_font) ImGui::PushFont(small_font, small_font->LegacySize);
            draw_gg_inline_text("+", IM_COL32(199, 224, 245, 255));
            if (small_font) ImGui::PopFont();
            ++i;
            continue;
        }
        if (cmd[i] == '/') {
            advance(4.0f);
            if (small_font) ImGui::PushFont(small_font, small_font->LegacySize);
            draw_gg_inline_text("/", IM_COL32(158, 184, 209, 255));
            if (small_font) ImGui::PopFont();
            ++i;
            continue;
        }
        if (cmd.compare(i, 2, "HS") == 0) {
            advance(3.0f);
            if (badge_font) ImGui::PushFont(badge_font, 13.5f);
            draw_gg_attack_token("HS");
            if (badge_font) ImGui::PopFont();
            i += 2;
            continue;
        }
        if ((cmd[i] == 'P' || cmd[i] == 'K' || cmd[i] == 'S' || cmd[i] == 'D') &&
            (i + 1 == n || !std::isalpha(static_cast<unsigned char>(cmd[i + 1])))) {
            advance(3.0f);
            if (badge_font) ImGui::PushFont(badge_font, 13.5f);
            draw_gg_attack_token(std::string(1, cmd[i]));
            if (badge_font) ImGui::PopFont();
            ++i;
            continue;
        }
        if (cmd[i] == 'o' &&
            (i == 0 || cmd[i - 1] == ' ') &&
            (i + 1 == n || cmd[i + 1] == ' ')) {
            advance(5.0f);
            if (small_font) ImGui::PushFont(small_font, small_font->LegacySize);
            draw_gg_inline_text("o", IM_COL32(158, 184, 209, 255));
            if (small_font) ImGui::PopFont();
            ++i;
            continue;
        }
        size_t j = i + 1;
        while (j < n && cmd[j] != ' ' && cmd[j] != '/' && cmd[j] != '+') ++j;
        advance(4.0f);
        if (small_font) ImGui::PushFont(small_font, small_font->LegacySize);
        draw_gg_inline_text(cmd.substr(i, j - i).c_str(), IM_COL32(194, 217, 240, 255));
        if (small_font) ImGui::PopFont();
        i = j;
    }
}

void render_gg_input_visual(const char* raw_input, ImFont* badge_font, ImFont* small_font) {
    if (!raw_input) return;
    std::string s = raw_input;
    std::string note;
    size_t paren = s.find('(');
    if (paren != std::string::npos) {
        note = s.substr(paren);
        s.erase(paren);
        while (!s.empty() && s.back() == ' ') s.pop_back();
    }

    // Split multiple complete alternative motions like "236 + P / 214 + P" across clean lines.
    std::vector<std::string> lines;
    size_t split_pos = s.find(" / ");
    if (split_pos != std::string::npos &&
        s.find("En bloqueo:") == std::string::npos &&
        std::any_of(s.begin() + static_cast<std::ptrdiff_t>(split_pos), s.end(),
                    [](unsigned char c) { return std::isdigit(c) != 0; })) {
        size_t start = 0;
        while (true) {
            size_t next = s.find(" / ", start);
            if (next == std::string::npos) {
                lines.push_back(s.substr(start));
                break;
            }
            lines.push_back(s.substr(start, next - start));
            start = next + 3;
        }
    } else {
        lines.push_back(s);
    }

    ImGui::BeginGroup();
    for (size_t li = 0; li < lines.size(); ++li) {
        render_gg_command_line(lines[li], badge_font, small_font);
    }
    if (!note.empty()) {
        if (small_font) ImGui::PushFont(small_font, 13.0f);
        ImGui::TextDisabled("%s", note.c_str());
        if (small_font) ImGui::PopFont();
    }
    ImGui::EndGroup();
}

} // namespace

OverlayUI::~OverlayUI() {
    shutdown();
}

bool OverlayUI::init(SDL_Window* window, SDL_GLContext gl_ctx,
                     const fs::path& app_font_dir, const fs::path& fallback_font_dir,
                     const fs::path& icon_path) {
    if (initialized_) return true;
    window_ = window;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad |
                      ImGuiConfigFlags_NoMouseCursorChange;
    io.IniFilename = nullptr;

    std::error_code ec;
    ImFontConfig pixel_cfg;
    pixel_cfg.OversampleH = 1;
    pixel_cfg.OversampleV = 1;
    pixel_cfg.PixelSnapH = true;

    fs::path pixel_path = app_font_dir / "PixelifySans.ttf";
    fs::path reg_fallback = fallback_font_dir / "Roboto_SemiCondensed-Regular.ttf";
    fs::path bold_fallback = fallback_font_dir / "Roboto_SemiCondensed-Bold.ttf";
    fs::path mono_path = fallback_font_dir / "Inconsolata-Regular.ttf";

    const bool has_reg_fallback = !fallback_font_dir.empty() && fs::exists(reg_fallback, ec);
    const bool has_bold_fallback = !fallback_font_dir.empty() && fs::exists(bold_fallback, ec);

    // Excluir dígitos (0-9) de PixelifySans para renderizar los números con Roboto limpia.
    static const ImWchar kExcludeDigits[] = { '0', '9', 0 };
    auto load_pixel_with_clean_digits = [&](float pixel_size, const fs::path& digit_font, bool has_digit_font) -> ImFont* {
        ImFontConfig cfg = pixel_cfg;
        if (has_digit_font) {
            cfg.GlyphExcludeRanges = kExcludeDigits;
        }
        ImFont* font = io.Fonts->AddFontFromFileTTF(pixel_path.u8string().c_str(), pixel_size, &cfg);
        if (font && has_digit_font) {
            ImFontConfig merge_cfg;
            merge_cfg.MergeMode = true;
            merge_cfg.DstFont = font;
            io.Fonts->AddFontFromFileTTF(digit_font.u8string().c_str(), pixel_size * 0.96f, &merge_cfg);
        }
        return font;
    };

    if (!app_font_dir.empty() && fs::exists(pixel_path, ec)) {
        font_regular_ = load_pixel_with_clean_digits(16.5f, reg_fallback, has_reg_fallback);
        const fs::path& bold_digit_font = has_bold_fallback ? bold_fallback : reg_fallback;
        font_bold_ = load_pixel_with_clean_digits(18.0f, bold_digit_font, has_bold_fallback || has_reg_fallback);
    }
    if (has_reg_fallback) {
        font_small_ = io.Fonts->AddFontFromFileTTF(reg_fallback.u8string().c_str(), 14.5f);
        if (!font_regular_) {
            font_regular_ = io.Fonts->AddFontFromFileTTF(reg_fallback.u8string().c_str(), 16.5f);
        }
    }
    if (has_bold_fallback) {
        font_title_ = io.Fonts->AddFontFromFileTTF(bold_fallback.u8string().c_str(), 18.0f);
        if (!font_bold_) {
            font_bold_ = font_title_;
        }
    }
    if (!fallback_font_dir.empty() && fs::exists(mono_path, ec)) {
        font_mono_ = io.Fonts->AddFontFromFileTTF(mono_path.u8string().c_str(), 14.5f);
    }

    if (!font_regular_) font_regular_ = io.Fonts->AddFontDefault();
    if (!font_bold_) font_bold_ = font_regular_;
    if (!font_small_) font_small_ = font_regular_;
    if (!font_title_) font_title_ = font_small_;
    if (!font_mono_) font_mono_ = font_small_;

    apply_theme();

    if (!ImGui_ImplSDL2_InitForOpenGL(window, gl_ctx)) {
        return false;
    }
    if (!ImGui_ImplOpenGL3_Init("#version 330")) {
        ImGui_ImplSDL2_Shutdown();
        return false;
    }
    if (!icon_path.empty()) {
        fs::path asset_dir = icon_path.parent_path();
        if (fs::exists(icon_path, ec)) {
            int iw = 0, ih = 0;
            app_icon_tex_ = load_png_file_to_gl(icon_path, iw, ih);
        }
        fs::path bg_path = asset_dir / "app_bg.png";
        if (!fs::exists(bg_path, ec)) {
            bg_path = asset_dir / "splash_bg.png";
        }
        if (fs::exists(bg_path, ec)) {
            app_bg_tex_ = load_png_file_to_gl(bg_path, app_bg_w_, app_bg_h_);
        }
    }
    initialized_ = true;
    return true;
}

namespace {
void push_scaled_font(ImFont* font, float size) {
    if (font) {
        ImGui::PushFont(font, size > 0.0f ? size : font->LegacySize);
    }
}
} // namespace

void OverlayUI::push_bold(float size) const {
    push_scaled_font(font_bold_, size);
}

void OverlayUI::push_title(float size) const {
    push_scaled_font(font_title_, size);
}

void OverlayUI::push_small(float size) const {
    push_scaled_font(font_small_, size);
}

void OverlayUI::push_mono(float size) const {
    push_scaled_font(font_mono_, size);
}

void OverlayUI::pop_font() const {
    if (font_bold_ || font_title_ || font_small_ || font_mono_) {
        ImGui::PopFont();
    }
}

void OverlayUI::draw_rounded_image(GLuint tex, float w, float h, float rounding,
                                     unsigned int border_col) const {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(w, h));
    ImVec2 p_max(pos.x + w, pos.y + h);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddImageRounded(static_cast<ImTextureID>(tex), pos, p_max,
                        ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                        IM_COL32(255, 255, 255, 255), rounding);
    if (border_col != 0) {
        dl->AddRect(pos, p_max, border_col, rounding, 0, 1.5f);
    }
}

void OverlayUI::shutdown() {
    if (!initialized_) return;
    stop_native_file_dialog();
    release_splash_textures();
    if (app_bg_tex_ != 0) {
        glDeleteTextures(1, &app_bg_tex_);
        app_bg_tex_ = 0;
    }
    if (app_icon_tex_ != 0) {
        glDeleteTextures(1, &app_icon_tex_);
        app_icon_tex_ = 0;
    }
    release_library_textures(library_);
    release_slot_thumbnails();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    initialized_ = false;
}

void OverlayUI::invalidate_slot_thumbnails() {
    release_slot_thumbnails();
}

void OverlayUI::release_slot_thumbnails() {
    for (auto& kv : slot_thumbs_) {
        if (kv.second.tex != 0) {
            glDeleteTextures(1, &kv.second.tex);
        }
    }
    slot_thumbs_.clear();
}

const OverlayUI::SlotThumbnail* OverlayUI::get_slot_thumbnail(const fs::path& png_path) {
    std::string key = png_path.string();
    std::error_code ec;
    bool file_exists = fs::exists(png_path, ec);
    fs::file_time_type mtime{};
    if (file_exists) {
        mtime = fs::last_write_time(png_path, ec);
    }

    auto it = slot_thumbs_.find(key);
    if (it != slot_thumbs_.end()) {
        if (!file_exists) {
            if (it->second.tex != 0) glDeleteTextures(1, &it->second.tex);
            it->second = SlotThumbnail{};
            return nullptr;
        }
        if (it->second.exists && it->second.mtime == mtime && it->second.tex != 0) {
            return &it->second;
        }
        if (it->second.tex != 0) glDeleteTextures(1, &it->second.tex);
    }

    if (!file_exists) {
        slot_thumbs_[key] = SlotThumbnail{};
        return nullptr;
    }

    SlotThumbnail entry;
    entry.tex = load_png_file_to_gl(png_path, entry.w, entry.h);
    entry.mtime = mtime;
    entry.exists = (entry.tex != 0);
    slot_thumbs_[key] = entry;
    return entry.exists ? &slot_thumbs_[key] : nullptr;
}

void OverlayUI::init_splash(const fs::path& asset_dir) {
    release_splash_textures();
    std::error_code ec;
    fs::path bg_p = asset_dir / "splash_bg.png";
    fs::path logo_p = asset_dir / "splash_logo.png";
    fs::path text_p = asset_dir / "splash_text.png";
    if (!fs::exists(bg_p, ec)) return;

    splash_bg_tex_ = load_png_file_to_gl(bg_p, splash_bg_w_, splash_bg_h_);
    if (splash_bg_tex_ == 0) return;

    if (fs::exists(logo_p, ec)) {
        splash_logo_tex_ = load_png_file_to_gl(logo_p, splash_logo_w_, splash_logo_h_);
    }
    if (fs::exists(text_p, ec)) {
        splash_text_tex_ = load_png_file_to_gl(text_p, splash_text_w_, splash_text_h_);
    }
    splash_active_ = true;
    splash_clock_started_ = false;
    splash_boot_sfx_played_ = false;
}

void OverlayUI::release_splash_textures() {
    if (splash_bg_tex_ != 0) {
        glDeleteTextures(1, &splash_bg_tex_);
        splash_bg_tex_ = 0;
    }
    if (splash_logo_tex_ != 0) {
        glDeleteTextures(1, &splash_logo_tex_);
        splash_logo_tex_ = 0;
    }
    if (splash_text_tex_ != 0) {
        glDeleteTextures(1, &splash_text_tex_);
        splash_text_tex_ = 0;
    }
    splash_active_ = false;
}

void OverlayUI::render_splash_screen(InputAudioSystem& input_audio, const HostConfig& cfg) {
    if (!splash_active_ || splash_bg_tex_ == 0) return;

    const auto now = std::chrono::steady_clock::now();
    if (!splash_clock_started_) {
        splash_start_tp_ = now;
        splash_clock_started_ = true;
    }

    constexpr float kHoldSec = 3.00f;
    constexpr float kFadeSec = 0.65f;
    constexpr float kBootTriggerSec = 2.15f; // Crescendo (+0.78s) aligns cleanly with fade-out start at 3.00s.
    const float elapsed = std::chrono::duration<float>(now - splash_start_tp_).count();

    if (!splash_boot_sfx_played_ && elapsed >= kBootTriggerSec) {
        splash_boot_sfx_played_ = true;
        input_audio.play_ui_sound(cfg.audio_volume * cfg.ui_sound_volume, UiSfx::Boot);
    }

    if (elapsed >= kHoldSec + kFadeSec) {
        release_splash_textures();
        return;
    }

    float fade_t = 0.0f;
    float alpha = 1.0f;
    if (elapsed > kHoldSec) {
        float u = std::clamp((elapsed - kHoldSec) / kFadeSec, 0.0f, 1.0f);
        fade_t = u * u * (3.0f - 2.0f * u);
        alpha = 1.0f - fade_t;
    }
    if (alpha <= 0.004f) {
        release_splash_textures();
        return;
    }

    ImGuiViewport* vp = ImGui::GetMainViewport();
    if (vp->Size.x <= 0.0f || vp->Size.y <= 0.0f) return;

    constexpr float kSvgW = 1672.0f;
    constexpr float kSvgH = 941.0f;
    const float base_scale = std::max(vp->Size.x / kSvgW, vp->Size.y / kSvgH);
    const float zoom_scale = base_scale * (1.0f + 0.028f * fade_t);
    const float draw_w = kSvgW * zoom_scale;
    const float draw_h = kSvgH * zoom_scale;
    const ImVec2 origin(vp->Pos.x + (vp->Size.x - draw_w) * 0.5f,
                        vp->Pos.y + (vp->Size.y - draw_h) * 0.5f);

    auto svg_pt = [&](float x, float y) -> ImVec2 {
        return ImVec2(origin.x + x * zoom_scale, origin.y + y * zoom_scale);
    };

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImU32 white_a = IM_COL32(255, 255, 255, static_cast<int>(alpha * 255.0f));

    // Cover background (#0B0B0B fallback behind artwork)
    dl->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y),
                      IM_COL32(11, 11, 11, static_cast<int>(alpha * 255.0f)));
    dl->AddImage(static_cast<ImTextureID>(splash_bg_tex_),
                 origin, ImVec2(origin.x + draw_w, origin.y + draw_h),
                 ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), white_a);

    // .nieve (36 snowflakes, 18s linear falling loop)
    static constexpr float kSnow[][3] = {
        {483.f, 310.f, 1.5f},  {1477.f, 405.f, 2.0f}, {317.f, 92.f, 1.5f},   {40.f, 411.f, 3.0f},
        {592.f, 819.f, 1.5f},  {454.f, 532.f, 3.0f},  {737.f, 283.f, 1.5f},  {217.f, 268.f, 1.5f},
        {52.f, 848.f, 3.0f},   {1652.f, 266.f, 2.0f}, {396.f, 168.f, 2.0f},  {593.f, 642.f, 3.0f},
        {762.f, 88.f, 3.0f},   {691.f, 687.f, 2.0f},  {1036.f, 254.f, 1.5f}, {506.f, 484.f, 2.0f},
        {182.f, 837.f, 3.0f},  {614.f, 7.f, 2.0f},    {1172.f, 721.f, 2.0f}, {1567.f, 520.f, 1.5f},
        {847.f, 433.f, 3.0f},  {590.f, 441.f, 2.0f},  {330.f, 238.f, 2.0f},  {531.f, 832.f, 1.5f},
        {166.f, 47.f, 2.0f},   {1282.f, 287.f, 3.0f}, {1094.f, 663.f, 2.0f}, {1435.f, 351.f, 1.5f},
        {1379.f, 200.f, 1.5f}, {845.f, 935.f, 1.5f},  {1300.f, 647.f, 2.0f}, {565.f, 188.f, 2.0f},
        {892.f, 764.f, 3.0f},  {656.f, 649.f, 3.0f},  {406.f, 926.f, 2.0f},  {206.f, 859.f, 1.5f},
    };
    const float snow_y_shift = std::fmod(elapsed / 18.0f, 1.0f) * kSvgH;
    const ImU32 snow_col = IM_COL32(242, 242, 242, static_cast<int>(alpha * 0.35f * 255.0f));
    dl->PushClipRect(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), true);
    for (const auto& s : kSnow) {
        float cy = std::fmod(s[1] + snow_y_shift, kSvgH);
        dl->AddCircleFilled(svg_pt(s[0], cy), std::max(1.0f, s[2] * zoom_scale), snow_col, 10);
    }
    dl->PopClipRect();

    // .flota (2s ease-in-out alternate: +7px -> -11px)
    if (splash_logo_tex_ != 0) {
        float p_logo = std::fmod(elapsed / 2.0f, 2.0f);
        float u_logo = (p_logo <= 1.0f) ? p_logo : (2.0f - p_logo);
        float ease_logo = u_logo * u_logo * (3.0f - 2.0f * u_logo);
        float dy = 7.0f + (-11.0f - 7.0f) * ease_logo;
        dl->AddImage(static_cast<ImTextureID>(splash_logo_tex_),
                     svg_pt(1086.0f, 288.0f + dy),
                     svg_pt(1329.0f, 507.0f + dy),
                     ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), white_a);
    }

    // .barra (1.8s ease-in-out slide -190 -> +560 inside x=927..1487, y=600..610)
    float p_bar = std::fmod(elapsed / 1.8f, 1.0f);
    float ease_bar = p_bar * p_bar * (3.0f - 2.0f * p_bar);
    float bar_dx = -190.0f + (560.0f + 190.0f) * ease_bar;
    ImVec2 rail_min = svg_pt(927.0f, 600.0f);
    ImVec2 rail_max = svg_pt(927.0f + 560.0f, 610.0f);
    dl->PushClipRect(rail_min, rail_max, true);
    dl->AddRectFilled(svg_pt(927.0f + bar_dx, 600.0f),
                      svg_pt(927.0f + bar_dx + 190.0f, 610.0f),
                      IM_COL32(232, 232, 232, static_cast<int>(alpha * 255.0f)), 0.0f);
    dl->PopClipRect();

    // .texto (1.8s ease-in-out alternate opacity: 1.0 -> 0.4)
    if (splash_text_tex_ != 0) {
        float p_txt = std::fmod(elapsed / 1.8f, 2.0f);
        float u_txt = (p_txt <= 1.0f) ? p_txt : (2.0f - p_txt);
        float ease_txt = u_txt * u_txt * (3.0f - 2.0f * u_txt);
        float txt_alpha = alpha * (1.0f - 0.6f * ease_txt);
        dl->AddImage(static_cast<ImTextureID>(splash_text_tex_),
                     svg_pt(1047.0f, 641.0f),
                     svg_pt(1367.0f, 700.0f),
                     ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                     IM_COL32(255, 255, 255, static_cast<int>(txt_alpha * 255.0f)));
    }
}

void OverlayUI::apply_theme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 10.0f;
    style.FrameRounding = 0.0f;
    style.TabRounding = 0.0f;
    style.PopupRounding = 8.0f;
    style.ScrollbarRounding = 6.0f;
    style.ChildRounding = 10.0f;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.WindowPadding = ImVec2(14.0f, 12.0f);
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.ItemSpacing = ImVec2(10.0f, 7.0f);

    ImVec4* c = style.Colors;
    // Negro azulado (#111318) surfaces + Azul hielo (#BFEAFF) controls & accents
    c[ImGuiCol_WindowBg] = ImVec4(0.067f, 0.075f, 0.094f, 0.98f);
    c[ImGuiCol_ChildBg] = ImVec4(0.086f, 0.098f, 0.125f, 0.96f);
    c[ImGuiCol_PopupBg] = ImVec4(0.075f, 0.086f, 0.110f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(0.749f, 0.918f, 1.000f, 0.38f);
    c[ImGuiCol_TitleBg] = ImVec4(0.067f, 0.075f, 0.094f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.115f, 0.150f, 0.195f, 1.00f);
    c[ImGuiCol_FrameBg] = ImVec4(0.106f, 0.125f, 0.165f, 1.00f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.749f, 0.918f, 1.000f, 0.20f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.749f, 0.918f, 1.000f, 0.30f);
    c[ImGuiCol_Button] = ImVec4(0.749f, 0.918f, 1.000f, 0.16f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.749f, 0.918f, 1.000f, 0.30f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.749f, 0.918f, 1.000f, 0.44f);
    c[ImGuiCol_Header] = ImVec4(0.749f, 0.918f, 1.000f, 0.20f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.749f, 0.918f, 1.000f, 0.32f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.749f, 0.918f, 1.000f, 0.44f);
    c[ImGuiCol_Tab] = ImVec4(0.749f, 0.918f, 1.000f, 0.10f);
    c[ImGuiCol_TabHovered] = ImVec4(0.749f, 0.918f, 1.000f, 0.26f);
    c[ImGuiCol_TabSelected] = ImVec4(0.749f, 0.918f, 1.000f, 0.28f);
    c[ImGuiCol_TabSelectedOverline] = ImVec4(0.749f, 0.918f, 1.000f, 1.00f);
    c[ImGuiCol_TabDimmed] = ImVec4(0.749f, 0.918f, 1.000f, 0.06f);
    c[ImGuiCol_TabDimmedSelected] = ImVec4(0.749f, 0.918f, 1.000f, 0.18f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.749f, 0.918f, 1.000f, 0.90f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.749f, 0.918f, 1.000f, 1.00f);
    c[ImGuiCol_CheckMark] = ImVec4(0.749f, 0.918f, 1.000f, 1.00f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.067f, 0.075f, 0.094f, 0.85f);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(0.749f, 0.918f, 1.000f, 0.24f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.749f, 0.918f, 1.000f, 0.44f);
    c[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.749f, 0.918f, 1.000f, 0.65f);
    c[ImGuiCol_Separator] = ImVec4(0.749f, 0.918f, 1.000f, 0.22f);
    c[ImGuiCol_TableBorderStrong] = ImVec4(0.749f, 0.918f, 1.000f, 0.28f);
    c[ImGuiCol_TableBorderLight] = ImVec4(0.749f, 0.918f, 1.000f, 0.14f);
    c[ImGuiCol_Text] = ImVec4(0.920f, 0.965f, 0.995f, 1.00f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.560f, 0.640f, 0.720f, 1.00f);
    c[ImGuiCol_NavCursor] = ImVec4(0.749f, 0.918f, 1.000f, 1.00f);
}

void OverlayUI::sync_controllers(const std::vector<SDL_GameController*>& controllers) {
    if (!initialized_) return;
    if (controllers.empty()) {
        ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_Manual, nullptr, 0);
        return;
    }
    std::vector<struct _SDL_GameController*> raw;
    raw.reserve(controllers.size());
    for (SDL_GameController* gc : controllers) {
        if (gc) raw.push_back(reinterpret_cast<struct _SDL_GameController*>(gc));
    }
    ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_Manual,
                                  raw.data(), static_cast<int>(raw.size()));
}

void OverlayUI::process_event(const SDL_Event& ev) {
    if (initialized_) {
        ImGui_ImplSDL2_ProcessEvent(&ev);
    }
}

void OverlayUI::show_toast(const std::string& msg, double seconds) {
    toast_text_ = msg;
    toast_until_ = std::chrono::steady_clock::now() +
                   std::chrono::milliseconds(static_cast<int>(seconds * 1000.0));
}

void OverlayUI::refresh_library(const fs::path& app_root, const HostConfig& cfg) {
    std::string prev_selected;
    if (selected_game_ >= 0 && selected_game_ < static_cast<int>(library_.size())) {
        prev_selected = library_[selected_game_].path.string();
    } else if (!cfg.iso_path.empty()) {
        prev_selected = resolve_path(app_root, cfg.iso_path).string();
    }

    release_library_textures(library_);

    std::vector<fs::path> dirs;
    for (const auto& raw : cfg.library_dirs) {
        dirs.push_back(resolve_path(app_root, raw));
    }
    fs::path extra = cfg.iso_path.empty() ? fs::path{} : resolve_path(app_root, cfg.iso_path);

    library_ = scan_psp_library(dirs, extra);
    for (auto& game : library_) {
        upload_game_textures(game);
    }

    selected_game_ = 0;
    if (!prev_selected.empty()) {
        select_game_by_path(prev_selected);
    }
}

void OverlayUI::select_game_by_path(const fs::path& iso_path) {
    std::error_code ec;
    fs::path canon = fs::weakly_canonical(iso_path, ec);
    std::string target = (ec || canon.empty()) ? iso_path.string() : canon.string();
    for (int i = 0; i < static_cast<int>(library_.size()); ++i) {
        if (library_[i].path.string() == target) {
            selected_game_ = i;
            return;
        }
    }
}

void OverlayUI::update_animations(float dt, bool game_loaded) {
    float clamped_dt = std::clamp(dt, 0.0f, 0.08f);
    anim_time_ += clamped_dt;

    float target_overlay = (game_loaded && visible_) ? 1.0f : 0.0f;
    overlay_alpha_ = smooth_toward(overlay_alpha_, target_overlay, 22.0f, clamped_dt);
    if (overlay_alpha_ < 0.005f && target_overlay == 0.0f) overlay_alpha_ = 0.0f;

    bool toast_active = !toast_text_.empty() && std::chrono::steady_clock::now() <= toast_until_;
    toast_alpha_ = smooth_toward(toast_alpha_, toast_active ? 1.0f : 0.0f, 18.0f, clamped_dt);
    if (!toast_active && toast_alpha_ < 0.01f) {
        toast_alpha_ = 0.0f;
        toast_text_.clear();
    }

    if (last_hero_game_ == -1) {
        last_hero_game_ = selected_game_;
        hero_fade_ = 1.0f;
        hero_slide_ = 0.0f;
    } else if (last_hero_game_ != selected_game_) {
        last_hero_game_ = selected_game_;
        hero_fade_ = 0.12f;
        hero_slide_ = 12.0f;
    } else {
        hero_fade_ = smooth_toward(hero_fade_, 1.0f, 12.0f, clamped_dt);
        hero_slide_ = smooth_toward(hero_slide_, 0.0f, 14.0f, clamped_dt);
    }

    if (card_hover_anim_.size() != library_.size()) {
        card_hover_anim_.assign(library_.size(), 0.0f);
    }
}

void OverlayUI::trigger_ui_sound(InputAudioSystem& input_audio, const HostConfig& cfg,
                                 float gain, UiSfx kind) {
    const double now = ImGui::GetTime();
    if (kind == UiSfx::Button && last_sfx_time_ >= 0.0 && (now - last_sfx_time_) < 0.035) {
        return;
    }
    last_sfx_time_ = now;
    explicit_sfx_played_ = true;
    input_audio.play_ui_sound(cfg.audio_volume * cfg.ui_sound_volume * gain, kind);
}

void OverlayUI::suppress_last_item_auto_sfx() {
    const unsigned int id = static_cast<unsigned int>(ImGui::GetItemID());
    if (id != 0) {
        suppressed_sfx_ids_.insert(id);
    }
}

bool OverlayUI::checkbox_with_sfx(const char* label, bool* value,
                                  InputAudioSystem& input_audio, const HostConfig& cfg) {
    const bool changed = ImGui::Checkbox(label, value);
    suppress_last_item_auto_sfx();
    if (changed) {
        trigger_ui_sound(input_audio, cfg, 1.0f, *value ? UiSfx::ToggleOn : UiSfx::ToggleOff);
    }
    return changed;
}

bool OverlayUI::button_with_sfx(const char* label, float w, float h, UiSfx kind,
                                InputAudioSystem& input_audio, const HostConfig& cfg) {
    const bool clicked = ImGui::Button(label, ImVec2(w, h));
    suppress_last_item_auto_sfx();
    if (clicked) {
        trigger_ui_sound(input_audio, cfg, 1.0f, kind);
    }
    return clicked;
}

bool OverlayUI::combo_with_sfx(const char* label, int* current_idx, const char* const items[],
                               int count, float width, InputAudioSystem& input_audio,
                               const HostConfig& cfg, UiSfx change_sfx,
                               const UiSfx* item_sfx) {
    if (!current_idx || count <= 0) return false;
    *current_idx = std::clamp(*current_idx, 0, count - 1);
    ImGui::SetNextItemWidth(width);
    bool changed = false;
    if (ImGui::BeginCombo(label, items[*current_idx])) {
        for (int i = 0; i < count; ++i) {
            const bool is_sel = (*current_idx == i);
            const bool clicked = ImGui::Selectable(items[i], is_sel);
            suppress_last_item_auto_sfx();
            if (clicked) {
                const UiSfx sfx = item_sfx ? item_sfx[i] : change_sfx;
                if (*current_idx != i) {
                    *current_idx = i;
                    changed = true;
                }
                trigger_ui_sound(input_audio, cfg, 1.0f, sfx);
            }
            if (is_sel) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

void OverlayUI::render_snowflake_cursor(bool ui_interactive, const HostConfig& cfg) {
    ImGuiIO& io = ImGui::GetIO();
    const bool mouse_in_win = (window_ != nullptr) && (SDL_GetMouseFocus() == window_);
    if (!cfg.snowflake_cursor) {
        if (mouse_in_win && !ui_interactive && !splash_active_) {
            SDL_ShowCursor(SDL_DISABLE);
        }
        return;
    }

    const bool has_valid_mouse = ui_interactive && mouse_in_win && ImGui::IsMousePosValid(&io.MousePos);

    if (!has_valid_mouse) {
        SDL_ShowCursor(mouse_in_win ? SDL_DISABLE : SDL_ENABLE);
        return;
    }

    SDL_ShowCursor(SDL_DISABLE);

    const float dt = std::clamp(io.DeltaTime, 0.0f, 0.08f);
    const bool hovering_item = ImGui::IsAnyItemHovered();
    const bool mouse_down = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    cursor_hover_t_ = smooth_toward(cursor_hover_t_, hovering_item ? 1.0f : 0.0f, 18.0f, dt);
    cursor_click_t_ = smooth_toward(cursor_click_t_, mouse_down ? 1.0f : 0.0f, 26.0f, dt);

    const ImVec2 flake_c = io.MousePos;
    const float sc = 1.0f - 0.10f * cursor_click_t_;
    const float radius = (9.6f + 1.3f * cursor_hover_t_) * sc;
    const float spin = anim_time_ * (0.45f + 0.90f * cursor_hover_t_);

    const int glow_add = static_cast<int>(28.0f * cursor_hover_t_ + 16.0f * cursor_click_t_);
    const ImU32 fill_col = IM_COL32(
        std::min(255, 202 + glow_add),
        std::min(255, 236 + glow_add),
        255, 250);
    const ImU32 outline_col = IM_COL32(17, 19, 24, 245);

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    if (cursor_hover_t_ > 0.04f || cursor_click_t_ > 0.04f) {
        const int aura_a = static_cast<int>(42.0f * cursor_hover_t_ + 48.0f * cursor_click_t_);
        dl->AddCircleFilled(flake_c, radius * 1.28f, IM_COL32(191, 234, 255, aura_a), 24);
    }

    auto draw_snowflake_pass = [&](ImU32 col, float arm_w, float barb_w, bool draw_hex_ring) {
        constexpr float kTwoPi = 6.28318530f;
        ImVec2 hex_pts[6];
        for (int k = 0; k < 6; ++k) {
            const float a = spin + (kTwoPi * static_cast<float>(k)) / 6.0f;
            const float ca = std::cos(a);
            const float sa = std::sin(a);
            hex_pts[k] = ImVec2(flake_c.x + ca * (radius * 0.28f),
                                flake_c.y + sa * (radius * 0.28f));

            const ImVec2 tip_arm(flake_c.x + ca * radius, flake_c.y + sa * radius);
            dl->AddLine(flake_c, tip_arm, col, arm_w);

            // Outer & inner crystalline chevron barbs along each of the 6 arms.
            const ImVec2 outer_mid(flake_c.x + ca * (radius * 0.70f),
                                   flake_c.y + sa * (radius * 0.70f));
            const float outer_len = radius * 0.34f;
            const ImVec2 inner_mid(flake_c.x + ca * (radius * 0.44f),
                                   flake_c.y + sa * (radius * 0.44f));
            const float inner_len = radius * 0.22f;
            for (int side : {-1, 1}) {
                const float ba = a + static_cast<float>(side) * 0.88f;
                const float bca = std::cos(ba);
                const float bsa = std::sin(ba);
                dl->AddLine(outer_mid,
                            ImVec2(outer_mid.x + bca * outer_len, outer_mid.y + bsa * outer_len),
                            col, barb_w);
                dl->AddLine(inner_mid,
                            ImVec2(inner_mid.x + bca * inner_len, inner_mid.y + bsa * inner_len),
                            col, barb_w);
            }
        }
        if (draw_hex_ring) {
            dl->AddPolyline(hex_pts, 6, col, ImDrawFlags_Closed, barb_w);
        }
    };

    draw_snowflake_pass(outline_col, 2.9f, 2.2f, true);
    draw_snowflake_pass(fill_col, 1.5f, 1.1f, true);
    dl->AddCircleFilled(flake_c, 2.2f * sc, outline_col, 12);
    dl->AddCircleFilled(flake_c, 1.3f * sc, IM_COL32(244, 252, 255, 255), 12);
}

void OverlayUI::update_ui_sound(InputAudioSystem& input_audio, const HostConfig& cfg, bool ui_interactive) {
    if (!ui_interactive || !GImGui || explicit_sfx_played_) return;

    ImGuiContext& g = *GImGui;
    const bool is_window_drag = (g.ActiveId != 0 && g.ActiveIdWindow &&
                                 g.ActiveId == g.ActiveIdWindow->MoveId);
    const bool activated_item = (g.ActiveIdIsJustActivated && g.ActiveId != 0 && !is_window_drag) ||
                                (g.NavActivatePressedId != 0);
    const bool is_hovered_move = (g.HoveredWindow && g.HoveredId == g.HoveredWindow->MoveId);
    const bool clicked_item = ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
                              g.HoveredId != 0 && !g.HoveredIdIsDisabled && !is_hovered_move;

    if (!activated_item && !clicked_item) return;

    auto is_suppressed = [&](ImGuiID id) {
        return id != 0 && suppressed_sfx_ids_.count(static_cast<unsigned int>(id)) != 0;
    };
    if ((activated_item && (is_suppressed(g.ActiveId) || is_suppressed(g.NavActivatePressedId))) ||
        (clicked_item && (is_suppressed(g.HoveredId) || is_suppressed(g.ActiveId)))) {
        return;
    }
    trigger_ui_sound(input_audio, cfg);
}

OverlayActions OverlayUI::render(LibretroHost& host,
                                 const GLRenderer& renderer,
                                 InputAudioSystem& input_audio,
                                 HostConfig& cfg,
                                 const fs::path& app_root,
                                 double current_fps) {
    OverlayActions actions;
    if (!initialized_) return actions;

    suppressed_sfx_ids_.clear();
    explicit_sfx_played_ = false;

    const bool splash_blocking = splash_active_;
    const bool ui_interactive = (!host.is_game_loaded() || visible_) && !splash_blocking;
    ImGuiIO& io = ImGui::GetIO();
    if (ui_interactive) {
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    } else {
        io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
    }
    if (cfg.snowflake_cursor) {
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    } else {
        io.ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    // Guard against initial Wayland/WM map reporting 0x0 or transient MINIMIZED while GL drawable is active.
    if ((io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f) && window_) {
        int win_w = 0, win_h = 0, draw_w = 0, draw_h = 0;
        SDL_GetWindowSize(window_, &win_w, &win_h);
        SDL_GL_GetDrawableSize(window_, &draw_w, &draw_h);
        if (win_w <= 0 || win_h <= 0) {
            win_w = draw_w > 0 ? draw_w : cfg.window_width;
            win_h = draw_h > 0 ? draw_h : cfg.window_height;
        }
        if (win_w > 0 && win_h > 0) {
            io.DisplaySize = ImVec2(static_cast<float>(win_w), static_cast<float>(win_h));
            io.DisplayFramebufferScale = ImVec2(
                static_cast<float>(draw_w > 0 ? draw_w : win_w) / static_cast<float>(win_w),
                static_cast<float>(draw_h > 0 ? draw_h : win_h) / static_cast<float>(win_h));
        }
    }
    ImGui::NewFrame();

    update_animations(io.DeltaTime, host.is_game_loaded());

    if (!host.is_game_loaded()) {
        render_launcher_hub(host, renderer, input_audio, cfg, app_root, current_fps, actions);
    } else if (visible_ || overlay_alpha_ > 0.01f) {
        render_main_overlay(host, renderer, input_audio, cfg, current_fps, actions);
    }

    if (host.is_game_loaded() && visible_ && !had_modal_or_active_prev_ && !io.WantTextInput &&
        ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
        visible_ = false;
        trigger_ui_sound(input_audio, cfg, 1.0f, UiSfx::Back);
    }
    had_modal_or_active_prev_ =
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || ImGui::IsAnyItemActive();

    if (cfg.show_fps && host.is_game_loaded()) {
        ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + 12.0f, vp->Pos.y + 12.0f), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.65f);
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                 ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
        if (ImGui::Begin("##fps_badge", nullptr, flags)) {
            push_mono();
            ImGui::TextColored(rgba(HostPalette::kAccentCyan), "%.1f FPS | %ux%u",
                               current_fps, renderer.frame_width(), renderer.frame_height());
            pop_font();
        }
        ImGui::End();
    }

    render_toast();
    if (splash_active_) {
        ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(vp->Size, ImGuiCond_Always);
        ImGuiWindowFlags shield_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove;
        if (ImGui::Begin("##SplashInputShield", nullptr, shield_flags)) {
        }
        ImGui::End();
    }
    update_ui_sound(input_audio, cfg, ui_interactive);
    render_splash_screen(input_audio, cfg);
    render_snowflake_cursor(ui_interactive, cfg);

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    return actions;
}

void OverlayUI::render_main_overlay(LibretroHost& host,
                                    const GLRenderer& renderer,
                                    InputAudioSystem& input_audio,
                                    HostConfig& cfg,
                                    double current_fps,
                                    OverlayActions& actions) {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    if (vp->Size.x <= 0.0f || vp->Size.y <= 0.0f) return;
    ImVec2 center = vp->GetCenter();
    center.y += (1.0f - overlay_alpha_) * 10.0f;
    ImGui::SetNextWindowPos(center, visible_ ? ImGuiCond_FirstUseEver : ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(780.0f, 540.0f), ImGuiCond_FirstUseEver);

    ImGuiWindowFlags wflags = visible_ ? 0 : ImGuiWindowFlags_NoInputs;
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::clamp(overlay_alpha_, 0.02f, 1.0f));

    if (visible_ && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) &&
        !ImGui::GetIO().WantTextInput) {
        int tab_delta = (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) ? 1 : 0) -
                        (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) ? 1 : 0);
        if (tab_delta != 0) {
            overlay_tab_req_ = (overlay_tab_idx_ + tab_delta + 5) % 5;
            trigger_ui_sound(input_audio, cfg);
        }
    }

    bool open = visible_;
    if (ImGui::Begin("BlueEmulator - Menu (F1 / Tab)", visible_ ? &open : nullptr, wflags)) {
        if (ImGui::BeginTabBar("HostTabs")) {
            auto tab_flags = [&](int idx) -> ImGuiTabItemFlags {
                return (overlay_tab_req_ == idx) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
            };
            if (ImGui::BeginTabItem("Partida", nullptr, tab_flags(0))) {
                overlay_tab_idx_ = 0;
                ImGui::Spacing();
                if (ImGui::Button("Reanudar Juego (F1 / Tab)", ImVec2(215.0f, 34.0f))) {
                    visible_ = false;
                }
                ImGui::SameLine();
                if (ImGui::Button(cfg.fullscreen ? "Modo Ventana (F11)##fs_overlay_btn"
                                                 : "Pantalla Completa (F11)##fs_overlay_btn",
                                  ImVec2(215.0f, 34.0f))) {
                    actions.request_toggle_fullscreen = true;
                }
                ImGui::SameLine();
                if (ImGui::Button("Reiniciar Juego", ImVec2(150.0f, 34.0f))) {
                    actions.request_reset = true;
                    visible_ = false;
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
                push_bold();
                ImGui::TextColored(rgba(HostPalette::kAccentCyan), "Estados Rapidos (Savestates)");
                pop_font();

                ImGui::Text("Slot activo:");
                ImGui::SameLine();
                for (int s = 1; s <= 5; ++s) {
                    const bool has = host.has_state_slot(s);
                    const bool is_active_slot = (s == state_slot_);
                    std::string label = "Slot " + std::to_string(s) + (has ? " *" : "");
                    if (is_active_slot) {
                        ImGui::PushStyleColor(ImGuiCol_Button, rgba(HostPalette::kIceBlue));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.84f, 0.95f, 1.0f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Text, rgba(HostPalette::kBgDark));
                    }
                    if (ImGui::Button(label.c_str(), ImVec2(78.0f, 0.0f))) {
                        state_slot_ = s;
                    }
                    if (is_active_slot) {
                        ImGui::PopStyleColor(3);
                    }
                    if (s < 5) ImGui::SameLine();
                }

                ImGui::Spacing();
                const fs::path active_state_path = host.state_path_for_slot(state_slot_);
                const fs::path active_thumb_path = host.state_thumb_path_for_slot(state_slot_);
                const bool can_load = host.has_state_slot(state_slot_);
                const SlotThumbnail* thumb = can_load ? get_slot_thumbnail(active_thumb_path) : nullptr;

                ImGui::BeginChild("SlotPreviewCard", ImVec2(0.0f, 108.0f), true,
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                if (thumb && thumb->tex != 0) {
                    draw_rounded_image(thumb->tex, 156.0f, 88.0f, 6.0f,
                                       IM_COL32(191, 234, 255, 130));
                } else {
                    ImGui::BeginDisabled();
                    ImGui::Button(can_load ? "Sin captura##preview" : "Slot vacio##preview", ImVec2(156.0f, 88.0f));
                    ImGui::EndDisabled();
                }
                ImGui::SameLine(0.0f, 14.0f);
                ImGui::BeginGroup();
                push_bold();
                ImGui::Text("Slot %d  —  %s", state_slot_, can_load ? "Partida guardada" : "Disponible");
                pop_font();
                if (can_load) {
                    std::error_code ec;
                    uint64_t sz = fs::file_size(active_state_path, ec);
                    push_mono(13.5f);
                    ImGui::TextDisabled("Tamano: %s", format_file_size(sz).c_str());
                    pop_font();
                } else {
                    push_small();
                    ImGui::TextDisabled("Pulsa F5 o Guardar Estado para crear una captura rapida.");
                    pop_font();
                }
                ImGui::Spacing();
                if (button_with_sfx("Guardar Estado (F5)", 180.0f, 32.0f, UiSfx::Confirm,
                                    input_audio, cfg)) {
                    actions.request_save_state = true;
                }
                ImGui::SameLine();
                if (!can_load) ImGui::BeginDisabled();
                if (button_with_sfx("Cargar Estado (F8)", 180.0f, 32.0f, UiSfx::Confirm,
                                    input_audio, cfg)) {
                    actions.request_load_state = true;
                    visible_ = false;
                }
                if (!can_load) ImGui::EndDisabled();
                ImGui::EndGroup();
                ImGui::EndChild();

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
                push_small();
                ImGui::TextDisabled("ISO activa: %s", host.loaded_iso_path().filename().string().c_str());
                ImGui::TextDisabled("Mando detectado: %s", input_audio.primary_controller_name().c_str());
                pop_font();
                ImGui::Spacing();
                if (button_with_sfx("Volver a la Biblioteca (Cambiar Juego)", 298.0f, 32.0f,
                                    UiSfx::Back, input_audio, cfg)) {
                    actions.request_unload_to_library = true;
                    visible_ = false;
                }
                ImGui::SameLine();
                if (button_with_sfx("Guardar Configuracion", 190.0f, 32.0f, UiSfx::Confirm,
                                    input_audio, cfg)) {
                    actions.request_save_config = true;
                }
                ImGui::SameLine();
                if (ImGui::Button("Cerrar Programa", ImVec2(150.0f, 32.0f))) {
                    actions.request_quit = true;
                }
                suppress_last_item_auto_sfx();
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Guia Guilty Gear", nullptr, tab_flags(1))) {
                overlay_tab_idx_ = 1;
                render_movelist_tab();
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Controles", nullptr, tab_flags(2))) {
                overlay_tab_idx_ = 2;
                render_controls_tab(input_audio);
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Video y Core", nullptr, tab_flags(3))) {
                overlay_tab_idx_ = 3;
                render_video_core_tab(host, input_audio, cfg, actions);
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Consola / Info", nullptr, tab_flags(4))) {
                overlay_tab_idx_ = 4;
                render_console_tab(host, renderer, input_audio, current_fps);
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
            overlay_tab_req_ = -1;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
    if (visible_ && !open) {
        visible_ = false;
        trigger_ui_sound(input_audio, cfg, 1.0f, UiSfx::Back);
    }
}

void OverlayUI::render_movelist_tab() {
    ImGui::Spacing();
    push_bold();
    ImGui::TextColored(rgba(HostPalette::kAccentCyan), "Notacion Visual y Mecanicas Clave");
    pop_font();

    ImFont* badge_font = font_title_ ? font_title_ : font_small_;
    const struct {
        const char* tok;
        const char* name;
    } kLegend[] = {
        {"P", "Punch"},
        {"K", "Kick"},
        {"S", "Slash"},
        {"HS", "Heavy Slash"},
        {"D", "Dust"},
    };
    for (size_t i = 0; i < sizeof(kLegend) / sizeof(kLegend[0]); ++i) {
        if (i > 0) ImGui::SameLine(0.0f, 12.0f);
        if (badge_font) ImGui::PushFont(badge_font, 13.5f);
        draw_gg_attack_token(kLegend[i].tok);
        if (badge_font) ImGui::PopFont();
        ImGui::SameLine(0.0f, 5.0f);
        push_small(13.5f);
        draw_gg_inline_text(kLegend[i].name, IM_COL32(150, 174, 198, 255));
        pop_font();
    }

    push_small();
    ImGui::BulletText("Roman Cancel (RC): P + K + S juntos (50%% Tension)");
    ImGui::BulletText("Faultless Defense (FD): Manten Atras + 2 ataques | Psych Burst: D + ataque");
    ImGui::BulletText("Dust (Launcher): D y pulsa Arriba tras impactar | Dead Angle: Adelante + 2 ataques en guardia");
    pop_font();

    ImGui::Separator();
    ImGui::Spacing();

    const float move_h = std::max(320.0f, ImGui::GetContentRegionAvail().y);
    ImGui::BeginChild("CharList", ImVec2(175.0f, move_h), ImGuiChildFlags_Borders);
    int char_count = static_cast<int>(sizeof(kCharacters) / sizeof(kCharacters[0]));
    for (int i = 0; i < char_count; ++i) {
        if (ImGui::Selectable(kCharacters[i].name, selected_char_ == i)) {
            selected_char_ = i;
        }
        if (ImGui::IsItemFocused() && selected_char_ != i) {
            selected_char_ = i;
            ImGui::SetScrollHereY(0.5f);
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("MoveTable", ImVec2(0.0f, move_h), ImGuiChildFlags_Borders);
    const auto& ch = kCharacters[selected_char_];
    push_bold(20.0f);
    ImGui::TextColored(rgba(HostPalette::kAccentCyan), "%s", ch.name);
    pop_font();
    ImGui::SameLine();
    push_small();
    ImGui::TextDisabled("(%s)", ch.style);
    pop_font();
    ImGui::Separator();

    if (ImGui::BeginTable("moves_tbl", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("Movimiento", ImGuiTableColumnFlags_WidthFixed, 170.0f);
        ImGui::TableSetupColumn("Comando", ImGuiTableColumnFlags_WidthFixed, 225.0f);
        ImGui::TableSetupColumn("Detalle", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < ch.count; ++i) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextWrapped("%s", ch.moves[i].title);
            ImGui::TableNextColumn();
            render_gg_input_visual(ch.moves[i].input, badge_font, font_small_);
            ImGui::TableNextColumn();
            push_small();
            ImGui::AlignTextToFramePadding();
            ImGui::TextWrapped("%s", ch.moves[i].note);
            pop_font();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}

void OverlayUI::render_controls_tab(const InputAudioSystem& input_audio) {
    ImGui::Spacing();
    ImGui::Text("Mando activo: %s (total conectados: %d)",
                input_audio.primary_controller_name().c_str(),
                input_audio.connected_controllers());
    push_small();
    ImGui::TextDisabled("Modo Consola: D-Pad/Stick navegan | A confirma | Y cambia Lista/Galeria | L1/R1 cambia pestanas | Start lanza juego.");
    pop_font();
    ImGui::Spacing();

    if (ImGui::BeginTable("ctrl_tbl", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders)) {
        ImGui::TableSetupColumn("Accion PSP");
        ImGui::TableSetupColumn("Teclado (Arcade / Clasico)");
        ImGui::TableSetupColumn("Mando USB (Xbox / PS)");
        ImGui::TableHeadersRow();

        const char* rows[][3] = {
            {"Cruceta (Movimiento)", "W A S D  o  Flechas", "D-Pad / Stick Izquierdo"},
            {"Cuadrado (Punch / P)", "U  o  Z", "X (Xbox) / Cuadrado (PS)"},
            {"Triangulo (Slash / S)", "I  o  X", "Y (Xbox) / Triangulo (PS)"},
            {"Cruz (Kick / K)", "J  o  C", "A (Xbox) / Cruz (PS)"},
            {"Circulo (Heavy Slash / HS)", "K  o  V", "B (Xbox) / Circulo (PS)"},
            {"Gatillo L (Dust / D)", "O  o  Q", "LB / LT  (L1 / L2)"},
            {"Gatillo R (Respect / Macro)", "L  o  E", "RB / RT  (R1 / R2)"},
            {"Start", "Enter", "Start / Options"},
            {"Select", "Shift Der. / Backspace", "Back / Share"},
            {"Menu en partida / Cerrar", "F1 (o Tab) / Esc", "Boton Guia o L3 + R3 (B cierra)"},
            {"Guardar / Cargar rapido", "F5 / F8", "Menu -> Slot -> Guardar / Cargar"},
            {"Pantalla Completa / Captura", "F11  /  F12", "-"},
        };

        for (const auto& r : rows) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(r[0]);
            ImGui::TableNextColumn();
            push_mono();
            ImGui::TextColored(rgba(HostPalette::kAccentCyan), "%s", r[1]);
            pop_font();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(r[2]);
        }
        ImGui::EndTable();
    }
}

void OverlayUI::render_appearance_options(InputAudioSystem& input_audio, HostConfig& cfg,
                                          OverlayActions& actions) {
    push_bold();
    ImGui::TextColored(rgba(HostPalette::kAccentCyan), "Apariencia y Rendimiento de Interfaz");
    pop_font();
    ImGui::Spacing();

    const char* cursor_items[] = {
        "Copo de nieve vectorial (Predeterminado)",
        "Cursor predeterminado del sistema",
    };
    static constexpr UiSfx kCursorSfx[] = {UiSfx::ToggleOn, UiSfx::ToggleOff};
    int cursor_idx = cfg.snowflake_cursor ? 0 : 1;
    if (combo_with_sfx("Cursor del raton", &cursor_idx, cursor_items, 2, 340.0f,
                       input_audio, cfg, UiSfx::Confirm, kCursorSfx)) {
        cfg.snowflake_cursor = (cursor_idx == 0);
        actions.request_save_config = true;
    }

    const char* bg_values[] = {"vivid", "subtle", "minimal"};
    const char* bg_labels[] = {
        "Animado con destellos y fondo (Predeterminado)",
        "Clasico sutil (como antes)",
        "Simple sin particulas ni imagen (Rendimiento)",
    };
    static constexpr UiSfx kBgSfx[] = {UiSfx::ToggleOn, UiSfx::Confirm, UiSfx::ToggleOff};
    int bg_idx = 0;
    for (int i = 0; i < 3; ++i) {
        if (cfg.background_mode == bg_values[i]) {
            bg_idx = i;
            break;
        }
    }
    if (combo_with_sfx("Fondo de interfaz", &bg_idx, bg_labels, 3, 340.0f,
                       input_audio, cfg, UiSfx::Confirm, kBgSfx)) {
        cfg.background_mode = bg_values[bg_idx];
        actions.request_save_config = true;
    }
}

void OverlayUI::render_common_settings(InputAudioSystem& input_audio, HostConfig& cfg,
                                       OverlayActions& actions, bool show_stretch) {
    float audio_pct = cfg.audio_volume * 100.0f;
    if (ImGui::SliderFloat("Volumen Audio", &audio_pct, 0.0f, 100.0f, "%.0f%%")) {
        cfg.audio_volume = std::clamp(audio_pct / 100.0f, 0.0f, 1.0f);
    }
    float ui_pct = cfg.ui_sound_volume * 100.0f;
    if (ImGui::SliderFloat("Volumen Sonido Botones", &ui_pct, 0.0f, 100.0f, "%.0f%%")) {
        cfg.ui_sound_volume = std::clamp(ui_pct / 100.0f, 0.0f, 1.0f);
    }
    checkbox_with_sfx("Filtro Scanlines CRT", &cfg.crt_scanlines, input_audio, cfg);
    if (show_stretch) {
        ImGui::SameLine();
        checkbox_with_sfx("Estirar a ventana (ignorar 16:9)", &cfg.stretch_to_window, input_audio, cfg);
    }
    ImGui::SameLine();
    checkbox_with_sfx("Mostrar FPS", &cfg.show_fps, input_audio, cfg);
    if (checkbox_with_sfx("Usar explorador de archivos del sistema al agregar juegos",
                          &cfg.use_system_file_dialog, input_audio, cfg)) {
        actions.request_save_config = true;
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    render_appearance_options(input_audio, cfg, actions);
}

void OverlayUI::render_video_core_tab(LibretroHost& host, InputAudioSystem& input_audio,
                                      HostConfig& cfg, OverlayActions& actions,
                                      bool embed_in_scroll) {
    ImGui::Spacing();
    render_common_settings(input_audio, cfg, actions, true);

    ImGui::Spacing();
    if (button_with_sfx("Guardar ajustes en host.cfg", 0.0f, 0.0f, UiSfx::Confirm,
                        input_audio, cfg)) {
        actions.request_save_config = true;
    }

    ImGui::Spacing();
    ImGui::Separator();
    push_bold();
    ImGui::TextColored(rgba(HostPalette::kAccentCyan), "Opciones Internas de PPSSPP");
    pop_font();
    ImGui::InputTextWithHint("##opt_filter", "Filtrar opcion (ej: resolution, texture, frameskip)...",
                             core_filter_buf_, sizeof(core_filter_buf_));

    // Dentro de DetailPanel (modo lista / ficha) el contenedor crece con el contenido para que el
    // panel padre haga scroll continuo sin colapsar a unos pocos pixeles ni atrapar la rueda.
    if (embed_in_scroll) {
        ImGui::BeginChild("CoreOpts", ImVec2(0.0f, 0.0f),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
                              ImGuiChildFlags_AlwaysAutoResize,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    } else {
        const float core_h = std::max(220.0f, ImGui::GetContentRegionAvail().y);
        ImGui::BeginChild("CoreOpts", ImVec2(0.0f, core_h), ImGuiChildFlags_Borders);
    }

    int shown_opts = 0;
    const float combo_w = std::min(240.0f, std::max(140.0f, ImGui::GetContentRegionAvail().x * 0.45f));
    for (const auto& opt : host.options()) {
        if (!opt.visible) continue;
        if (!contains_icase(opt.desc, core_filter_buf_) &&
            !contains_icase(opt.key, core_filter_buf_)) {
            continue;
        }
        if (opt.values.empty()) continue;

        int current_idx = 0;
        for (int i = 0; i < static_cast<int>(opt.values.size()); ++i) {
            if (opt.values[i].value == opt.current_value) {
                current_idx = i;
                break;
            }
        }

        std::vector<const char*> opt_labels;
        std::vector<UiSfx> opt_sfx;
        opt_labels.reserve(opt.values.size());
        opt_sfx.reserve(opt.values.size());
        for (const auto& val : opt.values) {
            opt_labels.push_back(val.label.c_str());
            opt_sfx.push_back(sfx_for_core_option_value(val.value));
        }

        ++shown_opts;
        ImGui::PushID(opt.key.c_str());
        if (combo_with_sfx(opt.desc.c_str(), &current_idx, opt_labels.data(),
                           static_cast<int>(opt_labels.size()), combo_w, input_audio, cfg,
                           UiSfx::Confirm, opt_sfx.data())) {
            host.set_option_value(opt.key, opt.values[current_idx].value);
            if (opt.key == "ppsspp_internal_resolution") {
                cfg.internal_resolution = opt.values[current_idx].value;
            }
        }
        if (!opt.info.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
            ImGui::SetTooltip("%s", opt.info.c_str());
        }
        ImGui::PopID();
    }
    if (shown_opts == 0) {
        ImGui::TextDisabled("No hay opciones visibles que coincidan con el filtro.");
    }
    ImGui::EndChild();
}

void OverlayUI::render_console_tab(const LibretroHost& host,
                                   const GLRenderer& renderer,
                                   const InputAudioSystem& input_audio,
                                   double current_fps) {
    ImGui::Spacing();
    push_small();
    ImGui::Text("Core: %s %s",
                host.system_info().library_name ? host.system_info().library_name : "-",
                host.system_info().library_version ? host.system_info().library_version : "-");
    ImGui::Text("Renderizado: %s | Frame: %ux%u | FBO: %ux%u",
                host.is_hw_render() ? "OpenGL Hardware" : "Software",
                renderer.frame_width(), renderer.frame_height(),
                renderer.fbo_width(), renderer.fbo_height());
    ImGui::Text("FPS: %.1f | Audio en cola: %.1f ms | Target FPS: %.2f",
                current_fps, input_audio.queued_audio_ms(), host.av_info().timing.fps);
    pop_font();
    ImGui::Separator();

    const float log_h = std::max(260.0f, ImGui::GetContentRegionAvail().y);
    ImGui::BeginChild("LogScroll", ImVec2(0.0f, log_h), ImGuiChildFlags_Borders);
    push_mono(14.0f);
    for (const auto& entry : host.logs()) {
        ImVec4 col(0.85f, 0.85f, 0.88f, 1.0f);
        if (entry.level == RETRO_LOG_WARN) col = ImVec4(0.95f, 0.78f, 0.28f, 1.0f);
        if (entry.level >= RETRO_LOG_ERROR) col = ImVec4(0.96f, 0.35f, 0.35f, 1.0f);
        ImGui::TextColored(col, "%s", entry.text.c_str());
    }
    pop_font();
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
}

void OverlayUI::render_toast() {
    if (toast_text_.empty() || toast_alpha_ <= 0.01f) return;

    ImGuiViewport* vp = ImGui::GetMainViewport();
    float slide_x = (1.0f - toast_alpha_) * 26.0f;
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x - 16.0f + slide_x, vp->Pos.y + 16.0f),
                            ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.88f * toast_alpha_);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, toast_alpha_);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                             ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("##toast", nullptr, flags)) {
        ImGui::TextColored(rgba(HostPalette::kAccentCyan), "%s", toast_text_.c_str());
    }
    ImGui::End();
    ImGui::PopStyleVar();
}
