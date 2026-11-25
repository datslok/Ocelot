#include "test.h"

#include "core/settings_visitor.h"

#include <array>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace {

enum class Fruit { Apple, Pear, Plum };
constexpr std::array<const char*, 3> fruitNames = {"Apple", "Pear", "Plum"};

// Writes down each field it sees as "kind label=value", and sets a field when told to, by label.
class RecordingVisitor : public core::SettingsVisitor {
public:
    std::vector<std::string> seen;
    std::map<std::string, double> numbersToSet;
    std::map<std::string, std::int64_t> integersToSet;
    std::map<std::string, std::string> textsToSet;

protected:
    void visitNumber(const char* label, double& value, const core::NumberLimits&) override {
        seen.push_back(std::string("number ") + label + "=" + std::to_string(value));
        if (numbersToSet.contains(label)) {
            value = numbersToSet[label];
        }
    }

    void visitInteger(const char* label, std::int64_t& value, const core::IntegerLimits&) override {
        seen.push_back(std::string("integer ") + label + "=" + std::to_string(value));
        if (integersToSet.contains(label)) {
            value = integersToSet[label];
        }
    }

    void visitBool(const char* label, bool& value, core::FieldApplies) override {
        seen.push_back(std::string("bool ") + label + "=" + (value ? "true" : "false"));
        value = !value;
    }

    void visitChoice(const char* label, int& index, const char* const* names, int count, core::FieldApplies) override {
        seen.push_back(std::string("choice ") + label + "=" + names[index] + " of " + std::to_string(count));
        index = (index + 1) % count;
    }

    void visitText(const char* label, std::string& value, const core::TextLimits&) override {
        seen.push_back(std::string("text ") + label + "=" + value);
        if (textsToSet.contains(label)) {
            value = textsToSet[label];
        }
    }

    void visitGroup(const char* label, const std::function<void()>& contents) override {
        seen.push_back(std::string("group ") + label);
        contents();
        seen.push_back(std::string("end ") + label);
    }
};

struct Example {
    double zoom = 1.5;
    int tabs = 3;
    bool sound = true;
    Fruit fruit = Fruit::Pear;
    std::string home = "about:blank";
};

void visit(Example& example, core::SettingsVisitor& visitor) {
    visitor.group("Window", [&] {
        visitor.field("Zoom", example.zoom, {.min = 0.25, .max = 5});
        visitor.field("Tabs", example.tabs, {.min = 1, .max = 100});
    });
    visitor.field("Sound", example.sound);
    visitor.choice("Fruit", example.fruit, fruitNames);
    visitor.field("Home", example.home, {.maxBytes = 2048});
}

} // namespace

TEST(settingKeysAreTheWordsOfTheLabelInLowerCamelCase) {
    CHECK_EQUAL(core::settingKey("Strength"), "strength");
    CHECK_EQUAL(core::settingKey("Paper white"), "paperWhite");
    CHECK_EQUAL(core::settingKey("Max levels"), "maxLevels");
    CHECK_EQUAL(core::settingKey("Ticks per second"), "ticksPerSecond");
}

// A leading abbreviation is lowered whole; later ones keep their capitals, so "Target FPS" stays readable.
TEST(settingKeysLowerALeadingAbbreviationAndKeepLaterOnes) {
    CHECK_EQUAL(core::settingKey("GPU validation"), "gpuValidation");
    CHECK_EQUAL(core::settingKey("Target FPS"), "targetFPS");
}

TEST(settingKeysDropEverythingButAsciiLettersAndDigits) {
    CHECK_EQUAL(core::settingKey("Fade (seconds)"), "fadeSeconds");
    CHECK_EQUAL(core::settingKey("(Cache) size"), "cacheSize");
    CHECK_EQUAL(core::settingKey("Caf\xC3\xA9 count 2"), "cafCount2");
    CHECK_EQUAL(core::settingKey("Line height"), "lineHeight");
}

TEST(aVisitorSeesEveryFieldOnceInOrderWithGroupsAroundTheirContents) {
    Example example;
    RecordingVisitor visitor;
    visit(example, visitor);
    const std::vector<std::string> expected = {"group Window",         "number Zoom=1.500000", "integer Tabs=3",
                                               "end Window",           "bool Sound=true",      "choice Fruit=Pear of 3",
                                               "text Home=about:blank"};
    CHECK(visitor.seen == expected);
}

TEST(aVisitorChangesFieldsOfEveryKind) {
    Example example;
    RecordingVisitor visitor;
    visitor.numbersToSet["Zoom"] = 2.25;
    visitor.integersToSet["Tabs"] = 7;
    visitor.textsToSet["Home"] = "https://example.com/";
    visit(example, visitor);
    CHECK_EQUAL(example.zoom, 2.25);
    CHECK_EQUAL(example.tabs, 7);
    CHECK_EQUAL(example.sound, false);
    CHECK(example.fruit == Fruit::Plum);
    CHECK_EQUAL(example.home, "https://example.com/");
}

// A float is seen as a double, which holds every float exactly, so it comes back unchanged.
TEST(aFloatFieldIsSeenAsANumberAndKeepsItsExactValue) {
    float value = 0.1F;
    RecordingVisitor visitor;
    visitor.field("Value", value, {});
    CHECK_EQUAL(visitor.seen.size(), std::size_t{1});
    CHECK(value == 0.1F);
    visitor.numbersToSet["Value"] = 0.5;
    visitor.field("Value", value, {});
    CHECK(value == 0.5F);
}

// A byte count past the largest int64 is seen as that largest value, and kept as it was unless the visitor changes it.
TEST(anUnsignedFieldPastTheIntegerRangeIsKeptUnlessChanged) {
    std::uint64_t huge = std::numeric_limits<std::uint64_t>::max() - 5;
    RecordingVisitor visitor;
    visitor.field("Bytes", huge, {});
    CHECK_EQUAL(huge, std::numeric_limits<std::uint64_t>::max() - 5);
    CHECK_EQUAL(visitor.seen[0], "integer Bytes=" + std::to_string(std::numeric_limits<std::int64_t>::max()));
    visitor.integersToSet["Bytes"] = 4096;
    visitor.field("Bytes", huge, {});
    CHECK_EQUAL(huge, std::uint64_t{4096});
}

TEST(aNegativeValueForAnUnsignedFieldBecomesZero) {
    std::uint64_t bytes = 10;
    RecordingVisitor visitor;
    visitor.integersToSet["Bytes"] = -3;
    visitor.field("Bytes", bytes, {});
    CHECK_EQUAL(bytes, std::uint64_t{0});
}

// An int is seen as an int64; a value past the int's range is clamped to it, never wrapped.
TEST(anIntFieldClampsAValuePastItsRange) {
    int count = 5;
    RecordingVisitor visitor;
    visitor.integersToSet["Count"] = std::int64_t{1} << 40;
    visitor.field("Count", count, {});
    CHECK_EQUAL(count, std::numeric_limits<int>::max());
    visitor.integersToSet["Count"] = -(std::int64_t{1} << 40);
    visitor.field("Count", count, {});
    CHECK_EQUAL(count, std::numeric_limits<int>::min());
}

TEST(sliderRangesDefaultToTheHardLimits) {
    const core::NumberLimits number = {.min = 0, .max = 4};
    CHECK_EQUAL(number.lowestSliderValue(), 0.0);
    CHECK_EQUAL(number.highestSliderValue(), 4.0);
    const core::IntegerLimits integer = {.min = 1, .max = 9, .sliderMax = 5};
    CHECK_EQUAL(integer.lowestSliderValue(), std::int64_t{1});
    CHECK_EQUAL(integer.highestSliderValue(), std::int64_t{5});
}
