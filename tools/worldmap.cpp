// worldmap - renders a top-down map of the generated terrain to a PPM image, no
// GPU or window needed. Handy for tuning landforms.
//   worldmap out.ppm [seed] [size] [blocksPerPixel] [centreX] [centreZ]
#include "Blocks.h"
#include "WorldGen.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: worldmap out.ppm [seed] [size] [blocksPerPixel] [cx] [cz]\n"); return 1; }
    const uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 1337;
    const int size = argc > 3 ? std::atoi(argv[3]) : 512;
    const int step = argc > 4 ? std::atoi(argv[4]) : 2;
    const int cx = argc > 5 ? std::atoi(argv[5]) : 0, cz = argc > 6 ? std::atoi(argv[6]) : 0;
    const TerrainGenerator t(seed);

    std::vector<unsigned char> img(static_cast<size_t>(size) * size * 3);
    int hMin = 999, hMax = -999;
    for (int py = 0; py < size; py++) {
        for (int px = 0; px < size; px++) {
            const int wx = cx + (px - size / 2) * step, wz = cz + (py - size / 2) * step;
            const TerrainSample s = t.sample(wx, wz);
            const uint8_t top = t.surfaceBlock(wx, wz);
            hMin = std::min(hMin, (int)s.height); hMax = std::max(hMax, (int)s.height);
            float r = 0.3f, g = 0.6f, b = 0.25f; // grass
            if (top == Block::Stone) { r = g = b = 0.55f; }
            else if (top == Block::Sand) { r = 0.85f; g = 0.78f; b = 0.5f; }
            // Hillshade from the height difference toward the light (north-west).
            const float dh = t.sample(wx - step, wz - step).height - s.height;
            const float shade = std::min(1.4f, std::max(0.55f, 1.0f + dh * 0.12f)) * (0.75f + 0.25f * s.height / 62.0f);
            unsigned char* p = &img[(static_cast<size_t>(py) * size + px) * 3];
            p[0] = static_cast<unsigned char>(std::min(1.0f, r * shade) * 255);
            p[1] = static_cast<unsigned char>(std::min(1.0f, g * shade) * 255);
            p[2] = static_cast<unsigned char>(std::min(1.0f, b * shade) * 255);
        }
    }
    std::FILE* f = std::fopen(argv[1], "wb");
    if (!f) return 1;
    std::fprintf(f, "P6\n%d %d\n255\n", size, size);
    std::fwrite(img.data(), 1, img.size(), f);
    std::fclose(f);
    std::printf("seed %llu, %dx%d px, %d blocks/px, heights %d..%d\n", (unsigned long long)seed, size, size, step, hMin, hMax);
    return 0;
}
