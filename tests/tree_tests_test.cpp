#include "test.h"

#include "tree_tests.h"

#include <string>
#include <vector>

// The reader of WPT's tree construction tests and the runner's bookkeeping, on small hand-written .dat texts, so a
// misread shows here rather than as a pass count gone wrong.

TEST(treeTestReaderSplitsATestIntoItsSections) {
    const std::vector<test::TreeTest> tests = test::readTreeTests(R"(#data
<p>One
#errors
(1,3): expected-doctype-but-got-start-tag
#document
| <html>
|   <head>
|   <body>
|     <p>
|       "One"
)");
    REQUIRE_EQUAL(tests.size(), 1u);
    CHECK_EQUAL(tests[0].number, 1u);
    CHECK_EQUAL(tests[0].data, "<p>One");
    CHECK(!tests[0].fragmentContext.has_value());
    CHECK(tests[0].scripting == test::Scripting::both);
    CHECK_EQUAL(tests[0].document, "| <html>\n|   <head>\n|   <body>\n|     <p>\n|       \"One\"\n");
}

// A blank line and #data start the next test; the blank line belongs to neither.
TEST(treeTestReaderSplitsTestsAtABlankLineAndData) {
    const std::vector<test::TreeTest> tests = test::readTreeTests(R"(#data
a
#errors
#document
| "a"

#data
b
#errors
#new-errors
(1:1) x
#document
| "b"
)");
    REQUIRE_EQUAL(tests.size(), 2u);
    CHECK_EQUAL(tests[0].document, "| \"a\"\n");
    CHECK_EQUAL(tests[1].number, 2u);
    CHECK_EQUAL(tests[1].data, "b");
    CHECK_EQUAL(tests[1].document, "| \"b\"\n");
}

// Data and text may span lines, and a text's blank line is no test boundary: only a blank line before #data is. In
// the expected tree, the last section, a text line that looks like a heading is text.
TEST(treeTestReaderKeepsLinesInsideDataAndText) {
    const std::vector<test::TreeTest> tests = test::readTreeTests(R"(#data
<pre>x

y
#errors
#document
| <pre>
|   "x

#errors
y"
)");
    REQUIRE_EQUAL(tests.size(), 1u);
    CHECK_EQUAL(tests[0].data, "<pre>x\n\ny");
    CHECK_EQUAL(tests[0].document, "| <pre>\n|   \"x\n\n#errors\ny\"\n");
}

// WPT's #description comes before #data and starts its test; its text is not the data.
TEST(treeTestReaderStartsATestAtItsDescription) {
    const std::vector<test::TreeTest> tests = test::readTreeTests(R"(#data
a
#errors
#document
| "a"

#description
why this test
#data
b
#errors
#document
| "b"
)");
    REQUIRE_EQUAL(tests.size(), 2u);
    CHECK_EQUAL(tests[1].data, "b");
}

TEST(treeTestReaderReadsTheFragmentContextAndScriptingFlag) {
    const std::vector<test::TreeTest> tests = test::readTreeTests(R"(#data
a
#errors
#document-fragment
svg path
#document
| "a"

#data
b
#errors
#script-on
#document
| "b"

#data
c
#errors
#script-off
#document
| "c"
)");
    REQUIRE_EQUAL(tests.size(), 3u);
    CHECK_EQUAL(tests[0].fragmentContext.value_or(""), "svg path");
    CHECK(tests[1].scripting == test::Scripting::on);
    CHECK(tests[2].scripting == test::Scripting::off);
}

// A test with neither flag runs with scripting off and on, as the format's README asks.
TEST(treeTestRunsFollowTheScriptingFlag) {
    CHECK_EQUAL(test::scriptingRuns(test::Scripting::both), (std::vector<bool>{false, true}));
    CHECK_EQUAL(test::scriptingRuns(test::Scripting::on), std::vector<bool>{true});
    CHECK_EQUAL(test::scriptingRuns(test::Scripting::off), std::vector<bool>{false});
    CHECK_EQUAL(test::runName("tests1.dat", 12, true), "tests1.dat 12 script-on");
    CHECK_EQUAL(test::runName("tests1.dat", 12, false), "tests1.dat 12 script-off");
}

// The list must match the runs that pass both ways: a listed run failing is a regression, a passing run not listed
// is progress the list must take in.
TEST(treeTestListDifferencesNameEachWay) {
    const std::vector<std::string> passing = {"b 1 script-on", "a 1 script-off"};
    const std::vector<std::string> listed = {"a 1 script-off", "c 2 script-off"};
    CHECK_EQUAL(test::listDifferences(passing, listed),
                (std::vector<std::string>{"now fails: c 2 script-off", "passes, not listed: b 1 script-on"}));
    CHECK(test::listDifferences(listed, listed).empty());
}
