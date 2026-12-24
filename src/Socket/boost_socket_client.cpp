#include <boost/asio.hpp>

#include <iostream>
#include <string>

using boost::asio::ip::tcp;

int main()
{
    try
    {
        boost::asio::io_context io_context;
        boost::asio::ip::tcp::socket socket(io_context);
        boost::asio::ip::tcp::resolver resolver(io_context);
        boost::asio::connect(socket, resolver.resolve("localhost", "12345"));

        std::cout << "Connected to localhost:12345. "
                     "Commands: time | echo <string> | help | exit"
                  << std::endl;

        std::string line;
        while (true)
        {
            std::cout << "> " << std::flush;
            if (!std::getline(std::cin, line))
            {
                break;
            }
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }
            if (line.empty())
            {
                continue;
            }

            const bool exiting = (line == "exit");
            const std::string request = line + "\n";
            try
            {
                boost::asio::write(socket, boost::asio::buffer(request));

                boost::asio::streambuf response_buffer;
                boost::asio::read_until(socket, response_buffer, '\n');
                std::istream response_stream(&response_buffer);
                std::string response;
                std::getline(response_stream, response);
                if (!response.empty() && response.back() == '\r')
                {
                    response.pop_back();
                }
                std::cout << "Server: " << response << std::endl;
            }
            catch (const boost::system::system_error&)
            {
                if (!exiting)
                {
                    throw;
                }
            }

            if (exiting)
            {
                break;
            }
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << "Exception: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
