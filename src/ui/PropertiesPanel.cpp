#include "PropertiesPanel.h"

#include <QFrame>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QStringList>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

#include "kernel/mesh.h"
#include "model/document.h"
#include "units/units.h"

namespace {

QString length(double metres, wb::Unit unit)
{
    return QString::fromStdString(wb::formatLength(metres, unit));
}

QString coordinate(const wb::Vec3& point, wb::Unit unit)
{
    return QStringLiteral("(%1, %2, %3)")
        .arg(length(point.x, unit), length(point.y, unit), length(point.z, unit));
}

QString area(double squareMetres, wb::Unit unit)
{
    // Square units: one square metre is 1 / unitInMeters^2 of the project's
    // squared unit, not 1 / unitInMeters. Dividing by the length scale made a
    // square metre read as 1000 mm² instead of 1,000,000 mm².
    const double scale = wb::unitInMeters(unit);
    const double inProjectUnits = squareMetres / (scale * scale);
    return QString::fromStdString(wb::formatNumber(inProjectUnits, unit)) +
           QStringLiteral(" ") + QString::fromLatin1(wb::unitSuffix(unit)) +
           QStringLiteral("²");
}

double faceArea(const wb::Mesh& mesh, int face)
{
    const std::vector<std::vector<int>> loops = mesh.faceLoops(face);
    if (loops.empty() || loops.front().size() < 3) return 0.0;

    // Project onto the dominant plane and take one signed shoelace area. A fan
    // of absolute triangle areas is only correct for convex faces: the ring
    // faces left by an inner-loop split, and any inward offset of a concave
    // boundary, are concave and would be over-counted.
    const wb::Vec3 normal = glm::abs(mesh.faceNormal(face));
    int axis = 2;
    if (normal.x >= normal.y && normal.x >= normal.z)
        axis = 0;
    else if (normal.y >= normal.z)
        axis = 1;

    const auto project = [axis](const wb::Vec3& point) {
        if (axis == 0) return glm::dvec2(point.y, point.z);
        if (axis == 1) return glm::dvec2(point.z, point.x);
        return glm::dvec2(point.x, point.y);
    };

    // Outer loops wind one way and holes the other, so their signed areas sum
    // to the surface area without a special subtraction step.
    double twiceArea = 0.0;
    for (const std::vector<int>& loop : loops) {
        for (std::size_t i = 0; i < loop.size(); ++i) {
            const glm::dvec2 a = project(mesh.vertices()[loop[i]].position);
            const glm::dvec2 b = project(mesh.vertices()[loop[(i + 1) % loop.size()]].position);
            twiceArea += a.x * b.y - b.x * a.y;
        }
    }
    return 0.5 * std::abs(twiceArea);
}

double facePerimeter(const wb::Mesh& mesh, int face)
{
    const std::vector<std::vector<int>> loops = mesh.faceLoops(face);
    if (loops.empty() || loops.front().size() < 2) return 0.0;

    double perimeter = 0.0;
    for (const std::vector<int>& loop : loops) {
        for (std::size_t i = 0; i < loop.size(); ++i) {
            const wb::Vec3& first = mesh.vertices()[loop[i]].position;
            const wb::Vec3& second = mesh.vertices()[loop[(i + 1) % loop.size()]].position;
            perimeter += glm::length(second - first);
        }
    }
    return perimeter;
}

QString number(double value)
{
    return QString::number(value, 'f', 3);
}

}  // namespace

PropertiesPanel::PropertiesPanel(QWidget* parent)
    : QWidget(parent)
{
    setMinimumWidth(235);
    setMaximumWidth(420);
    setObjectName(QStringLiteral("propertiesPanel"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral(
        "#propertiesPanel { background: #f7f9fc; border: 1px solid #b9c5d5; "
        "border-radius: 15px; }"
        "QLabel#propertiesTitle { color: #273449; font-size: 14px; font-weight: 600; }"
        "QLabel#propertiesSummary { color: #526176; font-size: 12px; }"
        "QLabel#propertiesDetails { color: #273449; font-size: 12px; }"
        "QToolButton { border: none; color: #526176; font-size: 16px; padding: 1px 6px; }"
        "QToolButton:hover { background: #dce6f5; border-radius: 4px; }"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 12, 14, 14);
    layout->setSpacing(8);

    auto* header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    auto* title = new QLabel(tr("Properties"), this);
    title->setObjectName(QStringLiteral("propertiesTitle"));
    auto* collapse = new QToolButton(this);
    collapse->setText(QStringLiteral("−"));
    collapse->setToolTip(tr("Minimize properties"));
    collapse->setAccessibleName(tr("Minimize properties"));
    connect(collapse, &QToolButton::clicked, this, &PropertiesPanel::collapseRequested);
    header->addWidget(title);
    header->addStretch(1);
    header->addWidget(collapse);
    layout->addLayout(header);

    auto* separator = new QFrame(this);
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Plain);
    layout->addWidget(separator);

    summary_ = new QLabel(tr("Nothing selected"), this);
    summary_->setObjectName(QStringLiteral("propertiesSummary"));
    summary_->setWordWrap(true);
    layout->addWidget(summary_);

    details_ = new QLabel(this);
    details_->setObjectName(QStringLiteral("propertiesDetails"));
    details_->setTextFormat(Qt::RichText);
    details_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    details_->setWordWrap(true);
    layout->addWidget(details_);
    layout->addStretch(1);
}

void PropertiesPanel::setDocument(const wb::Document& document, wb::Unit unit)
{
    const wb::Selection& selection = document.selection();
    const wb::Mesh& mesh = document.mesh();
    const std::size_t total = selection.faces.size() + selection.edges.size() +
                              selection.vertices.size() + selection.points.size();

    if (total == 0) {
        summary_->setText(tr("Nothing selected"));
        details_->setText(tr("%1 face(s)<br>%2 edge(s)<br>%3 vertex/vertices")
                              .arg(mesh.faceCount())
                              .arg(mesh.edgeCount())
                              .arg(mesh.vertexCount()));
        return;
    }

    summary_->setText(tr("%1 selected", nullptr, static_cast<int>(total)));
    QStringList lines;

    if (selection.edges.size() == 1) {
        const int halfEdge = selection.edges.front();
        if (halfEdge >= 0 && halfEdge < mesh.halfEdgeCount()) {
            const wb::HalfEdge& edge = mesh.halfEdges()[halfEdge];
            if (edge.next >= 0 && edge.next < mesh.halfEdgeCount()) {
                const wb::Vec3& first = mesh.vertices()[edge.origin].position;
                const wb::Vec3& second = mesh.vertices()[mesh.halfEdges()[edge.next].origin].position;
                const int adjacent = edge.twin >= 0 && edge.twin < mesh.halfEdgeCount() &&
                                              mesh.halfEdges()[edge.twin].face >= 0
                                          ? 2
                                          : (edge.face >= 0 ? 1 : 0);
                lines << tr("<b>Edge</b>")
                      << tr("Length: %1").arg(length(glm::length(second - first), unit))
                      << tr("Start: %1").arg(coordinate(first, unit))
                      << tr("End: %1").arg(coordinate(second, unit))
                      << tr("Adjacent faces: %1").arg(adjacent);
            }
        }
    } else if (!selection.edges.empty()) {
        lines << tr("<b>%1 edges</b>").arg(selection.edges.size());
    }

    if (selection.faces.size() == 1) {
        const int face = selection.faces.front();
        if (face >= 0 && face < mesh.faceCount()) {
            lines << tr("<b>Face</b>")
                  << tr("Area: %1").arg(area(faceArea(mesh, face), unit))
                  << tr("Perimeter: %1").arg(length(facePerimeter(mesh, face), unit))
                  << tr("Normal: (%1, %2, %3)")
                         .arg(number(mesh.faceNormal(face).x))
                         .arg(number(mesh.faceNormal(face).y))
                         .arg(number(mesh.faceNormal(face).z));
        }
    } else if (!selection.faces.empty()) {
        lines << tr("<b>%1 faces</b>").arg(selection.faces.size());
    }

    if (selection.vertices.size() == 1) {
        const int vertex = selection.vertices.front();
        if (vertex >= 0 && vertex < mesh.vertexCount())
            lines << tr("<b>Vertex</b>")
                  << tr("Position: %1")
                         .arg(coordinate(mesh.vertices()[vertex].position, unit));
    } else if (!selection.vertices.empty()) {
        lines << tr("<b>%1 vertices</b>").arg(selection.vertices.size());
    }

    if (selection.points.size() == 1) {
        const int point = selection.points.front();
        if (point >= 0 && point < static_cast<int>(document.points().size()))
            lines << tr("<b>Point</b>")
                  << tr("Position: %1")
                         .arg(coordinate(document.points()[point].position, unit));
    } else if (!selection.points.empty()) {
        lines << tr("<b>%1 points</b>").arg(selection.points.size());
    }

    details_->setText(lines.join(QStringLiteral("<br>")));
}
