/*
 * base.h
 *
 *  Created on: 2012-3-2
 *      Author: youngwolf
 *		email: mail2tao@163.com
 *		QQ: 676218192
 *		Community on QQ: 198941541
 *
 * interfaces, free functions, convenience and logs etc.
 */

#ifndef ST_ASIO_BASE_H_
#define ST_ASIO_BASE_H_

#include <stdio.h>

#include <vector>
#include <string>
#include <sstream>

#include <boost/asio.hpp>
#include <boost/chrono.hpp>
#include <boost/thread.hpp>
#include <boost/version.hpp>
#include <boost/date_time.hpp>
#include <boost/smart_ptr.hpp>
#if BOOST_VERSION >= 107300
#include <boost/bind/bind.hpp>
#else
#include <boost/bind.hpp>
#endif
#include <boost/typeof/typeof.hpp>
#include <boost/container/list.hpp>
#include <boost/lambda/lambda.hpp>
#include <boost/lambda/bind.hpp>
#include <boost/lambda/if.hpp>
#if BOOST_VERSION >= 105300
#include <boost/atomic.hpp>
#endif

#include "log.h"
#include "tracked_executor.h"

namespace st_asio_wrapper
{

#if BOOST_VERSION >= 107800
typedef boost::atomic_uint_fast64_t atomic_uint_fast64;
typedef boost::atomic_size_t atomic_size_t;
typedef boost::atomic_int_fast32_t atomic_int_fast32_t;
#else
	#if BOOST_VERSION >= 105300
	template<typename T> class atomic : public boost::atomic<T>
	{
	public:
		atomic() : boost::atomic<T>(0) {}
		atomic(T value) : boost::atomic<T>(value) {}

		T operator=(T value) {return boost::atomic<T>::operator=(value);}
	};
	#else
	template<typename T> class atomic
	{
	public:
		atomic() : data(0) {}
		atomic(T value) : data(value) {}

		T operator++() {boost::lock_guard<boost::mutex> lock(data_mutex); return ++data;}
		//deliberately omitted operator++(int)
		T operator+=(T value) {boost::lock_guard<boost::mutex> lock(data_mutex); return data += value;}
		T operator--() {boost::lock_guard<boost::mutex> lock(data_mutex); return --data;}
		//deliberately omitted operator--(int)
		T operator-=(T value) {boost::lock_guard<boost::mutex> lock(data_mutex); return data -= value;}
		T operator=(T value) {boost::lock_guard<boost::mutex> lock(data_mutex); return data = value;}
		T exchange(T value, boost::memory_order) {boost::lock_guard<boost::mutex> lock(data_mutex); T pre_data = data; data = value; return pre_data;}
		T fetch_add(T value, boost::memory_order) {boost::lock_guard<boost::mutex> lock(data_mutex); T pre_data = data; data += value; return pre_data;}
		T fetch_sub(T value, boost::memory_order) {boost::lock_guard<boost::mutex> lock(data_mutex); T pre_data = data; data -= value; return pre_data;}
		void store(T value, boost::memory_order) {boost::lock_guard<boost::mutex> lock(data_mutex); data = value;}
		T load(boost::memory_order) const {boost::lock_guard<boost::mutex> lock(data_mutex); return data;}

		bool is_lock_free() const {return false;}
		operator T() const {boost::lock_guard<boost::mutex> lock(data_mutex); return data;}

	private:
		T data;
		mutable boost::mutex data_mutex;
	};
	#endif
typedef atomic<boost::uint_fast64_t> atomic_uint_fast64;
typedef atomic<size_t> atomic_size_t;
typedef atomic<boost::int_fast32_t> atomic_int_fast32_t;
#endif

#if BOOST_VERSION >= 105600 || (BOOST_VERSION >= 105300 && !defined(BOOST_ATOMIC_FLAG_LOCK_FREE))
typedef boost::atomic_flag atomic_flag;
#else
class atomic_flag : public atomic_size_t
{
public:
	void clear(boost::memory_order order) {atomic_size_t::store(0, order);}
	bool test_and_set(boost::memory_order order) {return 1 == atomic_size_t::exchange(1, order);}
};
#endif
class scope_atomic_lock : public boost::noncopyable
{
public:
	scope_atomic_lock(atomic_flag& atomic_) : _locked(false), atomic(atomic_) {lock();} //atomic_ must has been initialized
	~scope_atomic_lock() {unlock();}

	void lock() {if (!_locked) _locked = !atomic.test_and_set(boost::memory_order_acq_rel);}
	void unlock() {if (_locked) atomic.clear(boost::memory_order_release); _locked = false;}
	bool locked() const {return _locked;}

private:
	bool _locked;
	atomic_flag& atomic;
};

class service_pump;
class i_matrix
{
public:
	virtual bool started() const = 0;
	virtual service_pump& get_service_pump() = 0;
	virtual const service_pump& get_service_pump() const = 0;

	//following implementation is useful for a dummy matrix, for example, in a proxy server, each server_socket (dummy matrix) contains a client_socket
	virtual bool socket_exist(boost::uint_fast64_t id) const {return false;}
	virtual boost::shared_ptr<tracked_executor> find_socket(boost::uint_fast64_t id) const {return boost::shared_ptr<tracked_executor>();}
	virtual bool del_socket(boost::uint_fast64_t id) {return false;}
};

namespace tcp
{
	class i_server : public i_matrix
	{
	private:
		using i_matrix::del_socket; //hide i_matrix::del_socket

	public:
		virtual bool del_socket(const boost::shared_ptr<tracked_executor>& socket_ptr, bool need_shutdown = true) = 0;
		virtual bool restore_socket(const boost::shared_ptr<tracked_executor>& socket_ptr, boost::uint_fast64_t id, bool init) = 0;
	};
} //namespace

class i_buffer
{
public:
	virtual ~i_buffer() {}

	virtual bool empty() const = 0;
	virtual size_t size() const = 0;
	virtual const char* data() const = 0;
};

#define IS_CONST(T) boost::is_const<typename boost::remove_reference<T>::type>::value
template<typename T, typename = typename boost::enable_if_c<!IS_CONST(T)>::type> struct tvalue
{
	T& v;
	explicit tvalue(T& v_) : v(v_) {}

	bool empty() const {return v.empty();}
	size_t size() const {return v.size();}
	//const char* data() const {return v.data();}

private:
	tvalue& operator=(const tvalue&);
};

#define DECAY(T) typename boost::decay<T>::type
template<typename T> typename boost::enable_if_c<!IS_CONST(T), tvalue<T> >::type as_tvalue(T& v) {return tvalue<T>(v);}
template<typename T, typename Type> struct is_tvalue : boost::false_type {};
template<typename T, typename Type> struct is_tvalue<tvalue<T>, Type> : boost::is_base_of<Type, DECAY(T)> {};

template<typename T> struct is_any_tvalue : boost::false_type {};
template<typename T> struct is_any_tvalue<tvalue<T> > : boost::true_type {};
template<typename T> struct decay_tvalue {typedef T type;};
template<typename T> struct decay_tvalue<tvalue<T> > {typedef typename decay_tvalue<T>::type type;};

//convert '->' operation to '.' operation
//user needs to allocate object, and object_buffer will free it
//A can be boost::scoped_ptr or boost::shared_ptr
//T is the object that represent a buffer (a buffer must at least has those interfaces in i_buffer, or inherit from i_buffer).
template<template<typename> class A, typename T> class object_buffer
{
public:
	typedef A<T> buffer_type;
	typedef const buffer_type buffer_ctype;

	object_buffer() {}
	object_buffer(T* buffer_) : buffer(buffer_) {}
	object_buffer(buffer_ctype& buffer_) : buffer(buffer_) {}
	object_buffer(const tvalue<buffer_type>& buffer_) {boost::swap(buffer, buffer_.v);}

	buffer_ctype& raw_buffer() const {return buffer;}
	void raw_buffer(T* buffer_) {buffer.reset(buffer_);}
	void raw_buffer(buffer_ctype& buffer_) {buffer = buffer_;}
	void raw_buffer(const tvalue<buffer_type>& buffer_) {clear(); boost::swap(buffer, buffer_.v);}

	//the following five functions are needed by st_asio_wrapper
	bool empty() const {return !buffer || buffer->empty();}
	size_t size() const {return !buffer ? 0 : buffer->size();}
	const char* data() const {return !buffer ? NULL : buffer->data();}
	void swap(object_buffer& other) {boost::swap(buffer, other.buffer);}
	void clear() {buffer.reset();}

protected:
	buffer_type buffer;
};

template<typename T> class unique_buffer : public object_buffer<boost::scoped_ptr, T>
{
private:
	typedef object_buffer<boost::scoped_ptr, T> super;

public:
	unique_buffer() {}
	unique_buffer(T* buffer) : super(buffer) {}
	unique_buffer(const tvalue<typename super::buffer_type>& buffer) : super(buffer) {}
#if defined(_MSC_VER) && !defined(HAS_CONSTEXPR_IF) //workaround for the defect of MSVC's SFINAF
	unique_buffer(const char*, size_t) {assert(false); unified_out::warning_out("DO NOT construct unique_buffer from here!");}
#endif
};

//unlike unique_buffer, shared_buffer is copyable (seemingly), but unique_buffer is a bit more efficient.
template<typename T> class shared_buffer : public object_buffer<boost::shared_ptr, T>
{
private:
	typedef object_buffer<boost::shared_ptr, T> super;

public:
	shared_buffer() {}
	shared_buffer(T* buffer) : super(buffer) {}
	shared_buffer(typename super::buffer_ctype& buffer) : super(buffer) {}
	shared_buffer(const tvalue<typename super::buffer_type>& buffer) : super(buffer) {}
#if defined(_MSC_VER) && !defined(HAS_CONSTEXPR_IF) //workaround for the defect of MSVC's SFINAF
	shared_buffer(const char*, size_t) {assert(false); unified_out::warning_out("DO NOT construct shared_buffer from here!");}
#endif
};

//st_asio_wrapper requires that container must take one and only one template argument
template<typename T> class list : public boost::container::list<T>
{
private:
	typedef boost::container::list<T> super;

public:
	list() {}
	list(size_t n) : super(n) {}

#if BOOST_VERSION < 106200
	using super::emplace_back;
	typename super::reference emplace_back() {super::emplace_back(); return super::back();}
	using super::emplace_front;
	typename super::reference emplace_front() {super::emplace_front(); return super::front();}
#endif
};

#define IS_CLASS(T) boost::is_class<DECAY(T)>::value
#define IS_BASE_OF(Type, T) boost::is_base_of<Type, DECAY(T)>::value
#define IS_MOVEABLE(Type, T) (is_any_tvalue<T>::value && IS_BASE_OF(Type, typename decay_tvalue<T>::type))
#define HAS_VALUE_TYPE(T) boost::is_same<DECAY(T)::value_type, DECAY(T)::value_type>::value
#define ENABLE_IF_IS(T, Type, Re) typename boost::enable_if_c<IS_BASE_OF(Type, T), Re>::type
#define ENABLE_IF_IS_NOT(T, Type, Re) typename boost::enable_if_c<IS_CLASS(T) && !IS_BASE_OF(Type, T), Re>::type
#define ENABLE_IF_HAS_VALUE_TYPE(T, Re) typename boost::enable_if_c<HAS_VALUE_TYPE(T), Re>::type

#define IS_BASE_OF_WITH_TVALUE(Type, T) (IS_BASE_OF(Type, T) || is_tvalue<T, Type>::value)
#define ENABLE_IF_IS_WITH_TVALUE(T, Type, Re) typename boost::enable_if_c<IS_BASE_OF_WITH_TVALUE(Type, T), Re>::type
#define ENABLE_IF_IS_NOT_WITH_TVALUE(T, Type, Re) typename boost::enable_if_c<IS_CLASS(T) && !IS_BASE_OF_WITH_TVALUE(Type, T), Re>::type

#define ENABLE_IF_IS_CLASS(T, Re) typename boost::enable_if_c<IS_CLASS(T), Re>::type
#define ENABLE_IF_IS_CLASS_2(T, U, Re) typename boost::enable_if_c<IS_CLASS(T) && IS_CLASS(U), Re>::type

//packer concept
template<typename MsgType>
class i_packer
{
public:
	typedef MsgType msg_type;
	typedef const msg_type msg_ctype;
	typedef list<msg_type> container_type;

protected:
	virtual ~i_packer() {}

public:
	virtual void reset() {}
	virtual bool pack_msg(msg_type& msg, const char* const pstr[], const size_t len[], size_t num, bool native = false) = 0;
	virtual bool pack_msg(container_type& in_out, bool native = false) {return false;}
	virtual bool pack_heartbeat(msg_type& msg) {return false;}

	//this default implementation is meaningless, just satisfy compilers
	virtual char* raw_data(msg_type& msg) const {return const_cast<char*>(msg.data());}
	virtual const char* raw_data(msg_ctype& msg) const {return msg.data();}
	virtual size_t raw_data_len(msg_ctype& msg) const {return msg.size();}

	inline bool pack_msg(msg_type& msg, const char* pstr, size_t len, bool native = false) {return pack_msg(msg, &pstr, &len, 1, native);}
	template<typename T> ENABLE_IF_IS(T, msg_type, bool) pack_msg(msg_type& msg, const T& other, bool native = false)
	{
		if (native)
			unified_out::warning_out("for native message, you don't need to pack it again!");
		return pack_msg(msg, other.data(), other.size(), native);
	}
	template<typename T> ENABLE_IF_IS_NOT(T, msg_type, bool) pack_msg(msg_type& msg, const T& other, bool native = false)
		{return pack_msg(msg, other.data(), other.size(), native);}
	template<typename T> ENABLE_IF_IS(T, msg_type, bool) pack_msg(const T& msg, container_type& in_out, bool native = false)
		{in_out.emplace_back(msg); return pack_msg(in_out, native);}
	template<typename T> ENABLE_IF_IS_NOT(T, msg_type, bool) pack_msg(const T& msg, container_type& in_out, bool native = false)
		{msg_type xvalue; pack_msg(xvalue, msg, true); return pack_msg(as_tvalue(xvalue), in_out, native);}
	template<typename T, typename U> ENABLE_IF_IS(T, msg_type, bool) pack_msg(const T& msg1, const U& msg2, container_type& in_out, bool native = false)
		{in_out.emplace_back(msg1); return pack_msg(msg2, in_out, native);}
	template<typename T, typename U> ENABLE_IF_IS_NOT(T, msg_type, bool) pack_msg(const T& msg1, const U& msg2, container_type& in_out, bool native = false)
		{msg_type xvalue; pack_msg(xvalue, msg1, true); return pack_msg(as_tvalue(xvalue), msg2, in_out, native);}

	template<typename T> ENABLE_IF_IS(T, msg_type, bool) pack_msg(msg_type& msg, const tvalue<T>& other, bool native = false)
		{return native ? (msg.swap(other.v), !msg.empty()) : pack_msg(msg, other.v, native);}
	template<typename T> ENABLE_IF_IS_NOT(T, msg_type, bool) pack_msg(msg_type& msg, const tvalue<T>& other, bool native = false)
		{return pack_msg(msg, other.v, native);}
	template<typename T> ENABLE_IF_IS(T, msg_type, bool) pack_msg(const tvalue<T>& msg, container_type& in_out, bool native = false)
		{in_out.emplace_back().swap(msg.v); return pack_msg(in_out, native);}
	template<typename T> ENABLE_IF_IS_NOT(T, msg_type, bool) pack_msg(const tvalue<T>& msg, container_type& in_out, bool native = false)
		{return pack_msg(msg.v, in_out, native);}
	template<typename T, typename U> ENABLE_IF_IS(T, msg_type, bool)
	pack_msg(const tvalue<T>& msg1, const U& msg2, container_type& in_out, bool native = false)
		{in_out.emplace_back().swap(msg1.v); return pack_msg(msg2, in_out, native);}
	template<typename T, typename U> ENABLE_IF_IS_NOT(T, msg_type, bool)
	pack_msg(const tvalue<T>& msg1, const U& msg2, container_type& in_out, bool native = false)
		{return pack_msg(msg1.v, msg2, in_out, native);}
};
//packer concept

//just provide msg_type definition, you should not call any functions of it, but send msgs directly
template<typename MsgType>
class dummy_packer : public i_packer<MsgType>
{
public:
	using typename i_packer<MsgType>::msg_type;
	using typename i_packer<MsgType>::msg_ctype;

	//'typename dummy_packer::msg_type' can be 'msg_type', using full name is just to satisy old gcc (at least, gcc 4.1 will complain)
	virtual bool pack_msg(msg_type&, const char* const [], const size_t [], size_t, bool native = false) {assert(false); return false;}
};

//unpacker concept
template<typename MsgType>
class i_unpacker
{
public:
	typedef MsgType msg_type;
	typedef const msg_type msg_ctype;
	typedef list<msg_type> container_type;
	typedef ST_ASIO_RECV_BUFFER_TYPE buffer_type;

protected:
	i_unpacker() : _stripped(ST_ASIO_UNPACKER_STRIPPED) {}
	virtual ~i_unpacker() {}

public:
	bool stripped() const {return _stripped;}
	virtual void stripped(bool stripped_) {_stripped = stripped_;}

	virtual void reset() = 0;
	virtual void dump_left_data() const {}
	//heartbeat must not be included in msg_can, otherwise you must handle heartbeat at where you handle normal messages.
	virtual bool parse_msg(size_t bytes_transferred, container_type& msg_can) = 0;
	virtual void compose_msg(const char* data, size_t size, container_type& msg_can) {} //reliable UDP socket needs this
	virtual size_t completion_condition(const boost::system::error_code& ec, size_t bytes_transferred) {return 0;}
	virtual buffer_type prepare_next_recv() = 0;

	//this default implementation is meaningless, just satisfy compilers
	virtual char* raw_data(msg_type& msg) const {return const_cast<char*>(msg.data());}
	virtual const char* raw_data(msg_ctype& msg) const {return msg.data();}
	virtual size_t raw_data_len(msg_ctype& msg) const {return msg.size();}

private:
	bool _stripped;
};

//just provide msg_type definition, you should not call any functions of it nor store msg in it
template<typename MsgType>
class dummy_unpacker : public i_unpacker<MsgType>
{
public:
	using typename i_unpacker<MsgType>::msg_type;
	using typename i_unpacker<MsgType>::msg_ctype;
	using typename i_unpacker<MsgType>::container_type;
	using typename i_unpacker<MsgType>::buffer_type;

	virtual void reset() {}
	virtual bool parse_msg(size_t bytes_transferred, container_type& msg_can) {assert(false); return false;}
	virtual buffer_type prepare_next_recv() {assert(false); return buffer_type();}
};

namespace udp
{
	template<typename MsgType, typename Family = boost::asio::ip::udp>
	class udp_msg : public MsgType
	{
	public:
		typename Family::endpoint peer_addr;

		udp_msg() {}
		udp_msg(const typename Family::endpoint& _peer_addr) : peer_addr(_peer_addr) {}
		udp_msg(const typename Family::endpoint& _peer_addr, const MsgType& msg) : MsgType(msg), peer_addr(_peer_addr) {}
		udp_msg(const typename Family::endpoint& _peer_addr, const tvalue<MsgType>& msg) : peer_addr(_peer_addr) {swap(msg.v);}
		udp_msg(const tvalue<udp_msg>& other) {swap(other.v);}

		using MsgType::operator=;
		using MsgType::swap;
		void swap(udp_msg& other) {MsgType::swap(other); std::swap(peer_addr, other.peer_addr);}
	};
} //namespace
//unpacker concept

struct statistic
{
#ifdef ST_ASIO_FULL_STATISTIC
	struct duration : public boost::chrono::system_clock::duration
	{
		typedef boost::chrono::system_clock::duration super;

		duration() {reset();}
		super get_avg() const {return 0 == num ? super(*this) : *this / num;}
		void reset() {super::operator=(min_duration = max_duration = super()); num = 0;}

		duration& operator+=(const super& other)
		{
			super::operator+=(other);
			++num;

			if (max_duration < other)
				max_duration = other;
			if (0 == min_duration.count() || min_duration > other)
				min_duration = other;

			return *this;
		}
		duration& operator+=(const duration& other)
		{
			super::operator+=(other);
			num += other.num;

			if (max_duration < other.max_duration)
				max_duration = other.max_duration;
			if (0 == min_duration.count() || min_duration > other.min_duration)
				min_duration = other.min_duration;

			return *this;
		}
		duration& operator-=(const duration& other) {super::operator-=(other); num -= other.num; return *this;}

		float to_float() const {return to_float(*this);}
		static float to_float(const super& dur) {return boost::chrono::duration_cast<boost::chrono::duration<float> >(dur).count();}

		template<typename stream_type> friend stream_type& operator<<(stream_type& stream, const duration& dur)
		{
			return stream << dur.to_float() << "[" << duration::to_float(dur.min_duration) << ", "
				<< duration::to_float(dur.get_avg()) << " * " << dur.num << ", " << duration::to_float(dur.max_duration) << "]";
		}

		super min_duration, max_duration;
		boost::int_fast64_t num;
	};

	typedef boost::chrono::system_clock::time_point stat_time;
	static stat_time now() {return boost::chrono::system_clock::now();}
	typedef duration stat_duration;
#else
	struct dummy_duration //not a real duration
	{
		dummy_duration& operator+=(const dummy_duration& other) {return *this;} //just satisfy compiler(d1 += d2)
		dummy_duration& operator-=(const dummy_duration& other) {return *this;} //just satisfy compiler(d1 -= d2)
	};
	struct dummy_time {dummy_duration operator-(const dummy_time& other) {return dummy_duration();}}; //not a real time, just satisfy compiler(t1 - t2)

	typedef dummy_time stat_time;
	static stat_time now() {return stat_time();}
	typedef dummy_duration stat_duration;
#endif
	statistic() {reset_number();}

	void reset_number()
	{
		send_msg_sum = 0;
		send_byte_sum = 0;

		recv_msg_sum = 0;
		recv_byte_sum = 0;

		establish_time = 0;
		break_time = 0;

		last_send_time = 0;
		last_recv_time = 0;
	}

#ifdef ST_ASIO_FULL_STATISTIC
	void reset() {reset_number(); reset_duration();}
	void reset_duration()
	{
		send_delay_sum.reset();
		send_time_sum.reset();
		pack_time_sum.reset();

		dispatch_delay_sum.reset();
		recv_idle_sum.reset();
		handle_time_sum.reset();
		unpack_time_sum.reset();
	}
#else
	void reset() {reset_number();}
#endif

	statistic& operator+=(const struct statistic& other)
	{
		send_msg_sum += other.send_msg_sum;
		send_byte_sum += other.send_byte_sum;
		send_delay_sum += other.send_delay_sum;
		send_time_sum += other.send_time_sum;
		pack_time_sum += other.pack_time_sum;

		recv_msg_sum += other.recv_msg_sum;
		recv_byte_sum += other.recv_byte_sum;
		dispatch_delay_sum += other.dispatch_delay_sum;
		recv_idle_sum += other.recv_idle_sum;
		handle_time_sum += other.handle_time_sum;
		unpack_time_sum += other.unpack_time_sum;

		return *this;
	}

	statistic operator+(const struct statistic& other) const
	{
		struct statistic re = *this;
		re += other;

		return re;
	}

	statistic& operator-=(const struct statistic& other)
	{
		send_msg_sum -= other.send_msg_sum;
		send_byte_sum -= other.send_byte_sum;
		send_delay_sum -= other.send_delay_sum;
		send_time_sum -= other.send_time_sum;
		pack_time_sum -= other.pack_time_sum;

		recv_msg_sum -= other.recv_msg_sum;
		recv_byte_sum -= other.recv_byte_sum;
		dispatch_delay_sum -= other.dispatch_delay_sum;
		recv_idle_sum -= other.recv_idle_sum;
		handle_time_sum -= other.handle_time_sum;
		unpack_time_sum -= other.unpack_time_sum;

		return *this;
	}

	statistic operator-(const struct statistic& other) const
	{
		struct statistic re = *this;
		re -= other;

		return re;
	}

	std::string to_string() const
	{
		std::ostringstream s;
		s << "send relevant statistic:\nmessage sum: " << send_msg_sum << std::endl << "size in bytes: " << send_byte_sum << std::endl
#ifdef ST_ASIO_FULL_STATISTIC
			<< "send delay: " << send_delay_sum << std::endl << "send duration: " << send_time_sum << std::endl << "pack duration: " << pack_time_sum << std::endl
#endif
			<< "\nrecv relevant statistic:\nmessage sum: " << recv_msg_sum << std::endl << "size in bytes: " << recv_byte_sum
#ifdef ST_ASIO_FULL_STATISTIC
			<< "\ndispatch delay: " << dispatch_delay_sum << std::endl << "recv idle duration: " << recv_idle_sum << std::endl
			<< "msg handling duration: " << handle_time_sum << std::endl << "unpack duration: " << unpack_time_sum
#endif
		;return s.str();
	}

	//send relevant statistic
	boost::uint_fast64_t send_msg_sum; //msgs in sending buffer are not counted
	boost::uint_fast64_t send_byte_sum; //include data added by packer, msgs in sending buffer are not counted
	stat_duration send_delay_sum; //from send_(native_)msg (exclude msg packing) to boost::asio::async_write
	stat_duration send_time_sum; //from boost::asio::async_write to send_handler
	//above two items indicate your network's speed or load
	stat_duration pack_time_sum; //udp::socket_base will not gather this item

	//recv relevant statistic
	boost::uint_fast64_t recv_msg_sum; //msgs returned by i_unpacker::parse_msg
	boost::uint_fast64_t recv_byte_sum; //msgs (in bytes) returned by i_unpacker::parse_msg
	stat_duration dispatch_delay_sum; //from parse_msg(exclude msg unpacking) to on_msg_handle
	stat_duration recv_idle_sum; //during this duration, socket suspended msg reception (receiving buffer overflow)
	stat_duration handle_time_sum; //on_msg_handle (and on_msg) consumed time, this indicate the performance of msg handling
	stat_duration unpack_time_sum; //udp::socket_base will not gather this item

	time_t establish_time; //time of link establishment
	time_t break_time; //time of link broken

	time_t last_send_time; //include heartbeat
	time_t last_recv_time; //include heartbeat
};

class auto_duration
{
public:
	auto_duration(statistic::stat_duration& duration_) : started(true), begin_time(statistic::now()), duration(duration_) {}
	virtual ~auto_duration() {end();}

	void end() {if (started) duration += statistic::now() - begin_time; started = false;}

private:
	bool started;
	statistic::stat_time begin_time;
	statistic::stat_duration& duration;
};

enum sync_call_result {SUCCESS, NOT_APPLICABLE, DUPLICATE, TIMEOUT};

template<typename T> struct obj_with_begin_time : public T
{
	obj_with_begin_time() {}
	obj_with_begin_time(const T& obj) : T(obj) {restart();}
	obj_with_begin_time(const tvalue<T>& obj) {swap(obj.v);}
	obj_with_begin_time(const char* data, size_t size) : T(data, size) {restart();}
	obj_with_begin_time& operator=(const T& obj) {T::operator=(obj); restart(); return *this;}
	obj_with_begin_time& operator=(const tvalue<T>& obj) {T::clear(); swap(obj.v); return *this;}
	obj_with_begin_time(const obj_with_begin_time& other) : T(other), begin_time(other.begin_time) {}
	obj_with_begin_time(const tvalue<obj_with_begin_time>& other) {swap(other.v);}
	obj_with_begin_time& operator=(const obj_with_begin_time& other) {T::operator=(other); begin_time = other.begin_time; return *this;}
	obj_with_begin_time& operator=(const tvalue<obj_with_begin_time>& other) {clear(); swap(other.v);}

	void restart() {restart(statistic::now());}
	void restart(const typename statistic::stat_time& begin_time_) {begin_time = begin_time_;}
	void swap(T& obj) {T::swap(obj); restart();}
#if defined(_MSC_VER) && !defined(HAS_CONSTEXPR_IF) //workaround for the defect of MSVC's SFINAF
	void swap(const T&) {assert(false); unified_out::warning_out("DO NOT construct obj_with_begin_time from here!");}
	template<typename Any> ENABLE_IF_IS_NOT(Any, T, void)
	swap(const Any&) {assert(false); unified_out::warning_out("DO NOT construct obj_with_begin_time from here!");}
#endif
	void swap(obj_with_begin_time& other) {T::swap(other); std::swap(begin_time, other.begin_time);}

	void clear() {T::clear(); begin_time = typename statistic::stat_time();}

	typename statistic::stat_time begin_time;
};

#ifdef ST_ASIO_SYNC_RECV
#ifdef BOOST_THREAD_USES_CHRONO
typedef boost::condition_variable condition_variable;
#else
class condition_variable : public boost::condition_variable
{
public:
	template<typename Predicate> bool wait_for(boost::unique_lock<boost::mutex>& lock, const boost::chrono::milliseconds& duration, Predicate pred)
		{return timed_wait(lock, boost::posix_time::milliseconds(duration.count()), pred);}
};
#endif
#endif

#ifdef ST_ASIO_SYNC_SEND
template<typename T> struct obj_with_begin_time_promise : public obj_with_begin_time<T>
{
#ifndef BOOST_THREAD_FUTURE
#define BOOST_THREAD_FUTURE unique_future
#endif
	typedef boost::BOOST_THREAD_FUTURE<sync_call_result> future;
	typedef obj_with_begin_time<T> super;

	//for tvalues, they become empty after used here, see obj_with_begin_time for more details.
	obj_with_begin_time_promise(bool promise = false) {check_and_create_promise(promise);}
	obj_with_begin_time_promise(const T& obj, bool promise = false) : super(obj) {check_and_create_promise(promise);}
	obj_with_begin_time_promise(const tvalue<T>& obj, bool promise = false) {swap(obj.v, promise);}
	obj_with_begin_time_promise(const obj_with_begin_time_promise& other) : super(other), p(other.p) {}
	obj_with_begin_time_promise(const tvalue<obj_with_begin_time_promise>& other) {swap(other.v);}
	obj_with_begin_time_promise(const char* data, size_t size, bool promise = false) : super(data, size) {check_and_create_promise(promise);}
	obj_with_begin_time_promise& operator=(const obj_with_begin_time_promise& other) {super::operator=(other); p = other.p; return *this;}
	obj_with_begin_time_promise& operator=(const tvalue<obj_with_begin_time_promise>& other) {clear(); swap(other.v); return *this;}

	void swap(T& obj, bool promise = false) {super::swap(obj); check_and_create_promise(promise);}
#if defined(_MSC_VER) && !defined(HAS_CONSTEXPR_IF) //workaround for the defect of MSVC's SFINAF
	void swap(const T&, bool promise = false) {assert(false); unified_out::warning_out("DO NOT construct obj_with_begin_time_promise from here!");}
	template<typename Any> ENABLE_IF_IS_NOT(Any, T, void)
	swap(const Any&, bool promise = false) {assert(false); unified_out::warning_out("DO NOT construct obj_with_begin_time_promise from here!");}
#endif
	void swap(obj_with_begin_time_promise& other) {super::swap(other); p.swap(other.p);}

	void clear() {super::clear(); p.reset();}
	void check_and_create_promise(bool promise) {if (!promise) p.reset(); else if (!p) p = boost::make_shared<boost::promise<sync_call_result> >();}

	boost::shared_ptr<boost::promise<sync_call_result> > p;
};
#endif

//free functions, used to do something to any container(except map and multimap) optionally with any mutex
#if _MSVC_LANG >= 201103L || defined(__GXX_EXPERIMENTAL_CXX0X__) || __cplusplus >= 201103L
template<typename _Can, typename _Mutex, typename _Predicate, template<typename> class LockType = boost::lock_guard>
#else
template<typename _Can, typename _Mutex, typename _Predicate, template<typename> class LockType>
#endif
void do_something_to_all(_Can& __can, _Mutex& __mutex, const _Predicate& __pred)
{
	LockType<_Mutex> lock(__mutex);
	for (BOOST_AUTO(iter, __can.begin()); iter != __can.end(); ++iter) __pred(*iter);
}

template<typename _Can, typename _Predicate>
void do_something_to_all(_Can& __can, const _Predicate& __pred) {for (BOOST_AUTO(iter, __can.begin()); iter != __can.end(); ++iter) __pred(*iter);}

#if _MSVC_LANG >= 201103L || defined(__GXX_EXPERIMENTAL_CXX0X__) || __cplusplus >= 201103L
template<typename _Can, typename _Mutex, typename _Predicate, template<typename> class LockType = boost::lock_guard>
#else
template<typename _Can, typename _Mutex, typename _Predicate, template<typename> class LockType>
#endif
void do_something_to_one(_Can& __can, _Mutex& __mutex, const _Predicate& __pred)
{
	LockType<_Mutex> lock(__mutex);
	for (BOOST_AUTO(iter, __can.begin()); iter != __can.end(); ++iter) if (__pred(*iter)) break;
}

template<typename _Can, typename _Predicate>
void do_something_to_one(_Can& __can, const _Predicate& __pred) {for (BOOST_AUTO(iter, __can.begin()); iter != __can.end(); ++iter) if (__pred(*iter)) break;}

template<typename _Can>
size_t get_size_in_byte(const _Can& __can)
{
	size_t size_in_byte = 0;
#if _MSVC_LANG >= 201703L || __cplusplus >= 201703L
	do_something_to_all(__can, [&](const auto& item) {size_in_byte += item.size();});
#else
	do_something_to_all(__can, size_in_byte += boost::lambda::bind(&_Can::value_type::size, boost::lambda::_1));
#endif
	return size_in_byte;
}

//member functions, used to do something to any member container(except map and multimap) optionally with any member mutex
#define DO_SOMETHING_TO_ALL_MUTEX(CAN, MUTEX, LOCKTYPE) DO_SOMETHING_TO_ALL_MUTEX_NAME(do_something_to_all, CAN, MUTEX, LOCKTYPE)
#define DO_SOMETHING_TO_ALL(CAN) DO_SOMETHING_TO_ALL_NAME(do_something_to_all, CAN)

#define DO_SOMETHING_TO_ALL_MUTEX_NAME(NAME, CAN, MUTEX, LOCKTYPE) \
template<typename _Predicate> void NAME(const _Predicate& __pred) {LOCKTYPE lock(MUTEX); for (BOOST_AUTO(iter, CAN.begin()); iter != CAN.end(); ++iter) __pred(*iter);}

#define DO_SOMETHING_TO_ALL_NAME(NAME, CAN) \
template<typename _Predicate> void NAME(const _Predicate& __pred) {for (BOOST_AUTO(iter, CAN.begin()); iter != CAN.end(); ++iter) __pred(*iter);} \
template<typename _Predicate> void NAME(const _Predicate& __pred) const {for (BOOST_AUTO(iter, CAN.begin()); iter != CAN.end(); ++iter) __pred(*iter);}

#define DO_SOMETHING_TO_ONE_MUTEX(CAN, MUTEX, LOCKTYPE) DO_SOMETHING_TO_ONE_MUTEX_NAME(do_something_to_one, CAN, MUTEX, LOCKTYPE)
#define DO_SOMETHING_TO_ONE(CAN) DO_SOMETHING_TO_ONE_NAME(do_something_to_one, CAN)

#define DO_SOMETHING_TO_ONE_MUTEX_NAME(NAME, CAN, MUTEX, LOCKTYPE) \
template<typename _Predicate> void NAME(const _Predicate& __pred) \
	{LOCKTYPE lock(MUTEX); for (BOOST_AUTO(iter, CAN.begin()); iter != CAN.end(); ++iter) if (__pred(*iter)) break;}

#define DO_SOMETHING_TO_ONE_NAME(NAME, CAN) \
template<typename _Predicate> void NAME(const _Predicate& __pred) {for (BOOST_AUTO(iter, CAN.begin()); iter != CAN.end(); ++iter) if (__pred(*iter)) break;} \
template<typename _Predicate> void NAME(const _Predicate& __pred) const {for (BOOST_AUTO(iter, CAN.begin()); iter != CAN.end(); ++iter) if (__pred(*iter)) break;}

//used by both TCP and UDP
#define SAFE_SEND_MSG_CHECK(F_VALUE) \
while (!can_overflow && !ST_THIS shrink_send_buffer()) \
{ \
	if (!is_ready()) return F_VALUE; \
	boost::this_thread::sleep_for(boost::chrono::milliseconds(50)); \
}

#define GET_PENDING_MSG_SIZE(FUNNAME, CAN) size_t FUNNAME() const {return CAN.size_in_byte();}
#define POP_FIRST_PENDING_MSG(FUNNAME, CAN, MSGTYPE) void FUNNAME(MSGTYPE& msg) {msg.clear(); CAN.try_dequeue(msg);}
#define POP_FIRST_PENDING_MSG_NOTIFY(FUNNAME, CAN, MSGTYPE) void FUNNAME(MSGTYPE& msg) \
	{msg.clear(); if (CAN.try_dequeue(msg)) {if (msg.p) msg.p->set_value(NOT_APPLICABLE);}}
#define POP_ALL_PENDING_MSG(FUNNAME, CAN, CANTYPE) void FUNNAME(CANTYPE& can) {can.clear(); CAN.swap(can);}
#define POP_ALL_PENDING_MSG_NOTIFY(FUNNAME, CAN, CANTYPE) void FUNNAME(CANTYPE& can) \
	{can.clear(); CAN.swap(can); for (BOOST_AUTO(iter, can.begin()); iter != can.end(); ++iter) if (iter->p) iter->p->set_value(NOT_APPLICABLE);}

///////////////////////////////////////////////////
//TCP msg sending interface
#define TCP_SEND_MSG_CALL_SWITCH(FUNNAME, TYPE) \
TYPE FUNNAME(const char* pstr, size_t len, bool can_overflow = false, bool prior = false) {return FUNNAME(&pstr, &len, 1, can_overflow, prior);} \
template<size_t size> TYPE FUNNAME(char(&buff)[size], size_t len, bool can_overflow = false, bool prior = false) \
	{return FUNNAME((char*) buff, std::min(size, len), can_overflow, prior);} \
template<size_t size> TYPE FUNNAME(const char(&buff)[size], bool can_overflow = false, bool prior = false) \
	{return FUNNAME(buff, size, can_overflow, prior);}

#define TCP_SEND_MSG(FUNNAME, NATIVE) \
template<typename T> ENABLE_IF_IS_CLASS(T, bool) FUNNAME(const T& msg, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	else constexpr_if (!IS_MOVEABLE(in_msg_type, T)) \
	{ \
		auto_duration dur(stat.pack_time_sum); \
		in_msg_type xvalue; \
		ST_THIS packer()->pack_msg(xvalue, msg, NATIVE); \
		dur.end(); \
		return do_direct_send_msg(as_tvalue(xvalue), prior); \
	} \
	typename Packer::container_type msg_can; \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg, msg_can, NATIVE); \
	dur.end(); \
	return re && do_direct_send_msgs(msg_can, prior); \
} \
template<typename T, typename U> ENABLE_IF_IS_CLASS_2(T, U, bool) FUNNAME(const T& msg1, const U& msg2, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	typename Packer::container_type msg_can; \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg1, msg2, msg_can, NATIVE); \
	dur.end(); \
	return re && do_direct_send_msgs(msg_can, prior); \
} \
bool FUNNAME(typename Packer::container_type& msg_can, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg_can, NATIVE); \
	dur.end(); \
	return re && do_direct_send_msgs(msg_can, prior); \
} \
bool FUNNAME(const char* const pstr[], const size_t len[], size_t num, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	auto_duration dur(stat.pack_time_sum); \
	in_msg_type msg; \
	ST_THIS packer()->pack_msg(msg, pstr, len, num, NATIVE); \
	dur.end(); \
	return do_direct_send_msg(as_tvalue(msg), prior); \
} \
TCP_SEND_MSG_CALL_SWITCH(FUNNAME, bool)

//guarantee send msg successfully even if can_overflow equal to false, success at here just means putting the msg into tcp::socket_base's
// send buffer successfully
//if can_overflow equal to false and the buffer is not available, will wait until it becomes available
#define TCP_SAFE_SEND_MSG(FUNNAME, SEND_FUNNAME) \
template<typename T> ENABLE_IF_IS_CLASS(T, bool) FUNNAME(const T& msg, bool can_overflow = false, bool prior = false) \
	{SAFE_SEND_MSG_CHECK(false); return SEND_FUNNAME(msg, true, prior);} \
template<typename T, typename U> ENABLE_IF_IS_CLASS_2(T, U, bool) FUNNAME(const T& msg1, const U& msg2, bool can_overflow = false, bool prior = false) \
	{SAFE_SEND_MSG_CHECK(false); return SEND_FUNNAME(msg1, msg2, true, prior);} \
bool FUNNAME(typename Packer::container_type& msg_can, bool can_overflow = false, bool prior = false) \
	{SAFE_SEND_MSG_CHECK(false); return SEND_FUNNAME(msg_can, true, prior);} \
bool FUNNAME(const char* const pstr[], const size_t len[], size_t num, bool can_overflow = false, bool prior = false) \
	{SAFE_SEND_MSG_CHECK(false); return SEND_FUNNAME(pstr, len, num, true, prior);} \
TCP_SEND_MSG_CALL_SWITCH(FUNNAME, bool)

#define TCP_BROADCAST_MSG(FUNNAME, SEND_FUNNAME) \
template<typename T> ENABLE_IF_IS_CLASS(T, void) FUNNAME(const T& msg, bool can_overflow = false, bool prior = false) \
	{ST_THIS do_something_to_all(boost::bind((bool (Socket::*)(const T&, bool, bool)) &Socket::SEND_FUNNAME, \
		boost::placeholders::_1, boost::cref(msg), can_overflow, prior));} \
template<typename T, typename U> ENABLE_IF_IS_CLASS_2(T, U, void) FUNNAME(const T& msg1, const U& msg2, bool can_overflow = false, bool prior = false) \
	{ST_THIS do_something_to_all(boost::bind((bool (Socket::*)(const T&, const U&, bool, bool)) &Socket::SEND_FUNNAME, \
		boost::placeholders::_1, boost::cref(msg1), boost::cref(msg2), can_overflow, prior));} \
void FUNNAME(const char* const pstr[], const size_t len[], size_t num, bool can_overflow = false, bool prior = false) \
	{ST_THIS do_something_to_all(boost::bind((bool (Socket::*)(const char* const[], const size_t[], size_t, bool, bool)) &Socket::SEND_FUNNAME, \
		boost::placeholders::_1, pstr, len, num, can_overflow, prior));} \
TCP_SEND_MSG_CALL_SWITCH(FUNNAME, void)
//TCP msg sending interface
///////////////////////////////////////////////////

#ifdef ST_ASIO_SYNC_SEND
///////////////////////////////////////////////////
//TCP sync msg sending interface
#define TCP_SYNC_SEND_MSG_CALL_SWITCH(FUNNAME) \
sync_call_result FUNNAME(const char* pstr, size_t len, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(&pstr, &len, 1, duration, can_overflow, prior);} \
template<size_t size> sync_call_result FUNNAME(char(&buff)[size], size_t len, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME((char*) buff, std::min(size, len), duration, can_overflow, prior);} \
template<size_t size> sync_call_result FUNNAME(const char(&buff)[size], bool can_overflow = false, bool prior = false) \
	{return FUNNAME(buff, size, can_overflow, prior);}

#define TCP_SYNC_SEND_MSG(FUNNAME, NATIVE) \
template<typename T> ENABLE_IF_IS_CLASS(T, sync_call_result) FUNNAME(const T& msg, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	else constexpr_if (!IS_MOVEABLE(in_msg_type, T)) \
	{ \
		auto_duration dur(stat.pack_time_sum); \
		in_msg_type xvalue; \
		ST_THIS packer()->pack_msg(xvalue, msg, NATIVE); \
		dur.end(); \
		return do_direct_sync_send_msg(as_tvalue(xvalue), duration, prior); \
	} \
	typename Packer::container_type msg_can; \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg, msg_can, NATIVE); \
	dur.end(); \
	return re ? do_direct_sync_send_msgs(msg_can, duration, prior) : NOT_APPLICABLE; \
} \
template<typename T, typename U> ENABLE_IF_IS_CLASS_2(T, U, sync_call_result) \
FUNNAME(const T& msg1, const U& msg2, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	typename Packer::container_type msg_can; \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg1, msg2, msg_can, NATIVE); \
	dur.end(); \
	return re ? do_direct_sync_send_msgs(msg_can, duration, prior) : NOT_APPLICABLE; \
} \
sync_call_result FUNNAME(typename Packer::container_type& msg_can, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg_can, NATIVE); \
	dur.end(); \
	return re ? do_direct_sync_send_msgs(msg_can, duration, prior) : NOT_APPLICABLE; \
} \
sync_call_result FUNNAME(const char* const pstr[], const size_t len[], size_t num, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	auto_duration dur(stat.pack_time_sum); \
	in_msg_type msg; \
	ST_THIS packer()->pack_msg(msg, pstr, len, num, NATIVE); \
	dur.end(); \
	return do_direct_sync_send_msg(as_tvalue(msg), duration, prior); \
} \
TCP_SYNC_SEND_MSG_CALL_SWITCH(FUNNAME)

//guarantee send msg successfully even if can_overflow equal to false, success at here just means putting the msg into tcp::socket_base's
// send buffer successfully
//if can_overflow equal to false and the buffer is not available, will wait until it becomes available
#define TCP_SYNC_SAFE_SEND_MSG(FUNNAME, SEND_FUNNAME) \
template<typename T> ENABLE_IF_IS_CLASS(T, sync_call_result) FUNNAME(const T& msg, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{SAFE_SEND_MSG_CHECK(NOT_APPLICABLE); return SEND_FUNNAME(msg, duration, true, prior);} \
template<typename T, typename U> ENABLE_IF_IS_CLASS_2(T, U, sync_call_result) \
FUNNAME(const T& msg1, const U& msg2, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{SAFE_SEND_MSG_CHECK(NOT_APPLICABLE); return SEND_FUNNAME(msg1, msg2, duration, true, prior);} \
sync_call_result FUNNAME(typename Packer::container_type& msg_can, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{SAFE_SEND_MSG_CHECK(NOT_APPLICABLE); return SEND_FUNNAME(msg_can, duration, true, prior);} \
sync_call_result FUNNAME(const char* const pstr[], const size_t len[], size_t num, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{SAFE_SEND_MSG_CHECK(NOT_APPLICABLE); return SEND_FUNNAME(pstr, len, num, duration, true, prior);} \
TCP_SYNC_SEND_MSG_CALL_SWITCH(FUNNAME)
//TCP sync msg sending interface
///////////////////////////////////////////////////
#endif

///////////////////////////////////////////////////
//UDP msg sending interface
#define UDP_SEND_MSG_CALL_SWITCH(FUNNAME) \
template<typename T> ENABLE_IF_IS_CLASS(T, bool) FUNNAME(const T& msg, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, msg, can_overflow, prior);} \
bool FUNNAME(const char* const pstr[], const size_t len[], size_t num, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, pstr, len, num, can_overflow, prior);} \
bool FUNNAME(const char* pstr, size_t len, bool can_overflow = false, bool prior = false) {return FUNNAME(peer_addr, pstr, len, can_overflow, prior);} \
template<size_t size> bool FUNNAME(char(&buff)[size], size_t len, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, buff, len, can_overflow, prior);} \
template<size_t size> bool FUNNAME(const char(&buff)[size], bool can_overflow = false, bool prior = false) \
	{return FUNNAME(buff, size, can_overflow, prior);} \
bool FUNNAME(const typename Family::endpoint& peer_addr, const char* pstr, size_t len, bool can_overflow = false, bool prior = false) \
    {return FUNNAME(peer_addr, &pstr, &len, 1, can_overflow, prior);} \
template<size_t size> bool FUNNAME(const typename Family::endpoint& peer_addr, char(&buff)[size], size_t len, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, (char*) buff, std::min(size, len), can_overflow, prior);} \
template<size_t size> bool FUNNAME(const typename Family::endpoint& peer_addr, const char(&buff)[size], bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, buff, size, can_overflow, prior);}

#define UDP_SEND_MSG(FUNNAME, NATIVE) \
template<typename T> ENABLE_IF_IS_CLASS(T, bool) \
FUNNAME(const typename Family::endpoint& peer_addr, const T& msg, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	in_msg_type xvalue(peer_addr); \
	ST_THIS packer()->pack_msg(xvalue, msg, NATIVE); \
	return do_direct_send_msg(as_tvalue(xvalue), prior); \
} \
bool FUNNAME(const typename Family::endpoint& peer_addr, \
	const char* const pstr[], const size_t len[], size_t num, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	in_msg_type msg(peer_addr); \
	ST_THIS packer()->pack_msg(msg, pstr, len, num, NATIVE); \
	return do_direct_send_msg(as_tvalue(msg), prior); \
} \
UDP_SEND_MSG_CALL_SWITCH(FUNNAME)

//guarantee send msg successfully even if can_overflow equal to false, success at here just means putting the msg into udp::socket_base's
// send buffer successfully
//if can_overflow equal to false and the buffer is not available, will wait until it becomes available
#define UDP_SAFE_SEND_MSG(FUNNAME, SEND_FUNNAME) \
template<typename T> ENABLE_IF_IS_CLASS(T, bool) \
FUNNAME(const typename Family::endpoint& peer_addr, const T& msg, bool can_overflow = false, bool prior = false) \
	{SAFE_SEND_MSG_CHECK(false); return SEND_FUNNAME(peer_addr, msg, true, prior);} \
bool FUNNAME(const typename Family::endpoint& peer_addr, \
	const char* const pstr[], const size_t len[], size_t num, bool can_overflow = false, bool prior = false) \
	{SAFE_SEND_MSG_CHECK(false); return SEND_FUNNAME(peer_addr, pstr, len, num, true, prior);} \
UDP_SEND_MSG_CALL_SWITCH(FUNNAME)
//UDP msg sending interface
///////////////////////////////////////////////////

#ifdef ST_ASIO_SYNC_SEND
///////////////////////////////////////////////////
//UDP sync msg sending interface
#define UDP_SYNC_SEND_MSG_CALL_SWITCH(FUNNAME) \
template<typename T> ENABLE_IF_IS_CLASS(T, sync_call_result) FUNNAME(const T& msg, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, msg, duration, can_overflow, prior);} \
sync_call_result FUNNAME(const char* const pstr[], const size_t len[], size_t num, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, pstr, len, num, duration, can_overflow, prior);} \
sync_call_result FUNNAME(const char* pstr, size_t len, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, pstr, len, duration, can_overflow, prior);} \
template<size_t size> sync_call_result FUNNAME(char(&buff)[size], size_t len, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, buff, len, duration, can_overflow, prior);} \
template<size_t size> sync_call_result FUNNAME(const char(&buff)[size], unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, buff, size, duration, can_overflow, prior);} \
sync_call_result FUNNAME(const typename Family::endpoint& peer_addr, \
	const char* pstr, size_t len, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, &pstr, &len, 1, duration, can_overflow, prior);} \
template<size_t size> sync_call_result FUNNAME(const typename Family::endpoint& peer_addr, \
	char(&buff)[size], size_t len, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, (char*) buff, std::min(size, len), duration, can_overflow, prior);} \
template<size_t size> sync_call_result FUNNAME(const typename Family::endpoint& peer_addr, \
	const char(&buff)[size], unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, buff, size, duration, can_overflow, prior);}

#define UDP_SYNC_SEND_MSG(FUNNAME, NATIVE) \
template<typename T> ENABLE_IF_IS_CLASS(T, sync_call_result) FUNNAME(const typename Family::endpoint& peer_addr, \
	const T& msg, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	in_msg_type xvalue(peer_addr); \
	ST_THIS packer()->pack_msg(xvalue, msg, NATIVE); \
	return do_direct_sync_send_msg(as_tvalue(xvalue), duration, prior); \
} \
sync_call_result FUNNAME(const typename Family::endpoint& peer_addr, \
	const char* const pstr[], const size_t len[], size_t num, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	in_msg_type msg(peer_addr); \
	ST_THIS packer()->pack_msg(msg, pstr, len, num, NATIVE); \
	return do_direct_sync_send_msg(msg, duration, prior); \
} \
UDP_SYNC_SEND_MSG_CALL_SWITCH(FUNNAME)

//guarantee send msg successfully even if can_overflow equal to false, success at here just means putting the msg into udp::socket_base's
// send buffer successfully
//if can_overflow equal to false and the buffer is not available, will wait until it becomes available
#define UDP_SYNC_SAFE_SEND_MSG(FUNNAME, SEND_FUNNAME) \
template<typename T> ENABLE_IF_IS_CLASS(T, sync_call_result) FUNNAME(const typename Family::endpoint& peer_addr, \
	const T& msg, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{SAFE_SEND_MSG_CHECK(NOT_APPLICABLE); return SEND_FUNNAME(peer_addr, msg, duration, true, prior);} \
sync_call_result FUNNAME(const typename Family::endpoint& peer_addr, \
	const char* const pstr[], const size_t len[], size_t num, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{SAFE_SEND_MSG_CHECK(NOT_APPLICABLE); return SEND_FUNNAME(peer_addr, pstr, len, num, duration, true, prior);} \
UDP_SYNC_SEND_MSG_CALL_SWITCH(FUNNAME)
//UDP sync msg sending interface
///////////////////////////////////////////////////
#endif

} //namespace

#endif /* ST_ASIO_BASE_H_ */
