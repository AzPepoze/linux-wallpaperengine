#include <cctype>
#include <cstring>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "shader_backend_internal.h"
#include "shared/core/logger.h"

namespace {
const char* uniform_type_to_glsl(sg_uniform_type type) {
    switch (type) {
        case SG_UNIFORMTYPE_FLOAT:
            return "float";
        case SG_UNIFORMTYPE_FLOAT2:
            return "vec2";
        case SG_UNIFORMTYPE_FLOAT3:
            return "vec3";
        case SG_UNIFORMTYPE_FLOAT4:
            return "vec4";
        case SG_UNIFORMTYPE_INT:
            return "int";
        case SG_UNIFORMTYPE_INT2:
            return "ivec2";
        case SG_UNIFORMTYPE_INT3:
            return "ivec3";
        case SG_UNIFORMTYPE_INT4:
            return "ivec4";
        case SG_UNIFORMTYPE_MAT4:
            return "mat4";
        default:
            return nullptr;
    }
}

const char* texture_type_to_slang(sg_image_type type) {
    switch (type) {
        case SG_IMAGETYPE_2D:
            return "Texture2D";
        case SG_IMAGETYPE_CUBE:
            return "TextureCube";
        case SG_IMAGETYPE_ARRAY:
            return "Texture2DArray";
        case SG_IMAGETYPE_3D:
            return "Texture3D";
        default:
            return nullptr;
    }
}

const char* combined_sampler_type(sg_image_type type) {
    switch (type) {
        case SG_IMAGETYPE_2D:
            return "LweCombinedSampler2D";
        case SG_IMAGETYPE_CUBE:
            return "LweCombinedSamplerCube";
        case SG_IMAGETYPE_ARRAY:
            return "LweCombinedSampler2DArray";
        case SG_IMAGETYPE_3D:
            return "LweCombinedSampler3D";
        default:
            return nullptr;
    }
}

void emit_sampler_adapter(std::string& declarations, sg_image_type type, bool& emitted_2d, bool& emitted_cube,
                          bool& emitted_array, bool& emitted_3d) {
    switch (type) {
        case SG_IMAGETYPE_2D:
            if (emitted_2d) return;
            emitted_2d = true;
            declarations +=
                "struct LweCombinedSampler2D { Texture2D t; SamplerState s; };\n"
                "vec4 texture(LweCombinedSampler2D sampler, vec2 uv) { return sampler.t.Sample(sampler.s, uv); }\n"
                "vec4 texSample2D(LweCombinedSampler2D sampler, vec2 uv) { return sampler.t.Sample(sampler.s, uv); }\n"
                "vec4 texture2D(LweCombinedSampler2D sampler, vec2 uv) { return sampler.t.Sample(sampler.s, uv); }\n"
                "vec4 textureLod(LweCombinedSampler2D sampler, vec2 uv, float lod) { return "
                "sampler.t.SampleLevel(sampler.s, uv, lod); }\n"
                "vec4 texSample2DLod(LweCombinedSampler2D sampler, vec2 uv, float lod) { return "
                "sampler.t.SampleLevel(sampler.s, uv, lod); }\n"
                "vec4 texture2DLod(LweCombinedSampler2D sampler, vec2 uv, float lod) { return "
                "sampler.t.SampleLevel(sampler.s, uv, lod); }\n"
                "vec4 textureGrad(LweCombinedSampler2D sampler, vec2 uv, vec2 dx, vec2 dy) { return "
                "sampler.t.SampleGrad(sampler.s, uv, dx, dy); }\n"
                "vec4 texSample2DGrad(LweCombinedSampler2D sampler, vec2 uv, vec2 dx, vec2 dy) { return "
                "sampler.t.SampleGrad(sampler.s, uv, dx, dy); }\n";
            return;
        case SG_IMAGETYPE_CUBE:
            if (emitted_cube) return;
            emitted_cube = true;
            declarations +=
                "struct LweCombinedSamplerCube { TextureCube t; SamplerState s; };\n"
                "vec4 texture(LweCombinedSamplerCube sampler, vec3 uv) { return sampler.t.Sample(sampler.s, uv); }\n"
                "vec4 textureLod(LweCombinedSamplerCube sampler, vec3 uv, float lod) { return "
                "sampler.t.SampleLevel(sampler.s, uv, lod); }\n";
            return;
        case SG_IMAGETYPE_ARRAY:
            if (emitted_array) return;
            emitted_array = true;
            declarations +=
                "struct LweCombinedSampler2DArray { Texture2DArray t; SamplerState s; };\n"
                "vec4 texture(LweCombinedSampler2DArray sampler, vec3 uv) { return sampler.t.Sample(sampler.s, uv); }\n"
                "vec4 textureLod(LweCombinedSampler2DArray sampler, vec3 uv, float lod) { return "
                "sampler.t.SampleLevel(sampler.s, uv, lod); }\n";
            return;
        case SG_IMAGETYPE_3D:
            if (emitted_3d) return;
            emitted_3d = true;
            declarations +=
                "struct LweCombinedSampler3D { Texture3D t; SamplerState s; };\n"
                "vec4 texture(LweCombinedSampler3D sampler, vec3 uv) { return sampler.t.Sample(sampler.s, uv); }\n"
                "vec4 textureLod(LweCombinedSampler3D sampler, vec3 uv, float lod) { return "
                "sampler.t.SampleLevel(sampler.s, uv, lod); }\n";
            return;
        default:
            return;
    }
}

void remove_uniform_declaration(std::string& source, const char* name) {
    if (!name || !name[0]) return;

    const auto is_token_char = [](char c) { return std::isalnum((unsigned char)c) || c == '_'; };
    size_t search_pos = 0;
    const size_t name_len = std::strlen(name);
    while (true) {
        const size_t name_pos = source.find(name, search_pos);
        if (name_pos == std::string::npos) break;

        const size_t name_end = name_pos + name_len;
        // Match whole names only: g_PointerPosition must not erase g_PointerPositionLast.
        if ((name_pos > 0 && is_token_char(source[name_pos - 1])) ||
            (name_end < source.size() && is_token_char(source[name_end]))) {
            search_pos = name_end;
            continue;
        }

        const size_t previous_newline = source.rfind('\n', name_pos);
        const size_t line_start = previous_newline == std::string::npos ? 0 : previous_newline + 1;
        const size_t line_end = source.find('\n', name_pos);
        const size_t uniform_pos = source.find("uniform", line_start);
        if (uniform_pos != std::string::npos && uniform_pos < name_pos &&
            (line_end == std::string::npos || uniform_pos < line_end)) {
            const size_t semicolon = source.find(';', name_pos);
            if (semicolon != std::string::npos && (line_end == std::string::npos || semicolon < line_end)) {
                source.erase(uniform_pos, semicolon - uniform_pos + 1);
                search_pos = uniform_pos;
                continue;
            }
        }
        search_pos = name_pos + name_len;
    }
}

// Only a statement that starts its line counts: a comment such as "precision errors" must not swallow the code after it.
void remove_precision_statement(std::string& source) {
    size_t search_pos = 0;
    while (true) {
        const size_t precision_pos = source.find("precision ", search_pos);
        if (precision_pos == std::string::npos) break;
        const size_t previous_newline = source.rfind('\n', precision_pos);
        const size_t line_start = previous_newline == std::string::npos ? 0 : previous_newline + 1;
        const size_t first_token = source.find_first_not_of(" \t\r", line_start);
        if (first_token != precision_pos) {
            search_pos = precision_pos + 1;
            continue;
        }
        const size_t semicolon = source.find(';', precision_pos);
        if (semicolon == std::string::npos) break;
        source.erase(precision_pos, semicolon - precision_pos + 1);
        search_pos = precision_pos;
    }
}

struct ZeroUniformType {
    const char* glsl_type;
    const char* zero;
};

bool zero_uniform_type(const std::string& type, ZeroUniformType& out) {
    if (type == "float") {
        out = {"float", "0.0"};
    } else if (type == "vec2" || type == "float2") {
        out = {"vec2", "vec2(0.0)"};
    } else if (type == "vec3" || type == "float3") {
        out = {"vec3", "vec3(0.0)"};
    } else if (type == "vec4" || type == "float4") {
        out = {"vec4", "vec4(0.0)"};
    } else if (type == "int") {
        out = {"int", "0"};
    } else if (type == "ivec2" || type == "int2") {
        out = {"ivec2", "ivec2(0)"};
    } else if (type == "ivec3" || type == "int3") {
        out = {"ivec3", "ivec3(0)"};
    } else if (type == "ivec4" || type == "int4") {
        out = {"ivec4", "ivec4(0)"};
    } else if (type == "uint") {
        out = {"uint", "0u"};
    } else if (type == "uvec2" || type == "uint2") {
        out = {"uvec2", "uvec2(0u)"};
    } else if (type == "uvec3" || type == "uint3") {
        out = {"uvec3", "uvec3(0u)"};
    } else if (type == "uvec4" || type == "uint4") {
        out = {"uvec4", "uvec4(0u)"};
    } else if (type == "bool") {
        out = {"bool", "false"};
    } else if (type == "bvec2" || type == "bool2") {
        out = {"bvec2", "bvec2(false)"};
    } else if (type == "bvec3" || type == "bool3") {
        out = {"bvec3", "bvec3(false)"};
    } else if (type == "bvec4" || type == "bool4") {
        out = {"bvec4", "bvec4(false)"};
    } else if (type == "mat2" || type == "float2x2") {
        out = {"mat2", "mat2(0.0)"};
    } else if (type == "mat3" || type == "float3x3") {
        out = {"mat3", "mat3(0.0)"};
    } else if (type == "mat4" || type == "float4x4") {
        out = {"mat4", "mat4(0.0)"};
    } else {
        return false;
    }
    return true;
}

bool is_uniform_token_char(char c) {
    return std::isalnum((unsigned char)c) || c == '_';
}

bool parse_uniform_token(const std::string& source, size_t& pos, std::string& token) {
    while (pos < source.size() && std::isspace((unsigned char)source[pos])) ++pos;
    const size_t start = pos;
    while (pos < source.size() && is_uniform_token_char(source[pos])) ++pos;
    if (pos == start) return false;
    token = source.substr(start, pos - start);
    return true;
}

// Unsupplied uniforms would become Slang global parameters on bindings Sokol never binds,
// aliasing the builtin blocks on shared bindings; pin them to zero instead.
void zero_leftover_uniforms(std::string& source, std::string& declarations) {
    std::map<std::string, bool> emitted;
    size_t search = 0;
    while (true) {
        const size_t pos = source.find("uniform", search);
        if (pos == std::string::npos) break;
        const size_t after = pos + 7;
        if ((pos > 0 && is_uniform_token_char(source[pos - 1])) ||
            (after < source.size() && is_uniform_token_char(source[after]))) {
            search = after;
            continue;
        }
        const size_t line_start_raw = source.rfind('\n', pos);
        const size_t line_start = line_start_raw == std::string::npos ? 0 : line_start_raw + 1;
        const size_t comment = source.find("//", line_start);
        if (comment != std::string::npos && comment < pos) {
            search = after;
            continue;
        }
        size_t cursor = after;
        std::string type;
        if (!parse_uniform_token(source, cursor, type)) {
            search = after;
            continue;
        }
        while (type == "lowp" || type == "mediump" || type == "highp") {
            type.clear();
            if (!parse_uniform_token(source, cursor, type)) break;
        }
        ZeroUniformType zero{};
        if (type.empty() || !zero_uniform_type(type, zero)) {
            search = after;
            continue;
        }
        std::string name;
        if (!parse_uniform_token(source, cursor, name)) {
            search = after;
            continue;
        }
        while (cursor < source.size() && std::isspace((unsigned char)source[cursor])) ++cursor;
        size_t array_count = 0;
        bool skip = false;
        if (cursor < source.size() && source[cursor] == '[') {
            ++cursor;
            while (cursor < source.size() && std::isspace((unsigned char)source[cursor])) ++cursor;
            const size_t digits_start = cursor;
            while (cursor < source.size() && std::isdigit((unsigned char)source[cursor])) {
                array_count = array_count * 10 + (size_t)(source[cursor] - '0');
                ++cursor;
            }
            while (cursor < source.size() && std::isspace((unsigned char)source[cursor])) ++cursor;
            if (cursor == digits_start || cursor >= source.size() || source[cursor] != ']' || array_count == 0 ||
                array_count > 1024) {
                skip = true;
            } else {
                ++cursor;
            }
        }
        while (!skip && cursor < source.size() && std::isspace((unsigned char)source[cursor])) ++cursor;
        if (skip || cursor >= source.size() || source[cursor] != ';') {
            search = after;
            continue;
        }
        size_t statement_start = pos;
        const size_t layout = source.find("layout(", line_start);
        if (layout != std::string::npos && layout < pos) {
            const size_t semicolon = source.find(';', layout);
            if (semicolon == std::string::npos || semicolon > pos) statement_start = layout;
        }
        std::string replacement;
        if (!emitted.count(name)) {
            emitted.emplace(name, true);
            if (array_count > 0) {
                const std::string zero_name = "_lwe_zero_" + name;
                declarations += "const ";
                declarations += zero.glsl_type;
                declarations += " ";
                declarations += zero_name;
                declarations += "[";
                declarations += std::to_string(array_count);
                declarations += "] = ";
                declarations += zero.glsl_type;
                declarations += "[";
                declarations += std::to_string(array_count);
                declarations += "](";
                for (size_t i = 0; i < array_count; ++i) {
                    if (i) declarations += ", ";
                    declarations += zero.zero;
                }
                declarations += ");\n";
                replacement = "#define " + name + " " + zero_name;
            } else {
                replacement = "#define " + name + " (" + zero.zero + ")";
            }
        }
        source.replace(statement_start, cursor - statement_start + 1, replacement);
        search = statement_start + replacement.size();
    }
}

std::string strip_version(std::string source) {
    const size_t version_pos = source.find("#version");
    if (version_pos != std::string::npos) {
        const size_t version_end = source.find('\n', version_pos);
        source.erase(version_pos,
                     version_end == std::string::npos ? source.size() - version_pos : version_end - version_pos + 1);
    }
    return source;
}

bool parse_varying_line(const std::string& line, const char* direction, std::string& name, int& slots) {
    std::string source = line;
    const size_t comment = source.find("//");
    if (comment != std::string::npos) source.erase(comment);

    std::istringstream stream(source);
    std::string first;
    if (!(stream >> first)) return false;
    if (first == "flat" || first == "smooth" || first == "noperspective") {
        if (!(stream >> first)) return false;
    }
    if (first != direction) return false;

    std::string type;
    if (!(stream >> type >> name)) return false;
    // A matrix varying occupies one location per column.
    if (type == "mat2" || type == "float2x2") {
        slots = 2;
    } else if (type == "mat3" || type == "float3x3") {
        slots = 3;
    } else if (type == "mat4" || type == "float4x4") {
        slots = 4;
    } else {
        slots = 1;
    }
    const size_t terminator = name.find_first_of(";[");
    if (terminator != std::string::npos) name.erase(terminator);
    return !name.empty();
}

void collect_varyings(const std::string& source, const char* direction, std::map<std::string, int>& locations,
                      int& next_location) {
    std::istringstream lines(source);
    std::string line;
    while (std::getline(lines, line)) {
        std::string name;
        int slots = 1;
        if (!parse_varying_line(line, direction, name, slots) || locations.count(name)) continue;
        locations[name] = next_location;
        next_location += slots;
    }
}

std::string apply_varying_locations(const std::string& source, const char* direction,
                                    const std::map<std::string, int>& locations) {
    std::istringstream lines(source);
    std::string result;
    std::string line;
    while (std::getline(lines, line)) {
        std::string name;
        int slots = 1;
        if (parse_varying_line(line, direction, name, slots)) {
            const auto location = locations.find(name);
            if (location != locations.end() && line.find("layout(") == std::string::npos) {
                const size_t first = line.find_first_not_of(" \t");
                const size_t insert_at = first == std::string::npos ? 0 : first;
                line.insert(insert_at, "layout(location = " + std::to_string(location->second) + ") ");
            }
        }
        result += line;
        result += '\n';
    }
    return result;
}

// ============================
// LightingV1
// ============================

// WE's `#require LightingV1` block is not shipped in its shader headers; the
// *4 fragment shaders only rely on PerformLighting_V1 over the scene point
// lights. Derive it from that call signature plus common_pbr_2.h, which every
// such shader includes before the directive: light positions arrive from the
// vertex stage (builtin block 1), color/radius from the fragment builtin block.
const char* kLightingV1Fragment = R"GLSL(in vec3 v_LweLightDelta0;
in vec3 v_LweLightDelta1;
in vec3 v_LweLightDelta2;
in vec3 v_LweLightDelta3;
vec3 PerformLighting_V1(vec3 worldPos, vec3 albedo, vec3 normal, vec3 viewDir, vec3 specularTint,
                        vec3 baseReflectance, float roughness, float metallic) {
    vec3 result = vec3(0.0);
    if (dot(g_LightsColorRadius[0].rgb, g_LightsColorRadius[0].rgb) > 0.0)
        result += ComputePBRLightShadow(normal, v_LweLightDelta0, viewDir, albedo, g_LightsColorRadius[0].rgb,
                                        g_LightsColorRadius[0].w, 2.0, specularTint, baseReflectance, roughness,
                                        metallic, 1.0);
    if (dot(g_LightsColorRadius[1].rgb, g_LightsColorRadius[1].rgb) > 0.0)
        result += ComputePBRLightShadow(normal, v_LweLightDelta1, viewDir, albedo, g_LightsColorRadius[1].rgb,
                                        g_LightsColorRadius[1].w, 2.0, specularTint, baseReflectance, roughness,
                                        metallic, 1.0);
    if (dot(g_LightsColorRadius[2].rgb, g_LightsColorRadius[2].rgb) > 0.0)
        result += ComputePBRLightShadow(normal, v_LweLightDelta2, viewDir, albedo, g_LightsColorRadius[2].rgb,
                                        g_LightsColorRadius[2].w, 2.0, specularTint, baseReflectance, roughness,
                                        metallic, 1.0);
    if (dot(g_LightsColorRadius[3].rgb, g_LightsColorRadius[3].rgb) > 0.0)
        result += ComputePBRLightShadow(normal, v_LweLightDelta3, viewDir, albedo, g_LightsColorRadius[3].rgb,
                                        g_LightsColorRadius[3].w, 2.0, specularTint, baseReflectance, roughness,
                                        metallic, 1.0);
    return result;
}
)GLSL";

const char* kLightingV1VertexDecls =
    "out vec3 v_LweLightDelta0;\n"
    "out vec3 v_LweLightDelta1;\n"
    "out vec3 v_LweLightDelta2;\n"
    "out vec3 v_LweLightDelta3;\n";

// Replaces the `#require LightingV1` line; returns false when absent.
bool replace_lighting_v1_directive(std::string& source) {
    size_t start = 0;
    while (start < source.size()) {
        const size_t end = source.find('\n', start);
        const size_t length = (end == std::string::npos ? source.size() : end) - start;
        const std::string line = source.substr(start, length);
        const size_t hash = line.find_first_not_of(" \t\r");
        bool match = false;
        if (hash != std::string::npos && line.compare(hash, 8, "#require") == 0) {
            size_t token = hash + 8;
            while (token < line.size() && (line[token] == ' ' || line[token] == '\t')) ++token;
            match = line.compare(token, 10, "LightingV1") == 0 &&
                    (token + 10 >= line.size() || !is_uniform_token_char(line[token + 10]));
        }
        if (match) {
            source.replace(start, length, kLightingV1Fragment);
            return true;
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return false;
}

// Appends per-light delta assignments after every `v_WorldPos = <expr>;` (the
// anchor every paired vertex shader provides); returns the assignment count.
int inject_light_deltas(std::string& source) {
    const std::string anchor = "v_WorldPos";
    int count = 0;
    size_t search = 0;
    while (true) {
        const size_t pos = source.find(anchor, search);
        if (pos == std::string::npos) break;
        const size_t after = pos + anchor.size();
        if ((pos > 0 && is_uniform_token_char(source[pos - 1])) ||
            (after < source.size() && is_uniform_token_char(source[after]))) {
            search = after;
            continue;
        }
        size_t cursor = after;
        while (cursor < source.size() && (source[cursor] == ' ' || source[cursor] == '\t')) ++cursor;
        if (cursor >= source.size() || source[cursor] != '=') {
            search = after;
            continue;
        }
        const size_t semicolon = source.find(';', cursor);
        const size_t line_end = source.find('\n', cursor);
        if (semicolon == std::string::npos || (line_end != std::string::npos && semicolon > line_end)) {
            search = after;
            continue;
        }
        std::string expr = source.substr(cursor + 1, semicolon - cursor - 1);
        const size_t first = expr.find_first_not_of(" \t\r");
        const size_t last = expr.find_last_not_of(" \t\r");
        if (first == std::string::npos) {
            search = after;
            continue;
        }
        expr = expr.substr(first, last - first + 1);
        std::string insertion;
        for (int light = 0; light < 4; ++light) {
            insertion += " v_LweLightDelta" + std::to_string(light) + " = g_LightsPosition[" + std::to_string(light) +
                         "] - (" + expr + ");";
        }
        source.insert(semicolon + 1, insertion);
        ++count;
        search = semicolon + 1 + insertion.size();
    }
    return count;
}

// ============================
// Screen aspect and view-projection
// ============================

// WE declares `uniform vec3 g_Screen` (width, height, aspect) and its reflection
// code scales normal.xy by g_Screen.z so the offsets stay pixel-consistent on
// both axes. Our builtin blocks declare g_Screen as the vec2 (width, height)
// already written by the CPU; widening it to vec3 would shift every following
// std140 member, so derive the same aspect from the pair that is bound.
void rewrite_screen_aspect(std::string& source) {
    const char* name = "g_Screen";
    const size_t name_len = std::strlen(name);
    size_t search = 0;
    while (true) {
        const size_t pos = source.find(name, search);
        if (pos == std::string::npos) break;
        const size_t end = pos + name_len;
        if ((pos > 0 && is_uniform_token_char(source[pos - 1])) ||
            (end < source.size() && is_uniform_token_char(source[end])) || end + 2 > source.size() ||
            source.compare(end, 2, ".z") != 0 ||
            (end + 2 < source.size() && is_uniform_token_char(source[end + 2]))) {
            search = end;
            continue;
        }
        const char* replacement = "(g_Screen.x / g_Screen.y)";
        source.replace(pos, end + 2 - pos, replacement);
        search = pos + std::strlen(replacement);
    }
}

bool is_whole_token_at(const std::string& source, size_t pos, size_t len) {
    if (pos > 0 && is_uniform_token_char(source[pos - 1])) return false;
    const size_t end = pos + len;
    return end >= source.size() || !is_uniform_token_char(source[end]);
}

bool has_whole_token(const std::string& source, const char* name) {
    const size_t name_len = std::strlen(name);
    size_t search = 0;
    while (true) {
        const size_t pos = source.find(name, search);
        if (pos == std::string::npos) return false;
        if (is_whole_token_at(source, pos, name_len)) return true;
        search = pos + name_len;
    }
}

// True when the name is used outside its own `uniform ... name;` declaration
// (a commented-out line does not count).
bool has_non_declaration_token(const std::string& source, const char* name) {
    const size_t name_len = std::strlen(name);
    size_t search = 0;
    while (true) {
        const size_t pos = source.find(name, search);
        if (pos == std::string::npos) return false;
        search = pos + name_len;
        if (!is_whole_token_at(source, pos, name_len)) continue;
        const size_t line_start_raw = source.rfind('\n', pos);
        const size_t line_start = line_start_raw == std::string::npos ? 0 : line_start_raw + 1;
        const size_t first_token = source.find_first_not_of(" \t\r", line_start);
        if (first_token != std::string::npos && source.compare(first_token, 2, "//") == 0) continue;
        const size_t line_end = source.find('\n', pos);
        const size_t uniform_pos = source.find("uniform", line_start);
        const size_t semicolon = source.find(';', pos);
        const bool declaration = uniform_pos != std::string::npos && uniform_pos < pos &&
                                 semicolon != std::string::npos &&
                                 (line_end == std::string::npos || semicolon < line_end);
        if (!declaration) return true;
    }
}

void replace_whole_token(std::string& source, const char* name, const char* replacement) {
    const size_t name_len = std::strlen(name);
    const size_t replacement_len = std::strlen(replacement);
    size_t search = 0;
    while (true) {
        const size_t pos = source.find(name, search);
        if (pos == std::string::npos) return;
        if (!is_whole_token_at(source, pos, name_len)) {
            search = pos + name_len;
            continue;
        }
        source.replace(pos, name_len, replacement);
        search = pos + replacement_len;
    }
}
}  // namespace

namespace shader_backend_internal {
void assign_matching_varying_locations(std::string& vertex_source, std::string& fragment_source) {
    // Slang assigns stage-interface locations independently; give shared varyings explicit locations.
    std::map<std::string, int> locations;
    int next_location = 0;
    collect_varyings(vertex_source, "out", locations, next_location);
    collect_varyings(fragment_source, "in", locations, next_location);
    vertex_source = apply_varying_locations(vertex_source, "out", locations);
    fragment_source = apply_varying_locations(fragment_source, "in", locations);
}

void apply_lighting_v1(std::string& vertex_source, std::string& fragment_source) {
    if (!replace_lighting_v1_directive(fragment_source)) return;
    vertex_source = kLightingV1VertexDecls + vertex_source;
    if (inject_light_deltas(vertex_source) == 0)
        core_log.warn("LightingV1: vertex shader has no v_WorldPos assignment; scene lights will be undefined");
}

// WE's reflection code transforms the world normal by CAST3X3(g_ViewProjectionMatrix)
// in the fragment shader, but that matrix is only bound to the vertex-stage object
// block (configureParticleBuiltins); the fragment builtin block is already at
// Sokol's 16-member cap. The matrix is constant for a whole draw, so carry it
// across the stage interface instead: the vertex stage assigns it from the bound
// uniform at the top of main, the fragment stage reads the varying. No-op when
// the fragment shader does not use the matrix, the vertex shader cannot supply
// it, or no main body anchor exists.
bool apply_view_projection_varying(std::string& vertex_source, std::string& fragment_source) {
    const char* name = "g_ViewProjectionMatrix";
    const char* varying = "v_LweViewProjectionMatrix";
    if (!has_non_declaration_token(fragment_source, name)) return false;
    if (!has_whole_token(vertex_source, name)) return false;
    if (has_whole_token(vertex_source, varying) || has_whole_token(fragment_source, varying)) return false;
    const size_t main_pos = vertex_source.find("void main");
    if (main_pos == std::string::npos) return false;
    const size_t brace = vertex_source.find('{', main_pos);
    if (brace == std::string::npos) return false;

    remove_uniform_declaration(fragment_source, name);
    replace_whole_token(fragment_source, name, varying);
    fragment_source = std::string("in mat4 ") + varying + ";\n" + fragment_source;
    vertex_source.insert(brace + 1, std::string("\n\t") + varying + " = " + name + ";\n");
    vertex_source = std::string("out mat4 ") + varying + ";\n" + vertex_source;
    return true;
}

bool prepare_vulkan_bindings(sg_shader_desc* desc) {
    for (int slot = 0; slot < SG_MAX_UNIFORMBLOCK_BINDSLOTS; ++slot) {
        if (desc->uniform_blocks[slot].stage != SG_SHADERSTAGE_NONE) {
            desc->uniform_blocks[slot].spirv_set0_binding_n = static_cast<uint8_t>(slot);
        }
    }

    for (int slot = 0; slot < SG_MAX_VIEW_BINDSLOTS; ++slot) {
        if (desc->views[slot].texture.stage != SG_SHADERSTAGE_NONE) {
            desc->views[slot].texture.spirv_set1_binding_n = static_cast<uint8_t>(slot);
        }
    }

    for (int slot = 0; slot < SG_MAX_SAMPLER_BINDSLOTS; ++slot) {
        if (desc->samplers[slot].stage != SG_SHADERSTAGE_NONE) {
            const int binding = SG_MAX_VIEW_BINDSLOTS + slot;
            if (binding > 127) {
                core_log.error("Vulkan sampler binding %d exceeds Sokol's SPIR-V binding range", binding);
                return false;
            }
            desc->samplers[slot].spirv_set1_binding_n = static_cast<uint8_t>(binding);
        }
    }
    return true;
}

// ============================
// Writable fragment inputs
// ============================

namespace {
struct Varying {
    size_t line;
    std::string type;
    std::string name;
};

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (true) {
        const size_t end = text.find('\n', start);
        if (end == std::string::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return lines;
}

std::string join_lines(const std::vector<std::string>& lines) {
    std::string text;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) text += '\n';
        text += lines[i];
    }
    return text;
}

std::string without_line_comment(const std::string& line) {
    const size_t comment = line.find("//");
    return comment == std::string::npos ? line : line.substr(0, comment);
}

std::string strip_line_comments(const std::string& text) {
    std::string out;
    for (const std::string& line : split_lines(text)) {
        out += without_line_comment(line);
        out += '\n';
    }
    return out;
}

std::string trimmed(const std::string& text) {
    const size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::vector<std::string> split_parameters(const std::string& list) {
    std::vector<std::string> parts;
    std::string current;
    for (const char c : list) {
        if (c == ',') {
            parts.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    parts.push_back(current);
    return parts;
}

bool token_char_at(const std::string& s, size_t pos) {
    return pos < s.size() && is_uniform_token_char(s[pos]);
}

std::vector<size_t> find_whole_tokens(const std::string& s, const std::string& name) {
    std::vector<size_t> hits;
    size_t pos = s.find(name);
    while (pos != std::string::npos) {
        const bool member = pos > 0 && s[pos - 1] == '.';
        const bool before = pos > 0 && is_uniform_token_char(s[pos - 1]);
        if (!member && !before && !token_char_at(s, pos + name.size())) hits.push_back(pos);
        pos = s.find(name, pos + name.size());
    }
    return hits;
}

size_t skip_blanks(const std::string& s, size_t pos) {
    while (pos < s.size() && std::isspace((unsigned char)s[pos])) ++pos;
    return pos;
}

// Assignment after the token ending at `end`: optional .swizzle, then =, a compound op or ++/--.
bool assigned_after(const std::string& s, size_t end) {
    size_t p = skip_blanks(s, end);
    if (p < s.size() && s[p] == '.') {
        ++p;
        while (token_char_at(s, p)) ++p;
        p = skip_blanks(s, p);
    }
    if (p + 1 >= s.size()) return false;
    const char c = s[p];
    const char d = s[p + 1];
    if ((c == '+' || c == '-') && d == c) return true;
    if ((c == '+' || c == '-' || c == '*' || c == '/') && d == '=') return true;
    return c == '=' && d != '=';
}

bool incremented_before(const std::string& s, size_t pos) {
    size_t p = pos;
    while (p > 0 && std::isspace((unsigned char)s[p - 1])) --p;
    return p >= 2 && s[p - 1] == s[p - 2] && (s[p - 1] == '+' || s[p - 1] == '-');
}

// Parameter positions declared inout or out, for each function this source defines.
std::map<std::string, std::set<size_t>> out_parameter_indexes(const std::string& s) {
    static const std::regex definition(R"(([A-Za-z_]\w*)\s+([A-Za-z_]\w*)\s*\(([^()]*)\)\s*\{)");
    static const std::regex out_qualifier(R"(\b(inout|out)\b)");
    std::map<std::string, std::set<size_t>> outs;
    for (std::sregex_iterator it(s.begin(), s.end(), definition), end; it != end; ++it) {
        const std::string fn = (*it)[2].str();
        if (fn == "main" || fn == "if" || fn == "for" || fn == "while" || fn == "switch") continue;
        const std::vector<std::string> params = split_parameters((*it)[3].str());
        for (size_t index = 0; index < params.size(); ++index) {
            if (std::regex_search(params[index], out_qualifier)) outs[fn].insert(index);
        }
    }
    return outs;
}

// Arguments of the call whose '(' is at `open`, split at top-level commas.
std::vector<std::string> call_arguments(const std::string& s, size_t open) {
    std::vector<std::string> args;
    size_t depth = 0;
    size_t arg_start = open + 1;
    for (size_t q = open + 1; q < s.size(); ++q) {
        const char c = s[q];
        if (c == '(') {
            ++depth;
        } else if (c == ')' && depth > 0) {
            --depth;
        } else if (c == ')' || (c == ',' && depth == 0)) {
            args.push_back(s.substr(arg_start, q - arg_start));
            if (c == ')') return args;
            arg_start = q + 1;
        }
    }
    return args;
}

bool is_bare_name(const std::string& text) {
    if (text.empty()) return false;
    for (const char ch : text) {
        if (!is_uniform_token_char(ch)) return false;
    }
    return true;
}

// Bare names passed into an inout/out parameter of a function this source defines.
std::set<std::string> bare_out_arguments(const std::string& s) {
    std::set<std::string> names;
    for (const auto& entry : out_parameter_indexes(s)) {
        for (const size_t pos : find_whole_tokens(s, entry.first)) {
            const size_t open = skip_blanks(s, pos + entry.first.size());
            if (open >= s.size() || s[open] != '(') continue;
            const std::vector<std::string> args = call_arguments(s, open);
            for (const size_t index : entry.second) {
                if (index >= args.size()) continue;
                const std::string arg = trimmed(args[index]);
                if (is_bare_name(arg)) names.insert(arg);
            }
        }
    }
    return names;
}

std::vector<Varying> find_fragment_inputs(const std::vector<std::string>& lines) {
    static const std::regex input_decl(
        R"(^\s*((?:layout\s*\([^)]*\)\s*)?(?:(?:flat|smooth|noperspective)\s+)?)in\s+([A-Za-z_]\w*)\s+([A-Za-z_]\w*)\s*;\s*$)");
    std::vector<Varying> inputs;
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string code = without_line_comment(lines[i]);
        std::smatch match;
        if (std::regex_match(code, match, input_decl)) {
            inputs.push_back({i, match[2].str(), match[3].str()});
        }
    }
    return inputs;
}

bool is_written(const std::string& code, const Varying& input, const std::set<std::string>& passed_out) {
    if (passed_out.count(input.name) > 0) return true;
    for (const size_t pos : find_whole_tokens(code, input.name)) {
        if (assigned_after(code, pos + input.name.size()) || incremented_before(code, pos)) return true;
    }
    return false;
}

std::vector<Varying> find_written_inputs(const std::string& code, const std::vector<Varying>& inputs) {
    const std::set<std::string> passed_out = bare_out_arguments(code);
    std::vector<Varying> written;
    for (const Varying& input : inputs) {
        if (is_written(code, input, passed_out)) written.push_back(input);
    }
    return written;
}

// Renames each written input to `_lwe_in_<name>` and declares a global `<name>` in its place.
std::string declare_writable_inputs(const std::vector<std::string>& lines, const std::vector<Varying>& writable) {
    std::vector<std::string> rebuilt;
    size_t next = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (next < writable.size() && writable[next].line == i) {
            const Varying& input = writable[next++];
            std::string renamed = lines[i];
            replace_whole_token(renamed, input.name.c_str(), ("_lwe_in_" + input.name).c_str());
            rebuilt.push_back(renamed);
            rebuilt.push_back(input.type + " " + input.name + ";");
            rebuilt.push_back("#define _LWE_WRITABLE_" + input.name);
        } else {
            rebuilt.push_back(lines[i]);
        }
    }
    return join_lines(rebuilt);
}

std::string seed_statements(const std::vector<Varying>& writable) {
    std::string seeds;
    std::set<std::string> seen;
    for (const Varying& input : writable) {
        if (!seen.insert(input.name).second) continue;
        seeds +=
            "\n#ifdef _LWE_WRITABLE_" + input.name + "\n" + input.name + " = _lwe_in_" + input.name + ";\n#endif\n";
    }
    return seeds;
}

// Inserts `seeds` after the opening brace of every `void main(...) {`.
void insert_after_main_braces(std::string& text, const std::string& seeds) {
    static const std::regex main_head(R"(void\s+main\s*\([^)]*\)\s*\{)");
    std::vector<size_t> open_braces;
    for (std::sregex_iterator it(text.begin(), text.end(), main_head), end; it != end; ++it) {
        open_braces.push_back(static_cast<size_t>(it->position() + it->length() - 1));
    }
    for (auto brace = open_braces.rbegin(); brace != open_braces.rend(); ++brace) text.insert(*brace + 1, seeds);
}

// A fragment `in` is read-only once compiled, so writes to it are dropped: copy it to a global seeded at main's start.
void make_fragment_varyings_writable(std::string& source) {
    const std::vector<std::string> lines = split_lines(source);
    const std::vector<Varying> inputs = find_fragment_inputs(lines);
    if (inputs.empty()) return;
    const std::vector<Varying> writable = find_written_inputs(strip_line_comments(source), inputs);
    if (writable.empty()) return;
    std::string result = declare_writable_inputs(lines, writable);
    insert_after_main_braces(result, seed_statements(writable));
    source = result;
}
}  // namespace

std::string make_vulkan_source(const sg_shader_desc& desc, const std::string& original, sg_shader_stage stage) {
    std::string source = strip_version(original);
    if (stage == SG_SHADERSTAGE_FRAGMENT) make_fragment_varyings_writable(source);
    remove_precision_statement(source);
    rewrite_screen_aspect(source);

    if (stage == SG_SHADERSTAGE_VERTEX) {
        // Slang numbers vertex inputs by declaration order, but the pipeline layout follows desc.attrs.
        std::map<std::string, int> attribute_locations;
        for (int slot = 0; slot < SG_MAX_VERTEX_ATTRIBUTES; ++slot) {
            const char* attribute_name = desc.attrs[slot].glsl_name;
            if (attribute_name && attribute_name[0]) attribute_locations.emplace(attribute_name, slot);
        }
        source = apply_varying_locations(source, "in", attribute_locations);
    }

    std::string declarations;

    for (int slot = 0; slot < SG_MAX_UNIFORMBLOCK_BINDSLOTS; ++slot) {
        const sg_shader_uniform_block& block = desc.uniform_blocks[slot];

        for (int member = 0; member < SG_MAX_UNIFORMBLOCK_MEMBERS; ++member) {
            const char* member_name = block.glsl_uniforms[member].glsl_name;
            if (member_name && member_name[0]) remove_uniform_declaration(source, member_name);
        }

        if (block.stage != stage) continue;

        declarations += "layout(std140, set = 0, binding = " + std::to_string(slot) + ") uniform LweUniformBlock" +
                        std::to_string(slot) + " {\n";
        bool has_member = false;
        for (int member = 0; member < SG_MAX_UNIFORMBLOCK_MEMBERS; ++member) {
            const sg_glsl_shader_uniform& uniform = block.glsl_uniforms[member];
            if (!uniform.glsl_name || !uniform.glsl_name[0]) break;
            const char* glsl_type = uniform_type_to_glsl(uniform.type);
            if (!glsl_type) {
                core_log.error("Unsupported Vulkan uniform type in block %d", slot);
                continue;
            }
            has_member = true;
            declarations += "    ";
            declarations += glsl_type;
            declarations += " ";
            declarations += uniform.glsl_name;
            if (uniform.array_count > 1) {
                declarations += "[" + std::to_string(uniform.array_count) + "]";
            }
            declarations += ";\n";
        }
        declarations += "};\n";

        if (!has_member) {
            core_log.error("Vulkan uniform block %d has no GLSL member metadata", slot);
        }
    }

    bool emitted_views[SG_MAX_VIEW_BINDSLOTS] = {};
    bool emitted_samplers[SG_MAX_SAMPLER_BINDSLOTS] = {};
    bool emitted_adapter_2d = false;
    bool emitted_adapter_cube = false;
    bool emitted_adapter_array = false;
    bool emitted_adapter_3d = false;
    const size_t pair_count = sizeof(desc.texture_sampler_pairs) / sizeof(desc.texture_sampler_pairs[0]);
    for (size_t pair_slot = 0; pair_slot < pair_count; ++pair_slot) {
        const sg_shader_texture_sampler_pair& pair = desc.texture_sampler_pairs[pair_slot];
        if (pair.glsl_name && pair.glsl_name[0]) remove_uniform_declaration(source, pair.glsl_name);
        if (pair.stage != stage || !pair.glsl_name || !pair.glsl_name[0]) continue;
        if (pair.view_slot >= SG_MAX_VIEW_BINDSLOTS || pair.sampler_slot >= SG_MAX_SAMPLER_BINDSLOTS) continue;

        const sg_shader_texture_view& texture = desc.views[pair.view_slot].texture;
        const char* texture_type = texture_type_to_slang(texture.image_type);
        const char* adapter_type = combined_sampler_type(texture.image_type);
        if (!texture_type || !adapter_type) {
            core_log.error("Unsupported Vulkan image type for shader texture '%s'", pair.glsl_name);
            continue;
        }

        emit_sampler_adapter(declarations, texture.image_type, emitted_adapter_2d, emitted_adapter_cube,
                             emitted_adapter_array, emitted_adapter_3d);

        if (!emitted_views[pair.view_slot]) {
            declarations += "layout(set = 1, binding = " + std::to_string(pair.view_slot) + ") ";
            declarations += texture_type;
            declarations += " _lwe_view" + std::to_string(pair.view_slot) + ";\n";
            emitted_views[pair.view_slot] = true;
        }

        if (!emitted_samplers[pair.sampler_slot]) {
            const int sampler_binding = SG_MAX_VIEW_BINDSLOTS + pair.sampler_slot;
            declarations += "layout(set = 1, binding = " + std::to_string(sampler_binding) +
                            ") SamplerState _lwe_sampler" + std::to_string(pair.sampler_slot) + ";\n";
            emitted_samplers[pair.sampler_slot] = true;
        }

        declarations += "#define ";
        declarations += pair.glsl_name;
        declarations += " ";
        declarations += adapter_type;
        declarations += "(_lwe_view" + std::to_string(pair.view_slot) + ", _lwe_sampler" +
                        std::to_string(pair.sampler_slot) + ")\n";
    }

    zero_leftover_uniforms(source, declarations);

    return "#version 450\n" + declarations + source;
}
}  // namespace shader_backend_internal
