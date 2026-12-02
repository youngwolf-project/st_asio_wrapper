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

#include <boost/functional.hpp>

#include "config.h"
#include "executor.h"

#if BOOST_ASIO_VERSION >= 101100
#define ST_STRAND_QUALIFIER const
#else
#define ST_STRAND_QUALIFIER
#endif

namespace st_asio_wrapper
{

typedef boost::function<void(const boost::system::error_code&)> handler_with_error;
typedef boost::function<void(const boost::system::error_code&, size_t)> handler_with_error_size;

#if 0 == ST_ASIO_DELAY_CLOSE
class tracked_executor
{
protected:
	tracked_executor(boost::asio::io_context& _io_context_) : io_context_(_io_context_), aci(boost::make_shared<char>((char) ST_ASIO_MIN_ACI_REF)) {}
	virtual ~tracked_executor() {}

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

	//convert lambda to boost::function is a waste, but we have no choice without c++0x
	template<typename F> handler_with_error track_async_call_error(const F& handler) const
		{return (aci, boost::lambda::bind(boost::lambda::unlambda(handler), boost::lambda::_1));}
	template<typename F> handler_with_error_size track_async_call_error_size(const F& handler) const
		{return (aci, boost::lambda::bind(boost::lambda::unlambda(handler), boost::lambda::_1, boost::lambda::_2));}

	//convert to boost::function is a waste, but we have no choice without c++0x
	template<typename F> handler_with_error make_strand_handler_error(ST_STRAND_QUALIFIER boost::asio::io_context::strand& strand, const F& handler) const
		{return make_strand_handler(strand, (aci, boost::lambda::bind(boost::lambda::unlambda(handler), boost::lambda::_1)));}
	template<typename F> handler_with_error_size make_strand_handler_error_size(ST_STRAND_QUALIFIER boost::asio::io_context::strand& strand, const F& handler) const
		{return make_strand_handler(strand, (aci, boost::lambda::bind(boost::lambda::unlambda(handler), boost::lambda::_1, boost::lambda::_2)));}

public:
	bool stopped() const {return io_context_.stopped();}

#if BOOST_ASIO_VERSION >= 101100
	template<typename F> void post(const F& handler) const {boost::asio::post(io_context_, (aci, boost::lambda::bind(boost::lambda::unlambda(handler))));}
	template<typename F> void defer(const F& handler) const {boost::asio::defer(io_context_, (aci, boost::lambda::bind(boost::lambda::unlambda(handler))));}
	template<typename F> void dispatch(const F& handler) const {boost::asio::dispatch(io_context_, (aci, boost::lambda::bind(boost::lambda::unlambda(handler))));}
	template<typename F> void post_strand(const boost::asio::io_context::strand& strand, const F& handler) const
		{assert(&io_context_ == &strand.context()); boost::asio::post(strand, (aci, boost::lambda::bind(boost::lambda::unlambda(handler))));}
	template<typename F> void defer_strand(const boost::asio::io_context::strand& strand, const F& handler) const
		{assert(&io_context_ == &strand.context()); boost::asio::defer(strand, (aci, boost::lambda::bind(boost::lambda::unlambda(handler))));}
	template<typename F> void dispatch_strand(const boost::asio::io_context::strand& strand, const F& handler) const
		{assert(&io_context_ == &strand.context()); boost::asio::dispatch(strand, (aci, boost::lambda::bind(boost::lambda::unlambda(handler))));}
#else
	template<typename F> void post(const F& handler) {io_context_.post((aci, boost::lambda::bind(boost::lambda::unlambda(handler))));}
	template<typename F> void dispatch(const F& handler) {io_context_.dispatch((aci, boost::lambda::bind(boost::lambda::unlambda(handler))));}
	template<typename F> void post_strand(boost::asio::io_context::strand& strand, const F& handler)
		{assert(&io_context_ == &strand.get_io_service()); strand.post((aci, boost::lambda::bind(boost::lambda::unlambda(handler))));}
	template<typename F>void dispatch_strand(boost::asio::io_context::strand& strand, const F& handler)
		{assert(&io_context_ == &strand.get_io_service()); strand.dispatch((aci, boost::lambda::bind(boost::lambda::unlambda(handler))));}
#endif

protected:
	boost::asio::io_context& io_context_;

private:
	boost::shared_ptr<char> aci; //asynchronous calling indicator
};
#else
class tracked_executor : public executor
{
protected:
	tracked_executor(boost::asio::io_context& io_context_) : executor(io_context_), aci(false) {}

	inline long get_aci_ref() const {return -1;} //na
	inline bool is_async_calling() const {return aci;}
	inline int is_last_async_call() const {return 1;} //1-yes
	inline void set_async_calling(bool value) {aci = value;}

	//convert to boost::function is a waste, but we have no choice without c++0x
	template<typename F> inline handler_with_error make_strand_handler_error(ST_STRAND_QUALIFIER boost::asio::io_context::strand& strand, const F& handler) const
		{return make_strand_handler(strand, handler);}
	template<typename F> inline handler_with_error_size make_strand_handler_error_size(ST_STRAND_QUALIFIER boost::asio::io_context::strand& strand, const F& handler) const
		{return make_strand_handler(strand, handler);}

private:
	bool aci; //asynchronous calling indicator
};
#endif

} //namespace

#endif /* _ST_ASIO_TRACKED_EXECUTOR_H_ */
