#pragma once

/**
 * \file pal/result.hpp
 * Convenience types pal::result<T>, pal::unexpected and pal::or_throw
 */

#include <expected>
#include <format>
#include <system_error>
#include <tuple>
#include <utility>

namespace pal
{

template <typename T>
using result = std::expected<T, std::error_code>;

using unexpected = std::unexpected<std::error_code>;

inline unexpected make_unexpected (std::errc ec) noexcept
{
	return unexpected{std::make_error_code(ec)};
}

/// Right side of \c operator| that turns an error of pal::result<T> into exception.
///
/// Holds references to the constructor arguments: use only within the full expression that creates it.
///
/// Usage:
/// \code
/// auto socket = pal::net::make_datagram_socket(protocol) | pal::or_throw("socket");
/// socket.bind(endpoint) | pal::or_throw("bind {}", endpoint);
/// \endcode
template <typename... Args>
class [[nodiscard]] or_throw
{
public:

	/// Construct with message \a format and its \a args
	[[nodiscard]] explicit or_throw (std::format_string<const Args &...> format, const Args &...args) noexcept
		: format_{format}
		, args_{args...}
	{
	}

	or_throw (const or_throw &) = delete;
	or_throw &operator= (const or_throw &) = delete;

	/// Return value of \a result, or throw \c std::system_error with its error and the message of \a handler.
	/// Formats only on error. Evaluation order of \a result and the arguments of \a handler is unspecified.
	template <typename T>
	[[nodiscard]] friend T operator| (result<T> &&result, or_throw &&handler)
	{
		if (!result)
		{
			const auto format = [&](const Args &...args)
			{
				return std::format(handler.format_, args...);
			};
			throw std::system_error(result.error(), std::apply(format, handler.args_));
		}
		return *std::move(result);
	}

private:

	std::format_string<const Args &...> format_;
	std::tuple<const Args &...> args_;
};

} // namespace pal
