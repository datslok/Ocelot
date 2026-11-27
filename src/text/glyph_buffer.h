#pragma once

#include "text/shaping_glyph.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace text {

/*
 * A run's glyphs as a substitution pass reads and writes them, HarfBuzz's hb_buffer_t (hb-buffer.hh): an input read
 * from a position, and an output of what the pass has written, which at its end becomes the next pass's input. A
 * contextual lookup matches what is behind in the output and what is ahead in the input, and moves the position back
 * and forth to apply nested lookups (moveTo). Both lists are kept between runs, so shaping allocates only as runs grow.
 */
class GlyphBuffer {
public:
    // The glyphs between passes: the run as it was made, then as the last finished pass left it.
    std::vector<ShapingGlyph>& glyphs() {
        return input;
    }

    const std::vector<ShapingGlyph>& glyphs() const {
        return input;
    }

    // A pass starts at the first glyph with nothing written.
    void startPass() {
        output.clear();
        position = 0;
    }

    // Whatever is left unread is copied across, and the output becomes the glyphs (hb_buffer_t::sync).
    void finishPass() {
        output.insert(output.end(), input.begin() + std::ptrdiff_t(position), input.end());
        std::swap(input, output);
        output.clear();
        position = 0;
    }

    bool atEnd() const {
        return position >= input.size();
    }

    // The glyph the pass is at; reading it at the end is the caller's bug.
    ShapingGlyph& current() {
        if (atEnd()) {
            throw std::out_of_range("no current glyph at the end of the input");
        }
        return input[position];
    }

    const ShapingGlyph& current() const {
        if (atEnd()) {
            throw std::out_of_range("no current glyph at the end of the input");
        }
        return input[position];
    }

    // Where the pass is in the input (hb_buffer_t::idx).
    std::size_t at() const {
        return position;
    }

    // The whole input, read and unread: a ligature matches and changes the glyphs ahead of the position in place.
    std::span<ShapingGlyph> inputGlyphs() {
        return input;
    }

    std::span<const ShapingGlyph> inputGlyphs() const {
        return input;
    }

    // What the pass has written so far (out_info), its glyphs behind.
    std::span<const ShapingGlyph> written() const {
        return output;
    }

    std::size_t writtenCount() const {
        return output.size();
    }

    // A glyph written; the position stays (output_glyph).
    void write(const ShapingGlyph& glyph) {
        output.push_back(glyph);
    }

    // The input up to `to` read without being written: what the caller wrote in its place stands for it.
    void skipTo(std::size_t to) {
        if (to < position || to > input.size()) {
            throw std::out_of_range("skipping outside the unread input");
        }
        position = to;
    }

    // The current glyph written as it is and passed (next_glyph).
    void copyCurrent() {
        output.push_back(current());
        ++position;
    }

    void moveTo(std::size_t place);

private:
    std::vector<ShapingGlyph> input;
    std::vector<ShapingGlyph> output;
    std::size_t position = 0;
};

/*
 * The pass moved to `place`, counted over the output and then the unread input as one sequence (hb_buffer_t::move_to):
 * forward, the input's glyphs up to it are written as they are; back, the output's last glyphs go back in front of
 * the position, into slots already read, the input shifted forward when too few were (shift_forward). A place past
 * the sequence is the caller's bug.
 */
inline void GlyphBuffer::moveTo(std::size_t place) {
    const std::size_t unread = input.size() - position;
    if (place > output.size() + unread) {
        throw std::out_of_range("moving past the end of the glyphs");
    }
    if (place > output.size()) {
        const std::size_t count = place - output.size();
        const auto from = input.begin() + std::ptrdiff_t(position);
        output.insert(output.end(), from, from + std::ptrdiff_t(count));
        position += count;
        return;
    }
    const std::size_t count = output.size() - place;
    if (position < count) {
        input.insert(input.begin() + std::ptrdiff_t(position), count - position, ShapingGlyph{});
        position = count;
    }
    position -= count;
    std::copy(output.begin() + std::ptrdiff_t(place), output.end(), input.begin() + std::ptrdiff_t(position));
    output.resize(place);
}

} // namespace text
