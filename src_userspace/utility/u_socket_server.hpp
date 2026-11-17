#pragma once

#include <sys/socket.h>
#include <sys/un.h>
#include <cstring>
#include "file_descriptor.hpp"
#include "u_socket.hpp"

class SocketBindPath{
    public:
        SocketBindPath(int fd, int domain, const std::string &path):
            path_{path}{
            if (domain != AF_UNIX) {
                throw std::invalid_argument("Only AF_UNIX is supported");
            }

            sockaddr_un addr{};
            addr.sun_family = domain;

            // MUST: Validate path length to prevent sun_path buffer overflow
            std::strcpy(addr.sun_path, path.c_str());

            int result = bind(
                fd,
                reinterpret_cast<const sockaddr*>(&addr),   // changing ptr type without changing underlying object
                sizeof(addr)
            );

            if(result == -1){
                throw std::system_error{
                    errno,
                    std::generic_category(),
                    "IPC socket bind failed!"
                };
            }
            
        }

        ~SocketBindPath(){
            if(unlink(path_.c_str()) == -1){
                std::perror("unlink failed");
            }
        }

    // MUST: Prevent copying/moving to avoid multiple objects owning the same socket pathname
    private:
        std::string path_;

};


class SocketServer{
    public:
        SocketServer(const int domain, const std::string &socket_path):
            fd_{create_socket(domain)},
            socket_bind_path_{fd_.get(), domain, socket_path}
        {

            if(::listen(fd_.get(), kSocketBacklog) == -1){
                throw std::system_error{
                    errno,
                    std::generic_category(),
                    "listen failed"
                };
            }

        }

        FileDescriptor accept_connection(){
            int fd = ::accept(fd_.get(), nullptr, nullptr);

            if(fd == -1){
                throw std::system_error{
                    errno,
                    std::generic_category(),
                    "accept failed"
                };
            }

            return FileDescriptor{fd};
        }

    private:
        const FileDescriptor fd_;
        const SocketBindPath socket_bind_path_;
        static constexpr int kSocketBacklog = 5;
};