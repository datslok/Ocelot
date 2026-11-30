#include "test.h"

#include "dom/node_pool.h"

#include <vector>

// The pool a document keeps its nodes in: each made in place, never moved, destroyed once when the pool goes.

namespace {

struct Counted {
    explicit Counted(int& liveCount) : live(liveCount) {
        ++live;
    }
    ~Counted() {
        --live;
    }
    Counted(const Counted&) = delete;
    Counted& operator=(const Counted&) = delete;

    int& live;
};

} // namespace

TEST(nodePoolDestroysEachNodeOnceAcrossChunks) {
    // 130 is two full chunks of 64 and two in a third: the last chunk's count differs from the others'.
    int live = 0;
    {
        dom::NodePool<Counted> pool;
        for (int index = 0; index < 130; ++index) {
            pool.make(live);
        }
        CHECK_EQUAL(live, 130);
    }
    CHECK_EQUAL(live, 0);
}

TEST(nodePoolNodesNeverMove) {
    int live = 0;
    dom::NodePool<Counted> pool;
    std::vector<const Counted*> addresses;
    for (int index = 0; index < 200; ++index) {
        addresses.push_back(&pool.make(live));
    }
    for (const Counted* node : addresses) {
        CHECK(&node->live == &live);
    }
}

TEST(nodePoolOfNothingDestroysNothing) {
    int live = 0;
    {
        dom::NodePool<Counted> pool;
    }
    CHECK_EQUAL(live, 0);
}
