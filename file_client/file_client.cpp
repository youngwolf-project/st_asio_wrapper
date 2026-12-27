
#include <iostream>
#include <boost/tokenizer.hpp>

//configuration
#define ST_ASIO_SERVER_PORT		5051
#define ST_ASIO_DELAY_CLOSE		5 //define this to avoid hooks for async call (and slightly improve performance)
#define ST_ASIO_PASSIVE_RECV
#ifndef ST_ASIO_DECREASE_THREAD_AT_RUNTIME
#define ST_ASIO_AVOID_AUTO_STOP_SERVICE
#endif
#define ST_ASIO_RECV_BUFFER_TYPE std::vector<boost::asio::mutable_buffer> //scatter-gather buffer, it's very useful under certain situations (for example, ring buffer).
#define ST_ASIO_SCATTERED_RECV_BUFFER //used by unpackers, not belongs to st_asio_wrapper
#define ST_ASIO_WANT_MSG_SEND_NOTIFY
#define ST_ASIO_DEFAULT_PACKER packer2<>
//configuration

#include "file_client.h"

#define QUIT_COMMAND	"quit"
#define RESTART_COMMAND	"restart"
#define STATUS			"status"
#define STATISTIC		"statistic"
#define LIST_ALL_CLIENT	"list all client"
#define GET_FILE		"get"
#define PUT_FILE		"put"

int link_num = 1;
fl_type file_size;
atomic_size transmit_size;

void add_socket(file_client& client, int argc, const char* argv[])
{
	for (int i = 0; i < link_num; ++i)
	{
//		argv[2] = "::1" //ipv6
//		argv[2] = "127.0.0.1" //ipv4
		if (argc > 2)
			client.add_socket(atoi(argv[1]), argv[2])->set_index(i);
		else if (argc > 1)
			client.add_socket(atoi(argv[1]))->set_index(i);
		else
			client.add_socket()->set_index(i);
	}
}

int main(int argc, const char* argv[])
{
	puts("this is a file transmission client.");
	printf("usage: %s [<port=%d> [<ip=%s> [link num=1]]]\n", argv[0], ST_ASIO_SERVER_PORT, ST_ASIO_SERVER_IP);
	if (argc >= 2 && (0 == strcmp(argv[1], "--help") || 0 == strcmp(argv[1], "-h")))
		return 0;
	else
		puts("type " QUIT_COMMAND " to end.");

	service_pump sp;
#ifndef ST_ASIO_DECREASE_THREAD_AT_RUNTIME
	//if you want to decrease service thread at runtime, then you cannot use multiple io_context, if somebody indeed needs it, please let me know.
	//with multiple io_context, the number of service thread must be bigger than or equal to the number of io_context, please note.
	//with multiple io_context, please also define macro ST_ASIO_AVOID_AUTO_STOP_SERVICE.
	sp.set_io_context_num(4);
#endif
	file_client client(sp);

	if (argc > 3)
		link_num = std::min(256, std::max(atoi(argv[3]), 1)); //link number cannot exceed 500, because file_server's macro ST_ASIO_START_OBJECT_ID is defined as 500

	add_socket(client, argc, argv);
	/*
	//we use packer2<> in this demo, so the msg type is unique_buffer<i_buffer>.
	unique_buffer<i_buffer> s1(new string_buffer("aaaaaaaaaa"));
	shared_buffer<i_buffer> s2(new string_buffer("bbbbbbbbbb"));
	unique_buffer<std::string> s3(new std::string("cccccccccc"));
	shared_buffer<std::string> s4(new std::string("dddddddddd"));

	//client.at(0)->send_msg(s1); //compilation error (intentionally), unique_buffer is not copyable, use send_msg(s1.data(), s1.size()) instead
	client.at(0)->send_msg(as_tvalue(s1));
	printf("s1 after UT 1 [%s]\n", s1.data());

	s1.raw_buffer(new string_buffer("aaaaaaaaaa"));
	//client.at(0)->direct_send_msg(s1); //compilation error, unique_buffer is not copyable and cannot be constructed by (const char*, size)
	client.at(0)->direct_send_msg(as_tvalue(s1));
	printf("s1 after UT 2 [%s]\n", s1.data());

	//for s2, s3 and s4, because of different data type, we cannot forward them, and not like direct_send_msg (it won't call the packer),
	// send_msg will use (const char*, size) to call the packer to pack a message, and they will be copied.
	client.at(0)->send_msg(s2);
	printf("s2 after UT 3 [%s]\n", s2.data());
	client.at(0)->send_msg(as_tvalue(s2));
	printf("s2 after UT 4 [%s]\n", s2.data());
	client.at(0)->send_msg(s3);
	printf("s3 after UT 5 [%s]\n", s3.data());
	client.at(0)->send_msg(as_tvalue(s3));
	printf("s3 after UT 6 [%s]\n", s3.data());
	client.at(0)->send_msg(s4);
	printf("s4 after UT 7 [%s]\n", s4.data());
	client.at(0)->send_msg(as_tvalue(s4));
	printf("s4 after UT 8 [%s]\n", s4.data());

	//following 6 rows cannot be compiled because of different data type, nor unique_buffer can be constructed by (const char*, size),
	// even they're compiled because of the defect of MSVC's SFINAF, no message will be sent and debug version will face assert failure,
	// see object_buffer in base.h for more details.
	//client.at(0)->direct_send_msg(s2);
	//client.at(0)->direct_send_msg(as_tvalue(s2));
	//client.at(0)->direct_send_msg(s3);
	//client.at(0)->direct_send_msg(as_tvalue(s3));
	//client.at(0)->direct_send_msg(s4);
	//client.at(0)->direct_send_msg(as_tvalue(s4));
	return 0;
	*/

	sp.start_service();
	while(sp.is_running())
	{
		std::string str;
		std::getline(std::cin, str);
		if (str.empty())
			;
		else if (QUIT_COMMAND == str)
			sp.stop_service();
		else if (RESTART_COMMAND == str)
		{
			sp.stop_service();

			//add all clients back
			add_socket(client, argc, argv);
			sp.start_service();
		}
		else if (STATISTIC == str)
		{
			printf("link #: " ST_ASIO_SF ", valid links: " ST_ASIO_SF ", invalid links: " ST_ASIO_SF "\n\n", client.size(), client.valid_size(), client.invalid_object_size());
			puts(client.get_statistic().to_string().data());
		}
		else if (STATUS == str)
			client.list_all_status();
		else if (LIST_ALL_CLIENT == str)
			client.list_all_object();
		else if (str.size() > sizeof(GET_FILE) && !strncmp(GET_FILE, str.data(), sizeof(GET_FILE) - 1) && isspace(str[sizeof(GET_FILE) - 1]))
		{
			str.erase(0, sizeof(GET_FILE));

			boost::char_separator<char> sep(" \t");
			boost::tokenizer<boost::char_separator<char> > tok(str, sep);

			boost::container::list<std::string> file_list;
			for (BOOST_AUTO(iter, tok.begin()); iter != tok.end(); ++iter)
				file_list.push_back(*iter);

			client.get_file(file_list);
		}
		else if (str.size() > sizeof(PUT_FILE) && !strncmp(PUT_FILE, str.data(), sizeof(PUT_FILE) - 1) && isspace(str[sizeof(PUT_FILE) - 1]))
		{
			str.erase(0, sizeof(PUT_FILE));

			boost::char_separator<char> sep(" \t");
			boost::tokenizer<boost::char_separator<char> > tok(str, sep);

			boost::container::list<std::string> file_list;
			for (BOOST_AUTO(iter, tok.begin()); iter != tok.end(); ++iter)
				file_list.push_back(*iter);

			client.put_file(file_list);
		}
		else
			client.at(0)->talk(str);
	}

	return 0;
}
