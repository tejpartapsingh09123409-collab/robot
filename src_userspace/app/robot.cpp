#include <iostream>
#include <unistd.h>
#include "u_socket_server.hpp"
#include <thread>
#include <iomanip>
#include <string>
#include "a_common.hpp"

static int comms_slave_worker(void);
static int controller_worker(void);

int main(void) {

    try{
        std::thread comms_slave_thread{comms_slave_worker};
        std::thread controller_thread{controller_worker};

        controller_thread.join();
        comms_slave_thread.join();
        
    }
    catch(const std::system_error &e){
        std::cerr <<"Thread error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}


static int comms_slave_worker(void){
    
    try{
        std::cerr << "COMMS slave thread running: PID = "
                << getpid() << '\n';

        const std::string socket_path = "/tmp/robot_controller.sock";
            
        SocketServer socket_server_fd{AF_UNIX, socket_path};

        while(1){
            FileDescriptor client_fd{socket_server_fd.accept_connection()};
            
            while (1) {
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
                if(string_received == "PING"){
                    std::cout << "PING received" << std::endl;

                    const char message[] = "PONG";
                    ssize_t bytes_sent{::send(client_fd.get(),
                                            message,
                                            strlen(message),
                                            MSG_NOSIGNAL)};
                    if(bytes_sent <= 0){
                        throw std::system_error{
                            errno,
                            std::generic_category(),
                            "Error in sending response on socket"
                        };
                    }
                    
                }
            }

        }
    }
    catch(const std::exception& e){
        std::cerr << "Comms slave failed: " << e.what() << '\n';
        return 1;
    }
    
    return 0;
}


static int controller_worker(void){
    std::cerr << "Controller thread running: PID = "
            << getpid() << '\n';

    return 0;
}