#pragma once

FileDescriptor create_socket(int domain){
    int fd = ::socket(domain, SOCK_STREAM, 0);
    if(fd < 0){
        throw std::system_error{
            errno,
            std::generic_category(),
            "socket creation failed"
        };
    }
    return FileDescriptor{fd};
}