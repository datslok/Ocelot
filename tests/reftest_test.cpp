#include "ahem_font_files.h"
#include "reftest.h"
#include "temp_folder.h"
#include "test.h"

#include "app/browser_settings.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

// The reference test runner (docs/research/REFTESTS.md) on pages written into a temp folder, in Ahem: "<p>a</p>" and
// "<p>ab</p>" differ by one 16 px square, whose top is 0.2 px into a row (baseline 13, ascent 12.8): 17 rows of 16,
// 272 pixels, the 15 whole rows off by 255.

namespace {

struct Pages {
    void write(std::string_view name, std::string_view markup) const {
        std::ofstream(folder.path / name, std::ios::binary) << markup;
    }

    test::ReftestResult run(std::string_view name) {
        return test::runReftest(folder.path / name, settings, ahem, folder.path / "failures");
    }

    test::TempFolder folder{"ocelot-reftest-test"};
    app::BrowserSettings settings;
    test::AhemFontFiles ahem;
};

constexpr std::string_view one = "<p>a</p>";
constexpr std::string_view two = "<p>ab</p>";

} // namespace

TEST(reftestPassesAPageMatchingItsReference) {
    Pages pages;
    pages.write("ref.html", one);
    pages.write("test.html", "<link rel=match href=ref.html><p>a</p>");
    const test::ReftestResult result = pages.run("test.html");
    CHECK(result.isTest);
    CHECK(result.passed);
    CHECK_EQUAL(result.message, "");
    CHECK(!std::filesystem::exists(pages.folder.path / "failures"));
}

// A page naming no references is only a reference.
TEST(reftestSkipsAPageWithoutReferences) {
    Pages pages;
    pages.write("ref.html", one);
    const test::ReftestResult result = pages.run("ref.html");
    CHECK(!result.isTest);
}

// A failing pair says how far apart, and leaves the test's, the reference's and a heatmap to look at.
TEST(reftestFailsAPageDifferingFromItsReference) {
    Pages pages;
    pages.write("ref.html", two);
    pages.write("test.html", "<link rel=match href=ref.html><p>a</p>");
    const test::ReftestResult result = pages.run("test.html");
    CHECK(result.isTest);
    CHECK(!result.passed);
    const std::string expected = "test.html should match ref.html: largest difference 255, 272 pixels differing";
    CHECK_EQUAL(result.message.substr(0, expected.size()), expected);
    CHECK(std::filesystem::exists(pages.folder.path / "failures" / "test.actual.png"));
    CHECK(std::filesystem::exists(pages.folder.path / "failures" / "test.ref.expected.png"));
    CHECK(std::filesystem::exists(pages.folder.path / "failures" / "test.ref.diff.png"));
}

TEST(reftestPassesAPageDifferingFromAMismatch) {
    Pages pages;
    pages.write("other.html", two);
    pages.write("test.html", "<link rel=mismatch href=other.html><p>a</p>");
    CHECK(pages.run("test.html").passed);
    pages.write("same.html", one);
    pages.write("test.html", "<link rel=mismatch href=same.html><p>a</p>");
    const test::ReftestResult result = pages.run("test.html");
    CHECK(!result.passed);
    CHECK(result.message.starts_with("test.html should differ from same.html"));
}

// WPT's rule: with match references at least one matches; with mismatch ones, all differ. The one deciding comes
// first, so a rule taking only the last reference fails.
TEST(reftestNeedsOneMatchAndEveryMismatch) {
    Pages pages;
    pages.write("one.html", one);
    pages.write("two.html", two);
    pages.write("either.html", "<link rel=match href=one.html><link rel=match href=two.html><p>a</p>");
    CHECK(pages.run("either.html").passed);
    pages.write("neither.html", "<link rel=mismatch href=one.html><link rel=mismatch href=two.html><p>a</p>");
    CHECK(!pages.run("neither.html").passed);
}

// The rel exactly, an href needed, and the href resolved against the page's folder.
TEST(reftestFindsReferencesAsTheManifest) {
    Pages pages;
    std::filesystem::create_directories(pages.folder.path / "refs");
    pages.write("refs/one.html", one);
    pages.write("test.html", "<link rel=MATCH href=refs/one.html><link rel=match><p>a</p>");
    CHECK(!pages.run("test.html").isTest);
    // A leading space would name a folder " refs"; the dots are resolved apart, as they would hide it.
    for (const char* href : {" refs/one.html ", "refs/../refs/one.html"}) {
        pages.write("test.html", std::string("<link rel=match href='") + href + "'><p>a</p>");
        const test::ReftestResult result = pages.run("test.html");
        CHECK(result.isTest);
        CHECK_EQUAL(result.message, "");
        CHECK(result.passed);
    }
}

// Within fuzzy they match; outside its ranges they do not.
TEST(reftestMatchesWithinFuzzy) {
    Pages pages;
    pages.write("ref.html", two);
    pages.write("test.html", "<meta name=fuzzy content='255;272'><link rel=match href=ref.html><p>a</p>");
    CHECK(pages.run("test.html").passed);
    pages.write("test.html", "<meta name=fuzzy content='255;271'><link rel=match href=ref.html><p>a</p>");
    CHECK(!pages.run("test.html").passed);
}

// A reference's own fuzzy over the one without a prefix; others take the unprefixed one.
TEST(reftestTakesAReferencesOwnFuzzy) {
    Pages pages;
    pages.write("ref.html", two);
    const std::string page = "<link rel=match href=ref.html><p>a</p>";
    pages.write("test.html", "<meta name=fuzzy content='0;0'><meta name=fuzzy content='ref.html:255;272'>" + page);
    CHECK(pages.run("test.html").passed);
    pages.write("test.html", "<meta name=fuzzy content='255;272'><meta name=fuzzy content='ref.html:0;0'>" + page);
    CHECK(!pages.run("test.html").passed);
}

// The manifest's errors fail the test, naming it.
TEST(reftestRefusesBadFuzzy) {
    Pages pages;
    pages.write("ref.html", one);
    pages.write("test.html", "<meta name=fuzzy content='1;2;3'><link rel=match href=ref.html><p>a</p>");
    test::ReftestResult result = pages.run("test.html");
    CHECK(result.isTest);
    CHECK(!result.passed);
    CHECK_EQUAL(result.message, "test.html: Malformed fuzzy value 1;2;3");
    pages.write("test.html", "<meta name=fuzzy content='other.html:1;2'><link rel=match href=ref.html><p>a</p>");
    result = pages.run("test.html");
    CHECK(result.message.ends_with("other.html doesn't correspond to a reference"));
    const std::string twoFuzzies = "<meta name=fuzzy content='1;2'><meta name=fuzzy content='3;4'>";
    pages.write("test.html", twoFuzzies + "<link rel=match href=ref.html><p>a</p>");
    CHECK_EQUAL(pages.run("test.html").message, "test.html: Got multiple fuzzy values for key None");
}

// A reference that cannot be read fails the test, naming it.
TEST(reftestNamesAMissingReference) {
    Pages pages;
    pages.write("test.html", "<link rel=match href=missing.html><p>a</p>");
    const test::ReftestResult result = pages.run("test.html");
    CHECK(!result.passed);
    CHECK(result.message.starts_with("Could not read "));
}
