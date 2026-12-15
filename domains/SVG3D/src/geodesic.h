#pragma once

#include <DirectXMath.h>
#include <vector>
#include "optical_processor.h"

using namespace DirectX;

// Generate icosahedral geodesic sphere
void generateIcosphere(std::vector<OpticalNode>& nodes, int subdivisions);
