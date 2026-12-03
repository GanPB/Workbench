#pragma once

#include <QPainterPath>

namespace wb {

/// The Lucide glyphs the command bar uses. Lucide (https://lucide.dev) is
/// ISC-licensed; the path data in LucideIcons.cpp is copied from the
/// lucide-static 0.469.0 icons of the same names.
enum class LucideGlyph { Save, Pencil, Undo, Redo, Scan };

/// The glyph as a painter path in Lucide's own 24 x 24 coordinate system. A
/// Lucide icon is a stroked outline with no fill: draw it with a 2-wide
/// round-capped pen and Qt::NoBrush.
QPainterPath lucidePath(LucideGlyph glyph);

}  // namespace wb
