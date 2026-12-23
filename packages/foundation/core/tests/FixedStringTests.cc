#include <catch2/catch_test_macros.hpp>

#include <foundation/core/FixedString.hh>

#include <algorithm>
#include <cstddef>
#include <span>
#include <string_view>

namespace
{
    using Text = foundation::core::FixedString<8U>;

    [[nodiscard]] bool unusedBytesAreZero(Text const &text)
    {
        const std::span storage{text.data(), Text::capacity()};
        return std::ranges::all_of(storage.subspan(text.size()), [](char ch) { return ch == '\0'; });
    }
} // namespace

TEST_CASE("FixedString is empty by default", "[foundation][fixed_string][unit]")
{
    const Text text{};
    REQUIRE(text.empty());
    REQUIRE(text.size() == 0U);
    REQUIRE(text.view().empty());
    STATIC_REQUIRE(Text::capacity() == 8U);
}

TEST_CASE("FixedString accepts text up to its capacity", "[foundation][fixed_string][unit]")
{
    Text text{};
    REQUIRE(text.assign("12345678"));
    REQUIRE(text.size() == 8U);
    REQUIRE(text.view() == "12345678");

    REQUIRE(text.assign(""));
    REQUIRE(text.empty());
}

TEST_CASE("FixedString keeps its value when new text does not fit", "[foundation][fixed_string][unit]")
{
    Text text{};
    REQUIRE(text.assign("previous"));
    REQUIRE_FALSE(text.assign("123456789"));
    REQUIRE(text.view() == "previous");
}

TEST_CASE("FixedString leaves no remains of longer text", "[foundation][fixed_string][unit]")
{
    // Passwords are stored in this type, so old characters must not survive.
    Text text{};
    REQUIRE(text.assign("password"));

    SECTION("after a shorter assignment")
    {
        REQUIRE(text.assign("ab"));
        REQUIRE(text.view() == "ab");
        REQUIRE(unusedBytesAreZero(text));
    }
    SECTION("after clear")
    {
        text.clear();
        REQUIRE(text.empty());
        REQUIRE(unusedBytesAreZero(text));
    }
}

TEST_CASE("FixedString compares contents including length", "[foundation][fixed_string][unit]")
{
    Text left{};
    Text right{};
    REQUIRE(left == right);

    REQUIRE(left.assign("abc"));
    REQUIRE_FALSE(left == right);
    REQUIRE(right.assign("abc"));
    REQUIRE(left == right);

    // A trailing zero byte is data, not padding.
    REQUIRE(right.assign(std::string_view{"abc\0", 4U}));
    REQUIRE(right.size() == 4U);
    REQUIRE_FALSE(left == right);
}
