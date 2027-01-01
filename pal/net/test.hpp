#pragma once

/**
 * \file pal/net/test.hpp
 * Test fixtures and utilities for pal::net tests
 */

#include <pal/buffer.hpp>
#include <pal/net/__socket.hpp>
#include <pal/net/socket_option.hpp>
#include <pal/net/ip/address_v4.hpp>
#include <pal/net/ip/address_v6.hpp>
#include <pal/net/ip/socket_option.hpp>
#include <pal/net/ip/tcp.hpp>
#include <pal/net/ip/udp.hpp>
#include <limits>
#include <tuple>

#if __pal_net_posix
	#include <fcntl.h>
	#include <unistd.h>
#else
	#include <windows.h>
#endif

namespace pal_test
{

//
// Protocol fixture types
//

struct udp_v4
{
	static constexpr auto protocol_v = pal::net::ip::udp::v4;

	static auto make_socket () noexcept
	{
		return pal::net::make_datagram_socket(protocol_v);
	}

	static pal::net::ip::udp::endpoint loopback_endpoint () noexcept
	{
		return {pal::net::ip::address_v4::loopback, pal::net::ip::port_type::unspecified};
	}
};

struct udp_v6
{
	static constexpr auto protocol_v = pal::net::ip::udp::v6;

	static auto make_socket () noexcept
	{
		return pal::net::make_datagram_socket(protocol_v);
	}

	static pal::net::ip::udp::endpoint loopback_endpoint () noexcept
	{
		return {pal::net::ip::address_v6::loopback, pal::net::ip::port_type::unspecified};
	}
};

struct tcp_v4
{
	static constexpr auto protocol_v = pal::net::ip::tcp::v4;

	static auto make_socket () noexcept
	{
		return pal::net::make_stream_socket(protocol_v);
	}

	static auto make_acceptor () noexcept
	{
		return pal::net::make_socket_acceptor(protocol_v);
	}

	static pal::net::ip::tcp::endpoint loopback_endpoint () noexcept
	{
		return {pal::net::ip::address_v4::loopback, pal::net::ip::port_type::unspecified};
	}
};

struct tcp_v6
{
	static constexpr auto protocol_v = pal::net::ip::tcp::v6;

	static auto make_socket () noexcept
	{
		return pal::net::make_stream_socket(protocol_v);
	}

	static auto make_acceptor () noexcept
	{
		return pal::net::make_socket_acceptor(protocol_v);
	}

	static pal::net::ip::tcp::endpoint loopback_endpoint () noexcept
	{
		return {pal::net::ip::address_v6::loopback, pal::net::ip::port_type::unspecified};
	}
};

template <typename Base>
struct v6_only_of: Base
{
	static auto make_socket () noexcept
	{
		return Base::make_socket().and_then([](auto s) -> decltype(Base::make_socket())
		{
			return s.set_option(pal::net::ip::v6_only{true}).transform([&]
			{
				return std::move(s);
			});
		});
	}
};

struct udp_v6_only: v6_only_of<udp_v6>
{
};

struct tcp_v6_only: v6_only_of<tcp_v6>
{
	static auto make_acceptor () noexcept
	{
		return tcp_v6::make_acceptor().and_then([](auto a) -> decltype(tcp_v6::make_acceptor())
		{
			return a.set_option(pal::net::ip::v6_only{true}).transform([&]
			{
				return std::move(a);
			});
		});
	}
};

struct invalid_protocol
{
	using socket = pal::net::basic_datagram_socket<invalid_protocol>;

	struct endpoint
	{
		using protocol_type = invalid_protocol;

		void *data () noexcept
		{
			return nullptr;
		}
		[[nodiscard]] const void *data () const noexcept
		{
			return nullptr;
		}
		[[nodiscard]] static size_t size () noexcept
		{
			return 0;
		}
		[[nodiscard]] static size_t capacity () noexcept
		{
			return 0;
		}
		static pal::result<void> resize (size_t) noexcept
		{
			return {};
		}
		[[nodiscard]] static invalid_protocol protocol () noexcept
		{
			return {};
		}
		bool operator== (const endpoint &) const noexcept = default;
	};

	constexpr invalid_protocol () noexcept = default;

	constexpr explicit invalid_protocol (int) noexcept
	{
	}

	static constexpr int invalid_value = (std::numeric_limits<int>::max)();

	[[nodiscard]] static constexpr int family () noexcept
	{
		return invalid_value;
	}
	[[nodiscard]] static constexpr int type () noexcept
	{
		return invalid_value;
	}
	[[nodiscard]] static constexpr int protocol () noexcept
	{
		return invalid_value;
	}
};
static_assert(pal::net::protocol<invalid_protocol>);
static_assert(pal::net::endpoint<invalid_protocol::endpoint>);
static_assert(pal::net::acceptable_protocol<invalid_protocol>);

//
// Type traits
//

// NOLINTBEGIN(readability-simplify-boolean-expr)

template <typename T>
constexpr bool is_tcp_v = false
	|| std::is_same_v<T, tcp_v4>
	|| std::is_same_v<T, tcp_v6>
	|| std::is_same_v<T, tcp_v6_only>
;

template <typename T>
constexpr bool is_udp_v = false
	|| std::is_same_v<T, udp_v4>
	|| std::is_same_v<T, udp_v6>
	|| std::is_same_v<T, udp_v6_only>
;

template <typename T>
constexpr bool is_v4_v = false
	|| std::is_same_v<T, tcp_v4>
	|| std::is_same_v<T, udp_v4>
;

template <typename T>
constexpr bool is_v6_v = false
	|| std::is_same_v<T, tcp_v6>
	|| std::is_same_v<T, tcp_v6_only>
	|| std::is_same_v<T, udp_v6>
	|| std::is_same_v<T, udp_v6_only>
;

// NOLINTEND(readability-simplify-boolean-expr)

template <typename T>
bool has_expected_family (const pal::net::ip::address &addr) noexcept
{
	if constexpr (is_v4_v<T>)
	{
		return addr.is_v4();
	}
	else
	{
		return addr.is_v6();
	}
}

//
// Bind to a free port chosen by the OS, returned in endpoint
//

template <typename Socket>
bool bind_available_port (Socket &socket, typename Socket::endpoint_type &endpoint)
{
	endpoint.port(pal::net::ip::port_type::unspecified);
	if (!socket.bind(endpoint))
	{
		return false;
	}
	endpoint = socket.local_endpoint().value();
	return true;
}

//
// Invalidate socket handle for error-path tests
//

template <typename Socket>
void close_native_handle (const Socket &socket) noexcept
{
	pal::net::native_socket::close(socket.native_socket().handle());
}

template <typename Socket>
bool is_inheritable (const Socket &socket) noexcept
{
	const auto handle = pal::net::__socket::to_sys(socket.native_socket().handle());
	#if __pal_net_posix
	{
		return ::fcntl(handle, F_GETFD) == 0;
	}
	#else
	{
		::DWORD flags = HANDLE_FLAG_INHERIT;
		std::ignore = ::GetHandleInformation(reinterpret_cast<::HANDLE>(handle), &flags);
		return (flags & HANDLE_FLAG_INHERIT) != 0;
	}
	#endif
}

template <typename Socket>
bool make_inheritable (const Socket &socket) noexcept
{
	const auto handle = pal::net::__socket::to_sys(socket.native_socket().handle());
	#if __pal_net_posix
	{
		return ::fcntl(handle, F_SETFD, 0) == 0;
	}
	#else
	{
		return ::SetHandleInformation(
			reinterpret_cast<::HANDLE>(handle),
			HANDLE_FLAG_INHERIT,
			HANDLE_FLAG_INHERIT
		) != 0;
	}
	#endif
}

#if __pal_net_posix

template <typename Socket>
pal::net::native_socket duplicate_native_handle (const Socket &socket) noexcept
{
	const auto &native = socket.native_socket();
	return {pal::net::__socket::from_sys(::dup(pal::net::__socket::to_sys(native.handle()))), native.family()};
}

#endif

} // namespace pal_test
