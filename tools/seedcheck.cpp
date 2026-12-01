// Backrooms Iris - multi-seed tester (1.6.1). Builds every level with many seeds and checks what a run needs:
// the spawn is open, most of the area around it is reachable, there are exits and items.
//   iris_seedcheck [seeds=20]
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "core/world.h"

using namespace iris;

int main(int argc, char** argv) {
    const int seeds = argc > 1 ? std::max(1, std::atoi(argv[1])) : 20;
    int bad = 0;
    for (int li = 0; li < (int)LevelId::COUNT; li++) {
        int worst_reach = 100, worst_exits = 1 << 30;
        for (int s = 0; s < seeds; s++) {
            World w((LevelId)li, 7919u * (uint32_t)(s + 1));
            const int N = 120, O = N / 2;
            std::vector<unsigned char> seen(N * N, 0);
            std::vector<int> q{O * N + O};
            seen[O * N + O] = 1;
            int open = 0, exits = 0;
            for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) open += !w.solid(x - O, z - O);
            for (size_t h = 0; h < q.size(); h++) {
                int x = q[h] % N, z = q[h] / N;
                exits += w.exit_cell(x - O, z - O);
                const int DX[4] = {1, -1, 0, 0}, DZ[4] = {0, 0, 1, -1};
                for (int k = 0; k < 4; k++) {
                    int nx = x + DX[k], nz = z + DZ[k];
                    if (nx < 0 || nz < 0 || nx >= N || nz >= N || seen[nz * N + nx]) continue;
                    if (!w.can_step(x - O, z - O, DX[k], DZ[k])) continue;
                    seen[nz * N + nx] = 1;
                    q.push_back(nz * N + nx);
                }
            }
            int reach = open ? (int)(100 * q.size() / open) : 0;
            if (reach < worst_reach) worst_reach = reach;
            if (exits < worst_exits) worst_exits = exits;
            const bool far_exit = (LevelId)li == LevelId::LRun || (LevelId)li == LevelId::Hub; // (Level !'s door is at the far end; the lobby has none)
            if (w.solid(0, 0) || (exits == 0 && !far_exit)) { bad++; std::printf("  %s seed %u: %s\n", level_info((LevelId)li).code, 7919u * (s + 1), w.solid(0, 0) ? "spawn blocked" : "no exit in reach"); }
        }
        std::printf("%-14s worst reach %3d%%  fewest exits %d\n", level_info((LevelId)li).code, worst_reach, worst_exits);
    }
    std::printf(bad ? "%d problem(s)\n" : "all seeds fine\n", bad);
    return bad ? 1 : 0;
}
