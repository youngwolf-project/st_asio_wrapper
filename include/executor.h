/*
 * executor.h
 *
 *  Created on: 2016-6-11
 *      Author: youngwolf
 *		email: mail2tao@163.com
 *		QQ: 676218192
 *		Community on QQ: 198941541
 *
 * the top class
 */

#ifndef _ST_ASIO_EXECUTOR_H_
#define _ST_ASIO_EXECUTOR_H_

#include <boost/asio.hpp>

namespace st_asio_wrapper
{

class forwarder
{
protected:
	// Returns a reference to handler, NOT a copy.
	//
	// If handler is a temporary object (e.g. boost::bind(...) or a lambda
	// expression), the returned reference points into that temporary.
	// Use the result immediately, e.g.:
	//   this->post(this->track_async_call(boost::bind(...)));
	//   boost::asio::async_read(..., this->track_async_call(boost::bind(...)));
	// The temporary lives until the end of the full-expression, so the
	// enclosing post/async_read call is safe.
	//
	// Do NOT bind the result to a reference, e.g.:
	//   BOOST_AUTO(&h, this->track_async_call(boost::bind(...)));  // dangling!
	//   const F& h = this->track_async_call(boost::bind(...));     // dangling!
	//
	// If handler is an lvalue, the returned reference is valid only as long
	// as the handler object lives.
	template<typename F> inline F& track_async_call(F& handler) const {return handler;}
	template<typename F> inline const F& track_async_call(const F& handler) const {return handler;}
};

template<typename Tracker> class executor_base : public Tracker
{
protected:
	executor_base(boost::asio::io_context& io_context_) : io_context(io_context_), io_context_refs(1) {}
	virtual ~executor_base() {}

public:
	bool stopped() const {return io_context.stopped();}

	//please don't track these handlers, st_asio_wrapper will do it for you
#if BOOST_ASIO_VERSION < 101100
#define STRAND_QUALIFIER
#define EXECUTE(EXECUTOR, FUN, HANDLER) EXECUTOR.FUN(HANDLER)
#else
#define STRAND_QUALIFIER const
#define EXECUTE(EXECUTOR, FUN, HANDLER) boost::asio::FUN(EXECUTOR, HANDLER)
	template<typename F> void defer(const F& handler) STRAND_QUALIFIER {EXECUTE(io_context, defer, ST_THIS track_async_call(handler));}
	template<typename F> void defer_strand(STRAND_QUALIFIER boost::asio::io_context::strand& strand, const F& handler) const
		{assert(&io_context == &strand.context()); EXECUTE(strand, defer, ST_THIS track_async_call(handler));}
#endif
	template<typename F> void post(const F& handler) STRAND_QUALIFIER {EXECUTE(io_context, post, ST_THIS track_async_call(handler));}
	template<typename F> void dispatch(const F& handler) STRAND_QUALIFIER {EXECUTE(io_context, dispatch, ST_THIS track_async_call(handler));}
	template<typename F> void post_strand(STRAND_QUALIFIER boost::asio::io_context::strand& strand, const F& handler) const
		{assert(&io_context == &strand.context()); EXECUTE(strand, post, ST_THIS track_async_call(handler));}
	template<typename F> void dispatch_strand(STRAND_QUALIFIER boost::asio::io_context::strand& strand, const F& handler) const
		{assert(&io_context == &strand.context()); EXECUTE(strand, dispatch, ST_THIS track_async_call(handler));}

	unsigned get_io_context_refs() const {return io_context_refs;}
	void add_io_context_refs(unsigned count)
	{
		if (count > 0)
		{
			io_context_refs += count;
			attach_io_context(io_context, count);
		}
	}
	void sub_io_context_refs(unsigned count)
	{
		if (count > 0 && io_context_refs >= count)
		{
			io_context_refs -= count;
			detach_io_context(io_context, count);
		}
	}
	void clear_io_context_refs() {sub_io_context_refs(io_context_refs);}

protected:
	void reset_io_context_refs() {if (0 == io_context_refs) add_io_context_refs(1);}
	virtual void attach_io_context(boost::asio::io_context& io_context, unsigned refs) {}
	virtual void detach_io_context(boost::asio::io_context& io_context, unsigned refs) {}

private:
	boost::asio::io_context& io_context;
	unsigned io_context_refs;
};

class executor : public executor_base<forwarder>
{
protected:
	executor(boost::asio::io_context& io_context) : executor_base<forwarder>(io_context) {}
};

} //namespace

#endif /* _ST_ASIO_EXECUTOR_H_ */
