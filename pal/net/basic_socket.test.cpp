#include <pal/net/test.hpp>
#include <catch2/catch_template_test_macros.hpp>

namespace
{

using namespace pal_test;

TEMPLATE_TEST_CASE("net/basic_socket", "[!nonportable]", udp_v4, tcp_v4, udp_v6, tcp_v6, udp_v6_only, tcp_v6_only)
{
	using protocol_t = std::remove_cvref_t<decltype(TestType::protocol_v)>;
	using endpoint_t = protocol_t::endpoint;

	auto s = TestType::make_socket().value();
	REQUIRE(s);
	CHECK(s.native_socket().handle() != pal::net::native_socket::handle_type::invalid);
	CHECK(s.protocol() == TestType::protocol_v);

	SECTION("move ctor")
	{
		auto s1 = std::move(s);
		REQUIRE(s1);
		CHECK(s1.native_socket().handle() != pal::net::native_socket::handle_type::invalid);
		CHECK(s1.protocol() == TestType::protocol_v);
		CHECK(!s);
	}

	SECTION("move assign")
	{
		auto orig_handle = s.native_socket().handle();
		auto s1 = TestType::make_socket().value();
		s1 = std::move(s);
		CHECK(!s);
		CHECK(s1.native_socket().handle() == orig_handle);
	}

	SECTION("release")
	{
		auto orig_handle = s.native_socket().handle();
		auto native = s.release();
		CHECK(!s);
		CHECK(native.handle() == orig_handle);
	}

	SECTION("not inheritable")
	{
		CHECK_FALSE(is_inheritable(s));
	}

	SECTION("bind")
	{
		endpoint_t endpoint = TestType::loopback_endpoint();
		REQUIRE(bind_available_port(s, endpoint));
		CHECK(endpoint.address() == TestType::loopback_endpoint().address());
		CHECK(endpoint.port() != pal::net::ip::port_type::unspecified);

		SECTION("address in use")
		{
			auto s1 = TestType::make_socket().value();
			auto bind = s1.bind(endpoint);
			REQUIRE_FALSE(bind);
			CHECK(bind.error() == std::errc::address_in_use);
		}

		SECTION("bad file descriptor")
		{
			close_native_handle(s);
			auto bind = s.bind(endpoint);
			REQUIRE_FALSE(bind);
			CHECK(bind.error() == std::errc::bad_file_descriptor);
		}
	}

	SECTION("connect")
	{
		endpoint_t endpoint = TestType::loopback_endpoint();

		if constexpr (is_tcp_v<TestType>)
		{
			auto a = TestType::make_acceptor().value();
			REQUIRE(bind_available_port(a, endpoint));
			REQUIRE_NOTHROW(a.listen().value());

			SECTION("success")
			{
				REQUIRE_NOTHROW(s.connect(endpoint).value());
				CHECK(s.remote_endpoint().value() == endpoint);
			}

			SECTION("no listener")
			{
				close_native_handle(a);
				auto connect = s.connect(endpoint);
				REQUIRE_FALSE(connect);
				CHECK(connect.error() == std::errc::connection_refused);
			}
		}
		else
		{
			auto peer = TestType::make_socket().value();
			REQUIRE(bind_available_port(peer, endpoint));
			REQUIRE_NOTHROW(s.connect(endpoint).value());
			CHECK(s.remote_endpoint().value() == endpoint);
		}

		SECTION("bad file descriptor")
		{
			close_native_handle(s);
			auto connect = s.connect(endpoint);
			REQUIRE_FALSE(connect);
			CHECK(connect.error() == std::errc::bad_file_descriptor);
		}
	}

	SECTION("shutdown")
	{
		SUCCEED(); // see tcp/udp-specific tests

		SECTION("not connected")
		{
			auto shutdown = s.shutdown(s.shutdown_both);
			if constexpr (pal::os == pal::os_type::windows && !is_tcp_v<TestType>)
			{
				REQUIRE(shutdown);
			}
			else
			{
				REQUIRE_FALSE(shutdown);
				CHECK(shutdown.error() == std::errc::not_connected);
			}
		}

		SECTION("bad file descriptor")
		{
			close_native_handle(s);
			auto shutdown = s.shutdown(s.shutdown_both);
			REQUIRE_FALSE(shutdown);
			CHECK(shutdown.error() == std::errc::bad_file_descriptor);
		}
	}

	SECTION("available")
	{
		auto available = s.available();
		REQUIRE(available);
		CHECK(available.value() == 0);

		SECTION("bad file descriptor")
		{
			close_native_handle(s);
			available = s.available();
			REQUIRE_FALSE(available);
			CHECK(available.error() == std::errc::bad_file_descriptor);
		}
	}

	SECTION("local_endpoint")
	{
		SUCCEED(); // see SECTION("bind")

		SECTION("unbound")
		{
			auto local_endpoint = s.local_endpoint().value();
			CHECK(has_expected_family<TestType>(local_endpoint.address()));
			CHECK(local_endpoint.address().is_unspecified());
			CHECK(local_endpoint.port() == pal::net::ip::port_type::unspecified);
		}

		SECTION("bad file descriptor")
		{
			close_native_handle(s);
			auto local_endpoint = s.local_endpoint();
			REQUIRE_FALSE(local_endpoint);
			CHECK(local_endpoint.error() == std::errc::bad_file_descriptor);
		}
	}

	SECTION("remote_endpoint")
	{
		SUCCEED(); // see SECTION("connect")

		SECTION("not connected")
		{
			auto remote_endpoint = s.remote_endpoint();
			REQUIRE_FALSE(remote_endpoint);
			CHECK(remote_endpoint.error() == std::errc::not_connected);
		}

		SECTION("bad file descriptor")
		{
			close_native_handle(s);
			auto remote_endpoint = s.remote_endpoint();
			REQUIRE_FALSE(remote_endpoint);
			CHECK(remote_endpoint.error() == std::errc::bad_file_descriptor);
		}
	}

	SECTION("non_blocking_io")
	{
		pal::net::non_blocking_io opt{false};

		if constexpr (pal::os == pal::os_type::windows)
		{
			// Windows does not support querying the non-blocking state
			auto r = s.get_option(opt);
			REQUIRE_FALSE(r);
			CHECK(r.error() == std::errc::operation_not_supported);
		}
		else
		{
			REQUIRE_NOTHROW(s.get_option(opt).value());
			CHECK_FALSE(opt.value());

			opt = true;
			REQUIRE_NOTHROW(s.set_option(opt).value());
			REQUIRE_NOTHROW(s.get_option(opt).value());
			CHECK(opt.value());

			opt = false;
			REQUIRE_NOTHROW(s.set_option(opt).value());
			REQUIRE_NOTHROW(s.get_option(opt).value());
			CHECK_FALSE(opt.value());
		}
	}
}

TEMPLATE_TEST_CASE("net/basic_socket", "", invalid_protocol)
{
	SECTION("make_datagram_socket")
	{
		auto s = pal::net::make_datagram_socket(TestType{});
		REQUIRE_FALSE(s);
		CHECK(s.error() == std::errc::protocol_not_supported);
	}

	SECTION("make_stream_socket")
	{
		auto s = pal::net::make_stream_socket(TestType{});
		REQUIRE_FALSE(s);
		CHECK(s.error() == std::errc::protocol_not_supported);
	}
}

} // namespace
