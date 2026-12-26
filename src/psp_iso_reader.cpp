#include "psp_iso_reader.hpp"

#include <algorithm>
#include <cctype>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <png.h>
#include <unordered_set>

namespace fs = std::filesystem;

namespace {

constexpr uint32_t kSectorSize = 2048;
constexpr uint32_t kMaxAssetBytes = 4 * 1024 * 1024;

uint16_t read_u16_le(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t read_u32_le(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

std::string to_lower_str(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

struct IsoDirEntry {
    std::string name;
    uint32_t lba = 0;
    uint32_t size = 0;
    bool is_dir = false;
};

std::vector<IsoDirEntry> read_iso_directory(std::ifstream& in, uint32_t lba, uint32_t size) {
    std::vector<IsoDirEntry> out;
    if (size == 0 || size > 4 * 1024 * 1024) return out;

    in.seekg(static_cast<std::streamoff>(lba) * kSectorSize, std::ios::beg);
    std::vector<uint8_t> buf(size);
    if (!in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(size))) {
        return out;
    }

    size_t pos = 0;
    while (pos + 33 < buf.size()) {
        uint8_t rec_len = buf[pos];
        if (rec_len == 0) {
            size_t next_sector = ((pos / kSectorSize) + 1) * kSectorSize;
            if (next_sector <= pos || next_sector >= buf.size()) break;
            pos = next_sector;
            continue;
        }
        if (pos + rec_len > buf.size()) break;

        uint32_t ext_lba = read_u32_le(&buf[pos + 2]);
        uint32_t ext_size = read_u32_le(&buf[pos + 10]);
        uint8_t flags = buf[pos + 25];
        uint8_t name_len = buf[pos + 32];
        if (pos + 33 + name_len <= pos + rec_len) {
            std::string name(reinterpret_cast<const char*>(&buf[pos + 33]), name_len);
            if (!(name_len == 1 && (name[0] == '\0' || name[0] == '\1'))) {
                size_t semi = name.find(';');
                if (semi != std::string::npos) {
                    name.resize(semi);
                }
                out.push_back({std::move(name), ext_lba, ext_size, (flags & 2) != 0});
            }
        }
        pos += rec_len;
    }
    return out;
}

bool read_iso_file_bytes(std::ifstream& in, uint32_t lba, uint32_t size,
                         std::vector<uint8_t>& out) {
    if (size == 0 || size > kMaxAssetBytes) return false;
    out.resize(size);
    in.seekg(static_cast<std::streamoff>(lba) * kSectorSize, std::ios::beg);
    return static_cast<bool>(
        in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size)));
}

void parse_param_sfo(const std::vector<uint8_t>& sfo, PspGameMetadata& meta) {
    if (sfo.size() < 20) return;
    if (sfo[0] != 0x00 || sfo[1] != 'P' || sfo[2] != 'S' || sfo[3] != 'F') return;

    uint32_t key_table_off = read_u32_le(&sfo[8]);
    uint32_t data_table_off = read_u32_le(&sfo[12]);
    uint32_t count = read_u32_le(&sfo[16]);
    if (20 + static_cast<size_t>(count) * 16 > sfo.size()) return;

    for (uint32_t i = 0; i < count; ++i) {
        size_t idx_off = 20 + static_cast<size_t>(i) * 16;
        uint16_t k_off = read_u16_le(&sfo[idx_off + 0]);
        uint16_t fmt = read_u16_le(&sfo[idx_off + 2]);
        uint32_t v_len = read_u32_le(&sfo[idx_off + 4]);
        uint32_t d_off = read_u32_le(&sfo[idx_off + 12]);

        size_t key_start = static_cast<size_t>(key_table_off) + k_off;
        if (key_start >= sfo.size()) continue;
        size_t key_end = key_start;
        while (key_end < sfo.size() && sfo[key_end] != '\0') {
            ++key_end;
        }
        std::string key(reinterpret_cast<const char*>(&sfo[key_start]), key_end - key_start);

        size_t val_start = static_cast<size_t>(data_table_off) + d_off;
        if (val_start + v_len > sfo.size()) continue;

        if (fmt == 0x0204 || fmt == 0x0004) {
            size_t actual_len = 0;
            while (actual_len < v_len && sfo[val_start + actual_len] != '\0') {
                ++actual_len;
            }
            std::string val(reinterpret_cast<const char*>(&sfo[val_start]), actual_len);
            if (key == "TITLE") meta.title = val;
            else if (key == "DISC_ID") meta.disc_id = val;
            else if (key == "DISC_VERSION") meta.disc_version = val;
            else if (key == "PSP_SYSTEM_VER") meta.psp_system_ver = val;
            else if (key == "CATEGORY") meta.category = val;
        }
    }
    meta.sfo_parsed = !meta.title.empty() || !meta.disc_id.empty();
}

struct MemReader {
    const uint8_t* data;
    size_t size;
    size_t offset;
};

void png_read_mem(png_structp png_ptr, png_bytep out, png_size_t count) {
    auto* reader = static_cast<MemReader*>(png_get_io_ptr(png_ptr));
    if (!reader || reader->offset + count > reader->size) {
        png_error(png_ptr, "PNG read out of bounds");
        return;
    }
    std::memcpy(out, reader->data + reader->offset, count);
    reader->offset += count;
}

bool decode_png_bytes_to_rgba(const std::vector<uint8_t>& bytes,
                               std::vector<uint8_t>& out_rgba, int& out_w, int& out_h) {
    out_w = 0;
    out_h = 0;
    out_rgba.clear();
    if (bytes.size() < 8 || png_sig_cmp(bytes.data(), 0, 8) != 0) {
        return false;
    }

    png_structp png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png_ptr) return false;
    png_infop info_ptr = png_create_info_struct(png_ptr);
    if (!info_ptr) {
        png_destroy_read_struct(&png_ptr, nullptr, nullptr);
        return false;
    }

    std::vector<png_bytep> row_ptrs;
    if (setjmp(png_jmpbuf(png_ptr))) {
        png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
        out_rgba.clear();
        return false;
    }

    MemReader reader{bytes.data(), bytes.size(), 0};
    png_set_read_fn(png_ptr, &reader, png_read_mem);
    png_read_info(png_ptr, info_ptr);

    png_uint_32 w = png_get_image_width(png_ptr, info_ptr);
    png_uint_32 h = png_get_image_height(png_ptr, info_ptr);
    png_byte color_type = png_get_color_type(png_ptr, info_ptr);
    png_byte bit_depth = png_get_bit_depth(png_ptr, info_ptr);

    if (w == 0 || h == 0 || w > 4096 || h > 4096) {
        png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
        return false;
    }

    if (bit_depth == 16) png_set_strip_16(png_ptr);
    if (color_type == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png_ptr);
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) png_set_expand_gray_1_2_4_to_8(png_ptr);
    if (png_get_valid(png_ptr, info_ptr, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png_ptr);
    if (color_type == PNG_COLOR_TYPE_RGB || color_type == PNG_COLOR_TYPE_GRAY ||
        color_type == PNG_COLOR_TYPE_PALETTE) {
        png_set_filler(png_ptr, 0xFF, PNG_FILLER_AFTER);
    }
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(png_ptr);
    }

    png_read_update_info(png_ptr, info_ptr);

    out_rgba.resize(static_cast<size_t>(w) * h * 4);
    row_ptrs.resize(h);
    for (png_uint_32 y = 0; y < h; ++y) {
        row_ptrs[y] = out_rgba.data() + static_cast<size_t>(y) * w * 4;
    }
    png_read_image(png_ptr, row_ptrs.data());
    png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);

    out_w = static_cast<int>(w);
    out_h = static_cast<int>(h);
    return true;
}

GLuint upload_png_bytes_to_gl(const std::vector<uint8_t>& bytes, int& out_w, int& out_h) {
    std::vector<uint8_t> rgba;
    if (!decode_png_bytes_to_rgba(bytes, rgba, out_w, out_h)) {
        return 0;
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(out_w), static_cast<GLsizei>(out_h),
                 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

bool read_file_bytes(const fs::path& path, std::vector<uint8_t>& out) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;
    auto sz = in.tellg();
    if (sz <= 8 || sz > static_cast<std::streamoff>(kMaxAssetBytes)) return false;
    in.seekg(0, std::ios::beg);
    out.resize(static_cast<size_t>(sz));
    return static_cast<bool>(in.read(reinterpret_cast<char*>(out.data()), sz));
}

bool is_psp_game_ext(const std::string& ext_lower) {
    return ext_lower == ".iso" || ext_lower == ".cso" || ext_lower == ".pbp";
}

} // namespace

PspGameMetadata inspect_psp_game(const fs::path& file_path) {
    PspGameMetadata meta;
    std::error_code ec;
    meta.path = fs::weakly_canonical(file_path, ec);
    if (ec || meta.path.empty()) meta.path = file_path;
    meta.filename = meta.path.filename().string();
    meta.extension = to_lower_str(meta.path.extension().string());
    meta.title = meta.path.stem().string();
    meta.file_size_bytes = fs::file_size(meta.path, ec);
    if (ec) meta.file_size_bytes = 0;

    if (meta.extension != ".iso") {
        return meta;
    }

    std::ifstream in(meta.path, std::ios::binary);
    if (!in.is_open()) return meta;

    uint8_t pvd[kSectorSize];
    in.seekg(16LL * kSectorSize, std::ios::beg);
    if (!in.read(reinterpret_cast<char*>(pvd), kSectorSize)) return meta;
    if (pvd[0] != 0x01 || std::memcmp(&pvd[1], "CD001", 5) != 0) {
        return meta;
    }

    uint32_t root_lba = read_u32_le(&pvd[156 + 2]);
    uint32_t root_size = read_u32_le(&pvd[156 + 10]);
    auto root_entries = read_iso_directory(in, root_lba, root_size);

    for (const auto& entry : root_entries) {
        if (entry.is_dir && entry.name == "PSP_GAME") {
            auto psp_entries = read_iso_directory(in, entry.lba, entry.size);
            for (const auto& f : psp_entries) {
                if (f.is_dir) continue;
                if (f.name == "PARAM.SFO") {
                    std::vector<uint8_t> sfo;
                    if (read_iso_file_bytes(in, f.lba, f.size, sfo)) {
                        parse_param_sfo(sfo, meta);
                    }
                } else if (f.name == "ICON0.PNG") {
                    read_iso_file_bytes(in, f.lba, f.size, meta.icon_png_bytes);
                } else if (f.name == "PIC1.PNG") {
                    read_iso_file_bytes(in, f.lba, f.size, meta.pic1_png_bytes);
                }
            }
            break;
        }
    }

    return meta;
}

void upload_game_textures(PspGameMetadata& meta) {
    if (meta.icon_tex == 0 && !meta.icon_png_bytes.empty()) {
        meta.icon_tex = upload_png_bytes_to_gl(meta.icon_png_bytes, meta.icon_w, meta.icon_h);
        meta.icon_png_bytes.clear();
        meta.icon_png_bytes.shrink_to_fit();
    }
    if (meta.pic1_tex == 0 && !meta.pic1_png_bytes.empty()) {
        meta.pic1_tex = upload_png_bytes_to_gl(meta.pic1_png_bytes, meta.pic1_w, meta.pic1_h);
        meta.pic1_png_bytes.clear();
        meta.pic1_png_bytes.shrink_to_fit();
    }
}

void release_game_textures(PspGameMetadata& meta) {
    if (meta.icon_tex != 0) {
        glDeleteTextures(1, &meta.icon_tex);
        meta.icon_tex = 0;
    }
    if (meta.pic1_tex != 0) {
        glDeleteTextures(1, &meta.pic1_tex);
        meta.pic1_tex = 0;
    }
}

void release_library_textures(std::vector<PspGameMetadata>& library) {
    for (auto& g : library) {
        release_game_textures(g);
    }
}

bool load_png_file_to_rgba(const fs::path& path,
                           std::vector<uint8_t>& out_rgba, int& out_w, int& out_h) {
    std::vector<uint8_t> bytes;
    if (!read_file_bytes(path, bytes)) return false;
    return decode_png_bytes_to_rgba(bytes, out_rgba, out_w, out_h);
}

GLuint load_png_file_to_gl(const fs::path& path, int& out_w, int& out_h) {
    out_w = 0;
    out_h = 0;
    std::vector<uint8_t> bytes;
    if (!read_file_bytes(path, bytes)) return 0;
    return upload_png_bytes_to_gl(bytes, out_w, out_h);
}

bool save_rgba_to_png_file(const fs::path& path, const uint8_t* rgba, int width, int height) {
    if (!rgba || width <= 0 || height <= 0) return false;
    std::error_code ec;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
    }

#ifdef _WIN32
    FILE* fp = _wfopen(path.c_str(), L"wb");
#else
    FILE* fp = std::fopen(path.c_str(), "wb");
#endif
    if (!fp) return false;

    png_structp png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png_ptr) {
        std::fclose(fp);
        return false;
    }
    png_infop info_ptr = png_create_info_struct(png_ptr);
    if (!info_ptr) {
        png_destroy_write_struct(&png_ptr, nullptr);
        std::fclose(fp);
        return false;
    }
    if (setjmp(png_jmpbuf(png_ptr))) {
        png_destroy_write_struct(&png_ptr, &info_ptr);
        std::fclose(fp);
        return false;
    }

    png_init_io(png_ptr, fp);
    png_set_IHDR(png_ptr, info_ptr, static_cast<png_uint_32>(width),
                 static_cast<png_uint_32>(height), 8, PNG_COLOR_TYPE_RGBA,
                 PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png_ptr, info_ptr);

    std::vector<png_bytep> rows(static_cast<size_t>(height));
    for (int y = 0; y < height; ++y) {
        rows[y] = const_cast<png_bytep>(rgba + static_cast<size_t>(y) * width * 4);
    }
    png_write_image(png_ptr, rows.data());
    png_write_end(png_ptr, nullptr);
    png_destroy_write_struct(&png_ptr, &info_ptr);
    std::fclose(fp);
    return true;
}

std::vector<PspGameMetadata> scan_psp_library(const std::vector<fs::path>& dirs,
                                              const fs::path& extra_iso) {
    std::vector<PspGameMetadata> results;
    std::unordered_set<std::string> seen;
    std::error_code ec;

    auto try_add = [&](const fs::path& p) {
        if (!fs::is_regular_file(p, ec)) return;
        std::string ext = to_lower_str(p.extension().string());
        if (!is_psp_game_ext(ext)) return;
        fs::path canon = fs::weakly_canonical(p, ec);
        std::string key = (ec || canon.empty()) ? p.u8string() : canon.u8string();
#ifdef _WIN32
        key = to_lower_str(std::move(key));
#endif
        if (!seen.insert(key).second) return;
        results.push_back(inspect_psp_game(p));
    };

    if (!extra_iso.empty()) {
        try_add(extra_iso);
    }

    for (const auto& dir : dirs) {
        if (dir.empty() || !fs::exists(dir, ec) || !fs::is_directory(dir, ec)) continue;
        for (const auto& entry : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
            if (entry.is_regular_file(ec)) {
                try_add(entry.path());
            } else if (entry.is_directory(ec)) {
                // Also inspect 1 level deep (e.g. games/GuiltyGear/game.iso).
                for (const auto& sub : fs::directory_iterator(entry.path(), fs::directory_options::skip_permission_denied, ec)) {
                    if (sub.is_regular_file(ec)) {
                        try_add(sub.path());
                    }
                }
            }
        }
    }

    std::sort(results.begin(), results.end(), [](const PspGameMetadata& a, const PspGameMetadata& b) {
        return to_lower_str(a.title) < to_lower_str(b.title);
    });
    return results;
}

std::string format_file_size(uint64_t bytes) {
    char buf[64];
    if (bytes >= 1024ULL * 1024ULL * 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.2f GB",
                      static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
    } else if (bytes >= 1024ULL * 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.1f MB",
                      static_cast<double>(bytes) / (1024.0 * 1024.0));
    } else if (bytes >= 1024ULL) {
        std::snprintf(buf, sizeof(buf), "%.1f KB", static_cast<double>(bytes) / 1024.0);
    } else {
        std::snprintf(buf, sizeof(buf), "%llu B", static_cast<unsigned long long>(bytes));
    }
    return buf;
}
