#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "shared/graphics/shader/shader_uniform_layout.h"
#include "test_util.h"

// The layout test creates no GPU resources; the RAII wrappers only reference these on destruction.
void sg_destroy_pipeline(sg_pipeline) {}
void sg_destroy_shader(sg_shader) {}
namespace pipeline_variants {
void forget(uint32_t) {}
}  // namespace pipeline_variants

namespace {
constexpr int kUniformCount = 60;

std::string uniformName(int index) {
    return "g_Float" + std::to_string(index);
}

bool listsName(const std::vector<std::string>& names, const std::string& name) {
    return std::find(names.begin(), names.end(), name) != names.end();
}

// More uniforms than one block's member cap must all bind, packed into one vec4 array.
void testManyUniformsShareOneBlock() {
    std::map<std::string, std::vector<float>> uniforms;
    std::string fragment;
    for (int i = 0; i < kUniformCount; ++i) {
        uniforms[uniformName(i)] = {(float)i};
        fragment += "uniform float " + uniformName(i) + ";\n";
    }
    fragment += "void main() {}\n";
    std::string vertex = "void main() {}\n";

    sg_shader_desc desc = {};
    CompiledShader result;
    int next_slot = 0;
    std::string names[SG_MAX_UNIFORMBLOCK_BINDSLOTS][SG_MAX_UNIFORMBLOCK_MEMBERS];
    configureCustomUniformBlocks(uniforms, vertex, fragment, desc, result, next_slot, names);

    CHECK(next_slot == 1);
    CHECK(result.custom_uniform_blocks.size() == 1);
    if (result.custom_uniform_blocks.size() == 1) {
        const CompiledUniformBlock& block = result.custom_uniform_blocks[0];
        CHECK(block.slot == 0);
        CHECK(block.uniform_names.size() == (size_t)kUniformCount);
        for (int i = 0; i < kUniformCount; ++i) {
            CHECK(listsName(block.uniform_names, uniformName(i)));
        }
    }
    CHECK(desc.uniform_blocks[0].stage == SG_SHADERSTAGE_FRAGMENT);
    CHECK(desc.uniform_blocks[0].size == (size_t)kUniformCount * 16);
    CHECK(fragment.find("_lwe_custom_0[59]") != std::string::npos);
}
}  // namespace

int main() {
    testManyUniformsShareOneBlock();
    return test::finish("uniform layout tests");
}
