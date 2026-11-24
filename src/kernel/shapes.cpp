#include "shapes.h"

namespace wb {

Mesh makeBox(const Vec3& min, const Vec3& max)
{
    Mesh mesh;

    const double x0 = min.x, y0 = min.y, z0 = min.z;
    const double x1 = max.x, y1 = max.y, z1 = max.z;

    // 0..3 bottom ring, 4..7 top ring.
    mesh.addVertex({x0, y0, z0});
    mesh.addVertex({x1, y0, z0});
    mesh.addVertex({x1, y1, z0});
    mesh.addVertex({x0, y1, z0});
    mesh.addVertex({x0, y0, z1});
    mesh.addVertex({x1, y0, z1});
    mesh.addVertex({x1, y1, z1});
    mesh.addVertex({x0, y1, z1});

    mesh.addFace({0, 3, 2, 1});  // bottom, -Z
    mesh.addFace({4, 5, 6, 7});  // top,    +Z
    mesh.addFace({0, 1, 5, 4});  // front,  -Y
    mesh.addFace({1, 2, 6, 5});  // right,  +X
    mesh.addFace({2, 3, 7, 6});  // back,   +Y
    mesh.addFace({3, 0, 4, 7});  // left,   -X

    return mesh;
}

Mesh makeBox(double size) { return makeBox(Vec3(0.0), Vec3(size, size, size)); }

}  // namespace wb
