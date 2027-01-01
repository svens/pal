#include <pal/net/test.hpp>
#include <catch2/catch_template_test_macros.hpp>

namespace
{

using namespace pal_test;

TEMPLATE_TEST_CASE("net/basic_socket_acceptor", "[!nonportable]", tcp_v4, tcp_v6, tcp_v6_only)
{
	using protocol_t = std::remove_cvref_t<decltype(TestType::protocol_v)>;
	using endpoint_t = protocol_t::endpoint;

	auto a = TestType::make_acceptor().value();
	REQUIRE(a);
	CHECK(a.native_socket().handle() != pal::net::native_socket::handle_type::invalid);
	CHECK(a.protocol() == TestType::protocol_v);

	SECTION("move ctor")
	{
		auto a1 = std::move(a);
		REQUIRE(a1);
		CHECK(a1.native_socket().handle() != pal::net::native_socket::handle_type::invalid);
		CHECK(a1.protocol() == TestType::protocol_v);
		CHECK(!a);
	}

	SECTION("move assign")
	{
		auto orig_handle = a.native_socket().handle();
		auto a1 = TestType::make_acceptor().value();
		a1 = std::move(a);
		CHECK(!a);
		CHECK(a1.native_socket().handle() == orig_handle);
	}

	SECTION("release")
	{
		auto orig_handle = a.native_socket().handle();
		auto native = a.release();
		CHECK(!a);
		CHECK(native.handle() == orig_handle);
	}

	SECTION("not inheritable")
	{
		CHECK_FALSE(is_inheritable(a));
	}

	SECTION("bind")
	{
		endpoint_t endpoint = TestType::loopback_endpoint();
		REQUIRE(bind_available_port(a, endpoint));
		CHECK(endpoint.address() == TestType::loopback_endpoint().address());
		CHECK(endpoint.port() != pal::net::ip::port_type::unspecified);

		SECTION("address in use")
		{
			auto a1 = TestType::make_acceptor().value();
			auto bind = a1.bind(endpoint);
			REQUIRE_FALSE(bind);
			CHECK(bind.error() == std::errc::address_in_use);
		}

		SECTION("bad file descriptor")
		{
			close_native_handle(a);
			auto bind = a.bind(endpoint);
			REQUIRE_FALSE(bind);
			CHECK(bind.error() == std::errc::bad_file_descriptor);
		}
	}

	SECTION("listen")
	{
		SECTION("success")
		{
			endpoint_t endpoint = TestType::loopback_endpoint();
			REQUIRE(bind_available_port(a, endpoint));
			REQUIRE_NOTHROW(a.listen().value());
		}

		SECTION("unbound")
		{
			CHECK(a.local_endpoint().value().port() == pal::net::ip::port_type::unspecified);
			REQUIRE_NOTHROW(a.listen().value());
			CHECK(a.local_endpoint().value().port() != pal::net::ip::port_type::unspecified);
		}

		SECTION("bad file descriptor")
		{
			close_native_handle(a);
			auto listen = a.listen();
			REQUIRE_FALSE(listen);
			CHECK(listen.error() == std::errc::bad_file_descriptor);
		}
	}

	SECTION("accept")
	{
		endpoint_t endpoint = TestType::loopback_endpoint();
		REQUIRE(bind_available_port(a, endpoint));
		REQUIRE_NOTHROW(a.listen().value());

		SECTION("success")
		{
			auto s = TestType::make_socket().value();
			REQUIRE_NOTHROW(s.connect(endpoint).value());
			CHECK(s.remote_endpoint().value() == endpoint);

			auto s2 = a.accept().value();
			CHECK(s2.local_endpoint().value() == endpoint);
			CHECK_FALSE(is_inheritable(s2));
		}

		SECTION("no connect")
		{
			REQUIRE_NOTHROW(a.set_option(pal::net::non_blocking_io{true}).value());
			auto accept = a.accept();
			REQUIRE_FALSE(accept);
			CHECK(accept.error() == std::errc::operation_would_block);
		}

		SECTION("bad file descriptor")
		{
			close_native_handle(a);
			auto accept = a.accept();
			REQUIRE_FALSE(accept);
			CHECK(accept.error() == std::errc::bad_file_descriptor);
		}
	}

	SECTION("accept with endpoint")
	{
		endpoint_t endpoint = TestType::loopback_endpoint();
		REQUIRE(bind_available_port(a, endpoint));
		REQUIRE_NOTHROW(a.listen().value());

		SECTION("success")
		{
			auto s = TestType::make_socket().value();
			REQUIRE_NOTHROW(s.connect(endpoint).value());

			endpoint_t s2_endpoint;
			auto s2 = a.accept(s2_endpoint).value();
			CHECK(s2.local_endpoint().value() == endpoint);
			CHECK(s2.remote_endpoint().value() == s2_endpoint);
			CHECK(s.local_endpoint().value() == s2_endpoint);
		}

		SECTION("no connect")
		{
			REQUIRE_NOTHROW(a.set_option(pal::net::non_blocking_io{true}).value());
			auto accept = a.accept(endpoint);
			REQUIRE_FALSE(accept);
			CHECK(accept.error() == std::errc::operation_would_block);
		}

		SECTION("bad file descriptor")
		{
			close_native_handle(a);
			auto accept = a.accept(endpoint);
			REQUIRE_FALSE(accept);
			CHECK(accept.error() == std::errc::bad_file_descriptor);
		}
	}

	SECTION("local_endpoint")
	{
		SUCCEED(); // see SECTION("bind")

		SECTION("unbound")
		{
			auto local_endpoint = a.local_endpoint().value();
			CHECK(has_expected_family<TestType>(local_endpoint.address()));
			CHECK(local_endpoint.address().is_unspecified());
			CHECK(local_endpoint.port() == pal::net::ip::port_type::unspecified);
		}

		SECTION("bad file descriptor")
		{
			close_native_handle(a);
			auto local_endpoint = a.local_endpoint();
			REQUIRE_FALSE(local_endpoint);
			CHECK(local_endpoint.error() == std::errc::bad_file_descriptor);
		}
	}

	SECTION("reuse_address")
	{
		pal::net::reuse_address opt{false};
		REQUIRE_NOTHROW(a.get_option(opt).value());
		CHECK_FALSE(opt.value());

		opt = true;
		REQUIRE_NOTHROW(a.set_option(opt).value());
		REQUIRE_NOTHROW(a.get_option(opt).value());
		CHECK(opt.value());

		SECTION("bad file descriptor")
		{
			close_native_handle(a);
			auto r = a.get_option(opt);
			REQUIRE_FALSE(r);
			CHECK(r.error() == std::errc::bad_file_descriptor);

			r = a.set_option(opt);
			REQUIRE_FALSE(r);
			CHECK(r.error() == std::errc::bad_file_descriptor);
		}
	}

	SECTION("reuse_port")
	{
		pal::net::reuse_port opt{false};

		if constexpr (pal::os == pal::os_type::windows)
		{
			auto r = a.get_option(opt);
			REQUIRE_FALSE(r);
			CHECK(r.error() == std::errc::no_protocol_option);

			r = a.set_option(opt);
			REQUIRE_FALSE(r);
			CHECK(r.error() == std::errc::no_protocol_option);
		}
		else
		{
			REQUIRE_NOTHROW(a.get_option(opt).value());
			CHECK_FALSE(opt.value());

			opt = true;
			REQUIRE_NOTHROW(a.set_option(opt).value());
			REQUIRE_NOTHROW(a.get_option(opt).value());
			CHECK(opt.value());

			SECTION("bad file descriptor")
			{
				close_native_handle(a);
				auto r = a.get_option(opt);
				REQUIRE_FALSE(r);
				CHECK(r.error() == std::errc::bad_file_descriptor);

				r = a.set_option(opt);
				REQUIRE_FALSE(r);
				CHECK(r.error() == std::errc::bad_file_descriptor);
			}
		}
	}

	SECTION("make_socket_acceptor with endpoint")
	{
		endpoint_t endpoint = TestType::loopback_endpoint();

		SECTION("success")
		{
			auto a1 = pal::net::make_socket_acceptor(TestType::protocol_v, endpoint).value();
			auto local_endpoint = a1.local_endpoint().value();
			CHECK(local_endpoint.address() == endpoint.address());
			CHECK(local_endpoint.port() != pal::net::ip::port_type::unspecified);
		}

		SECTION("address in use")
		{
			REQUIRE(bind_available_port(a, endpoint));
			auto a1 = pal::net::make_socket_acceptor(TestType::protocol_v, endpoint);
			REQUIRE_FALSE(a1);
			CHECK(a1.error() == std::errc::address_in_use);
		}
	}

	SECTION("make_socket_acceptor with handle")
	{
		auto handle = a.release().release();
		auto a1 = pal::net::make_socket_acceptor(TestType::protocol_v, handle).value();
		CHECK(a1.native_socket().handle() == handle);
		CHECK(a1.protocol() == TestType::protocol_v);
	}

	SECTION("make_socket_acceptor with inheritable handle")
	{
		REQUIRE(make_inheritable(a));
		auto a1 = pal::net::make_socket_acceptor(TestType::protocol_v, a.release().release()).value();
		CHECK(is_inheritable(a1));

		endpoint_t endpoint = TestType::loopback_endpoint();
		REQUIRE(bind_available_port(a1, endpoint));
		REQUIRE_NOTHROW(a1.listen().value());

		auto s = TestType::make_socket().value();
		REQUIRE_NOTHROW(s.connect(endpoint).value());

		auto s1 = a1.accept().value();
		CHECK_FALSE(is_inheritable(s1));
	}
}

TEMPLATE_TEST_CASE("net/basic_socket_acceptor", "", invalid_protocol)
{
	SECTION("make_socket_acceptor")
	{
		auto a = pal::net::make_socket_acceptor(TestType{});
		REQUIRE_FALSE(a);
		CHECK(a.error() == std::errc::protocol_not_supported);
	}

	SECTION("make_socket_acceptor with endpoint")
	{
		auto a = pal::net::make_socket_acceptor(TestType{}, typename TestType::endpoint{});
		REQUIRE_FALSE(a);
		CHECK(a.error() == std::errc::protocol_not_supported);
	}
}

} // namespace
