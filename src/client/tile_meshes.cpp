#include "tile_meshes.h"
#include "tile_meshes_l52.h"
#include "tile_meshes_l290.h"

namespace iris {
template <int N> static const BakedModel* pick(const BakedModel (&arr)[N], int tile, bool pc) {
    if (tile < 0 || tile * 2 + 1 >= N) return nullptr;
    const BakedModel& m = arr[tile * 2 + (pc ? 1 : 0)];
    return m.nt > 0 ? &m : nullptr;
}
const BakedModel* tile_mesh(LevelId id, int tile, bool pc) {
    if (id == LevelId::L52) return pick(L52_TILE_MESHES, tile, pc);
    if (id == LevelId::L290) return pick(L290_TILE_MESHES, tile, pc);
    return nullptr;
}
} // namespace iris
