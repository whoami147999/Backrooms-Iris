// Backrooms Iris - benchmark (1.6.1): how long building a level's chunk meshes takes, and how big they are.
//   iris_bench [chunks per side=5]
#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "client/chunk_mesh.h"
#include "core/world.h"

using namespace iris;

int main(int argc, char** argv) {
    const int R = argc > 1 ? std::max(1, std::atoi(argv[1])) : 5;
    double total = 0;
    for (int li = 0; li < (int)LevelId::COUNT; li++) {
        World w((LevelId)li, 1234);
        size_t verts = 0, worst = 0;
        auto t0 = std::chrono::steady_clock::now();
        for (int kz = -R / 2; kz <= R / 2; kz++)
            for (int kx = -R / 2; kx <= R / 2; kx++) {
                ChunkMesh m;
                build_chunk_mesh(w, kx, kz, m, 2);
                verts += m.verts.size();
                if (m.verts.size() > worst) worst = m.verts.size();
            }
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        total += ms;
        int n = (R / 2 * 2 + 1) * (R / 2 * 2 + 1);
        std::printf("%-14s %6.1f ms per chunk  %7zu verts per chunk (worst %zu)\n", level_info((LevelId)li).code, ms / n, verts / n, worst);
    }
    std::printf("total %.0f ms\n", total);
    return 0;
}
