#include <boost/asio/io_context.hpp>
#include <boost/asio/serial_port.hpp>
#include <boost/asio/write.hpp>
#include <boost/system/error_code.hpp>

#include <poll.h>

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
const std::string kDefaultPort = "/dev/ttyUSB1";
const std::string kStudentId = "2026211218";
const std::string kPlaintext = "BUPT-RobotTeam-" + kStudentId;

void configure_serial(boost::asio::serial_port& serial_port)
{
    serial_port.set_option(boost::asio::serial_port::baud_rate(115200));
    serial_port.set_option(boost::asio::serial_port::character_size(8));
    serial_port.set_option(boost::asio::serial_port::stop_bits(
        boost::asio::serial_port::stop_bits::one));
    serial_port.set_option(boost::asio::serial_port::parity(
        boost::asio::serial_port::parity::none));
    serial_port.set_option(boost::asio::serial_port::flow_control(
        boost::asio::serial_port::flow_control::none));
}

// Send one command to the backend and collect its reply.  The backend does not
// frame replies, and some of them (e.g. "help") span several lines, so read
// until the port has been idle for a short time.
std::string send_command(boost::asio::serial_port& serial_port,
                         const std::string& command)
{
    boost::system::error_code ec;
    boost::asio::write(serial_port, boost::asio::buffer(command), ec);
    if (ec)
    {
        throw std::runtime_error("write failed: " + ec.message());
    }

    std::string reply;
    char buffer[256];
    const int fd = serial_port.native_handle();
    const auto first_deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(3);
    const auto idle_time = std::chrono::milliseconds(100);

    while (true)
    {
        const auto now = std::chrono::steady_clock::now();
        std::chrono::milliseconds wait_for;
        if (reply.empty())
        {
            if (now >= first_deadline)
            {
                throw std::runtime_error("timed out waiting for backend reply");
            }
            wait_for = std::chrono::duration_cast<std::chrono::milliseconds>(
                first_deadline - now);
        }
        else
        {
            wait_for = idle_time;
        }

        pollfd pfd{};
        pfd.fd = fd;
        pfd.events = POLLIN;
        int ret = ::poll(&pfd, 1, static_cast<int>(wait_for.count()));
        if (ret < 0)
        {
            throw std::runtime_error("poll failed");
        }
        if (ret == 0)
        {
            if (!reply.empty())
            {
                break;
            }
            continue;
        }

        if (pfd.revents & (POLLERR | POLLNVAL))
        {
            throw std::runtime_error("serial port error while reading");
        }
        if (pfd.revents & (POLLIN | POLLHUP))
        {
            std::size_t read_size =
                serial_port.read_some(boost::asio::buffer(buffer), ec);
            if (ec)
            {
                throw std::runtime_error("read failed: " + ec.message());
            }
            if (read_size == 0)
            {
                break;
            }
            reply.append(buffer, read_size);
        }
    }

    while (!reply.empty() && (reply.back() == '\n' || reply.back() == '\r'))
    {
        reply.pop_back();
    }
    return reply;
}
}  // namespace

int main(int argc, char* argv[])
{
    const std::string port_name = argc > 1 ? argv[1] : kDefaultPort;

    try
    {
        boost::asio::io_context io_context;
        boost::asio::serial_port serial_port(io_context, port_name);
        if (!serial_port.is_open())
        {
            std::cerr << "Failed to open serial port: " << port_name << std::endl;
            return 1;
        }
        configure_serial(serial_port);

        // Required experiment: ask the backend to encrypt our identifier and
        // then to decrypt the returned ciphertext.
        std::cout << "Encrypting: " << kPlaintext << std::endl;
        const std::string ciphertext =
            send_command(serial_port, "encrypt " + kPlaintext);
        std::cout << "Ciphertext: " << ciphertext << std::endl;

        const std::string reply =
            send_command(serial_port, "decrypt " + ciphertext);
        std::cout << "Backend reply: " << reply << std::endl;

        // Optional complete console: forward interactive commands to the
        // backend and print the replies.
        std::cout << "Interactive console. Commands: help, encrypt <text>, "
                     "decrypt <base64>. Type exit or Ctrl-D to quit."
                  << std::endl;

        std::string command;
        while (true)
        {
            std::cout << "> " << std::flush;
            if (!std::getline(std::cin, command))
            {
                break;
            }
            if (!command.empty() && command.back() == '\r')
            {
                command.pop_back();
            }
            if (command.empty())
            {
                continue;
            }
            if (command == "exit" || command == "quit")
            {
                break;
            }
            std::cout << send_command(serial_port, command) << std::endl;
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
