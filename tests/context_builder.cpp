#include "context_builder.h"

#include "font_builder.h"

#include <stdexcept>
#include <utility>

namespace test {

namespace {

using Table = std::vector<std::uint8_t>;

// A field of a table's header: a number, or an Offset16 to a table written after the header, null when it has none.
struct Field {
    std::uint16_t value = 0;
    std::optional<Table> table = std::nullopt;
    bool offset = false;
};

Field number(std::size_t value) {
    return {.value = static_cast<std::uint16_t>(value)};
}

Field offsetTo(std::optional<Table> table) {
    return {.table = std::move(table), .offset = true};
}

// An empty table as a null offset.
Field offsetToUnlessEmpty(const Table& table) {
    return offsetTo(table.empty() ? std::nullopt : std::optional(table));
}

// The fields, then each table an offset points to, in their order.
Table withTables(const std::vector<Field>& fields) {
    ByteWriter writer;
    std::size_t next = 2 * fields.size();
    for (const Field& field : fields) {
        if (!field.offset) {
            writer.u16(field.value);
            continue;
        }
        writer.u16(field.table ? static_cast<std::uint16_t>(next) : 0);
        next += field.table ? field.table->size() : 0;
    }
    for (const Field& field : fields) {
        if (field.table) {
            writer.bytes.insert(writer.bytes.end(), field.table->begin(), field.table->end());
        }
    }
    return writer.bytes;
}

void appendValues(std::vector<Field>& fields, const std::vector<std::uint16_t>& values) {
    for (std::uint16_t value : values) {
        fields.push_back(number(value));
    }
}

void appendRecords(std::vector<Field>& fields, const std::vector<LookupRecord>& records) {
    for (const LookupRecord& record : records) {
        fields.push_back(number(record.sequenceIndex));
        fields.push_back(number(record.lookupIndex));
    }
}

void refuseContext(bool chained, bool hasContext) {
    if (!chained && hasContext) {
        throw std::invalid_argument("a context subtable has no backtrack or lookahead");
    }
}

// A context rule: glyphCount, seqLookupCount, the input, the records; a chained one each array after its count.
Table ruleBytes(bool chained, const ContextRuleFields& rule) {
    refuseContext(chained, !rule.backtrack.empty() || !rule.lookahead.empty());
    const std::size_t inputCount = rule.inputCount.value_or(static_cast<std::uint16_t>(rule.laterInput.size() + 1));
    std::vector<Field> fields;
    if (!chained) {
        fields = {number(inputCount), number(rule.records.size())};
        appendValues(fields, rule.laterInput);
        appendRecords(fields, rule.records);
        return withTables(fields);
    }
    fields.push_back(number(rule.backtrack.size()));
    appendValues(fields, rule.backtrack);
    fields.push_back(number(inputCount));
    appendValues(fields, rule.laterInput);
    fields.push_back(number(rule.lookahead.size()));
    appendValues(fields, rule.lookahead);
    fields.push_back(number(rule.records.size()));
    appendRecords(fields, rule.records);
    return withTables(fields);
}

std::optional<Table> ruleSetBytes(bool chained, const ContextRuleSetFields& set) {
    if (!set) {
        return std::nullopt;
    }
    std::vector<Field> fields = {number(set->size())};
    for (const ContextRuleFields& rule : *set) {
        fields.push_back(offsetTo(ruleBytes(chained, rule)));
    }
    return withTables(fields);
}

void appendRuleSets(std::vector<Field>& fields, bool chained, const std::vector<ContextRuleSetFields>& sets) {
    fields.push_back(number(sets.size()));
    for (const ContextRuleSetFields& set : sets) {
        fields.push_back(offsetTo(ruleSetBytes(chained, set)));
    }
}

void appendCoverages(std::vector<Field>& fields, const std::vector<Table>& coverages) {
    for (const Table& coverage : coverages) {
        fields.push_back(offsetToUnlessEmpty(coverage));
    }
}

} // namespace

std::vector<std::uint8_t> contextFormat1(bool chained, const std::vector<std::uint8_t>& coverage,
                                         const std::vector<ContextRuleSetFields>& sets) {
    std::vector<Field> fields = {number(1), offsetTo(coverage)};
    appendRuleSets(fields, chained, sets);
    return withTables(fields);
}

std::vector<std::uint8_t> contextFormat2(const ContextFormat2Fields& fields) {
    refuseContext(fields.chained, !fields.backtrackClassDef.empty() || !fields.lookaheadClassDef.empty());
    std::vector<Field> header = {number(2), offsetTo(fields.coverage)};
    if (fields.chained) {
        header.push_back(offsetToUnlessEmpty(fields.backtrackClassDef));
    }
    header.push_back(offsetToUnlessEmpty(fields.inputClassDef));
    if (fields.chained) {
        header.push_back(offsetToUnlessEmpty(fields.lookaheadClassDef));
    }
    appendRuleSets(header, fields.chained, fields.sets);
    return withTables(header);
}

std::vector<std::uint8_t> contextFormat3(const ContextFormat3Fields& fields) {
    refuseContext(fields.chained, !fields.backtrack.empty() || !fields.lookahead.empty());
    std::vector<Field> header = {number(3)};
    if (!fields.chained) {
        header.push_back(number(fields.input.size()));
        header.push_back(number(fields.records.size()));
        appendCoverages(header, fields.input);
        appendRecords(header, fields.records);
        return withTables(header);
    }
    header.push_back(number(fields.backtrack.size()));
    appendCoverages(header, fields.backtrack);
    header.push_back(number(fields.input.size()));
    appendCoverages(header, fields.input);
    header.push_back(number(fields.lookahead.size()));
    appendCoverages(header, fields.lookahead);
    header.push_back(number(fields.records.size()));
    appendRecords(header, fields.records);
    return withTables(header);
}

} // namespace test
