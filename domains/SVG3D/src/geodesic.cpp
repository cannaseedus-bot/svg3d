#include "geodesic.h"
#include <map>
#include <algorithm>
#include <array>
#include <cmath>

using namespace DirectX;

static XMFLOAT3 normalize_float3(XMFLOAT3 v)
{
    XMVECTOR vec = XMLoadFloat3(&v);
    vec = XMVector3Normalize(vec);
    XMStoreFloat3(&v, vec);
    return v;
}

struct EdgeKey {
    uint32_t a, b;
    bool operator<(const EdgeKey& o) const {
        if (a != o.a) return a < o.a;
        return b < o.b;
    }
};

static uint32_t midpoint(
    uint32_t a, uint32_t b,
    std::vector<XMFLOAT3>& verts,
    std::map<EdgeKey, uint32_t>& cache)
{
    uint32_t min_ab = (a < b) ? a : b;
    uint32_t max_ab = (a < b) ? b : a;
    EdgeKey key = { min_ab, max_ab };
    if (cache.count(key)) return cache[key];

    XMFLOAT3 v1 = verts[a];
    XMFLOAT3 v2 = verts[b];
    XMFLOAT3 mid = {
        (v1.x + v2.x) * 0.5f,
        (v1.y + v2.y) * 0.5f,
        (v1.z + v2.z) * 0.5f
    };
    mid = normalize_float3(mid);

    uint32_t idx = (uint32_t)verts.size();
    verts.push_back(mid);
    cache[key] = idx;
    return idx;
}

void generateIcosphere(std::vector<OpticalNode>& nodes, int subdivisions)
{
    std::vector<XMFLOAT3> verts;
    std::vector<std::array<uint32_t, 3>> faces;

    const float t = (1.0f + sqrtf(5.0f)) / 2.0f;

    // 12 base vertices (golden icosahedron)
    verts = {
        { -1,  t,  0 }, {  1,  t,  0 }, { -1, -t,  0 }, {  1, -t,  0 },
        {  0, -1,  t }, {  0,  1,  t }, {  0, -1, -t }, {  0,  1, -t },
        {  t,  0, -1 }, {  t,  0,  1 }, { -t,  0, -1 }, { -t,  0,  1 }
    };

    for (auto& v : verts)
        v = normalize_float3(v);

    // 20 triangular faces
    faces = {
        { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 },
        { 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 },
        { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 },
        { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 }
    };

    // Subdivide
    for (int i = 0; i < subdivisions; i++)
    {
        std::map<EdgeKey, uint32_t> cache;
        std::vector<std::array<uint32_t, 3>> newFaces;

        for (auto& f : faces)
        {
            uint32_t a = f[0], b = f[1], c = f[2];
            uint32_t ab = midpoint(a, b, verts, cache);
            uint32_t bc = midpoint(b, c, verts, cache);
            uint32_t ca = midpoint(c, a, verts, cache);

            newFaces.push_back({ a, ab, ca });
            newFaces.push_back({ b, bc, ab });
            newFaces.push_back({ c, ca, bc });
            newFaces.push_back({ ab, bc, ca });
        }

        faces = newFaces;
    }

    // Initialize nodes
    nodes.resize(verts.size());
    for (size_t i = 0; i < verts.size(); i++)
    {
        for (int j = 0; j < SH_BANDS; j++)
        {
            nodes[i].sh[j].x = 0.0f;
            nodes[i].sh[j].y = 0.0f;
        }
        for (int j = 0; j < 6; j++)
            nodes[i].neighbors[j] = 0;
    }

    // Build neighbor connectivity from faces
    for (const auto& f : faces)
    {
        for (int i = 0; i < 3; i++)
        {
            uint32_t a = f[i];
            uint32_t b = f[(i + 1) % 3];

            // Add b as neighbor of a
            bool found = false;
            for (int j = 0; j < 6; j++)
            {
                if (nodes[a].neighbors[j] == b)
                {
                    found = true;
                    break;
                }
            }
            if (!found)
            {
                for (int j = 0; j < 6; j++)
                {
                    if (nodes[a].neighbors[j] == 0)
                    {
                        nodes[a].neighbors[j] = b;
                        break;
                    }
                }
            }
        }
    }
}
