#include <iostream>
#include <thread>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <system_error>
#include <stdexcept>

#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

#include "file_descriptor.hpp"
#include "u_socket.hpp"
#include "u_socket_server.hpp"
#include "a_common.hpp"


//==============================================================================
// Function declarations
//==============================================================================

void tcp_rx_unix_tx_worker(int tcp_fd, int unix_fd);
void unix_rx_tcp_tx_worker(int unix_fd, int tcp_fd);

void connect_to_controller(FileDescriptor& fd);

void forward_data(int rx_fd, int tx_fd);
void send_all(int fd, const uint8_t* buf, std::size_t len);

void shutdown_connections(int tcp_fd, int unix_fd);


//==============================================================================
// Main
//==============================================================================

int main()
{
    std::cerr << "comms_main\n";

    try {

        //======================================================================
        // Create TCP server
        //======================================================================

        TcpSocketServer tcp_server{5000};


        //======================================================================
        // Connect to Controller Unix socket
        //======================================================================
        FileDescriptor unix_client_fd{
            create_socket(AF_UNIX)
        };

        connect_to_controller(unix_client_fd);

        std::cerr << "Connected to Controller\n";


        //======================================================================
        // Wait for PC connection
        //======================================================================

        std::cerr << "Waiting for PC connection...\n";

        FileDescriptor tcp_client_fd{
            tcp_server.accept_connection()
        };

        std::cerr << "PC connected\n";


        //======================================================================
        // Create worker threads
        //======================================================================

        std::thread tcp_rx_unix_tx{
            tcp_rx_unix_tx_worker,
            tcp_client_fd.get(),
            unix_client_fd.get()
        };

        std::thread unix_rx_tcp_tx{
            unix_rx_tcp_tx_worker,
            unix_client_fd.get(),
            tcp_client_fd.get()
        };


        //======================================================================
        // Wait for worker threads
        //======================================================================

        tcp_rx_unix_tx.join();
        unix_rx_tcp_tx.join();

    }
    catch (const std::exception& e) {

        std::cerr << "COMMS error: "
                  << e.what() << '\n';

        return 1;
    }

    return 0;
}


//==============================================================================
// TCP RX -> Unix TX
//==============================================================================

void tcp_rx_unix_tx_worker(int tcp_fd, int unix_fd)
{
    std::cerr << "tcp_rx_unix_tx_worker started\n";

    try {

        forward_data(tcp_fd, unix_fd);

    }
    catch (const std::exception& e) {

        std::cerr << "tcp_rx_unix_tx_worker failed: "
                  << e.what() << '\n';
    }

    shutdown_connections(tcp_fd, unix_fd);
}


//==============================================================================
// Unix RX -> TCP TX
//==============================================================================

void unix_rx_tcp_tx_worker(int unix_fd, int tcp_fd)
{
    std::cerr << "unix_rx_tcp_tx_worker started\n";

    try {

        // MUST: Implement response queue later

        forward_data(unix_fd, tcp_fd);

    }
    catch (const std::exception& e) {

        std::cerr << "unix_rx_tcp_tx_worker failed: "
                  << e.what() << '\n';
    }

    shutdown_connections(tcp_fd, unix_fd);
}


//==============================================================================
// Connect to Controller Unix socket server
//==============================================================================

void connect_to_controller(FileDescriptor& fd)
{
    sockaddr_un addr{};

    addr.sun_family = AF_UNIX;

    std::strcpy(addr.sun_path, "/tmp/robot_controller.sock");

    if (::connect(fd.get(),
                  reinterpret_cast<const sockaddr*>(&addr),
                  sizeof(addr)) == -1) {

        throw std::system_error{
            errno,
            std::generic_category(),
            "Controller Unix connection failed"
        };
    }
}


//==============================================================================
// Receive and forward data
//==============================================================================

void forward_data(int rx_fd, int tx_fd)
{
    uint8_t buf[SocketRcvBufLen]{};

    while (true) {

        ssize_t bytes_received{
            ::recv(
                rx_fd,
                buf,
                sizeof(buf),
                0
            )
        };

        if (bytes_received == -1) {

            if (errno == EINTR) {
                continue;
            }

            throw std::system_error{
                errno,
                std::generic_category(),
                "recv failed"
            };
        }

        if (bytes_received == 0) {

            std::cerr << "Peer disconnected. FD = "
                      << rx_fd << '\n';

            return;
        }

        send_all(
            tx_fd,
            buf,
            static_cast<std::size_t>(bytes_received)
        );
    }
}


//==============================================================================
// Send complete buffer
//==============================================================================

void send_all(int fd, const uint8_t* buf, std::size_t len)
{
    std::size_t total_sent{0};

    while (total_sent < len) {

        ssize_t bytes_sent{
            ::send(
                fd,
                buf + total_sent,
                len - total_sent,
                MSG_NOSIGNAL
            )
        };

        if (bytes_sent == -1) {

            if (errno == EINTR) {
                continue;
            }

            throw std::system_error{
                errno,
                std::generic_category(),
                "send failed"
            };
        }

        if (bytes_sent == 0) {

            throw std::runtime_error{
                "send made no progress"
            };
        }

        total_sent += static_cast<std::size_t>(bytes_sent);
    }
}


//==============================================================================
// Shutdown socket connections
//==============================================================================

void shutdown_connections(int tcp_fd, int unix_fd)
{
    ::shutdown(tcp_fd, SHUT_RDWR);
    ::shutdown(unix_fd, SHUT_RDWR);
}