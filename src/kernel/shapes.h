#pragma once

#include "mesh.h"

namespace wb {

/// Axis-aligned box. Faces wind counter-clockwise seen from outside.
Mesh makeBox(const Vec3& min, const Vec3& max);

/// Cube of the given edge length with one corner at the origin.
Mesh makeBox(double size);

}  // namespace wb
