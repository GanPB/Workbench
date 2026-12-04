// Document save/load tests. The format is plain text, so these exercise the
// writer and reader together with no Qt, no GL and no window.

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <sstream>
#include <string>

#include "io/document_io.h"
#include "model/document.h"

namespace {

int g_failures = 0;

void check(bool condition, const std::string& what)
{
    if (!condition) {
        std::printf("io_test: FAIL - %s\n", what.c_str());
        ++g_failures;
    }
}

bool near(double a, double b, double epsilon = 1e-9) { return std::abs(a - b) <= epsilon; }

wb::Document makeDocument()
{
    wb::Document document;
    document.addFace({wb::Vec3(0.0, 0.0, 0.0), wb::Vec3(2.0, 0.0, 0.0),
                      wb::Vec3(2.0, 3.0, 0.0), wb::Vec3(0.0, 3.0, 0.0)});
    document.addEdge(wb::Vec3(9.0, 0.0, 0.0), wb::Vec3(11.0, 0.0, 0.0));
    document.addGuide(wb::Vec3(0.0, 0.0, 0.0), wb::Vec3(0.0, 0.0, 2.0));
    document.addText(wb::Vec3(1.0, 1.5, 0.0), "Front door");
    document.addText(wb::Vec3(4.0, 1.0, 0.0), wb::Vec3(4.0, 3.0, 0.0), "Name plate");
    document.addPoint(wb::Vec3(5.0, 5.0, 1.0));
    document.setFaceColors({0}, wb::Vec3(0.2, 0.7, 0.3));
    document.setFaceFinishes({0}, wb::FaceFinish::Oak);
    document.createGroup({0}, "Walls 2");
    document.clearHistory();
    return document;
}

void roundTrip()
{
    const wb::Document original = makeDocument();

    std::stringstream stream;
    std::string error;
    check(wb::saveDocument(original, stream, &error), "saving succeeds: " + error);

    wb::Document loaded;
    check(wb::loadDocument(loaded, stream, &error), "loading succeeds: " + error);

    check(loaded.mesh().faceCount() == 1, "the face comes back");
    check(loaded.points().size() == 1, "the point comes back, got " +
                                          std::to_string(loaded.points().size()));
    if (loaded.points().size() == 1) {
        check(near(loaded.points().front().position.x, 5.0) &&
                  near(loaded.points().front().position.y, 5.0) &&
                  near(loaded.points().front().position.z, 1.0),
              "the point keeps its position");
    }
    check(loaded.mesh().vertexCount() == 4, "four corners come back, got " +
                                                std::to_string(loaded.mesh().vertexCount()));
    check(loaded.mesh().edgeCount() == 4, "four edges come back, got " +
                                               std::to_string(loaded.mesh().edgeCount()));

    if (loaded.mesh().faceCount() == 1) {
        bool all = true;
        for (const wb::Vec3& corner : {wb::Vec3(2.0, 3.0, 0.0), wb::Vec3(0.0, 3.0, 0.0)}) {
            bool found = false;
            for (const wb::Vertex& vertex : loaded.mesh().vertices())
                if (near(vertex.position.x, corner.x) && near(vertex.position.y, corner.y))
                    found = true;
            all = all && found;
        }
        check(all, "the corners are at their original positions");
        check(near(loaded.mesh().faceNormal(0).z, 1.0, 1e-9), "the face still points up");
    }

    check(loaded.mesh().faceFinish(0) == wb::FaceFinish::Oak,
          "the face finish comes back");
    check(loaded.mesh().faceFinish(1) == wb::FaceFinish::Plain,
          "a face without a finish stays plain");

    check(loaded.mesh().hasFaceColor(0), "the face colour comes back");
    if (loaded.mesh().hasFaceColor(0)) {
        check(near(loaded.mesh().faceColor(0).x, 0.2) &&
                  near(loaded.mesh().faceColor(0).y, 0.7) &&
                  near(loaded.mesh().faceColor(0).z, 0.3),
              "the face colour round-trips");
    }

    // Every finish is written by name, so brick and concrete survive a file the
    // same way wood does.
    {
        wb::Document brick;
        check(brick.addFace({wb::Vec3(0.0, 0.0, 0.0), wb::Vec3(1.0, 0.0, 0.0),
                             wb::Vec3(1.0, 1.0, 0.0), wb::Vec3(0.0, 1.0, 0.0)}),
              "a face is drawn for the brick file");
        check(brick.applyMaterial({0}, wb::Material::finishOf(wb::FaceFinish::Brick)),
              "a brick finish is applied");

        std::stringstream brickStream;
        std::string brickError;
        check(wb::saveDocument(brick, brickStream, &brickError),
              "saving the brick file succeeds: " + brickError);
        wb::Document brickLoaded;
        check(wb::loadDocument(brickLoaded, brickStream, &brickError),
              "loading the brick file succeeds: " + brickError);
        check(brickLoaded.mesh().faceFinish(0) == wb::FaceFinish::Brick,
              "the brick finish comes back");

        check(brick.applyMaterial({0}, wb::Material::finishOf(wb::FaceFinish::Checker)),
              "a checker finish is applied");
        std::stringstream checkerStream;
        std::string checkerError;
        check(wb::saveDocument(brick, checkerStream, &checkerError),
              "saving the checker file succeeds: " + checkerError);
        wb::Document checkerLoaded;
        check(wb::loadDocument(checkerLoaded, checkerStream, &checkerError),
              "loading the checker file succeeds: " + checkerError);
        check(checkerLoaded.mesh().faceFinish(0) == wb::FaceFinish::Checker,
              "the checker finish comes back");
    }

    check(loaded.looseEdges().size() == 1, "the loose edge comes back");
    if (!loaded.looseEdges().empty()) {
        check(near(loaded.looseEdges()[0].a.x, 9.0) && near(loaded.looseEdges()[0].b.x, 11.0),
              "the loose edge keeps its endpoints");
    }

    check(loaded.guides().size() == 1, "the guide comes back");
    if (!loaded.guides().empty())
        check(near(loaded.guides()[0].b.z, 2.0), "the guide keeps its endpoints");

    check(loaded.texts().size() == 2, "the text labels come back");
    if (loaded.texts().size() == 2) {
        check(loaded.texts()[1].hasLeader, "a label keeps its leader line");
        check(near(loaded.texts()[1].anchor.x, 4.0) && near(loaded.texts()[1].anchor.y, 1.0),
              "the leader starts where it did");
        check(near(loaded.texts()[1].position.x, 4.0) &&
                  near(loaded.texts()[1].position.y, 3.0),
              "and the text keeps the point it was dragged to");
    }
    if (!loaded.texts().empty()) {
        check(loaded.texts()[0].text == "Front door", "the label text keeps its spaces, got \"" +
                                                          loaded.texts()[0].text + "\"");
        check(near(loaded.texts()[0].position.x, 1.0) &&
                  near(loaded.texts()[0].position.y, 1.5),
              "the label keeps its anchor");
    }

    check(loaded.groups().size() == 1, "the group comes back");
    if (!loaded.groups().empty()) {
        check(loaded.groups()[0].name == "Walls 2", "the group name keeps its spaces and digit, got \"" +
                                                        loaded.groups()[0].name + "\"");
        check(loaded.groups()[0].faceIds.size() == 1, "the group keeps its member face");
        if (!loaded.groups()[0].faceIds.empty() && loaded.mesh().faceCount() == 1)
            check(loaded.groupFacesForFace(0).size() == 1,
                  "the group resolves to the rebuilt face");
    }

    check(!loaded.canUndo(), "a loaded document starts with no undo history");
    check(loaded.revision() > 0, "a loaded document is ready to draw on");

    std::string meshError;
    check(loaded.mesh().validate(&meshError), "the loaded mesh is valid: " + meshError);
}

void holesRoundTrip()
{
    wb::Document original;
    original.addFace({wb::Vec3(0.0, 0.0, 0.0), wb::Vec3(10.0, 0.0, 0.0),
                      wb::Vec3(10.0, 10.0, 0.0), wb::Vec3(0.0, 10.0, 0.0)});
    original.addFace({wb::Vec3(3.0, 3.0, 0.0), wb::Vec3(7.0, 3.0, 0.0),
                      wb::Vec3(7.0, 7.0, 0.0), wb::Vec3(3.0, 7.0, 0.0)});
    original.clearHistory();

    std::stringstream stream;
    std::string error;
    check(wb::saveDocument(original, stream, &error), "saving a holed face succeeds: " + error);

    wb::Document loaded;
    check(wb::loadDocument(loaded, stream, &error), "loading a holed face succeeds: " + error);
    check(loaded.mesh().faceCount() == 2, "the ring and inner face come back");
    check(loaded.mesh().faceHasHoles(0), "the ring still has an opening");
    check(loaded.mesh().faceLoops(0).size() == 2, "the ring keeps both loops");
    const std::vector<std::vector<int>> loadedLoops = loaded.mesh().faceLoops(0);
    if (loadedLoops.size() == 2) {
        const std::vector<int>& hole = loadedLoops[1];
        check(hole.size() == 4, "the opening keeps four corners");
        bool inside = true;
        for (int vertex : hole) {
            const wb::Vec3& point = loaded.mesh().vertices()[vertex].position;
            if (point.x < 3.0 - 1e-9 || point.x > 7.0 + 1e-9 || point.y < 3.0 - 1e-9 ||
                point.y > 7.0 + 1e-9 || std::abs(point.z) > 1e-9)
                inside = false;
        }
        check(inside, "the opening keeps its position in the face");
    }
}

void malformedFilesAreRefused()
{
    const wb::Document original = makeDocument();
    wb::Document document = makeDocument();
    const int facesBefore = document.mesh().faceCount();

    const char* bad[] = {
        "",
        "not workbench\n",
        "workbench 999\n",
        "workbench 1\nface 0 0 0\n",
        "workbench 1\nface 0 0 0 1 0 0 2 0 0\n",          // collinear corners
        "workbench 1\nedge 0 0 0\n",
        "workbench 1\ntext 1 1 0\n",
        "workbench 1\nwidget 1 2 3\n",
        "workbench 1\nedge 0 0 0 0 0 0\n",
        "workbench 1\nface 0 0 0 1 0 0 1 1 0\ngroup 7 Some name\n",
        "workbench 1\nface 0 0 0 1 0 0 1 1 0\ngroup a,b Some name\n",
        "workbench 1\nface 0 0 0 1 0 0 1 1 0\ngroup 0\n",
    };

    for (const char* text : bad) {
        std::stringstream stream(text);
        std::string error;
        check(!wb::loadDocument(document, stream, &error), std::string("a bad file is refused: \"") +
                                                             text + "\"");
        check(!error.empty(), "the refusal explains itself");
        check(document.mesh().faceCount() == facesBefore,
              "a refused load leaves the open document untouched");
    }

    // The original is untouched too (makeDocument is not modified by parsing).
    check(original.mesh().faceCount() == 1, "the source document is unchanged");
}

void componentsRoundTrip()
{
    wb::Document original;
    original.addFace({wb::Vec3(0.0, 0.0, 0.0), wb::Vec3(1.0, 0.0, 0.0),
                      wb::Vec3(1.0, 1.0, 0.0), wb::Vec3(0.0, 1.0, 0.0)});
    original.addFace({wb::Vec3(3.0, 0.0, 0.0), wb::Vec3(4.0, 0.0, 0.0),
                      wb::Vec3(4.0, 1.0, 0.0), wb::Vec3(3.0, 1.0, 0.0)});
    original.createGroup({0}, "Walls");
    original.createComponent({1}, "Door");
    original.clearHistory();

    std::stringstream stream;
    std::string error;
    check(wb::saveDocument(original, stream, &error), "saving components succeeds: " + error);

    wb::Document loaded;
    check(wb::loadDocument(loaded, stream, &error), "loading components succeeds: " + error);
    check(loaded.groups().size() == 1, "the group survives beside a component");
    check(loaded.components().size() == 1, "the component comes back");
    if (!loaded.components().empty()) {
        check(loaded.components()[0].name == "Door", "the component name comes back");
        check(loaded.groupFacesForFace(1).size() == 1,
              "the component resolves to its rebuilt face");
    }
}

// A 2 x 2 x 1 box built from six drawn faces, so a push can stand a volume on
// one of its walls.
wb::Document makeBoxDocument()
{
    wb::Document document;
    document.addFace({wb::Vec3(0, 0, 0), wb::Vec3(0, 2, 0), wb::Vec3(2, 2, 0), wb::Vec3(2, 0, 0)});
    document.addFace({wb::Vec3(0, 0, 1), wb::Vec3(2, 0, 1), wb::Vec3(2, 2, 1), wb::Vec3(0, 2, 1)});
    document.addFace({wb::Vec3(0, 0, 0), wb::Vec3(2, 0, 0), wb::Vec3(2, 0, 1), wb::Vec3(0, 0, 1)});
    document.addFace({wb::Vec3(2, 2, 0), wb::Vec3(0, 2, 0), wb::Vec3(0, 2, 1), wb::Vec3(2, 2, 1)});
    document.addFace({wb::Vec3(0, 2, 0), wb::Vec3(0, 0, 0), wb::Vec3(0, 0, 1), wb::Vec3(0, 2, 1)});
    document.addFace({wb::Vec3(2, 0, 0), wb::Vec3(2, 2, 0), wb::Vec3(2, 2, 1), wb::Vec3(2, 0, 1)});
    document.clearHistory();
    return document;
}

int topFaceOf(const wb::Mesh& mesh)
{
    for (int face = 0; face < mesh.faceCount(); ++face)
        if (near(mesh.faceNormal(face).z, 1.0)) return face;
    return -1;
}

// A Ctrl push stands a volume on the face it was pulled from, and that volume
// has its own boundary corners sitting exactly on the face's. Saving must keep
// them apart: welding them into the face on load puts three faces on an edge,
// and the whole file is then refused.
void volumeStandingOnAFaceRoundTrips()
{
    wb::Document original = makeBoxDocument();
    check(original.mesh().faceCount() == 6, "the box has six faces");
    const int top = topFaceOf(original.mesh());
    check(original.extrudeFace(top, 0.5, true) >= 0, "a Ctrl push stands a volume");
    check(original.mesh().faceCount() == 11, "the volume adds four walls and a cap, got " +
                                               std::to_string(original.mesh().faceCount()));
    check(original.mesh().vertexCount() == 16, "the volume owns fresh corners, got " +
                                                 std::to_string(original.mesh().vertexCount()));

    std::stringstream stream;
    std::string error;
    check(wb::saveDocument(original, stream, &error), "saving succeeds: " + error);

    wb::Document loaded;
    check(wb::loadDocument(loaded, stream, &error), "the volume reopens: " + error);
    check(loaded.mesh().faceCount() == 11, "all eleven faces come back, got " +
                                             std::to_string(loaded.mesh().faceCount()));
    check(loaded.mesh().vertexCount() == 16, "the coincident corners stay separate, got " +
                                               std::to_string(loaded.mesh().vertexCount()));

    std::string meshError;
    check(loaded.mesh().validate(&meshError), "the loaded mesh is valid: " + meshError);
}

// Files written before the vertex table still load: their faces carry bare
// coordinates, which are welded as they always were.
void olderFilesStillLoad()
{
    const char* text = "workbench 3\n"
                       "face 0 0 0 2 0 0 2 2 0 0 2 0\n"
                       "face 2 0 0 0 0 0 0 0 1 2 0 1\n";
    std::stringstream stream(text);
    std::string error;
    wb::Document loaded;
    check(wb::loadDocument(loaded, stream, &error), "a version 3 file loads: " + error);
    check(loaded.mesh().faceCount() == 2, "both faces come back");
    check(loaded.mesh().vertexCount() == 6, "the shared corners are welded, got " +
                                                std::to_string(loaded.mesh().vertexCount()));
}

}  // namespace

/// A document under a non-ASCII name has to save and load. The wrappers take
/// UTF-8, so on Windows this is the difference between a working path and the
/// ANSI code page failing to open it.
void accentedPathRoundTrips()
{
    // Explicit UTF-8 bytes ("café") so the test does not depend on the source
    // encoding or on the platform's narrow encoding.
    const std::string name = "workbench-caf\xc3\xa9.wb";
    const std::filesystem::path directory = std::filesystem::temp_directory_path();
    const std::filesystem::path filePath = directory / name;
    std::error_code ignored;
    std::filesystem::remove(filePath, ignored);

    const std::u8string wide = filePath.u8string();
    const std::string utf8(wide.begin(), wide.end());

    const wb::Document saved = makeDocument();
    std::string error;
    check(wb::saveDocumentFile(saved, utf8, &error),
          "a document under an accented name saves: " + error);
    check(std::filesystem::exists(filePath), "the accented file is on disk");

    wb::Document loaded;
    error.clear();
    check(wb::loadDocumentFile(loaded, utf8, &error),
          "a document under an accented name loads: " + error);
    check(loaded.mesh().faceCount() == saved.mesh().faceCount(),
          "the accented file keeps its faces");
    check(loaded.texts().size() == saved.texts().size(),
          "the accented file keeps its labels");

    std::filesystem::remove(filePath, ignored);
}

int main()
{
    roundTrip();
    holesRoundTrip();
    malformedFilesAreRefused();
    componentsRoundTrip();
    volumeStandingOnAFaceRoundTrips();
    olderFilesStillLoad();
    accentedPathRoundTrips();

    if (g_failures == 0) {
        std::printf("io_test: all checks passed\n");
        return 0;
    }
    std::printf("io_test: %d failure(s)\n", g_failures);
    return 1;
}
