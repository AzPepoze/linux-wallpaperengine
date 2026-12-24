#include <string>

#include "shared/graphics/shader/shader_backend_internal.h"
#include "shared/graphics/shader/shader_preparation_key.h"
#include "test_util.h"

using namespace shader_backend_internal;

namespace {
bool contains(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

// Declaration order differs from the pipeline layout (a_Color last), as the native rope shader is written.
void testVertexInputsFollowPipelineLayout() {
    sg_shader_desc desc = {};
    desc.attrs[0].glsl_name = "a_PositionVec4";
    desc.attrs[1].glsl_name = "a_TexCoordVec4";
    desc.attrs[2].glsl_name = "a_Color";
    desc.attrs[3].glsl_name = "a_TexCoordVec4C1";

    const std::string source =
        "#version 450\n"
        "in vec4 a_PositionVec4;\n"
        "in vec4 a_TexCoordVec4;\n"
        "in vec4 a_TexCoordVec4C1;\n"
        "in vec4 a_Color;\n"
        "out vec4 v_Color;\n"
        "void main() { v_Color = a_Color; }\n";

    const std::string vertex = make_vulkan_source(desc, source, SG_SHADERSTAGE_VERTEX);
    CHECK(contains(vertex, "layout(location = 0) in vec4 a_PositionVec4;"));
    CHECK(contains(vertex, "layout(location = 1) in vec4 a_TexCoordVec4;"));
    CHECK(contains(vertex, "layout(location = 2) in vec4 a_Color;"));
    CHECK(contains(vertex, "layout(location = 3) in vec4 a_TexCoordVec4C1;"));
    // Varyings are not vertex inputs.
    CHECK(!contains(vertex, "layout(location = 0) out"));

    const std::string fragment = make_vulkan_source(desc, "in vec4 a_Color;\n", SG_SHADERSTAGE_FRAGMENT);
    CHECK(!contains(fragment, "layout(location"));
}
}  // namespace

// Uniforms no descriptor block binds (scene lights) must not reach Slang as global
// parameters on colliding bindings; they are pinned to zero, bound ones stay untouched.
void testLeftoverUniformsAreZeroed() {
    sg_shader_desc desc = {};
    desc.uniform_blocks[0].stage = SG_SHADERSTAGE_VERTEX;
    desc.uniform_blocks[0].size = sizeof(float) * 16;
    desc.uniform_blocks[0].glsl_uniforms[0].glsl_name = "g_ModelMatrix";
    desc.uniform_blocks[0].glsl_uniforms[0].type = SG_UNIFORMTYPE_MAT4;

    const std::string source =
        "uniform mat4 g_ModelMatrix;\n"
        "uniform vec3 g_LightsPosition[4];\n"
        "uniform float g_Unsupplied;\n"
        "uniform sampler2D g_Texture9;\n"
        "out vec4 v_Color;\n"
        "void main() { v_Color = g_ModelMatrix * vec4(g_LightsPosition[1], 1.0) + vec4(g_Unsupplied); }\n";

    const std::string vertex = make_vulkan_source(desc, source, SG_SHADERSTAGE_VERTEX);
    CHECK(contains(vertex, "layout(std140, set = 0, binding = 0) uniform LweUniformBlock0"));
    CHECK(contains(vertex, "mat4 g_ModelMatrix;"));
    CHECK(!contains(vertex, "#define g_ModelMatrix"));
    CHECK(contains(vertex,
                   "const vec3 _lwe_zero_g_LightsPosition[4] = vec3[4](vec3(0.0), vec3(0.0), vec3(0.0), "
                   "vec3(0.0));"));
    CHECK(contains(vertex, "#define g_LightsPosition _lwe_zero_g_LightsPosition"));
    CHECK(contains(vertex, "#define g_Unsupplied (0.0)"));
    CHECK(!contains(vertex, "uniform vec3 g_LightsPosition"));
    CHECK(!contains(vertex, "uniform float g_Unsupplied"));
    CHECK(contains(vertex, "uniform sampler2D g_Texture9;"));
}

// Scene point lights are descriptor members now: the authored declarations are stripped and
// re-emitted inside the builtin blocks, never pinned to the zero macros leftover uniforms get.
void testLightsAreBoundMembers() {
    sg_shader_desc desc = {};
    desc.uniform_blocks[1].stage = SG_SHADERSTAGE_VERTEX;
    desc.uniform_blocks[1].size = sizeof(float) * 32;
    desc.uniform_blocks[1].glsl_uniforms[0].glsl_name = "g_LightsPosition";
    desc.uniform_blocks[1].glsl_uniforms[0].type = SG_UNIFORMTYPE_FLOAT3;
    desc.uniform_blocks[1].glsl_uniforms[0].array_count = 4;
    desc.uniform_blocks[2].stage = SG_SHADERSTAGE_FRAGMENT;
    desc.uniform_blocks[2].size = sizeof(float) * 36;
    desc.uniform_blocks[2].glsl_uniforms[0].glsl_name = "g_LightsColorRadius";
    desc.uniform_blocks[2].glsl_uniforms[0].type = SG_UNIFORMTYPE_FLOAT4;
    desc.uniform_blocks[2].glsl_uniforms[0].array_count = 4;

    const std::string vertex = make_vulkan_source(
        desc, "uniform vec3 g_LightsPosition[4];\nout vec3 v_Dir;\nvoid main() { v_Dir = g_LightsPosition[1]; }\n",
        SG_SHADERSTAGE_VERTEX);
    CHECK(contains(vertex, "layout(std140, set = 0, binding = 1) uniform LweUniformBlock1"));
    CHECK(contains(vertex, "vec3 g_LightsPosition[4];"));
    CHECK(!contains(vertex, "_lwe_zero_g_LightsPosition"));
    CHECK(!contains(vertex, "#define g_LightsPosition"));
    CHECK(contains(vertex, "v_Dir = g_LightsPosition[1];"));

    const std::string fragment = make_vulkan_source(
        desc,
        "uniform vec4 g_LightsColorRadius[4];\nout vec4 v_Color;\nvoid main() { v_Color = "
        "g_LightsColorRadius[2]; }\n",
        SG_SHADERSTAGE_FRAGMENT);
    CHECK(contains(fragment, "layout(std140, set = 0, binding = 2) uniform LweUniformBlock2"));
    CHECK(contains(fragment, "vec4 g_LightsColorRadius[4];"));
    CHECK(!contains(fragment, "_lwe_zero_g_LightsColorRadius"));
    CHECK(!contains(fragment, "#define g_LightsColorRadius"));
    CHECK(contains(fragment, "v_Color = g_LightsColorRadius[2];"));
}

// `#require LightingV1` is WE-internal and not shipped as a header: the fragment
// injection must define PerformLighting_V1 over the bound scene-light uniforms,
// fed by vertex-stage deltas anchored on the v_WorldPos assignment. Shaders
// without the directive pass through untouched.
void testLightingV1Injection() {
    std::string vertex =
        "out vec3 v_WorldPos;\n"
        "void main() { vec4 worldPos = vec4(0.0); v_WorldPos = worldPos.xyz; }\n";
    std::string fragment =
        "#require LightingV1\n"
        "out vec4 frag_color;\n"
        "void main() { frag_color = vec4(PerformLighting_V1(v_WorldPos, vec3(1.0), vec3(0.0, 1.0, 0.0),\n"
        "    vec3(0.0, 0.0, 1.0), vec3(1.0), vec3(0.04), 0.7, 0.0), 1.0); }\n";
    const std::string plain_vertex = "out vec3 v_WorldPos;\nvoid main() { v_WorldPos = vec3(0.0); }\n";
    const std::string plain_fragment = "out vec4 frag_color;\nvoid main() { frag_color = vec4(1.0); }\n";
    std::string untouched_vertex = plain_vertex;
    std::string untouched_fragment = plain_fragment;

    apply_lighting_v1(untouched_vertex, untouched_fragment);
    CHECK(untouched_vertex == plain_vertex);
    CHECK(untouched_fragment == plain_fragment);

    apply_lighting_v1(vertex, fragment);
    CHECK(!contains(fragment, "#require"));
    CHECK(contains(fragment, "in vec3 v_LweLightDelta0;"));
    CHECK(contains(fragment, "vec3 PerformLighting_V1(vec3 worldPos, vec3 albedo, vec3 normal, vec3 viewDir,"));
    CHECK(contains(fragment, "ComputePBRLightShadow(normal, v_LweLightDelta0,"));
    CHECK(contains(fragment, "g_LightsColorRadius[3].w, 2.0,"));
    CHECK(contains(vertex, "out vec3 v_LweLightDelta3;"));
    CHECK(contains(vertex, "v_LweLightDelta0 = g_LightsPosition[0] - (worldPos.xyz);"));
    CHECK(contains(vertex, "v_LweLightDelta3 = g_LightsPosition[3] - (worldPos.xyz);"));

    // The vec3 anchor form (particle vertex shaders) injects the same way.
    std::string particle_vertex = "out vec3 v_WorldPos;\nvoid main() { vec3 worldPos = vec3(0.0); v_WorldPos = worldPos; }\n";
    std::string particle_fragment = "#require LightingV1\n";
    apply_lighting_v1(particle_vertex, particle_fragment);
    CHECK(contains(particle_vertex, "v_LweLightDelta1 = g_LightsPosition[1] - (worldPos);"));

    // Through make_vulkan_source the injected light uniforms stay descriptor
    // members: no leftover-zero macro may claim g_LightsColorRadius.
    sg_shader_desc desc = {};
    desc.uniform_blocks[2].stage = SG_SHADERSTAGE_FRAGMENT;
    desc.uniform_blocks[2].size = sizeof(float) * 36;
    desc.uniform_blocks[2].glsl_uniforms[0].glsl_name = "g_LightsColorRadius";
    desc.uniform_blocks[2].glsl_uniforms[0].type = SG_UNIFORMTYPE_FLOAT4;
    desc.uniform_blocks[2].glsl_uniforms[0].array_count = 4;
    const std::string vulkan_fragment = make_vulkan_source(desc, fragment, SG_SHADERSTAGE_FRAGMENT);
    CHECK(contains(vulkan_fragment, "vec4 g_LightsColorRadius[4];"));
    CHECK(!contains(vulkan_fragment, "_lwe_zero_g_LightsColorRadius"));
    CHECK(!contains(vulkan_fragment, "#require"));
}

// WE declares g_Screen as a vec3 whose z is the aspect, but the bound builtin
// declares the vec2 (width, height) pair the CPU writes; the .z accesses in the
// reflection code must be derived from that pair, not reach a vec2 member.
void testScreenAspectRewrite() {
    sg_shader_desc desc = {};
    desc.uniform_blocks[2].stage = SG_SHADERSTAGE_FRAGMENT;
    desc.uniform_blocks[2].size = sizeof(float) * 4;
    desc.uniform_blocks[2].glsl_uniforms[0].glsl_name = "g_Screen";
    desc.uniform_blocks[2].glsl_uniforms[0].type = SG_UNIFORMTYPE_FLOAT2;

    const std::string source =
        "uniform vec3 g_Screen;\n"
        "out vec4 frag_color;\n"
        "void main() { vec2 a = vec2(0.15, 0.15 * g_Screen.z); vec2 b = vec2(0.20 / g_Screen.z, 0.20); "
        "vec2 q = g_Screen.zw; frag_color = vec4(a + b + q, 1.0); }\n";
    const std::string fragment = make_vulkan_source(desc, source, SG_SHADERSTAGE_FRAGMENT);
    CHECK(contains(fragment, "(g_Screen.x / g_Screen.y)"));
    CHECK(!contains(fragment, "g_Screen.z)"));
    CHECK(!contains(fragment, "g_Screen.z,"));
    CHECK(contains(fragment, "g_Screen.zw"));
    CHECK(contains(fragment, "vec2 g_Screen;"));
    CHECK(!contains(fragment, "uniform vec3 g_Screen"));
}

// The fragment reflection code uses g_ViewProjectionMatrix, which is bound only
// in the vertex-stage object block; it must arrive as a varying assigned in the
// vertex main, with no fragment uniform declaration or zero macro left behind.
void testViewProjectionVarying() {
    std::string vertex =
        "uniform mat4 g_ViewProjectionMatrix;\n"
        "out vec3 v_WorldPos;\n"
        "void main() { v_WorldPos = vec3(g_ViewProjectionMatrix[0][0]); }\n";
    std::string fragment =
        "uniform mat4 g_ViewProjectionMatrix;\n"
        "in vec3 v_WorldPos;\n"
        "out vec4 frag_color;\n"
        "void main() { vec3 n = normalize(mul(vec3(0.0, 1.0, 0.0), CAST3X3(g_ViewProjectionMatrix))); "
        "frag_color = vec4(n + v_WorldPos, 1.0); }\n";
    CHECK(apply_view_projection_varying(vertex, fragment));
    CHECK(contains(fragment, "in mat4 v_LweViewProjectionMatrix;"));
    CHECK(contains(fragment, "CAST3X3(v_LweViewProjectionMatrix)"));
    CHECK(!contains(fragment, "g_ViewProjectionMatrix"));
    CHECK(contains(vertex, "out mat4 v_LweViewProjectionMatrix;"));
    CHECK(contains(vertex, "v_LweViewProjectionMatrix = g_ViewProjectionMatrix;"));
    CHECK(vertex.find("v_LweViewProjectionMatrix = g_ViewProjectionMatrix;") <
          vertex.find("v_WorldPos = vec3(g_ViewProjectionMatrix"));

    // A declaration alone is not a use, and a vertex stage that cannot supply
    // the matrix leaves both sources untouched.
    std::string plain_vertex = "void main() { }\n";
    std::string plain_fragment = "uniform mat4 g_ViewProjectionMatrix;\nvoid main() { }\n";
    std::string plain_vertex_copy = plain_vertex;
    std::string plain_fragment_copy = plain_fragment;
    CHECK(!apply_view_projection_varying(plain_vertex_copy, plain_fragment_copy));
    CHECK(plain_vertex_copy == plain_vertex);
    CHECK(plain_fragment_copy == plain_fragment);
    std::string unsupplied_vertex = "void main() { }\n";
    std::string unsupplied_fragment =
        "uniform mat4 g_ViewProjectionMatrix;\n"
        "void main() { vec3 n = CAST3X3(g_ViewProjectionMatrix) * vec3(1.0); }\n";
    const std::string unsupplied_fragment_copy = unsupplied_fragment;
    CHECK(!apply_view_projection_varying(unsupplied_vertex, unsupplied_fragment));
    CHECK(unsupplied_fragment == unsupplied_fragment_copy);

    // Through make_vulkan_source the matrix stays a vertex object-block member:
    // emitted for the vertex stage, absent (and never zero-pinned) in fragment.
    sg_shader_desc desc = {};
    desc.uniform_blocks[3].stage = SG_SHADERSTAGE_VERTEX;
    desc.uniform_blocks[3].size = sizeof(float) * 48;
    desc.uniform_blocks[3].glsl_uniforms[0].glsl_name = "g_ModelMatrix";
    desc.uniform_blocks[3].glsl_uniforms[0].type = SG_UNIFORMTYPE_MAT4;
    desc.uniform_blocks[3].glsl_uniforms[1].glsl_name = "g_ModelMatrixInverse";
    desc.uniform_blocks[3].glsl_uniforms[1].type = SG_UNIFORMTYPE_MAT4;
    desc.uniform_blocks[3].glsl_uniforms[2].glsl_name = "g_ViewProjectionMatrix";
    desc.uniform_blocks[3].glsl_uniforms[2].type = SG_UNIFORMTYPE_MAT4;

    const std::string vulkan_vertex = make_vulkan_source(desc, vertex, SG_SHADERSTAGE_VERTEX);
    CHECK(contains(vulkan_vertex, "layout(std140, set = 0, binding = 3) uniform LweUniformBlock3"));
    CHECK(contains(vulkan_vertex, "mat4 g_ViewProjectionMatrix;"));
    CHECK(!contains(vulkan_vertex, "#define g_ViewProjectionMatrix"));
    const std::string vulkan_fragment = make_vulkan_source(desc, fragment, SG_SHADERSTAGE_FRAGMENT);
    CHECK(!contains(vulkan_fragment, "LweUniformBlock3"));
    CHECK(!contains(vulkan_fragment, "#define g_ViewProjectionMatrix"));
    CHECK(contains(vulkan_fragment, "in mat4 v_LweViewProjectionMatrix;"));
}

// A mat4 varying consumes four interface locations, so the next varying must
// not be assigned a location inside it.
void testMatrixVaryingLocations() {
    std::string vertex = "out mat4 v_M;\nout vec3 v_C;\nvoid main() { }\n";
    std::string fragment = "in mat4 v_M;\nin vec3 v_C;\nout vec4 frag_color;\nvoid main() { }\n";
    assign_matching_varying_locations(vertex, fragment);
    CHECK(contains(vertex, "layout(location = 0) out mat4 v_M;"));
    CHECK(contains(vertex, "layout(location = 4) out vec3 v_C;"));
    CHECK(contains(fragment, "layout(location = 0) in mat4 v_M;"));
    CHECK(contains(fragment, "layout(location = 4) in vec3 v_C;"));
}

void testPreparationCacheIdentity() {
    sg_shader_desc a = {};
    a.attrs[0].glsl_name = "position";
    a.uniform_blocks[0].stage = SG_SHADERSTAGE_VERTEX;
    a.uniform_blocks[0].size = 16;
    a.uniform_blocks[0].glsl_uniforms[0].glsl_name = "color";
    a.uniform_blocks[0].glsl_uniforms[0].type = SG_UNIFORMTYPE_FLOAT4;
    const auto key = shader_preparation::preparedKey(a, "vertex", "fragment");
    auto b = a;
    std::string own_name = "position";
    b.attrs[0].glsl_name = own_name.c_str();
    b.label = "different diagnostic label";
    CHECK(key == shader_preparation::preparedKey(b, "vertex", "fragment"));
    CHECK(key != shader_preparation::preparedKey(b, "vertex2", "fragment"));
    b.uniform_blocks[0].size = 32;
    CHECK(key != shader_preparation::preparedKey(b, "vertex", "fragment"));
    b = a;
    b.uniform_blocks[0].glsl_uniforms[0].array_count = 2;
    CHECK(key != shader_preparation::preparedKey(b, "vertex", "fragment"));
    b = a;
    b.views[0].texture.stage = SG_SHADERSTAGE_FRAGMENT;
    b.views[0].texture.image_type = SG_IMAGETYPE_2D;
    CHECK(key != shader_preparation::preparedKey(b, "vertex", "fragment"));
    b = a;
    b.texture_sampler_pairs[0].view_slot = 1;
    CHECK(key != shader_preparation::preparedKey(b, "vertex", "fragment"));
}

// A fragment input the source writes is copied to a global, seeded at the top of main.
void testWrittenFragmentInputIsWritable() {
    sg_shader_desc desc = {};
    const std::string source =
        "in vec2 v_TexCoord;\n"
        "out vec4 frag_color;\n"
        "void main() {\n"
        "    v_TexCoord.xz *= 2.0;\n"
        "    frag_color = vec4(v_TexCoord, 0.0, 1.0);\n"
        "}\n";
    const std::string fragment = make_vulkan_source(desc, source, SG_SHADERSTAGE_FRAGMENT);
    CHECK(contains(fragment, "in vec2 _lwe_in_v_TexCoord;"));
    CHECK(contains(fragment, "\nvec2 v_TexCoord;\n"));
    CHECK(contains(fragment, "v_TexCoord = _lwe_in_v_TexCoord;"));
}

// An input passed to an inout parameter counts as written too.
void testInoutArgumentFragmentInputIsWritable() {
    sg_shader_desc desc = {};
    const std::string source =
        "in vec2 v_Uv;\n"
        "out vec4 frag_color;\n"
        "void bump(inout vec2 value) { value += vec2(1.0); }\n"
        "void main() {\n"
        "    bump(v_Uv);\n"
        "    frag_color = vec4(v_Uv, 0.0, 1.0);\n"
        "}\n";
    const std::string fragment = make_vulkan_source(desc, source, SG_SHADERSTAGE_FRAGMENT);
    CHECK(contains(fragment, "in vec2 _lwe_in_v_Uv;"));
    CHECK(contains(fragment, "v_Uv = _lwe_in_v_Uv;"));
}

// A fragment input that is only read keeps its declaration untouched.
void testUnwrittenFragmentInputIsUnchanged() {
    sg_shader_desc desc = {};
    const std::string source =
        "in vec2 v_TexCoord;\n"
        "out vec4 frag_color;\n"
        "void main() { frag_color = vec4(v_TexCoord, 0.0, 1.0); }\n";
    const std::string fragment = make_vulkan_source(desc, source, SG_SHADERSTAGE_FRAGMENT);
    CHECK(contains(fragment, "in vec2 v_TexCoord;"));
    CHECK(!contains(fragment, "_lwe_in_"));
    CHECK(!contains(fragment, "_LWE_WRITABLE_"));
}

int main() {
    testWrittenFragmentInputIsWritable();
    testInoutArgumentFragmentInputIsWritable();
    testUnwrittenFragmentInputIsUnchanged();
    testLeftoverUniformsAreZeroed();
    testLightsAreBoundMembers();
    testLightingV1Injection();
    testScreenAspectRewrite();
    testViewProjectionVarying();
    testMatrixVaryingLocations();
    testPreparationCacheIdentity();
    testVertexInputsFollowPipelineLayout();
    return test::finish("vulkan source tests");
}
