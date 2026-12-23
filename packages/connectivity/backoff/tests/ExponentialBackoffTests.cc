#include <catch2/catch_test_macros.hpp>

#include <connectivity/backoff/ExponentialBackoff.hh>

#include <chrono>
#include <cstddef>

namespace
{
    using namespace std::chrono_literals;
} // namespace

TEST_CASE("Backoff grows to its limit and stays inside the jitter range", "[connectivity][backoff][unit]")
{
    connectivity::ExponentialBackoff policy{1s, 60s};
    REQUIRE(policy.next(0U) == 500ms);
    REQUIRE(policy.next(0U) == 1s);
    REQUIRE(policy.next(0U) == 2s);
    for (std::size_t index = 0U; index < 40U; ++index)
    {
        const auto delay = policy.next(0xFFFFFFFFU);
        REQUIRE(delay >= 2s);
        REQUIRE(delay <= 60s);
    }
    policy.reset();
    REQUIRE(policy.next(0U) == 500ms);
}
