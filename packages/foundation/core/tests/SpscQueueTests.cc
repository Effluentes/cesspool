#include <catch2/catch_test_macros.hpp>

#include <foundation/core/SpscQueue.hh>

TEST_CASE("A full SPSC queue refuses new entries and keeps the order", "[foundation][unit]")
{
    foundation::core::SpscQueue<int, 2U> queue;
    REQUIRE(queue.push(1));
    REQUIRE(queue.push(2));
    REQUIRE_FALSE(queue.push(3));
    CHECK(queue.pop() == 1);
    REQUIRE(queue.push(3));
    CHECK(queue.pop() == 2);
    CHECK(queue.pop() == 3);
    CHECK_FALSE(queue.pop());
}
