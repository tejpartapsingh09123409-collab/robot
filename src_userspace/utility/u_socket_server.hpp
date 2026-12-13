#pragma once

#include <sys/socket.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <stdexcept>
#include <system_error>

#include "file_descriptor.hpp"
#include "u_socket.hpp"


class SocketBindPath {
public:
    SocketBindPath(int fd, const std::string& path):
        path_{path}
    {
        sockaddr_un addr{};

        addr.sun_family = AF_UNIX;

        if (path_.empty() ||
            path_.size() >= sizeof(addr.sun_path)) {
            throw std::invalid_argument{
                "Invalid Unix socket path"
            };
        }

        std::strcpy(addr.sun_path, path_.c_str());

        if (::bind(
                fd,
                reinterpret_cast<const sockaddr*>(&addr),
                sizeof(addr)
            ) == -1) {

            throw std::system_error{
                errno,
                std::generic_category(),
                "Unix socket bind failed"
            };
        }
    }

    ~SocketBindPath()
    {
        if (::unlink(path_.c_str()) == -1 &&
            errno != ENOENT) {
            std::perror("unlink failed");
        }
    }

    SocketBindPath(const SocketBindPath&) = delete;
    SocketBindPath& operator=(const SocketBindPath&) = delete;

    SocketBindPath(SocketBindPath&&) = delete;
    SocketBindPath& operator=(SocketBindPath&&) = delete;

private:
    const std::string path_;
};


class SocketServer {
public:
    FileDescriptor accept_connection()
    {
        int fd{};

        do {
            fd = ::accept(fd_.get(), nullptr, nullptr);
        } while (fd == -1 && errno == EINTR);

        if (fd == -1) {
            throw std::system_error{
                errno,
                std::generic_category(),
                "accept failed"
            };
        }

        return FileDescriptor{fd};
    }

    SocketServer(const SocketServer&) = delete;
    SocketServer& operator=(const SocketServer&) = delete;

    SocketServer(SocketServer&&) = delete;
    SocketServer& operator=(SocketServer&&) = delete;

protected:
    explicit SocketServer(int domain):
        fd_{create_socket(domain)}
    {
    }

    ~SocketServer() = default;

    void start_listening()
    {
        if (::listen(fd_.get(), kSocketBacklog) == -1) {
            throw std::system_error{
                errno,
                std::generic_category(),
                "listen failed"
            };
        }
    }

    const FileDescriptor fd_;

private:
    static constexpr int kSocketBacklog{5};
};


class UnixSocketServer : public SocketServer {
public:
    explicit UnixSocketServer(const std::string& path):
        SocketServer{AF_UNIX},
        socket_bind_path_{fd_.get(), path}
    {
        start_listening();
    }

private:
    const SocketBindPath socket_bind_path_;
};


class TcpSocketServer : public SocketServer {
public:
    explicit TcpSocketServer(uint16_t port):
        SocketServer{AF_INET}
    {
        bind_address(port);
        start_listening();
    }

private:
    void bind_address(uint16_t port)
    {
        sockaddr_in addr{};

        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        addr.sin_addr.s_addr = htonl(INADDR_ANY);

        if (::bind(
                fd_.get(),
                reinterpret_cast<const sockaddr*>(&addr),
                sizeof(addr)
            ) == -1) {

            throw std::system_error{
                errno,
                std::generic_category(),
                "TCP socket bind failed"
            };
        }
    }
};