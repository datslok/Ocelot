#pragma once

namespace dom {

// A link inside the tree: a plain pointer that owns nothing, since the document owns every node. Every link goes
// through this one type, so when phase 7's garbage-collected heap arrives, the links' width (Blink's and Ladybird's
// 4-byte offsets) and the collector's rewriting change here alone (docs/research/TREE_BUILDER.md).
template <typename T>
class TreePointer {
public:
    TreePointer() = default;
    TreePointer(T* target) : pointer(target) {}

    T* get() const {
        return pointer;
    }
    T* operator->() const {
        return pointer;
    }
    T& operator*() const {
        return *pointer;
    }
    explicit operator bool() const {
        return pointer != nullptr;
    }

private:
    T* pointer = nullptr;
};

} // namespace dom
