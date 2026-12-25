#pragma once

#include <cstdint>
#include <vector>

// Renumbers the locations shared by a compiled vertex/fragment pair to 0, 1, 2..., keeping their order.
// Returns false and changes nothing when either module is not valid SPIR-V.
bool packVaryingLocations(std::vector<uint32_t>& vertex, std::vector<uint32_t>& fragment);
