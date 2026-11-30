#pragma once

#include <cstddef>
#include <memory>
#include <new>
#include <utility>
#include <vector>

namespace dom {

// A document's nodes of one type, made in chunks and never freed one by one: nothing deletes a node until JS, and the
// document frees them all at once, in a flat loop, so a tree of any depth dies without recursion. Nodes never move, so
// the adoption agency's moves keep every pointer valid. Phase 7's heap replaces it behind Document's create functions.
template <typename T>
class NodePool {
public:
    NodePool() = default;
    NodePool(const NodePool&) = delete;
    NodePool& operator=(const NodePool&) = delete;

    ~NodePool() {
        for (std::size_t chunk = 0; chunk < chunks.size(); ++chunk) {
            const std::size_t count = chunk + 1 == chunks.size() ? usedInLastChunk : nodesPerChunk;
            for (std::size_t index = 0; index < count; ++index) {
                std::destroy_at(std::launder(static_cast<T*>(chunks[chunk]->at(index))));
            }
        }
    }

    template <typename... Arguments>
    T& make(Arguments&&... arguments) {
        if (usedInLastChunk == nodesPerChunk) {
            // For overwrite: the nodes fill the bytes, so zeroing them first would be wasted.
            chunks.push_back(std::make_unique_for_overwrite<Chunk>());
            usedInLastChunk = 0;
        }
        T* node = new (chunks.back()->at(usedInLastChunk)) T(std::forward<Arguments>(arguments)...);
        ++usedInLastChunk;
        return *node;
    }

private:
    // 64 nodes a chunk, about 6 KB for elements: one allocation per 64 nodes, and at most one chunk's worth unused.
    static constexpr std::size_t nodesPerChunk = 64;

    struct Chunk {
        alignas(T) std::byte storage[sizeof(T) * nodesPerChunk];

        void* at(std::size_t index) {
            return storage + sizeof(T) * index;
        }
    };

    std::vector<std::unique_ptr<Chunk>> chunks;
    std::size_t usedInLastChunk = nodesPerChunk;
};

} // namespace dom
