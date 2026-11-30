#include <iostream>
#include <unistd.h>
#include "file_descriptor.hpp"
#include <sys/socket.h>  
#include <sys/un.h>      
#include <cstring>       
#include <cerrno>        
#include <system_error>  
#include "u_socket.hpp"
#include "a_common.hpp"
#include <iomanip>

int main(){
   
    // Create a unix socket to send data to robot process
    FileDescriptor client_fd{create_socket(AF_UNIX)};

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strcpy(addr.sun_path, "/tmp/robot_controller.sock");

    if(::connect(client_fd.get(),
                reinterpret_cast<const sockaddr*>(&addr),
                sizeof(addr)) != 0){
        throw std::system_error{
            errno,
            std::generic_category(),
            "Client side connection failed"
        };
    }

    // send test data
    const char message[] = "PING";
    constexpr std::size_t message_size = sizeof(message) - 1;
    
    while(1){
        ssize_t sent = ::send(client_fd.get(),
                message,
                strlen(message),
                MSG_NOSIGNAL);

        if(sent == -1){
            throw std::system_error{
                errno,
                std::generic_category(),
                "Client send failed"
            };
        }

        if(sent != static_cast<ssize_t>(message_size)){
            throw std::runtime_error("Client sent only part of the message");
        }

        uint8_t buf[SocketRcvBufLen];

        ssize_t bytes_received = ::recv(client_fd.get(), buf, sizeof(buf), 0);

        if (bytes_received < 0) {
            throw std::system_error{
                errno,
                std::generic_category(),
                "Receive failed for client fd = " + std::to_string(client_fd.get())
            };
        }

        if(bytes_received == 0) {
            std::cerr << "Client disconnected. Client fd = "
                    << client_fd.get() << '\n';
            break;
        }

        std::cout << "Bytes received (" << bytes_received << "):\n";
        
        // print ascii
        std::cout << "Hex-\n";
        for (ssize_t i = 0; i < bytes_received; ++i) {
            std::cout << "0x"
            << std::hex
            << std::uppercase
            << std::setw(2)
            << std::setfill('0')
            << static_cast<unsigned int>(buf[i])
            << ' ';
        }
        std::cout << "\n";
        
        std::string string_received{reinterpret_cast<const char*>(buf),
                                    static_cast<std::size_t>(bytes_received)};
        if(string_received == "PONG"){
            std::cout << "PONG received" << std::endl;
            
        }


        // sleep for 10ms
        timespec duration{0, 10000000};

        clock_nanosleep(
            CLOCK_MONOTONIC,
            0,
            &duration,
            nullptr
        );
    }


    return 0;
}