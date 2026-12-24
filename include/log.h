/*
 * log.h
 *
 *  Created on: 2026-12-23
 *      Author: youngwolf
 *		email: mail2tao@163.com
 *		QQ: 676218192
 *		Community on QQ: 198941541
 *
 * default log implementation.
 */

#ifndef _ST_ASIO_LOG_H_
#define _ST_ASIO_LOG_H_

#include <time.h>
#include <stdio.h>
#include <assert.h>
#include <stdarg.h>
#include <string.h>

#include <sstream>

#include <boost/thread.hpp>
#include <boost/next_prior.hpp>

#include "config.h"

namespace st_asio_wrapper
{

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

#endif /* _ST_ASIO_LOG_H_ */
