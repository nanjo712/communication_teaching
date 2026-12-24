#include <boost/asio.hpp>

#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

using boost::asio::ip::tcp;

static const char* kHelpMessage =
    "Commands: time | echo <string> | help | exit";

std::string get_current_time()
{
    auto now = std::chrono::system_clock::now();
    std::time_t now_time = std::chrono::system_clock::to_time_t(now);
    std::tm* local_time = std::localtime(&now_time);

    std::ostringstream oss;
    oss << std::put_time(local_time, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

class Session : public std::enable_shared_from_this<Session>
{
   public:
    explicit Session(tcp::socket socket) : socket_(std::move(socket)) {}
    ~Session() { std::cout << "Session closed" << std::endl; }

    void start() { do_read(); }

   private:
    // Commands are newline delimited, one reply line per command.
    void do_read()
    {
        auto self(shared_from_this());
        boost::asio::async_read_until(
            socket_, boost::asio::dynamic_buffer(read_buffer_), '\n',
            [this, self](std::error_code ec, std::size_t length)
            {
                if (ec)
                {
                    return;
                }

                std::string command = read_buffer_.substr(0, length);
                read_buffer_.erase(0, length);
                if (!command.empty() && command.back() == '\n')
                {
                    command.pop_back();
                }
                if (!command.empty() && command.back() == '\r')
                {
                    command.pop_back();
                }

                std::cout << "Received: " << command << std::endl;

                bool close_after_write = false;
                std::string response;

                if (command == "time")
                {
                    response = get_current_time();
                }
                else if (command == "help")
                {
                    response = kHelpMessage;
                }
                else if (command == "echo" ||
                         command.rfind("echo ", 0) == 0)
                {
                    response = command.size() > 5 ? command.substr(5) : "";
                }
                else if (command == "exit")
                {
                    response = "Bye.";
                    close_after_write = true;
                }
                else
                {
                    response =
                        "Unknown command. Type 'help' for a list of commands.";
                }

                do_write(response + "\n", close_after_write);
            });
    }

    void do_write(std::string response, bool close_after_write)
    {
        auto self(shared_from_this());
        auto data = std::make_shared<std::string>(std::move(response));
        boost::asio::async_write(
            socket_, boost::asio::buffer(*data),
            [this, self, data, close_after_write](std::error_code ec,
                                                  std::size_t /*length*/)
            {
                if (ec)
                {
                    return;
                }
                if (close_after_write)
                {
                    boost::system::error_code ignored;
                    socket_.close(ignored);
                    return;
                }
                do_read();
            });
    }

    tcp::socket socket_;
    std::string read_buffer_;
};

class Server
{
   public:
    Server(boost::asio::io_context& io_context, short port)
        : acceptor_(io_context, tcp::endpoint(tcp::v4(), port))
    {
        do_accept();
    }

   private:
    void do_accept()
    {
        acceptor_.async_accept(
            [this](std::error_code ec, tcp::socket socket)
            {
                if (!ec)
                {
                    std::make_shared<Session>(std::move(socket))->start();
                }
                do_accept();
            });
    }

    tcp::acceptor acceptor_;
};

int main()
{
    try
    {
        boost::asio::io_context io_context;
        Server s(io_context, 12345);
        std::cout << "Server listening on port 12345" << std::endl;
        io_context.run();
    }
    catch (std::exception& e)
    {
        std::cerr << "Exception: " << e.what() << "\n";
    }

    return 0;
}
