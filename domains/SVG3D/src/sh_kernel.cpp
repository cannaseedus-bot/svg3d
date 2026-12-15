#include "sh_kernel.h"
#include <cmath>

float evaluateSHBasis(int index, float theta, float phi)
{
    float cosTheta = cosf(theta);
    float sinTheta = sinf(theta);

    switch (index)
    {
        case 0:  // Y00
            return 0.282095f;
        case 1:  // Y10
            return 0.488603f * cosTheta;
        case 2:  // Y11
            return 0.488603f * sinTheta * cosf(phi);
        case 3:  // Y1-1
            return 0.488603f * sinTheta * sinf(phi);
        case 4:  // Y20
            return 1.092548f * (cosTheta * cosTheta - 0.333333f);
        case 5:  // Y21
            return 2.185095f * sinTheta * cosTheta * cosf(phi);
        case 6:  // Y2-1
            return 2.185095f * sinTheta * cosTheta * sinf(phi);
        case 7:  // Y22
            return 1.092548f * sinTheta * sinTheta * cosf(2 * phi);
        case 8:  // Y2-2
            return 1.092548f * sinTheta * sinTheta * sinf(2 * phi);
        default:
            return 0.0f;
    }
}

void normalizeSHPhase(XMVECTOR& phase)
{
    phase = XMVector2Normalize(phase);
}
