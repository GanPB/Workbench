#include "MeshRenderer.h"

#include <algorithm>
#include <vector>

#include <QDebug>
#include <QOpenGLFunctions_3_3_Core>
#include <QVector3D>
#include <glm/gtc/type_ptr.hpp>

namespace {

const char* kSolidVertexShader = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in float aMark;
layout(location = 3) in vec4 aColor;
layout(location = 4) in float aFinish;
uniform mat4 uViewProj;
// Positions are packed relative to the view's reference point, so this puts a
// vertex back in world space for the finish's figure.
uniform vec3 uReference;
out vec3 vNormal;
out float vMark;
out vec4 vColor;
out vec3 vWorld;
out float vFinish;
void main()
{
    vNormal = aNormal;
    vMark = aMark;
    vColor = aColor;
    vWorld = aPos + uReference;
    vFinish = aFinish;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

// Two-sided lighting: a single face still has to look solid from behind, which
// is how SketchUp behaves before geometry is closed.
const char* kSolidFragmentShader = R"(#version 330 core
in vec3 vNormal;
in float vMark;
in vec4 vColor;
in vec3 vWorld;
in float vFinish;
out vec4 FragColor;

uniform vec3 uBaseColor;
uniform vec3 uKeyDirection;
uniform float uAlpha;
uniform float uDotScale;
uniform vec3 uSelectedColor;
uniform vec3 uHoverColor;

float hash13(vec3 p)
{
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float valueNoise(vec3 p)
{
    vec3 cell = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float n000 = hash13(cell + vec3(0.0, 0.0, 0.0));
    float n100 = hash13(cell + vec3(1.0, 0.0, 0.0));
    float n010 = hash13(cell + vec3(0.0, 1.0, 0.0));
    float n110 = hash13(cell + vec3(1.0, 1.0, 0.0));
    float n001 = hash13(cell + vec3(0.0, 0.0, 1.0));
    float n101 = hash13(cell + vec3(1.0, 0.0, 1.0));
    float n011 = hash13(cell + vec3(0.0, 1.0, 1.0));
    float n111 = hash13(cell + vec3(1.0, 1.0, 1.0));
    return mix(mix(mix(n000, n100, f.x), mix(n010, n110, f.x), f.y),
               mix(mix(n001, n101, f.x), mix(n011, n111, f.x), f.y), f.z);
}

/// Three octaves. Enough figure to break up the rings without a texture lookup.
float woodNoise(vec3 p)
{
    float total = 0.0;
    float amplitude = 0.5;
    for (int i = 0; i < 3; ++i) {
        total += amplitude * valueNoise(p);
        p *= 2.03;
        amplitude *= 0.5;
    }
    return total;
}

/// The figure is a function of world position alone: the rings are cylinders
/// about a log axis, so every face of one solid samples the same board and the
/// grain runs unbroken across their shared edges instead of restarting per face.
vec3 woodColor(vec3 world)
{
    vec3 axis = normalize(vec3(0.86, 0.50, 0.0));
    float radial = length(cross(world, axis));
    float wobble = woodNoise(vec3(world.x, world.y, world.z) * 1.6) - 0.5;
    float rings = fract(radial * 5.0 + wobble * 1.5);
    float band = smoothstep(0.55, 0.74, rings) * smoothstep(1.0, 0.86, rings);
    float pores = woodNoise(world * 26.0);

    vec3 light = vec3(0.78, 0.61, 0.38);
    vec3 dark = vec3(0.52, 0.35, 0.19);
    vec3 wood = mix(light, dark, 0.24 + 0.52 * band);
    return wood * (0.90 + 0.20 * pores);
}

void main()
{
    vec3 normal = normalize(vNormal);
    if (!gl_FrontFacing) normal = -normal;

    float key = max(dot(normal, normalize(uKeyDirection)), 0.0);
    float fill = max(dot(normal, normalize(vec3(-0.55, 0.65, 0.25))), 0.0);
    float shade = 0.60 + 0.30 * key + 0.10 * fill;

    // A finished face is wood; otherwise a flat face colour replaces the default
    // grey.
    vec3 base = uBaseColor;
    if (vFinish > 0.5)
        base = woodColor(vWorld);
    else if (vColor.a > 0.5)
        base = vColor.rgb;
    vec3 color = base * shade;

    // Selection is a solid fill. Hover is a stipple: "a click would take this"
    // has to read as ink on the face rather than as the fill that means "this is
    // held". The dots are placed in screen space, so they keep the same size
    // and spacing at every zoom. The two colours are the project palette's
    // (#0EB1D2 and #527A7A); which one carries the fill is the CuePalette the
    // user picked.
    if (vMark > 1.5) {
        color = uSelectedColor * (0.65 + 0.35 * shade);
    } else if (vMark > 0.5) {
        float pitch = max(uDotScale, 1.0);
        vec2 cell = (mod(gl_FragCoord.xy, 8.0 * pitch) - 4.0 * pitch) / pitch;
        float dots = 1.0 - smoothstep(1.1, 2.1, length(cell));
        vec3 ink = uHoverColor * (0.70 + 0.30 * shade);
        color = mix(color, ink, 0.10 + 0.90 * dots);
    }

    FragColor = vec4(color, uAlpha);
}
)";

const char* kEdgeVertexShader = R"(#version 330 core
layout(location = 0) in vec3 aPos;
uniform mat4 uViewProj;
void main()
{
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

const char* kEdgeFragmentShader = R"(#version 330 core
out vec4 FragColor;
uniform vec3 uColor;
void main()
{
    FragColor = vec4(uColor, 1.0);
}
)";

// Preview lines and snap markers carry their own colour: the rubber band turns
// red, green or blue while it is locked to an axis.
const char* kOverlayVertexShader = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aColor;
uniform mat4 uViewProj;
out vec3 vColor;
void main()
{
    vColor = aColor;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

const char* kOverlayFragmentShader = R"(#version 330 core
in vec3 vColor;
out vec4 FragColor;
void main()
{
    FragColor = vec4(vColor, 1.0);
}
)";

bool buildProgram(QOpenGLShaderProgram& program, const char* vertex, const char* fragment,
                  const char* name)
{
    if (!program.addShaderFromSourceCode(QOpenGLShader::Vertex, vertex)) {
        qWarning() << name << "vertex shader failed:" << program.log();
        return false;
    }
    if (!program.addShaderFromSourceCode(QOpenGLShader::Fragment, fragment)) {
        qWarning() << name << "fragment shader failed:" << program.log();
        return false;
    }
    if (!program.link()) {
        qWarning() << name << "shader link failed:" << program.log();
        return false;
    }
    return true;
}

}  // namespace

bool MeshRenderer::initialize(QOpenGLFunctions_3_3_Core* gl)
{
    if (!buildProgram(solidProgram_, kSolidVertexShader, kSolidFragmentShader, "Mesh solid"))
        return false;
    if (!buildProgram(edgeProgram_, kEdgeVertexShader, kEdgeFragmentShader, "Mesh edge"))
        return false;
    if (!buildProgram(overlayProgram_, kOverlayVertexShader, kOverlayFragmentShader, "Overlay"))
        return false;

    gl->glGenVertexArrays(1, &solidVao_);
    gl->glGenBuffers(1, &solidVbo_);
    gl->glBindVertexArray(solidVao_);
    gl->glBindBuffer(GL_ARRAY_BUFFER, solidVbo_);
    gl->glEnableVertexAttribArray(0);
    gl->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12 * sizeof(float), nullptr);
    gl->glEnableVertexAttribArray(1);
    gl->glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 12 * sizeof(float),
                              reinterpret_cast<const void*>(3 * sizeof(float)));
    gl->glEnableVertexAttribArray(2);
    gl->glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 12 * sizeof(float),
                              reinterpret_cast<const void*>(6 * sizeof(float)));
    gl->glEnableVertexAttribArray(3);
    gl->glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 12 * sizeof(float),
                              reinterpret_cast<const void*>(7 * sizeof(float)));
    gl->glEnableVertexAttribArray(4);
    gl->glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 12 * sizeof(float),
                              reinterpret_cast<const void*>(11 * sizeof(float)));
    gl->glBindVertexArray(0);

    gl->glGenVertexArrays(1, &edgeVao_);
    gl->glGenBuffers(1, &edgeVbo_);
    gl->glBindVertexArray(edgeVao_);
    gl->glBindBuffer(GL_ARRAY_BUFFER, edgeVbo_);
    gl->glEnableVertexAttribArray(0);
    gl->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    gl->glBindVertexArray(0);

    gl->glGenVertexArrays(1, &overlayVao_);
    gl->glGenBuffers(1, &overlayVbo_);
    gl->glBindVertexArray(overlayVao_);
    gl->glBindBuffer(GL_ARRAY_BUFFER, overlayVbo_);
    gl->glEnableVertexAttribArray(0);
    gl->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    gl->glEnableVertexAttribArray(1);
    gl->glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                              reinterpret_cast<const void*>(3 * sizeof(float)));
    gl->glBindVertexArray(0);

    gl->glGenVertexArrays(1, &overlayFillVao_);
    gl->glGenBuffers(1, &overlayFillVbo_);
    gl->glBindVertexArray(overlayFillVao_);
    gl->glBindBuffer(GL_ARRAY_BUFFER, overlayFillVbo_);
    gl->glEnableVertexAttribArray(0);
    gl->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    gl->glEnableVertexAttribArray(1);
    gl->glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                              reinterpret_cast<const void*>(3 * sizeof(float)));
    gl->glBindVertexArray(0);

    gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
    return true;
}

void MeshRenderer::setMesh(QOpenGLFunctions_3_3_Core* gl, const wb::RenderMesh& mesh,
                           const std::vector<int>& selectedFaces,
                           const std::vector<int>& hoveredFaces,
                           const glm::dvec3& reference)
{
    // Each face is marked once, then looked up per vertex: 0 plain, 1 hovered,
    // 2 selected. Selection wins over hover, so a face being held keeps its
    // blue fill while the cursor passes over it.
    int faceSlots = 0;
    for (int face : mesh.triangleFaces) faceSlots = std::max(faceSlots, face + 1);
    std::vector<unsigned char> marks(static_cast<std::size_t>(faceSlots), 0);
    for (int face : hoveredFaces)
        if (face >= 0 && face < faceSlots) marks[face] = 1;
    for (int face : selectedFaces)
        if (face >= 0 && face < faceSlots) marks[face] = 2;

    // Interleave position, normal and mark for the solid pass.
    reference_ = reference;
    std::vector<float> interleaved;
    interleaved.reserve(mesh.trianglePositions.size() * 12 / 3);
    const int vertices = static_cast<int>(mesh.trianglePositions.size() / 3);
    for (int i = 0; i < vertices; ++i) {
        const int triangle = i / 3;
        const int face = triangle < static_cast<int>(mesh.triangleFaces.size())
                             ? mesh.triangleFaces[triangle]
                             : -1;
        const float marked =
            face >= 0 && face < faceSlots
                ? static_cast<float>(marks[static_cast<std::size_t>(face)])
                : 0.0f;

        interleaved.push_back(static_cast<float>(mesh.trianglePositions[i * 3 + 0] - reference.x));
        interleaved.push_back(static_cast<float>(mesh.trianglePositions[i * 3 + 1] - reference.y));
        interleaved.push_back(static_cast<float>(mesh.trianglePositions[i * 3 + 2] - reference.z));
        interleaved.push_back(mesh.triangleNormals[i * 3 + 0]);
        interleaved.push_back(mesh.triangleNormals[i * 3 + 1]);
        interleaved.push_back(mesh.triangleNormals[i * 3 + 2]);
        interleaved.push_back(marked);
        const bool hasColor = (i * 4 + 3) < static_cast<int>(mesh.triangleColors.size());
        if (hasColor) {
            interleaved.push_back(mesh.triangleColors[i * 4 + 0]);
            interleaved.push_back(mesh.triangleColors[i * 4 + 1]);
            interleaved.push_back(mesh.triangleColors[i * 4 + 2]);
            interleaved.push_back(mesh.triangleColors[i * 4 + 3]);
        } else {
            interleaved.push_back(1.0f);
            interleaved.push_back(1.0f);
            interleaved.push_back(1.0f);
            interleaved.push_back(0.0f);
        }
        const bool hasFinish = i < static_cast<int>(mesh.triangleFinishes.size());
        interleaved.push_back(hasFinish ? mesh.triangleFinishes[i] : 0.0f);
    }

    solidVertexCount_ = vertices;
    gl->glBindBuffer(GL_ARRAY_BUFFER, solidVbo_);
    gl->glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(interleaved.size() * sizeof(float)),
                     interleaved.empty() ? nullptr : interleaved.data(), GL_DYNAMIC_DRAW);

    // Edges are packed around the same reference as the faces.
    std::vector<float> edges;
    edges.reserve(mesh.linePositions.size());
    for (std::size_t i = 0; i + 2 < mesh.linePositions.size(); i += 3) {
        edges.push_back(static_cast<float>(mesh.linePositions[i + 0] - reference.x));
        edges.push_back(static_cast<float>(mesh.linePositions[i + 1] - reference.y));
        edges.push_back(static_cast<float>(mesh.linePositions[i + 2] - reference.z));
    }
    edgeVertexCount_ = static_cast<int>(edges.size() / 3);
    gl->glBindBuffer(GL_ARRAY_BUFFER, edgeVbo_);
    gl->glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(edges.size() * sizeof(float)),
                     edges.empty() ? nullptr : edges.data(), GL_DYNAMIC_DRAW);

    gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void MeshRenderer::draw(QOpenGLFunctions_3_3_Core* gl, const glm::mat4& viewProjection)
{
    if (solidVertexCount_ == 0 && edgeVertexCount_ == 0) return;

    // --- Faces -------------------------------------------------------------
    if (solidVertexCount_ > 0) {
        gl->glEnable(GL_DEPTH_TEST);
        // X-ray faces are glass: they never occlude what is behind them, so
        // every edge of the model stays drawable.
        gl->glDepthMask(xray_ ? GL_FALSE : GL_TRUE);
        if (xray_) {
            gl->glEnable(GL_BLEND);
            // Keep the destination alpha at 1: the framebuffer is read back as
            // premultiplied RGBA, so writing glassy alpha into it turns every
            // covered pixel white once it is un-premultiplied for display.
            gl->glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                                    GL_ONE_MINUS_SRC_ALPHA);
        } else {
            gl->glDisable(GL_BLEND);
        }
        gl->glDisable(GL_CULL_FACE);

        // Push faces away from the eye so the edge lines drawn next win the
        // depth test by a comfortable margin at any scale.
        gl->glEnable(GL_POLYGON_OFFSET_FILL);
        gl->glPolygonOffset(1.0f, 1.0f);

        solidProgram_.bind();
        gl->glUniformMatrix4fv(solidProgram_.uniformLocation("uViewProj"), 1, GL_FALSE,
                               glm::value_ptr(viewProjection));
        solidProgram_.setUniformValue("uBaseColor", QVector3D(0.91f, 0.92f, 0.94f));
        solidProgram_.setUniformValue("uReference", QVector3D(static_cast<float>(reference_.x),
                                                             static_cast<float>(reference_.y),
                                                             static_cast<float>(reference_.z)));
        solidProgram_.setUniformValue("uKeyDirection", QVector3D(0.35f, -0.55f, 0.76f));
        solidProgram_.setUniformValue("uAlpha", xray_ ? 0.25f : 1.0f);
        solidProgram_.setUniformValue("uDotScale", pixelScale_);

        // The palette's two cue colours. The alternative pair swaps which one
        // fills a selected face: the muted teal is the strongest contrast
        // against the model, and the cyan hover keeps the stipple visible.
        const bool mutedSelected = cuePalette_ == CuePalette::Muted;
        solidProgram_.setUniformValue(
            "uSelectedColor",
            mutedSelected ? QVector3D(0.322f, 0.478f, 0.478f) : QVector3D(0.055f, 0.694f, 0.824f));
        solidProgram_.setUniformValue(
            "uHoverColor",
            mutedSelected ? QVector3D(0.055f, 0.694f, 0.824f) : QVector3D(0.322f, 0.478f, 0.478f));

        gl->glBindVertexArray(solidVao_);
        gl->glDrawArrays(GL_TRIANGLES, 0, solidVertexCount_);
        gl->glBindVertexArray(0);
        solidProgram_.release();

        gl->glDisable(GL_POLYGON_OFFSET_FILL);
    }

    // --- Edges -------------------------------------------------------------
    if (edgeVertexCount_ > 0) {
        // In x-ray the depth buffer is empty (the faces above did not write it),
        // so the far side of the model draws too; in the solid view it is tested
        // normally and the hidden lines stay hidden.
        if (xray_)
            gl->glDisable(GL_DEPTH_TEST);
        else
            gl->glEnable(GL_DEPTH_TEST);
        gl->glDepthMask(GL_FALSE);
        gl->glLineWidth(1.0f);

        edgeProgram_.bind();
        gl->glUniformMatrix4fv(edgeProgram_.uniformLocation("uViewProj"), 1, GL_FALSE,
                               glm::value_ptr(viewProjection));
        edgeProgram_.setUniformValue(
            "uColor", xray_ ? QVector3D(0.30f, 0.33f, 0.38f) : QVector3D(0.16f, 0.18f, 0.22f));

        gl->glBindVertexArray(edgeVao_);
        gl->glDrawArrays(GL_LINES, 0, edgeVertexCount_);
        gl->glBindVertexArray(0);
        edgeProgram_.release();
    }

    // Leave the context in the state expected by the next pass. In particular,
    // x-ray deliberately disables depth writes and changes the blend equation;
    // callers should not have to know which mesh pass ran to draw overlays.
    gl->glDepthMask(GL_TRUE);
    gl->glEnable(GL_DEPTH_TEST);
    gl->glDisable(GL_POLYGON_OFFSET_FILL);
    gl->glEnable(GL_BLEND);
    // Keep destination alpha at 1 for the next pass. Any later translucent
    // grid or overlay would otherwise make the widget's premultiplied back
    // buffer read back as white.
    gl->glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                            GL_ONE_MINUS_SRC_ALPHA);
}

void MeshRenderer::setOverlay(QOpenGLFunctions_3_3_Core* gl, const std::vector<float>& interleaved)
{
    overlayVertexCount_ = static_cast<int>(interleaved.size() / 6);
    gl->glBindBuffer(GL_ARRAY_BUFFER, overlayVbo_);
    gl->glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(interleaved.size() * sizeof(float)),
                     interleaved.empty() ? nullptr : interleaved.data(), GL_DYNAMIC_DRAW);
    gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void MeshRenderer::setOverlayFill(QOpenGLFunctions_3_3_Core* gl,
                                  const std::vector<float>& interleaved)
{
    overlayFillVertexCount_ = static_cast<int>(interleaved.size() / 6);
    gl->glBindBuffer(GL_ARRAY_BUFFER, overlayFillVbo_);
    gl->glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(interleaved.size() * sizeof(float)),
                     interleaved.empty() ? nullptr : interleaved.data(), GL_DYNAMIC_DRAW);
    gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void MeshRenderer::drawOverlay(QOpenGLFunctions_3_3_Core* gl,
                              const glm::mat4& viewProjection)
{
    if (overlayVertexCount_ == 0 && overlayFillVertexCount_ == 0) return;

    gl->glDisable(GL_DEPTH_TEST);
    gl->glDepthMask(GL_FALSE);
    gl->glEnable(GL_BLEND);
    gl->glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                            GL_ONE_MINUS_SRC_ALPHA);

    overlayProgram_.bind();
    gl->glUniformMatrix4fv(overlayProgram_.uniformLocation("uViewProj"), 1, GL_FALSE,
                           glm::value_ptr(viewProjection));
    if (overlayFillVertexCount_ > 0) {
        gl->glBindVertexArray(overlayFillVao_);
        gl->glDrawArrays(GL_TRIANGLES, 0, overlayFillVertexCount_);
    }
    if (overlayVertexCount_ > 0) {
        gl->glBindVertexArray(overlayVao_);
        gl->glDrawArrays(GL_LINES, 0, overlayVertexCount_);
    }
    gl->glBindVertexArray(0);
    overlayProgram_.release();

    gl->glDepthMask(GL_TRUE);
    gl->glEnable(GL_DEPTH_TEST);
}

void MeshRenderer::destroy(QOpenGLFunctions_3_3_Core* gl)
{
    if (solidVbo_ != 0) gl->glDeleteBuffers(1, &solidVbo_);
    if (solidVao_ != 0) gl->glDeleteVertexArrays(1, &solidVao_);
    if (edgeVbo_ != 0) gl->glDeleteBuffers(1, &edgeVbo_);
    if (edgeVao_ != 0) gl->glDeleteVertexArrays(1, &edgeVao_);
    if (overlayVbo_ != 0) gl->glDeleteBuffers(1, &overlayVbo_);
    if (overlayVao_ != 0) gl->glDeleteVertexArrays(1, &overlayVao_);
    if (overlayFillVbo_ != 0) gl->glDeleteBuffers(1, &overlayFillVbo_);
    if (overlayFillVao_ != 0) gl->glDeleteVertexArrays(1, &overlayFillVao_);
    solidVbo_ = solidVao_ = edgeVbo_ = edgeVao_ = 0;
    overlayVbo_ = overlayVao_ = 0;
    overlayFillVbo_ = overlayFillVao_ = 0;
    solidVertexCount_ = 0;
    edgeVertexCount_ = 0;
    overlayVertexCount_ = 0;
    overlayFillVertexCount_ = 0;
}
