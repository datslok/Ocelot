#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

namespace core {

/*
 * One description of every tunable value, walked by many visitors. Each settings struct has a visit() next to it that
 * names its fields once (a label, the field, its limits and unit), and everything that needs the list of fields walks
 * that one description: the settings file, the commands, the tests of every default against its limits, later a
 * settings page. Plan and sources: docs/research/SETTINGS_COMMANDS.md.
 *
 * Labels are written for people ("Line height"); the file key is made from them (settingKey: "lineHeight"), so a
 * label is best named after its member.
 */

// When a change to a field takes effect. Start-up fields (the command pipe's name) are read once, so changing them
// live is refused; the settings file and --set still set them, before they are read.
enum class FieldApplies { Live, AtStartup };

/*
 * The limits of a number field. min and max are hard limits: values outside them are wrong (the file clamps to them,
 * the tests check every default within them). The slider covers the useful part, which may be narrower; without one
 * it uses the hard limits, so a field without finite hard limits must give a slider range.
 */
struct NumberLimits {
    double min = -std::numeric_limits<double>::infinity();
    double max = std::numeric_limits<double>::infinity();
    std::optional<double> sliderMin = std::nullopt;
    std::optional<double> sliderMax = std::nullopt;
    const char* unit = "";
    FieldApplies applies = FieldApplies::Live;

    double lowestSliderValue() const {
        return sliderMin.value_or(min);
    }

    double highestSliderValue() const {
        return sliderMax.value_or(max);
    }
};

struct IntegerLimits {
    std::int64_t min = std::numeric_limits<std::int64_t>::min();
    std::int64_t max = std::numeric_limits<std::int64_t>::max();
    std::optional<std::int64_t> sliderMin = std::nullopt;
    std::optional<std::int64_t> sliderMax = std::nullopt;
    const char* unit = "";
    FieldApplies applies = FieldApplies::Live;

    std::int64_t lowestSliderValue() const {
        return sliderMin.value_or(min);
    }

    std::int64_t highestSliderValue() const {
        return sliderMax.value_or(max);
    }
};

// Text is capped, so a settings file or command cannot make a field hold megabytes.
struct TextLimits {
    std::size_t maxBytes = 1024;
    FieldApplies applies = FieldApplies::Live;
};

/*
 * A visitor sees each field in turn and may read or change it. The public functions are what visit() calls; the types
 * that are not double, int64, bool or text (float, int, unsigned counts, enums) are converted here, once, so each
 * visitor handles only the basic kinds.
 */
class SettingsVisitor {
public:
    virtual ~SettingsVisitor() = default;

    void field(const char* label, double& value, const NumberLimits& limits) {
        visitNumber(label, value, limits);
    }

    // Seen as a double, which holds every float exactly, so looking never changes it.
    void field(const char* label, float& value, const NumberLimits& limits) {
        double seen = value;
        visitNumber(label, seen, limits);
        value = static_cast<float>(seen);
    }

    // Every integer type is seen as an int64. Its value is written back only when the visitor changed it, clamped to
    // the type's range: an unsigned count past the int64 range is not cut by being looked at.
    template <typename Integer>
        requires(std::is_integral_v<Integer> && !std::is_same_v<Integer, bool>)
    void field(const char* label, Integer& value, const IntegerLimits& limits) {
        const std::int64_t original = toInteger(value);
        std::int64_t seen = original;
        visitInteger(label, seen, limits);
        if (seen != original) {
            value = fromInteger<Integer>(seen);
        }
    }

    void field(const char* label, bool& value, FieldApplies applies = FieldApplies::Live) {
        visitBool(label, value, applies);
    }

    void field(const char* label, std::string& value, const TextLimits& limits) {
        visitText(label, value, limits);
    }

    // An enum whose values are 0, 1, 2... in the order of their names.
    template <typename Enum, std::size_t Count>
    void choice(const char* label, Enum& value, const std::array<const char*, Count>& names,
                FieldApplies applies = FieldApplies::Live) {
        int index = static_cast<int>(value);
        visitChoice(label, index, names.data(), static_cast<int>(Count), applies);
        value = static_cast<Enum>(index);
    }

    // Fields that belong together (a struct inside a struct). A visitor may skip the contents.
    void group(const char* label, const std::function<void()>& contents) {
        visitGroup(label, contents);
    }

protected:
    virtual void visitNumber(const char* label, double& value, const NumberLimits& limits) = 0;
    virtual void visitInteger(const char* label, std::int64_t& value, const IntegerLimits& limits) = 0;
    virtual void visitBool(const char* label, bool& value, FieldApplies applies) = 0;
    virtual void visitText(const char* label, std::string& value, const TextLimits& limits) = 0;

    // index is 0..count-1 on the way in; a visitor that changes it keeps it in that range.
    virtual void visitChoice(const char* label, int& index, const char* const* names, int count,
                             FieldApplies applies) = 0;

    virtual void visitGroup(const char* label, const std::function<void()>& contents) = 0;

private:
    template <typename Integer>
    static std::int64_t toInteger(Integer value) {
        if (std::cmp_greater(value, std::numeric_limits<std::int64_t>::max())) {
            return std::numeric_limits<std::int64_t>::max();
        }
        return static_cast<std::int64_t>(value);
    }

    template <typename Integer>
    static Integer fromInteger(std::int64_t value) {
        if (std::cmp_less(value, std::numeric_limits<Integer>::min())) {
            return std::numeric_limits<Integer>::min();
        }
        if (std::cmp_greater(value, std::numeric_limits<Integer>::max())) {
            return std::numeric_limits<Integer>::max();
        }
        return static_cast<Integer>(value);
    }
};

// Walks one tree of settings: usually a lambda calling visit() on a struct.
using SettingsWalk = std::function<void(SettingsVisitor&)>;

/*
 * The settings file's name for a label: its words joined in lower camel case, ASCII letters and digits only ("Line
 * height" gives "lineHeight"). Keys of nested fields are joined with dots by whoever walks them.
 */
std::string settingKey(const char* label);

} // namespace core
