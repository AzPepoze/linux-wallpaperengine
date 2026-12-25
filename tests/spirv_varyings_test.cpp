#include "shared/graphics/shader/spirv_varyings.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "test_util.h"

namespace {
constexpr uint32_t kSpirvMagic = 0x07230203;
constexpr uint32_t kSpirvVersion = 0x00010000;
constexpr uint32_t kBound = 2000;
constexpr size_t kHeaderWords = 5;
constexpr uint32_t kWordCountShift = 16;
constexpr uint32_t kOpcodeMask = 0xFFFF;
constexpr size_t kDecorationKindWord = 2;
constexpr size_t kDecorationValueWord = 3;

constexpr uint32_t kOpTypeInt = 21;
constexpr uint32_t kOpTypeFloat = 22;
constexpr uint32_t kOpConstant = 43;
constexpr uint32_t kOpTypeMatrix = 24;
constexpr uint32_t kOpTypeArray = 28;
constexpr uint32_t kOpTypePointer = 32;
constexpr uint32_t kOpVariable = 59;
constexpr uint32_t kOpDecorate = 71;
constexpr uint32_t kDecorationLocation = 30;
constexpr uint32_t kStorageInput = 1;
constexpr uint32_t kStorageOutput = 3;

constexpr uint32_t kFloatType = 1;
constexpr uint32_t kIntType = 2;
constexpr uint32_t kLengthConstant = 3;
constexpr uint32_t kMatrixType = 4;
constexpr uint32_t kArrayType = 5;
constexpr uint32_t kBitWidth = 32;
constexpr uint32_t kMatrixColumns = 4;
constexpr uint32_t kArrayLength = 3;
constexpr uint32_t kPointerBase = 100;
constexpr uint32_t kVariableBase = 200;

class ModuleBuilder {
   public:
    ModuleBuilder() : words_{kSpirvMagic, kSpirvVersion, 0, kBound, 0} {}

    void add(uint32_t opcode, std::initializer_list<uint32_t> operands) {
        words_.push_back((static_cast<uint32_t>(operands.size() + 1) << kWordCountShift) | opcode);
        words_.insert(words_.end(), operands.begin(), operands.end());
    }

    const std::vector<uint32_t>& words() const {
        return words_;
    }

   private:
    std::vector<uint32_t> words_;
};

struct Varying {
    uint32_t location;
    uint32_t pointee;
    uint32_t storage;
};

Varying input(uint32_t location, uint32_t pointee) {
    return {location, pointee, kStorageInput};
}

Varying output(uint32_t location, uint32_t pointee) {
    return {location, pointee, kStorageOutput};
}

void declareTypes(ModuleBuilder& module) {
    module.add(kOpTypeFloat, {kFloatType, kBitWidth});
    module.add(kOpTypeInt, {kIntType, kBitWidth, 0});
    module.add(kOpConstant, {kIntType, kLengthConstant, kArrayLength});
    module.add(kOpTypeMatrix, {kMatrixType, kFloatType, kMatrixColumns});
    module.add(kOpTypeArray, {kArrayType, kFloatType, kLengthConstant});
}

std::vector<uint32_t> stageModule(const std::vector<Varying>& varyings) {
    ModuleBuilder module;
    declareTypes(module);
    for (size_t index = 0; index < varyings.size(); ++index) {
        const Varying& varying = varyings[index];
        const uint32_t pointer = kPointerBase + static_cast<uint32_t>(index);
        const uint32_t variable = kVariableBase + static_cast<uint32_t>(index);
        module.add(kOpTypePointer, {pointer, varying.storage, varying.pointee});
        module.add(kOpVariable, {pointer, variable, varying.storage});
        module.add(kOpDecorate, {variable, kDecorationLocation, varying.location});
    }
    return module.words();
}

// Literal of every Location decoration, in module order.
std::vector<uint32_t> decoratedLocations(const std::vector<uint32_t>& words) {
    std::vector<uint32_t> locations;
    size_t offset = kHeaderWords;
    while (offset < words.size()) {
        const uint32_t opcode = words[offset] & kOpcodeMask;
        const size_t wordCount = words[offset] >> kWordCountShift;
        if (opcode == kOpDecorate && words[offset + kDecorationKindWord] == kDecorationLocation) {
            locations.push_back(words[offset + kDecorationValueWord]);
        }
        offset += wordCount;
    }
    return locations;
}

void testSharedLocationsPackToZeroUp() {
    std::vector<uint32_t> vertex =
        stageModule({output(65, kFloatType), output(66, kFloatType), output(72, kFloatType)});
    std::vector<uint32_t> fragment = stageModule({input(65, kFloatType), input(66, kFloatType), input(72, kFloatType)});
    const std::vector<uint32_t> packed{0, 1, 2};
    CHECK(packVaryingLocations(vertex, fragment));
    CHECK(decoratedLocations(vertex) == packed);
    CHECK(decoratedLocations(fragment) == packed);
}

void testMatrixAndVectorSlots() {
    std::vector<uint32_t> vertex = stageModule({output(10, kMatrixType), output(40, kFloatType)});
    std::vector<uint32_t> fragment = stageModule({input(10, kMatrixType), input(40, kFloatType)});
    const std::vector<uint32_t> packed{0, 4};
    CHECK(packVaryingLocations(vertex, fragment));
    CHECK(decoratedLocations(vertex) == packed);
    CHECK(decoratedLocations(fragment) == packed);
}

void testArrayAndVectorSlots() {
    std::vector<uint32_t> vertex = stageModule({output(5, kArrayType), output(20, kFloatType)});
    std::vector<uint32_t> fragment = stageModule({input(5, kArrayType), input(20, kFloatType)});
    const std::vector<uint32_t> packed{0, 3};
    CHECK(packVaryingLocations(vertex, fragment));
    CHECK(decoratedLocations(vertex) == packed);
    CHECK(decoratedLocations(fragment) == packed);
}

void testVertexOnlyVaryingGetsOwnNumber() {
    std::vector<uint32_t> vertex =
        stageModule({output(20, kFloatType), output(30, kFloatType), output(65, kFloatType)});
    std::vector<uint32_t> fragment = stageModule({input(20, kFloatType), input(65, kFloatType)});
    const std::vector<uint32_t> vertexPacked{0, 1, 2};
    const std::vector<uint32_t> fragmentPacked{0, 2};
    CHECK(packVaryingLocations(vertex, fragment));
    CHECK(decoratedLocations(vertex) == vertexPacked);
    CHECK(decoratedLocations(fragment) == fragmentPacked);
}

void testNonVaryingLocationsStayPut() {
    std::vector<uint32_t> vertex = stageModule({input(7, kFloatType), output(65, kFloatType)});
    std::vector<uint32_t> fragment = stageModule({output(7, kFloatType), input(65, kFloatType)});
    const std::vector<uint32_t> packed{7, 0};
    CHECK(packVaryingLocations(vertex, fragment));
    CHECK(decoratedLocations(vertex) == packed);
    CHECK(decoratedLocations(fragment) == packed);
}

void testInvalidModulesChangeNothing() {
    const std::vector<uint32_t> vertex = stageModule({output(65, kFloatType)});
    const std::vector<uint32_t> fragment = stageModule({input(65, kFloatType)});

    std::vector<uint32_t> truncated = vertex;
    truncated.pop_back();
    std::vector<uint32_t> vertexOut = truncated;
    std::vector<uint32_t> fragmentOut = fragment;
    CHECK(!packVaryingLocations(vertexOut, fragmentOut));
    CHECK(vertexOut == truncated && fragmentOut == fragment);

    std::vector<uint32_t> wrongMagic = fragment;
    wrongMagic[0] = 0;
    vertexOut = vertex;
    fragmentOut = wrongMagic;
    CHECK(!packVaryingLocations(vertexOut, fragmentOut));
    CHECK(vertexOut == vertex && fragmentOut == wrongMagic);
}
}  // namespace

int main() {
    testSharedLocationsPackToZeroUp();
    testMatrixAndVectorSlots();
    testArrayAndVectorSlots();
    testVertexOnlyVaryingGetsOwnNumber();
    testNonVaryingLocationsStayPut();
    testInvalidModulesChangeNothing();
    return test::finish("spirv_varyings_tests");
}
