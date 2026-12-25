#include "spirv_varyings.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <map>
#include <unordered_map>

namespace {
constexpr uint32_t kSpirvMagic = 0x07230203;
constexpr size_t kHeaderWords = 5;
constexpr uint32_t kWordCountShift = 16;
constexpr uint32_t kOpcodeMask = 0xFFFF;

constexpr uint32_t kOpConstant = 43;
constexpr uint32_t kOpTypeArray = 28;
constexpr uint32_t kOpTypeMatrix = 24;
constexpr uint32_t kOpTypePointer = 32;
constexpr uint32_t kOpVariable = 59;
constexpr uint32_t kOpDecorate = 71;

constexpr uint32_t kDecorationLocation = 30;
constexpr uint32_t kStorageInput = 1;
constexpr uint32_t kStorageOutput = 3;

// Operand positions, counted from the opcode word.
constexpr size_t kTypeResult = 1;
constexpr size_t kPointerTarget = 3;
constexpr size_t kMatrixColumnCount = 3;
constexpr size_t kArrayElement = 2;
constexpr size_t kArrayLength = 3;
constexpr size_t kConstantResult = 2;
constexpr size_t kConstantValue = 3;
constexpr size_t kVariableResultType = 1;
constexpr size_t kVariableResult = 2;
constexpr size_t kVariableStorage = 3;
constexpr size_t kDecorateTarget = 1;
constexpr size_t kDecorateKind = 2;
constexpr size_t kDecorateLiteral = 3;

constexpr uint32_t kSingleSlot = 1;
constexpr uint64_t kMaxLocation = std::numeric_limits<uint32_t>::max();

struct Instruction {
    size_t offset = 0;
    uint32_t opcode = 0;
    size_t wordCount = 0;
};

struct TypeTable {
    std::unordered_map<uint32_t, uint32_t> constants;
    std::unordered_map<uint32_t, uint32_t> pointees;
    std::unordered_map<uint32_t, uint32_t> slots;
};

struct LocationUse {
    uint32_t location = 0;
    uint32_t slots = 0;
    size_t wordIndex = 0;
};

struct Range {
    uint64_t oldStart = 0;
    uint64_t newStart = 0;
    uint64_t slots = 0;
};

uint32_t operand(const std::vector<uint32_t>& words, const Instruction& ins, size_t index) {
    return words[ins.offset + index];
}

bool hasOperand(const Instruction& ins, size_t index) {
    return ins.wordCount > index;
}

bool readInstructions(const std::vector<uint32_t>& words, std::vector<Instruction>& out) {
    if (words.size() < kHeaderWords || words[0] != kSpirvMagic) return false;
    size_t offset = kHeaderWords;
    while (offset < words.size()) {
        const uint32_t first = words[offset];
        const size_t wordCount = first >> kWordCountShift;
        if (wordCount == 0 || wordCount > words.size() - offset) return false;
        out.push_back({offset, first & kOpcodeMask, wordCount});
        offset += wordCount;
    }
    return true;
}

uint32_t slotsOf(const TypeTable& types, uint32_t typeId) {
    const auto found = types.slots.find(typeId);
    return found == types.slots.end() ? kSingleSlot : found->second;
}

bool recordConstant(const std::vector<uint32_t>& words, const Instruction& ins, TypeTable& types) {
    if (!hasOperand(ins, kConstantValue)) return false;
    types.constants[operand(words, ins, kConstantResult)] = operand(words, ins, kConstantValue);
    return true;
}

bool recordPointer(const std::vector<uint32_t>& words, const Instruction& ins, TypeTable& types) {
    if (!hasOperand(ins, kPointerTarget)) return false;
    types.pointees[operand(words, ins, kTypeResult)] = operand(words, ins, kPointerTarget);
    return true;
}

bool recordMatrix(const std::vector<uint32_t>& words, const Instruction& ins, TypeTable& types) {
    if (!hasOperand(ins, kMatrixColumnCount)) return false;
    types.slots[operand(words, ins, kTypeResult)] = operand(words, ins, kMatrixColumnCount);
    return true;
}

bool recordArray(const std::vector<uint32_t>& words, const Instruction& ins, TypeTable& types) {
    if (!hasOperand(ins, kArrayLength)) return false;
    const auto length = types.constants.find(operand(words, ins, kArrayLength));
    if (length == types.constants.end()) return false;
    const uint64_t slots = static_cast<uint64_t>(length->second) * slotsOf(types, operand(words, ins, kArrayElement));
    if (slots > kMaxLocation) return false;
    types.slots[operand(words, ins, kTypeResult)] = static_cast<uint32_t>(slots);
    return true;
}

bool recordDeclaration(const std::vector<uint32_t>& words, const Instruction& ins, TypeTable& types) {
    switch (ins.opcode) {
        case kOpConstant:
            return recordConstant(words, ins, types);
        case kOpTypePointer:
            return recordPointer(words, ins, types);
        case kOpTypeMatrix:
            return recordMatrix(words, ins, types);
        case kOpTypeArray:
            return recordArray(words, ins, types);
        default:
            return true;
    }
}

bool recordTypes(const std::vector<uint32_t>& words, const std::vector<Instruction>& instructions, TypeTable& types) {
    for (const Instruction& ins : instructions) {
        if (!recordDeclaration(words, ins, types)) return false;
    }
    return true;
}

bool recordVariable(const std::vector<uint32_t>& words, const Instruction& ins, uint32_t storage,
                    const TypeTable& types, std::unordered_map<uint32_t, uint32_t>& slotsById) {
    if (!hasOperand(ins, kVariableStorage)) return false;
    if (operand(words, ins, kVariableStorage) != storage) return true;
    const auto pointer = types.pointees.find(operand(words, ins, kVariableResultType));
    if (pointer == types.pointees.end()) return false;
    slotsById[operand(words, ins, kVariableResult)] = slotsOf(types, pointer->second);
    return true;
}

bool collectVaryingSlots(const std::vector<uint32_t>& words, const std::vector<Instruction>& instructions,
                         const TypeTable& types, uint32_t storage, std::unordered_map<uint32_t, uint32_t>& slotsById) {
    for (const Instruction& ins : instructions) {
        if (ins.opcode == kOpVariable && !recordVariable(words, ins, storage, types, slotsById)) return false;
    }
    return true;
}

bool recordLocationUse(const std::vector<uint32_t>& words, const Instruction& ins,
                       const std::unordered_map<uint32_t, uint32_t>& slotsById, std::vector<LocationUse>& uses) {
    if (!hasOperand(ins, kDecorateKind)) return false;
    if (operand(words, ins, kDecorateKind) != kDecorationLocation) return true;
    if (!hasOperand(ins, kDecorateLiteral)) return false;
    const auto varying = slotsById.find(operand(words, ins, kDecorateTarget));
    if (varying == slotsById.end()) return true;
    uses.push_back({operand(words, ins, kDecorateLiteral), varying->second, ins.offset + kDecorateLiteral});
    return true;
}

bool collectLocationUses(const std::vector<uint32_t>& words, const std::vector<Instruction>& instructions,
                         const std::unordered_map<uint32_t, uint32_t>& slotsById, std::vector<LocationUse>& uses) {
    for (const Instruction& ins : instructions) {
        if (ins.opcode == kOpDecorate && !recordLocationUse(words, ins, slotsById, uses)) return false;
    }
    return true;
}

bool collectStageUses(const std::vector<uint32_t>& words, uint32_t storage, std::vector<LocationUse>& uses) {
    std::vector<Instruction> instructions;
    TypeTable types;
    std::unordered_map<uint32_t, uint32_t> varyingSlots;
    return readInstructions(words, instructions) && recordTypes(words, instructions, types) &&
           collectVaryingSlots(words, instructions, types, storage, varyingSlots) &&
           collectLocationUses(words, instructions, varyingSlots, uses);
}

void mergeSlots(const std::vector<LocationUse>& uses, std::map<uint32_t, uint32_t>& slotsByLocation) {
    for (const LocationUse& use : uses) {
        uint32_t& slots = slotsByLocation[use.location];
        slots = std::max(slots, use.slots);
    }
}

void extendRange(Range& range, uint32_t oldLocation, uint32_t slots) {
    const uint64_t oldEnd = static_cast<uint64_t>(oldLocation) + slots;
    range.slots = std::max(range.oldStart + range.slots, oldEnd) - range.oldStart;
}

bool assignNewLocations(const std::map<uint32_t, uint32_t>& slotsByLocation, std::map<uint32_t, uint32_t>& newByOld) {
    Range range;
    uint64_t nextFree = 0;
    for (const auto& [oldLocation, slots] : slotsByLocation) {
        if (oldLocation < range.oldStart + range.slots) {
            extendRange(range, oldLocation, slots);
        } else {
            range = {oldLocation, nextFree, slots};
        }
        const uint64_t newLocation = range.newStart + (oldLocation - range.oldStart);
        if (newLocation > kMaxLocation) return false;
        newByOld[oldLocation] = static_cast<uint32_t>(newLocation);
        nextFree = range.newStart + range.slots;
    }
    return true;
}

void rewriteLocations(std::vector<uint32_t>& words, const std::vector<LocationUse>& uses,
                      const std::map<uint32_t, uint32_t>& newByOld) {
    for (const LocationUse& use : uses) {
        words[use.wordIndex] = newByOld.at(use.location);
    }
}
}  // namespace

bool packVaryingLocations(std::vector<uint32_t>& vertex, std::vector<uint32_t>& fragment) {
    std::vector<LocationUse> vertexUses;
    std::vector<LocationUse> fragmentUses;
    if (!collectStageUses(vertex, kStorageOutput, vertexUses)) return false;
    if (!collectStageUses(fragment, kStorageInput, fragmentUses)) return false;

    std::map<uint32_t, uint32_t> slotsByLocation;
    mergeSlots(vertexUses, slotsByLocation);
    mergeSlots(fragmentUses, slotsByLocation);

    std::map<uint32_t, uint32_t> newByOld;
    if (!assignNewLocations(slotsByLocation, newByOld)) return false;

    rewriteLocations(vertex, vertexUses, newByOld);
    rewriteLocations(fragment, fragmentUses, newByOld);
    return true;
}
