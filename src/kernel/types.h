#pragma once

#include <glm/glm.hpp>

namespace wb {

/// The kernel works in double precision. Only vertex buffers handed to the GPU
/// are narrowed to float.
using Vec3 = glm::dvec3;

/// Tolerance for exact-ish geometric comparisons (orientation, coplanarity).
inline constexpr double kGeometryEpsilon = 1e-9;

/// Distance at which two vertices are considered the same point when drawing.
/// 1e-6 world units is 1 micrometre at 1 unit = 1 metre: far below anything a
/// user can click, far above floating point noise.
inline constexpr double kWeldTolerance = 1e-6;

}  // namespace wb
