#include <pal/net/__socket.hpp>

#if __pal_net_posix

#include <pal/net/socket_base.hpp>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <tuple>

namespace pal::net
{

using __socket::from_sys;
using __socket::to_sys;

const result<void> &init () noexcept
{
	static const result<void> no_error;
	return no_error;
}

namespace
{

#ifndef SO_INCOMING_CPU
	constexpr int SO_INCOMING_CPU = -1;
#endif

#ifndef SO_NOSIGPIPE
	constexpr int SO_NOSIGPIPE = -1;
#endif

#ifndef SOCK_CLOEXEC
	constexpr int SOCK_CLOEXEC = 0;
#endif

__socket::handle_type init (__socket::handle_type h) noexcept
{
	if constexpr (SO_NOSIGPIPE != -1)
	{
		int optval = 1;
		::setsockopt(to_sys(h), SOL_SOCKET, SO_NOSIGPIPE, &optval, sizeof(optval));
	}
	return h;
}

void ensure_close_on_exec (int fd) noexcept
{
	if constexpr (os != os_type::linux)
	{
		if (fd != -1)
		{
			std::ignore = ::fcntl(fd, F_SETFD, FD_CLOEXEC);
		}
	}
}

} // namespace

__socket::handle_type __socket::open (int family, int type, int protocol) noexcept
{
	const auto fd = ::socket(family, type | SOCK_CLOEXEC, protocol);
	ensure_close_on_exec(fd);
	return from_sys(fd);
}

__socket::handle_type __socket::accept (handle_type listener, void *endpoint, size_t *endpoint_size) noexcept
{
	::socklen_t size = (endpoint_size != nullptr) ? *endpoint_size : 0;

	int fd = -1;
	#if __pal_os_linux
	{
		fd = ::accept4(to_sys(listener), static_cast<::sockaddr *>(endpoint), &size, SOCK_CLOEXEC);
	}
	#else
	{
		fd = ::accept(to_sys(listener), static_cast<::sockaddr *>(endpoint), &size);
		ensure_close_on_exec(fd);
	}
	#endif

	if (fd != -1 && endpoint_size != nullptr)
	{
		*endpoint_size = size;
	}

	return from_sys(fd);
}

native_socket adopt (native_socket::handle_type handle, int family, int) noexcept
{
	return native_socket{init(handle), family};
}

result<native_socket> open (int family, int type, int protocol) noexcept
{
	if (auto h = __socket::open(family, type, protocol); h != __socket::handle_type::invalid)
	{
		return native_socket{init(h), family};
	}

	// Library public API deals with Protocol types/instances, translate
	// invalid argument(s) to std::errc::protocol_not_supported
	auto error = errno;
	if constexpr (os == os_type::linux)
	{
		if (error == EINVAL)
		{
			error = EPROTONOSUPPORT;
		}
	}
	else if constexpr (os == os_type::macos)
	{
		if (error == EAFNOSUPPORT)
		{
			error = EPROTONOSUPPORT;
		}
	}

	return __socket::sys_error(error);
}

void native_socket::close (handle_type h) noexcept
{
	// LCOV_EXCL_START
	while (::close(to_sys(h)) != 0 && errno == EINTR)
	{
	}
	// LCOV_EXCL_STOP
}

result<void> native_socket::bind (const void *endpoint, size_t endpoint_size) const noexcept
{
	if (::bind(to_sys(handle_), static_cast<const sockaddr *>(endpoint), endpoint_size) == 0)
	{
		return {};
	}
	return __socket::sys_error();
}

result<void> native_socket::listen (int backlog) const noexcept
{
	if (::listen(to_sys(handle_), backlog) == 0)
	{
		return {};
	}
	return __socket::sys_error();
}

namespace
{

constexpr bool is_blocking_error (int error) noexcept
{
	static_assert(EAGAIN == EWOULDBLOCK);
	return error == EAGAIN;
}

constexpr bool is_connection_error (int error) noexcept
{
	return error == EDESTADDRREQ || error == EPIPE;
}

} // namespace

result<native_socket> native_socket::accept (void *endpoint, size_t *endpoint_size) const noexcept
{
	if (auto h = __socket::accept(handle_, endpoint, endpoint_size); h != handle_type::invalid)
	{
		return native_socket{init(h), family_};
	}
	return __socket::sys_error();
}

result<void> native_socket::connect (const void *endpoint, size_t endpoint_size) const noexcept
{
	if (::connect(to_sys(handle_), static_cast<const sockaddr *>(endpoint), endpoint_size) == 0)
	{
		return {};
	}
	return __socket::sys_error();
}

result<void> native_socket::shutdown (int what) const noexcept
{
	if (::shutdown(to_sys(handle_), what) == 0)
	{
		return {};
	}
	return __socket::sys_error();
}

result<size_t> native_socket::send (const __socket::message &message) const noexcept
{
	if (auto r = ::sendmsg(to_sys(handle_), &message, message.msg_flags | MSG_NOSIGNAL); r > -1)
	{
		return static_cast<size_t>(r);
	}
	if (is_blocking_error(errno))
	{
		// unify with Windows
		return __socket::sys_error(ETIMEDOUT);
	}
	if (is_connection_error(errno))
	{
		// unify with Windows for sendmsg() with no recipient
		// (adjusting Windows for Linux would be more expensive, requiring additional syscall)
		return __socket::sys_error(ENOTCONN);
	}
	return __socket::sys_error();
}

result<size_t> native_socket::receive (__socket::message &message) const noexcept
{
	if (auto r = ::recvmsg(to_sys(handle_), &message, message.msg_flags | MSG_NOSIGNAL); r > -1)
	{
		return static_cast<size_t>(r);
	}
	if (is_blocking_error(errno))
	{
		// unify with Windows
		return __socket::sys_error(ETIMEDOUT);
	}
	return __socket::sys_error();
}

result<size_t> native_socket::available () const noexcept
{
	int value{};
	if (::ioctl(to_sys(handle_), FIONREAD, &value) > -1)
	{
		return static_cast<size_t>(value);
	}
	return __socket::sys_error();
}

result<void> native_socket::local_endpoint (void *endpoint, size_t *endpoint_size) const noexcept
{
	auto size = static_cast<socklen_t>(*endpoint_size);
	if (::getsockname(to_sys(handle_), static_cast<sockaddr *>(endpoint), &size) == 0)
	{
		*endpoint_size = size;
		return {};
	}
	return __socket::sys_error();
}

result<void> native_socket::remote_endpoint (void *endpoint, size_t *endpoint_size) const noexcept
{
	auto size = static_cast<socklen_t>(*endpoint_size);
	if (::getpeername(to_sys(handle_), static_cast<sockaddr *>(endpoint), &size) == 0)
	{
		*endpoint_size = size;
		return {};
	}
	return __socket::sys_error();
}

namespace
{

result<void> get_native_non_blocking (__socket::handle_type handle, int &mode) noexcept
{
	auto flags = ::fcntl(to_sys(handle), F_GETFL, 0);
	if (flags > -1)
	{
		mode = ((flags & O_NONBLOCK) == O_NONBLOCK) ? 1 : 0;
		return {};
	}
	return __socket::sys_error();
}

result<void> set_native_non_blocking (__socket::handle_type handle, int mode) noexcept
{
	auto flags = ::fcntl(to_sys(handle), F_GETFL, 0);
	if (flags > -1)
	{
		if (mode != 0)
		{
			flags |= O_NONBLOCK;
		}
		else
		{
			flags &= ~O_NONBLOCK;
		}
		if (::fcntl(to_sys(handle), F_SETFL, flags) > -1)
		{
			return {};
		}
	}
	return __socket::sys_error();
}

result<void> get_receive_cpu (__socket::handle_type handle, uint16_t &cpu) noexcept
{
	if constexpr (SO_INCOMING_CPU != -1)
	{
		int value = 0;
		::socklen_t size = sizeof(value);
		if (::getsockopt(to_sys(handle), SOL_SOCKET, SO_INCOMING_CPU, &value, &size) == -1)
		{
			return __socket::sys_error();
		}
		cpu = static_cast<uint16_t>(value);
		return {};
	}
	else
	{
		return __socket::sys_error(EOPNOTSUPP);
	}
}

result<void> set_receive_cpu (__socket::handle_type handle, uint16_t cpu) noexcept
{
	if constexpr (__socket::reuse_port == -1)
	{
		return __socket::sys_error(ENOPROTOOPT);
	}
	else
	{
		const int enable = 1;
		if (::setsockopt(to_sys(handle), SOL_SOCKET, __socket::reuse_port, &enable, sizeof(enable)) == -1)
		{
			return __socket::sys_error();
		}
	}

	if constexpr (SO_INCOMING_CPU != -1)
	{
		const int value = cpu;
		if (::setsockopt(to_sys(handle), SOL_SOCKET, SO_INCOMING_CPU, &value, sizeof(value)) == -1)
		{
			return __socket::sys_error();
		}
	}

	return {};
}

} // namespace

result<void> native_socket::get_option (int level, int name, void *data, size_t &data_size) const noexcept
{
	if (level == __socket::option_level::lib)
	{
		switch (name)
		{
			case __socket::option_name::non_blocking_io:
				return get_native_non_blocking(handle_, *static_cast<int *>(data));
			case __socket::option_name::receive_cpu:
				return get_receive_cpu(handle_, *static_cast<uint16_t *>(data));
			default:
				break;
		}
	}

	socklen_t size = data_size;
	if (::getsockopt(to_sys(handle_), level, name, data, &size) > -1)
	{
		data_size = size;
		return {};
	}
	return __socket::sys_error();
}

result<void> native_socket::set_option (int level, int name, const void *data, size_t data_size) const noexcept
{
	if (level == __socket::option_level::lib)
	{
		switch (name)
		{
			case __socket::option_name::non_blocking_io:
				return set_native_non_blocking(handle_, *static_cast<const int *>(data));
			case __socket::option_name::receive_cpu:
				return set_receive_cpu(handle_, *static_cast<const uint16_t *>(data));
			default:
				break;
		}
	}

	if (::setsockopt(to_sys(handle_), level, name, data, data_size) > -1)
	{
		return {};
	}
	return __socket::sys_error();
}

} // namespace pal::net

#endif // __pal_net_posix
