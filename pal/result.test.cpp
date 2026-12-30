#include <pal/result.hpp>
#include <pal/test.hpp>
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <string_view>
#include <tuple>
#include <type_traits>

namespace
{

struct unformattable
{
};

} // namespace

template <>
struct std::formatter<unformattable>
{
	static constexpr auto parse (std::format_parse_context &ctx)
	{
		return ctx.begin();
	}

	static std::format_context::iterator format (const unformattable &, std::format_context &)
	{
		throw std::format_error("unformattable");
	}
};

namespace
{

TEST_CASE("result")
{
	SECTION("make_unexpected")
	{
		auto u = pal::make_unexpected(std::errc::not_enough_memory);
		CHECK(u.error() == std::errc::not_enough_memory);
	}

	SECTION("make_unexpected into result")
	{
		pal::result<int> r = pal::make_unexpected(std::errc::not_enough_memory);
		REQUIRE_FALSE(r.has_value());
		CHECK(r.error() == std::errc::not_enough_memory);
	}

	SECTION("result is expected")
	{
		static_assert(std::is_same_v<pal::result<int>, std::expected<int, std::error_code>>);

		static_assert(std::is_same_v<pal::result<void>, std::expected<void, std::error_code>>);
	}

	SECTION("or_throw")
	{
		CHECK(*(pal::result<std::unique_ptr<int>>{std::make_unique<int>(1)} | pal::or_throw("test")) == 1);
		CHECK(*(pal::result<std::unique_ptr<int>>{std::make_unique<int>(1)} | pal::or_throw("{}", 2)) == 1);
		CHECK_NOTHROW(pal::result<void>{} | pal::or_throw("test"));
		CHECK_NOTHROW(pal::result<void>{} | pal::or_throw("{}", 2));
	}

	SECTION("or_throw: error")
	{
		const auto check = [](std::string_view what, auto f)
		{
			try
			{
				f();
				FAIL("no exception");
			}
			catch (const std::system_error &e)
			{
				CHECK(e.code() == std::errc::not_enough_memory);
				CHECK(e.what() == std::format("{}: {}", what, e.code().message()));
			}
		};
		const auto fail = []<typename T>(std::type_identity<T>)
		{
			return pal::result<T>{pal::make_unexpected(std::errc::not_enough_memory)};
		};
		constexpr std::type_identity<int> value{};
		constexpr std::type_identity<void> no_value{};

		check("{} text", [&] { std::ignore = fail(value) | pal::or_throw("{{}} text"); });
		check("{} text", [&] { fail(no_value) | pal::or_throw("{{}} text"); });
		check("1 text", [&] { std::ignore = fail(value) | pal::or_throw("{} text", 1); });
		check("1 text", [&] { fail(no_value) | pal::or_throw("{} {}", 1, "text"); });
	}

	SECTION("or_throw: format only on error")
	{
		CHECK((pal::result<int>{1} | pal::or_throw("{}", unformattable{})) == 1);
		CHECK_THROWS_AS(
			pal::result<int>{pal::make_unexpected(std::errc::not_enough_memory)}
				| pal::or_throw("{}", unformattable{}),
			std::format_error
		);
	}
}

} // namespace
