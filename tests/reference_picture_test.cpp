#include "reference_picture.h"
#include "temp_folder.h"
#include "test.h"

#include "base/pixel_buffer.h"

#include <cstdint>
#include <filesystem>
#include <string>

// Reference checks, in a folder of their own: a missing reference fails and saves the picture to look at; saving makes
// the reference; a match passes; a difference fails and saves the picture and a heatmap; a size change fails.

namespace {

// The bodies run as tests of their own (test::runTest), which take plain functions, so they share these.
test::ReferenceFolders folders;
base::PixelBuffer picture;

// Each sets the saving mode it needs and puts back the run's, so a run saving references does not change them.
void checkPicture() {
    const bool saving = test::setSavingReferences(false);
    test::checkReferencePicture(picture, "square", folders, __FILE__, __LINE__);
    test::setSavingReferences(saving);
}

void savePicture() {
    const bool saving = test::setSavingReferences(true);
    test::checkReferencePicture(picture, "square", folders, __FILE__, __LINE__);
    test::setSavingReferences(saving);
}

base::PixelBuffer grey(int width, int height, std::uint8_t level) {
    base::PixelBuffer made(width, height);
    made.fill(made.bounds(), base::rgb(level, level, level));
    return made;
}

bool runsClean(test::TestFunction body) {
    return test::runTest({.name = "body", .function = body, .file = __FILE__, .line = __LINE__}).failures.empty();
}

std::string firstFailure(test::TestFunction body) {
    const test::Outcome outcome = test::runTest({.name = "body", .function = body, .file = __FILE__, .line = __LINE__});
    return outcome.failures.empty() ? "" : outcome.failures.front();
}

} // namespace

TEST(referencePictureMissingFailsAndSavesThePicture) {
    const test::TempFolder temp("ocelot-reference-missing");
    folders = {.references = temp.path / "references", .failures = temp.path / "failures"};
    picture = grey(3, 2, 90);
    CHECK(firstFailure(checkPicture).find("no reference") != std::string::npos);
    CHECK(std::filesystem::exists(folders.failures / "square.png"));
    CHECK(!std::filesystem::exists(folders.references / "square.png"));
}

TEST(referencePictureSavedThenMatches) {
    const test::TempFolder temp("ocelot-reference-saved");
    folders = {.references = temp.path / "references", .failures = temp.path / "failures"};
    picture = grey(3, 2, 90);
    CHECK(runsClean(savePicture));
    CHECK(std::filesystem::exists(folders.references / "square.png"));
    CHECK(runsClean(checkPicture));
    CHECK(!std::filesystem::exists(folders.failures));
}

TEST(referencePictureDifferenceFailsWithAHeatmap) {
    const test::TempFolder temp("ocelot-reference-differs");
    folders = {.references = temp.path / "references", .failures = temp.path / "failures"};
    picture = grey(3, 2, 90);
    CHECK(runsClean(savePicture));
    picture = grey(3, 2, 99);
    CHECK(firstFailure(checkPicture).find("6 pixels, 6 past the tolerance, at most 9 steps") != std::string::npos);
    CHECK(std::filesystem::exists(folders.failures / "square.png"));
    CHECK(std::filesystem::exists(folders.failures / "square-heatmap.png"));
}

TEST(referencePictureSizeChangeFails) {
    const test::TempFolder temp("ocelot-reference-size");
    folders = {.references = temp.path / "references", .failures = temp.path / "failures"};
    picture = grey(3, 2, 90);
    CHECK(runsClean(savePicture));
    picture = grey(2, 3, 90);
    CHECK(firstFailure(checkPicture).find("is 2 by 3, its reference 3 by 2") != std::string::npos);
}
