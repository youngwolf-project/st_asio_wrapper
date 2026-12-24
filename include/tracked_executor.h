/*
 * stracked_executor.h
 *
 *  Created on: 2018-4-19
 *      Author: youngwolf
 *		email: mail2tao@163.com
 *		QQ: 676218192
 *		Community on QQ: 198941541
 *
 * the top class
 */

#ifndef _ST_ASIO_TRACKED_EXECUTOR_H_
#define _ST_ASIO_TRACKED_EXECUTOR_H_

#include <boost/smart_ptr.hpp>

#include "executor.h"

namespace st_asio_wrapper
{

#if 0 == ST_ASIO_DELAY_CLOSE
class async_call_tracker
{
protected:
	async_call_tracker() : aci(boost::make_shared<char>((char) ST_ASIO_MIN_ACI_REF)) {}

	long get_aci_ref() const {return aci.use_count();} //how many async task is performing
	bool is_async_calling() const {return aci.use_count() > 1;}
	int is_last_async_call() const //can only be called in callbacks, 0-not, -1-fault error, 1-yes
	{
		long cur_ref = aci.use_count();
		if (cur_ref > *aci)
			return 0;

		return cur_ref < *aci ? -1 : 1;
	}
	inline void set_async_calling(bool) {}

	template<typename F, typename = typename boost::enable_if_c<!boost::is_reference<F>::value>::type> class track_forwarder
	{
	private:
		boost::shared_ptr<char> aci;
		F handler;

	public:
		track_forwarder(const boost::shared_ptr<char>& aci_, const F& handler_) : aci(aci_), handler(handler_) {}

		void operator()() {handler();}
		void operator()() const {handler();}
		template<typename Arg> void operator()(const Arg& arg) {handler(arg);}
		template<typename Arg> void operator()(const Arg& arg) const {handler(arg);}
		template<typename Arg1, typename Arg2> void operator()(const Arg1& arg1, const Arg2& arg2) {handler(arg1, arg2);}
		template<typename Arg1, typename Arg2> void operator()(const Arg1& arg1, const Arg2& arg2) const {handler(arg1, arg2);}
	};
	template<typename F> track_forwarder<typename boost::decay<F>::type>
	track_async_call(const F& handler) const {return track_forwarder<typename boost::decay<F>::type>(aci, handler);}

private:
	boost::shared_ptr<char> aci; //asynchronous calling indicator
};

class tracked_executor : public executor_base<async_call_tracker>
{
protected:
	tracked_executor(boost::asio::io_context& io_context) : executor_base<async_call_tracker>(io_context) {}
};
#else
class dummy_async_call_tracker : public forwarder
{
protected:
	dummy_async_call_tracker() : aci(false) {}

	inline long get_aci_ref() const {return -1;} //na
	inline bool is_async_calling() const {return aci;}
	inline int is_last_async_call() const {return 1;} //1-yes
	inline void set_async_calling(bool value) {aci = value;}

private:
	bool aci; //asynchronous calling indicator
};

class tracked_executor : public executor_base<dummy_async_call_tracker>
{
protected:
	tracked_executor(boost::asio::io_context& io_context) : executor_base<dummy_async_call_tracker>(io_context) {}
};
#endif

} //namespace

#endif /* _ST_ASIO_TRACKED_EXECUTOR_H_ */
