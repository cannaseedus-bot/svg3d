#pragma once

#include "optical_processor.h"

// Compute SH basis functions
float evaluateSHBasis(int index, float theta, float phi);

// Normalize phase vector
void normalizeSHPhase(XMVECTOR& phase);
