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
#include <stdarg.h>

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
#include <boost/static_assert.hpp>
#include <boost/typeof/typeof.hpp>
#include <boost/container/list.hpp>
#include <boost/lambda/lambda.hpp>
#include <boost/lambda/bind.hpp>
#include <boost/lambda/if.hpp>
#if BOOST_VERSION >= 105300
#include <boost/atomic.hpp>
#endif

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
	object_buffer(T* _buffer) : buffer(_buffer) {}

	buffer_ctype& raw_buffer() const {return buffer;}
	void raw_buffer(T* _buffer) {buffer.reset(_buffer);}
	void raw_buffer(buffer_ctype& _buffer) {buffer = _buffer;}
	void raw_buffer(buffer_type& _buffer) {clear(); boost::swap(buffer, _buffer);}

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
public:
	unique_buffer() {}
	unique_buffer(T* _buffer) : object_buffer<boost::scoped_ptr, T>(_buffer) {}
};

//unlike unique_buffer, shared_buffer is copyable (seemingly), but unique_buffer is a bit more efficient.
template<typename T> class shared_buffer : public object_buffer<boost::shared_ptr, T>
{
public:
	shared_buffer() {}
	shared_buffer(T* _buffer) : object_buffer<boost::shared_ptr, T>(_buffer) {}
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
	//no native parameter anymore, which means it's always false, if true, you should call direct_(sync_)send_msg instead
	virtual bool pack_msg(msg_type& msg, container_type& msg_can) {return false;}
	virtual bool pack_msg(msg_type& msg1, msg_type& msg2, container_type& msg_can) {return false;}
	virtual bool pack_msg(container_type& in, container_type& out) {return false;}
	virtual bool pack_heartbeat(msg_type& msg) {return false;}

	//this default implementation is meaningless, just satisfy compilers
	virtual char* raw_data(msg_type& msg) const {return const_cast<char*>(msg.data());}
	virtual const char* raw_data(msg_ctype& msg) const {return msg.data();}
	virtual size_t raw_data_len(msg_ctype& msg) const {return msg.size();}

	bool pack_msg(msg_type& msg, const char* pstr, size_t len, bool native = false) {return pack_msg(msg, &pstr, &len, 1, native);}
	bool pack_msg(msg_type& msg, const std::string& str, bool native = false) {return pack_msg(msg, str.data(), str.size(), native);}
	bool pack_msg(msg_ctype& msg, container_type& msg_can) {msg_type stub(msg); return pack_msg(stub, msg_can);}
	bool pack_msg(msg_ctype& msg1, msg_ctype& msg2, container_type& msg_can) {msg_type stub1(msg1), stub2(msg2); return pack_msg(stub1, stub2, msg_can);}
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
	virtual bool pack_msg(typename dummy_packer::msg_type& msg, const char* const pstr[], const size_t len[], size_t num, bool native = false) {assert(false); return false;}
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
		udp_msg(const typename Family::endpoint& _peer_addr, MsgType& msg) : peer_addr(_peer_addr) {MsgType::swap(msg);} //after this call, msg becomes empty, please note.

		using MsgType::operator=;
		using MsgType::swap;
		void swap(udp_msg& other) {MsgType::swap(other); std::swap(peer_addr, other.peer_addr);}

		udp_msg(const udp_msg& other) : MsgType(other), peer_addr(other.peer_addr) {}
		udp_msg(udp_msg& other) {swap(other);} //after this call, other becomes empty, please note.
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
	boost::uint_fast64_t send_msg_sum; //not counted msgs in sending buffer
	boost::uint_fast64_t send_byte_sum; //include data added by packer, not counted msgs in sending buffer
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

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable:4521)
#pragma warning(disable:4522)
#endif
template<typename T> struct obj_with_begin_time : public T
{
	obj_with_begin_time() {}
	obj_with_begin_time(const T& obj) : T(obj) {restart();}
	obj_with_begin_time(T& obj) {T::swap(obj); restart();} //after this call, obj becomes empty, please note.
	obj_with_begin_time& operator=(const T& obj) {T::operator=(obj); restart(); return *this;}
	obj_with_begin_time& operator=(T& obj) {T::clear(); T::swap(obj); restart(); return *this;} //after this call, obj becomes empty, please note.
	obj_with_begin_time(const obj_with_begin_time& other) : T(other), begin_time(other.begin_time) {}
	obj_with_begin_time(obj_with_begin_time& other) {swap(other);} //after this call, other becomes empty, please note.
	obj_with_begin_time& operator=(const obj_with_begin_time& other) {T::operator=(other); begin_time = other.begin_time; return *this;}
	obj_with_begin_time& operator=(obj_with_begin_time& other) {clear(); swap(other);} //after this call, other becomes empty, please note.

	void restart() {restart(statistic::now());}
	void restart(const typename statistic::stat_time& begin_time_) {begin_time = begin_time_;}
	void swap(T& obj) {T::swap(obj); restart();}
	void swap(obj_with_begin_time& other) {T::swap(other); std::swap(begin_time, other.begin_time);}

	void clear() {T::clear(); begin_time = typename statistic::stat_time();}

	typename statistic::stat_time begin_time;
};
#ifdef _MSC_VER
#pragma warning(pop)
#endif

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
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable:4521)
#pragma warning(disable:4522)
#endif
template<typename T> struct obj_with_begin_time_promise : public obj_with_begin_time<T>
{
#ifndef BOOST_THREAD_FUTURE
#define BOOST_THREAD_FUTURE unique_future
#endif
	typedef boost::BOOST_THREAD_FUTURE<sync_call_result> future;
	typedef obj_with_begin_time<T> super;

	//for reference lvalues, they become empty after used here, see obj_with_begin_time for more details.
	obj_with_begin_time_promise(bool need_promise = false) {check_and_create_promise(need_promise);}
	obj_with_begin_time_promise(const T& obj, bool need_promise = false) : super(obj) {check_and_create_promise(need_promise);}
	obj_with_begin_time_promise(T& obj, bool need_promise = false) : super(obj) {check_and_create_promise(need_promise);}
	obj_with_begin_time_promise(const obj_with_begin_time_promise& other) : super(other), p(other.p) {}
	obj_with_begin_time_promise(obj_with_begin_time_promise& other) : super(other) {p.swap(other.p);}
	obj_with_begin_time_promise& operator=(const obj_with_begin_time_promise& other) {super::operator=(other); p = other.p; return *this;}
	obj_with_begin_time_promise& operator=(obj_with_begin_time_promise& other) {clear(); swap(other); return *this;}

	void swap(T& obj, bool need_promise = false) {super::swap(obj); check_and_create_promise(need_promise);}
	void swap(obj_with_begin_time_promise& other) {super::swap(other); p.swap(other.p);}

	void clear() {super::clear(); p.reset();}
	void check_and_create_promise(bool need_promise) {if (!need_promise) p.reset(); else if (!p) p = boost::make_shared<boost::promise<sync_call_result> >();}

	boost::shared_ptr<boost::promise<sync_call_result> > p;
};
#ifdef _MSC_VER
#pragma warning(pop)
#endif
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
TYPE FUNNAME(char* pstr, size_t len, bool can_overflow = false, bool prior = false) {return FUNNAME(&pstr, &len, 1, can_overflow, prior);} \
template<typename Buffer> \
TYPE FUNNAME(const Buffer& buffer, bool can_overflow = false, bool prior = false) {return FUNNAME(buffer.data(), buffer.size(), can_overflow, prior);}

#define TCP_SEND_MSG(FUNNAME, NATIVE) \
bool FUNNAME(in_msg_type& msg, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	else constexpr_if (NATIVE) \
		return do_direct_send_msg(msg, prior); \
	typename Packer::container_type msg_can; \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg, msg_can); \
	dur.end(); \
	return re && do_direct_send_msg(msg_can, prior); \
} \
bool FUNNAME(in_msg_ctype& msg, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	else constexpr_if (NATIVE) \
		return do_direct_send_msg(msg, prior); \
	typename Packer::container_type msg_can; \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg, msg_can); \
	dur.end(); \
	return re && do_direct_send_msg(msg_can, prior); \
} \
bool FUNNAME(in_msg_type& msg1, in_msg_type& msg2, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	typename Packer::container_type msg_can; \
	constexpr_if (NATIVE) \
	{ \
		msg_can.emplace_back().swap(msg1); msg_can.emplace_back().swap(msg2); \
		return do_direct_send_msg(msg_can, prior); \
	} \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg1, msg2, msg_can); \
	dur.end(); \
	return re && do_direct_send_msg(msg_can, prior); \
} \
bool FUNNAME(in_msg_ctype& msg1, in_msg_ctype& msg2, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	typename Packer::container_type msg_can; \
	constexpr_if (NATIVE) \
	{ \
		msg_can.emplace_back(msg1); msg_can.emplace_back(msg2); \
		return do_direct_send_msg(msg_can, prior); \
	} \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg1, msg2, msg_can); \
	dur.end(); \
	return re && do_direct_send_msg(msg_can, prior); \
} \
bool FUNNAME(typename Packer::container_type& msg_can, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	else constexpr_if (NATIVE) \
		return do_direct_send_msg(msg_can, prior); \
	typename Packer::container_type out; \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg_can, out); \
	dur.end(); \
	return re && do_direct_send_msg(out, prior); \
} \
bool FUNNAME(const char* const pstr[], const size_t len[], size_t num, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	auto_duration dur(stat.pack_time_sum); \
	in_msg_type msg; \
	ST_THIS packer()->pack_msg(msg, pstr, len, num, NATIVE); \
	dur.end(); \
	return do_direct_send_msg(msg, prior); \
} \
TCP_SEND_MSG_CALL_SWITCH(FUNNAME, bool)

//guarantee send msg successfully even if can_overflow equal to false, success at here just means putting the msg into tcp::socket_base's send buffer successfully
//if can_overflow equal to false and the buffer is not available, will wait until it becomes available
#define TCP_SAFE_SEND_MSG(FUNNAME, SEND_FUNNAME) \
bool FUNNAME(in_msg_type& msg, bool can_overflow = false, bool prior = false) \
	{while (!SEND_FUNNAME(msg, can_overflow, prior)) SAFE_SEND_MSG_CHECK(false) return true;} \
bool FUNNAME(in_msg_ctype& msg, bool can_overflow = false, bool prior = false) \
	{while (!SEND_FUNNAME(msg, can_overflow, prior)) SAFE_SEND_MSG_CHECK(false) return true;} \
bool FUNNAME(in_msg_type& msg1, in_msg_type& msg2, bool can_overflow = false, bool prior = false) \
	{while (!SEND_FUNNAME(msg1, msg2, can_overflow, prior)) SAFE_SEND_MSG_CHECK(false) return true;} \
bool FUNNAME(in_msg_ctype& msg1, in_msg_ctype& msg2, bool can_overflow = false, bool prior = false) \
	{while (!SEND_FUNNAME(msg1, msg2, can_overflow, prior)) SAFE_SEND_MSG_CHECK(false) return true;} \
bool FUNNAME(typename Packer::container_type& msg_can, bool can_overflow = false, bool prior = false) \
	{while (!SEND_FUNNAME(msg_can, can_overflow, prior)) SAFE_SEND_MSG_CHECK(false) return true;} \
bool FUNNAME(const char* const pstr[], const size_t len[], size_t num, bool can_overflow = false, bool prior = false) \
	{while (!SEND_FUNNAME(pstr, len, num, can_overflow, prior)) SAFE_SEND_MSG_CHECK(false) return true;} \
TCP_SEND_MSG_CALL_SWITCH(FUNNAME, bool)

#define TCP_BROADCAST_MSG(FUNNAME, SEND_FUNNAME) \
void FUNNAME(typename Pool::in_msg_ctype& msg, bool can_overflow = false, bool prior = false) \
	{ST_THIS do_something_to_all(boost::bind((bool (Socket::*)(typename Pool::in_msg_ctype&, bool, bool)) &Socket::SEND_FUNNAME, \
		boost::placeholders::_1, boost::cref(msg), can_overflow, prior));} \
void FUNNAME(typename Pool::in_msg_ctype& msg1, typename Pool::in_msg_ctype& msg2, bool can_overflow = false, bool prior = false) \
	{ST_THIS do_something_to_all(boost::bind((bool (Socket::*)(typename Pool::in_msg_ctype&, typename Pool::in_msg_ctype&, bool, bool)) &Socket::SEND_FUNNAME, \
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
#define TCP_SYNC_SEND_MSG_CALL_SWITCH(FUNNAME, TYPE) \
TYPE FUNNAME(const char* pstr, size_t len, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(&pstr, &len, 1, duration, can_overflow, prior);} \
TYPE FUNNAME(char* pstr, size_t len, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(&pstr, &len, 1, duration, can_overflow, prior);} \
template<typename Buffer> TYPE FUNNAME(const Buffer& buffer, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(buffer.data(), buffer.size(), duration, can_overflow, prior);}

#define TCP_SYNC_SEND_MSG(FUNNAME, NATIVE) \
sync_call_result FUNNAME(in_msg_type& msg, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	else constexpr_if (NATIVE) \
		return do_direct_sync_send_msg(msg, duration, prior); \
	typename Packer::container_type msg_can; \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg, msg_can); \
	dur.end(); \
	return re ? do_direct_sync_send_msg(msg_can, duration, prior) : NOT_APPLICABLE; \
} \
sync_call_result FUNNAME(in_msg_ctype& msg, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	else constexpr_if (NATIVE) \
		return do_direct_sync_send_msg(msg, duration, prior); \
	typename Packer::container_type msg_can; \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg, msg_can); \
	dur.end(); \
	return re ? do_direct_sync_send_msg(msg_can, duration, prior) : NOT_APPLICABLE; \
} \
sync_call_result FUNNAME(in_msg_type& msg1, in_msg_type& msg2, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	typename Packer::container_type msg_can; \
	constexpr_if (NATIVE) \
	{ \
		msg_can.emplace_back().swap(msg1); msg_can.emplace_back().swap(msg2); \
		return do_direct_sync_send_msg(msg_can, duration, prior); \
	} \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg1, msg2, msg_can); \
	dur.end(); \
	return re ? do_direct_sync_send_msg(msg_can, duration, prior) : NOT_APPLICABLE; \
} \
sync_call_result FUNNAME(in_msg_ctype& msg1, in_msg_ctype& msg2, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	typename Packer::container_type msg_can; \
	constexpr_if (NATIVE) \
	{ \
		msg_can.emplace_back(msg1); msg_can.emplace_back(msg2); \
		return do_direct_sync_send_msg(msg_can, duration, prior); \
	} \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg1, msg2, msg_can); \
	dur.end(); \
	return re ? do_direct_sync_send_msg(msg_can, duration, prior) : NOT_APPLICABLE; \
} \
sync_call_result FUNNAME(typename Packer::container_type& msg_can, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	else constexpr_if (NATIVE) \
		return do_direct_sync_send_msg(msg_can, duration, prior); \
	typename Packer::container_type out; \
	auto_duration dur(stat.pack_time_sum); \
	bool re = ST_THIS packer()->pack_msg(msg_can, out); \
	dur.end(); \
	return re ? do_direct_sync_send_msg(out, duration, prior) : NOT_APPLICABLE; \
} \
sync_call_result FUNNAME(const char* const pstr[], const size_t len[], size_t num, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	auto_duration dur(stat.pack_time_sum); \
	in_msg_type msg; \
	ST_THIS packer()->pack_msg(msg, pstr, len, num, NATIVE); \
	dur.end(); \
	return do_direct_sync_send_msg(msg, duration, prior); \
} \
TCP_SYNC_SEND_MSG_CALL_SWITCH(FUNNAME, sync_call_result)

//guarantee send msg successfully even if can_overflow equal to false, success at here just means putting the msg into tcp::socket_base's send buffer successfully
//if can_overflow equal to false and the buffer is not available, will wait until it becomes available
#define TCP_SYNC_SAFE_SEND_MSG(FUNNAME, SEND_FUNNAME) \
sync_call_result FUNNAME(in_msg_type& msg, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{while (SUCCESS != SEND_FUNNAME(msg, duration, can_overflow, prior)) \
		SAFE_SEND_MSG_CHECK(NOT_APPLICABLE) return SUCCESS;} \
sync_call_result FUNNAME(in_msg_ctype& msg, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{while (SUCCESS != SEND_FUNNAME(msg, duration, can_overflow, prior)) \
		SAFE_SEND_MSG_CHECK(NOT_APPLICABLE) return SUCCESS;} \
sync_call_result FUNNAME(in_msg_type& msg1, in_msg_type& msg2, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{while (SUCCESS != SEND_FUNNAME(msg1, msg2, duration, can_overflow, prior)) \
		SAFE_SEND_MSG_CHECK(NOT_APPLICABLE) return SUCCESS;} \
sync_call_result FUNNAME(in_msg_ctype& msg1, in_msg_ctype& msg2, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{while (SUCCESS != SEND_FUNNAME(msg1, msg2, duration, can_overflow, prior)) \
		SAFE_SEND_MSG_CHECK(NOT_APPLICABLE) return SUCCESS;} \
sync_call_result FUNNAME(typename Packer::container_type& msg_can, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{while (SUCCESS != SEND_FUNNAME(msg_can, duration, can_overflow, prior)) \
		SAFE_SEND_MSG_CHECK(NOT_APPLICABLE) return SUCCESS;} \
sync_call_result FUNNAME(const char* const pstr[], const size_t len[], size_t num, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{while (SUCCESS != SEND_FUNNAME(pstr, len, num, duration, can_overflow, prior)) \
		SAFE_SEND_MSG_CHECK(NOT_APPLICABLE) return SUCCESS;} \
TCP_SYNC_SEND_MSG_CALL_SWITCH(FUNNAME, sync_call_result)
//TCP sync msg sending interface
///////////////////////////////////////////////////
#endif

///////////////////////////////////////////////////
//UDP msg sending interface
#define UDP_SEND_MSG_CALL_SWITCH(FUNNAME, TYPE) \
TYPE FUNNAME(const char* pstr, size_t len, bool can_overflow = false, bool prior = false) {return FUNNAME(peer_addr, pstr, len, can_overflow, prior);} \
TYPE FUNNAME(char* pstr, size_t len, bool can_overflow = false, bool prior = false) {return FUNNAME(peer_addr, pstr, len, can_overflow, prior);} \
TYPE FUNNAME(const typename Family::endpoint& peer_addr, const char* pstr, size_t len, bool can_overflow = false, bool prior = false) \
    {return FUNNAME(peer_addr, &pstr, &len, 1, can_overflow, prior);} \
TYPE FUNNAME(const typename Family::endpoint& peer_addr, char* pstr, size_t len, bool can_overflow = false, bool prior = false) \
    {return FUNNAME(peer_addr, &pstr, &len, 1, can_overflow, prior);} \
template<typename Buffer> TYPE FUNNAME(const Buffer& buffer, bool can_overflow = false, bool prior = false) {return FUNNAME(peer_addr, buffer, can_overflow, prior);} \
template<typename Buffer> TYPE FUNNAME(const typename Family::endpoint& peer_addr, const Buffer& buffer, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, buffer.data(), buffer.size(), can_overflow, prior);}

#define UDP_SEND_MSG(FUNNAME, NATIVE) \
bool FUNNAME(const char* const pstr[], const size_t len[], size_t num, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, pstr, len, num, can_overflow, prior);} \
bool FUNNAME(const typename Family::endpoint& peer_addr, const char* const pstr[], const size_t len[], size_t num, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return false; \
	in_msg_type msg(peer_addr); \
	ST_THIS packer()->pack_msg(msg, pstr, len, num, NATIVE); \
	return do_direct_send_msg(msg, prior); \
} \
UDP_SEND_MSG_CALL_SWITCH(FUNNAME, bool)

//guarantee send msg successfully even if can_overflow equal to false, success at here just means putting the msg into udp::socket_base's send buffer successfully
//if can_overflow equal to false and the buffer is not available, will wait until it becomes available
#define UDP_SAFE_SEND_MSG(FUNNAME, SEND_FUNNAME) \
bool FUNNAME(const char* const pstr[], const size_t len[], size_t num, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, pstr, len, num, can_overflow, prior);} \
bool FUNNAME(const typename Family::endpoint& peer_addr, const char* const pstr[], const size_t len[], size_t num, bool can_overflow = false, bool prior = false) \
	{while (!SEND_FUNNAME(peer_addr, pstr, len, num, can_overflow, prior)) SAFE_SEND_MSG_CHECK(false) return true;} \
UDP_SEND_MSG_CALL_SWITCH(FUNNAME, bool)
//UDP msg sending interface
///////////////////////////////////////////////////

#ifdef ST_ASIO_SYNC_SEND
///////////////////////////////////////////////////
//UDP sync msg sending interface
#define UDP_SYNC_SEND_MSG_CALL_SWITCH(FUNNAME, TYPE) \
TYPE FUNNAME(const char* pstr, size_t len, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, pstr, len, duration, can_overflow, prior);} \
TYPE FUNNAME(char* pstr, size_t len, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, pstr, len, duration, can_overflow, prior);} \
TYPE FUNNAME(const typename Family::endpoint& peer_addr, const char* pstr, size_t len, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, &pstr, &len, 1, duration, can_overflow, prior);} \
TYPE FUNNAME(const typename Family::endpoint& peer_addr, char* pstr, size_t len, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, &pstr, &len, 1, duration, can_overflow, prior);} \
template<typename Buffer> TYPE FUNNAME(const Buffer& buffer, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, buffer, duration, can_overflow, prior);} \
template<typename Buffer> \
TYPE FUNNAME(const typename Family::endpoint& peer_addr, const Buffer& buffer, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, buffer.data(), buffer.size(), duration, can_overflow, prior);}

#define UDP_SYNC_SEND_MSG(FUNNAME, NATIVE) \
sync_call_result FUNNAME(const char* const pstr[], const size_t len[], size_t num, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, pstr, len, num, duration, can_overflow, prior);} \
sync_call_result FUNNAME(const typename Family::endpoint& peer_addr, const char* const pstr[], const size_t len[], size_t num, \
	unsigned duration = 0, bool can_overflow = false, bool prior = false) \
{ \
	if (!can_overflow && !ST_THIS shrink_send_buffer()) \
		return NOT_APPLICABLE; \
	in_msg_type msg(peer_addr); \
	ST_THIS packer()->pack_msg(msg, pstr, len, num, NATIVE); \
	return do_direct_sync_send_msg(msg, duration, prior); \
} \
UDP_SYNC_SEND_MSG_CALL_SWITCH(FUNNAME, sync_call_result)

//guarantee send msg successfully even if can_overflow equal to false, success at here just means putting the msg into udp::socket_base's send buffer successfully
//if can_overflow equal to false and the buffer is not available, will wait until it becomes available
#define UDP_SYNC_SAFE_SEND_MSG(FUNNAME, SEND_FUNNAME) \
sync_call_result FUNNAME(const char* const pstr[], const size_t len[], size_t num, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{return FUNNAME(peer_addr, pstr, len, num, duration, can_overflow, prior);} \
sync_call_result FUNNAME(const typename Family::endpoint& peer_addr, \
	const char* const pstr[], const size_t len[], size_t num, unsigned duration = 0, bool can_overflow = false, bool prior = false) \
	{while (SUCCESS != SEND_FUNNAME(peer_addr, pstr, len, num, duration, can_overflow, prior)) \
		SAFE_SEND_MSG_CHECK(NOT_APPLICABLE) return SUCCESS;} \
UDP_SYNC_SEND_MSG_CALL_SWITCH(FUNNAME, sync_call_result)
//UDP sync msg sending interface
///////////////////////////////////////////////////
#endif

class log_formater
{
public:
	static void to_time_str(time_t time, std::stringstream& os)
	{
		char time_buff[64];
#if defined(_MSC_VER) || defined(__MSVCRT__)
		ctime_s(time_buff, sizeof(time_buff), &time);
#else
		ctime_r(&time, time_buff);
#endif
		size_t len = strlen(time_buff);
		assert(len > 0);
		if ('\n' == *boost::next(time_buff, --len))
			*boost::next(time_buff, len) = '\0';

		os << time_buff;
	}

	static void all_out(const char* head, char* buff, size_t buff_len, const char* fmt, va_list& ap)
	{
		assert(NULL != buff && buff_len > 0);

		std::stringstream os;
		os.rdbuf()->pubsetbuf(buff, buff_len);

		if (NULL != head)
			os << '[' << head << "] ";
		os << '[' << boost::this_thread::get_id() << "] ";

		to_time_str(time(NULL), os);
		os << " -> ";

#if defined(_MSVC_STL_VERSION) || defined(_LIBCPP_VERSION)
		os.rdbuf()->sgetn(buff, buff_len);
#endif
		size_t len = (size_t) os.tellp();
		if (len >= buff_len)
			*boost::next(buff, buff_len - 1) = '\0';
		else
			vsnprintf(boost::next(buff, len), buff_len - len, fmt, ap);
	}
};

#define all_out_helper(head, buff, buff_len) va_list ap; va_start(ap, fmt); log_formater::all_out(head, buff, buff_len, fmt, ap); va_end(ap)
#define all_out_helper2(head) char output_buff[ST_ASIO_UNIFIED_OUT_BUF_NUM]; all_out_helper(head, output_buff, sizeof(output_buff)); puts(output_buff)

#ifndef ST_ASIO_CUSTOM_LOG
class unified_out
{
public:
#ifdef ST_ASIO_NO_UNIFIED_OUT
	static void fatal_out(const char* fmt, ...) {}
	static void error_out(const char* fmt, ...) {}
	static void warning_out(const char* fmt, ...) {}
	static void info_out(const char* fmt, ...) {}
	static void debug_out(const char* fmt, ...) {}
#else
	static void fatal_out(const char* fmt, ...) {all_out_helper2(NULL);}
	static void error_out(const char* fmt, ...) {all_out_helper2(NULL);}
	static void warning_out(const char* fmt, ...) {all_out_helper2(NULL);}
	static void info_out(const char* fmt, ...) {all_out_helper2(NULL);}
	static void debug_out(const char* fmt, ...) {all_out_helper2(NULL);}
#endif
};
#endif

} //namespace

#endif /* ST_ASIO_BASE_H_ */
