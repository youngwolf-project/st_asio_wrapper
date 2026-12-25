/*
 * packer.h
 *
 *  Created on: 2012-3-2
 *      Author: youngwolf
 *		email: mail2tao@163.com
 *		QQ: 676218192
 *		Community on QQ: 198941541
 *
 * packers
 */

#ifndef ST_ASIO_EXT_PACKER_H_
#define ST_ASIO_EXT_PACKER_H_

#include "ext.h"

namespace st_asio_wrapper { namespace ext {

class packer_helper
{
public:
	//return (size_t) -1 means length exceeded the ST_ASIO_MSG_BUFFER_SIZE
	static size_t msg_size_check(size_t pre_len, const char* const pstr[], const size_t len[], size_t num)
	{
		if (NULL == pstr || NULL == len)
			return -1;

		size_t total_len = pre_len;
		size_t last_total_len = total_len;
		for (size_t i = 0; i < num; ++i)
			if (NULL != pstr[i])
			{
				total_len += len[i];
				if (last_total_len > total_len || total_len > ST_ASIO_MSG_BUFFER_SIZE) //overflow
				{
					unified_out::error_out("pack msg error: length exceeded the ST_ASIO_MSG_BUFFER_SIZE!");
					return -1;
				}
				last_total_len = total_len;
			}

		return total_len;
	}

	static ST_ASIO_HEAD_TYPE pack_header(size_t len)
	{
		assert(len < ST_ASIO_MSG_BUFFER_SIZE);
		size_t total_len = ST_ASIO_HEAD_LEN + len;
		assert(total_len <= ST_ASIO_MSG_BUFFER_SIZE);
		ST_ASIO_HEAD_TYPE head_len = (ST_ASIO_HEAD_TYPE) total_len;
		assert(head_len == total_len);

		return ST_ASIO_HEAD_H2N(head_len);
	}
};

//protocol: length + body
//T can be std::string or basic_buffer
template<typename T = std::string>
class packer : public i_packer<T>
{
private:
	typedef i_packer<T> super;

public:
	static size_t get_max_msg_size() {return ST_ASIO_MSG_BUFFER_SIZE - ST_ASIO_HEAD_LEN;}

	packer() {ST_ASIO_HEAD_TYPE head_len = packer_helper::pack_header(0); heartbeat.assign((const char*) &head_len, ST_ASIO_HEAD_LEN);}

	using i_packer<typename super::msg_type>::pack_msg;
	virtual bool pack_msg(typename super::msg_type& msg, const char* const pstr[], const size_t len[], size_t num, bool native = false)
	{
		msg.clear();
		size_t pre_len = native ? 0 : ST_ASIO_HEAD_LEN;
		size_t total_len = packer_helper::msg_size_check(pre_len, pstr, len, num);
		if ((size_t) -1 == total_len)
			return false;
		else if (total_len > pre_len)
		{
			if (!native)
			{
				ST_ASIO_HEAD_TYPE head_len = (ST_ASIO_HEAD_TYPE) total_len;
				if (total_len != head_len)
				{
					unified_out::error_out("pack msg error: length exceeded the header's range!");
					return false;
				}

				head_len = ST_ASIO_HEAD_H2N(head_len);
				msg.reserve(total_len);
				msg.append((const char*) &head_len, ST_ASIO_HEAD_LEN);
			}
			else
				msg.reserve(total_len);

			for (size_t i = 0; i < num; ++i)
				if (NULL != pstr[i])
					msg.append(pstr[i], len[i]);
		} //if (total_len > pre_len)

		return true;
	}
	virtual bool pack_msg(typename super::container_type& in_out, bool native = false)
	{
		size_t len = st_asio_wrapper::get_size_in_byte(in_out);
		if (len > get_max_msg_size()) //not considered overflow
			return false;
		else if (native)
			return true;

		ST_ASIO_HEAD_TYPE head_len = packer_helper::pack_header(len);
		in_out.emplace_front((const char*) &head_len, ST_ASIO_HEAD_LEN);

		return true;
	}
	virtual bool pack_heartbeat(typename super::msg_type& msg) {msg = heartbeat; return true;}

	//msg must has been packed by this packer with native == false
	virtual char* raw_data(typename super::msg_type& msg) const {return const_cast<char*>(boost::next(msg.data(), ST_ASIO_HEAD_LEN));}
	virtual const char* raw_data(typename super::msg_ctype& msg) const {return boost::next(msg.data(), ST_ASIO_HEAD_LEN);}
	virtual size_t raw_data_len(typename super::msg_ctype& msg) const {return msg.size() - ST_ASIO_HEAD_LEN;}

private:
	typename super::msg_type heartbeat;
};

//protocol: length + body
//Buffer can be unique_buffer<XXXX> or shared_buffer<XXXX>, the latter makes output messages seemingly copyable.
//T is XXXX or a class that inherit from XXXX (because XXXX can be a virtual interface).
//Packer is the real packer who packs messages, which means packer2 is just a wrapper.
template<typename Buffer = unique_buffer<i_buffer>, typename T = string_buffer, typename Packer = packer<> >
class packer2 : public i_packer<Buffer>
{
private:
	typedef i_packer<Buffer> super;

public:
	static size_t get_max_msg_size() {return Packer::get_max_msg_size();}

	using super::pack_msg;
	virtual bool pack_msg(typename super::msg_type& msg, const char* const pstr[], const size_t len[], size_t num, bool native = false)
	{
		typename Packer::msg_type str;
		if (impl.pack_msg(str, pstr, len, num, native))
		{
			BOOST_AUTO(raw_msg, new T());
			raw_msg->swap(str);
			msg.raw_buffer(raw_msg);

			return true;
		}

		return false;
	}
	virtual bool pack_msg(typename super::container_type& in_out, bool native = false)
	{
		size_t len = st_asio_wrapper::get_size_in_byte(in_out);
		if (len > get_max_msg_size()) //not considered overflow
			return false;
		else if (native)
			return true;

		ST_ASIO_HEAD_TYPE head_len = packer_helper::pack_header(len);
		BOOST_AUTO(raw_msg, new T());
		raw_msg->assign((const char*) &head_len, ST_ASIO_HEAD_LEN);
		in_out.emplace_front(raw_msg);

		return true;
	}
	virtual bool pack_heartbeat(typename super::msg_type& msg)
	{
		typename Packer::msg_type str;
		if (impl.pack_heartbeat(str))
		{
			BOOST_AUTO(raw_msg, new T());
			raw_msg->swap(str);
			msg.raw_buffer(raw_msg);

			return true;
		}

		return false;
	}

	//msg must has been packed by this packer with native == false
	virtual char* raw_data(typename super::msg_type& msg) const {return const_cast<char*>(boost::next(msg.data(), ST_ASIO_HEAD_LEN));}
	virtual const char* raw_data(typename super::msg_ctype& msg) const {return boost::next(msg.data(), ST_ASIO_HEAD_LEN);}
	virtual size_t raw_data_len(typename super::msg_ctype& msg) const {return msg.size() - ST_ASIO_HEAD_LEN;}

private:
	Packer impl;
};

//protocol: fixed length
class fixed_length_packer : public packer<>
{
public:
	using packer::pack_msg;
	virtual bool pack_msg(msg_type& msg, const char* const pstr[], const size_t len[], size_t num, bool native = false)
		{return packer::pack_msg(msg, pstr, len, num, true);}
	virtual bool pack_msg(container_type& in_out, bool native = false) {return true;}
	//not support heartbeat because fixed_length_unpacker cannot recognize heartbeat message
};

//protocol: [prefix] + body + suffix
class prefix_suffix_packer : public i_packer<std::string>
{
public:
	void prefix_suffix(const std::string& prefix, const std::string& suffix)
		{assert(!suffix.empty() && prefix.size() + suffix.size() < ST_ASIO_MSG_BUFFER_SIZE); _prefix = prefix; _suffix = suffix; heartbeat = prefix + suffix;}
	const std::string& prefix() const {return _prefix;}
	const std::string& suffix() const {return _suffix;}

public:
	using i_packer<msg_type>::pack_msg;
	virtual bool pack_msg(msg_type& msg, const char* const pstr[], const size_t len[], size_t num, bool native = false)
	{
		msg.clear();
		size_t pre_len = native ? 0 : _prefix.size() + _suffix.size();
		size_t total_len = packer_helper::msg_size_check(pre_len, pstr, len, num);
		if ((size_t) -1 == total_len)
			return false;
		else if (total_len > pre_len)
		{
			msg.reserve(total_len);
			if (!native)
				msg.append(_prefix);
			for (size_t i = 0; i < num; ++i)
				if (NULL != pstr[i])
					msg.append(pstr[i], len[i]);
			if (!native)
				msg.append(_suffix);
		} //if (total_len > pre_len)

		return true;
	}
	virtual bool pack_msg(container_type& in_out, bool native = false)
	{
		size_t len = _prefix.size() + _suffix.size() + st_asio_wrapper::get_size_in_byte(in_out);
		if (len > ST_ASIO_MSG_BUFFER_SIZE) //not considered overflow
			return false;
		else if (native)
			return true;

		if (!_prefix.empty())
			in_out.emplace_front(_prefix);
		if (!_suffix.empty())
			in_out.emplace_back(_suffix);

		return true;
	}
	virtual bool pack_heartbeat(msg_type& msg) {msg = heartbeat; return true;}

	//msg must has been packed by this packer with native == false
	virtual char* raw_data(msg_type& msg) const {return const_cast<char*>(boost::next(msg.data(), _prefix.size()));}
	virtual const char* raw_data(msg_ctype& msg) const {return boost::next(msg.data(), _prefix.size());}
	virtual size_t raw_data_len(msg_ctype& msg) const {return msg.size() - _prefix.size() - _suffix.size();}

private:
	std::string _prefix, _suffix;
	msg_type heartbeat;
};

}} //namespace

#endif /* ST_ASIO_EXT_PACKER_H_ */
