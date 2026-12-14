#pragma once
#include <print>
#include <cstring>
#include "types/ItchTypes.h"
#include "data_source/filesource/FileDescriptor.h"

#include <string>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <system_error>

class UdpSender
{
public:
    UdpSender(const std::string& address, const std::uint16_t port)
    :   socketfd_ { socket(AF_INET, SOCK_DGRAM, 0) }
    {

        if (socketfd_.get() == -1)
        {
            throw std::system_error(errno, std::system_category(), "Failed to open socket");
        }

        // Setup server address struct
        std::memset(&destAddr_, 0, sizeof(destAddr_));
        destAddr_.sin_family = AF_INET;
        destAddr_.sin_port = htons(port);
        if (inet_pton(AF_INET, address.c_str(), &destAddr_.sin_addr) <= 0)
        {
            throw std::invalid_argument("Invalid IPv4 address");
        }
        std::println("Created UDP socket to address {}, on port {}", address, port);
    }

    void sendPacket(itch::Bytes packet)
    {
        const auto sentBytes = sendto(socketfd_.get(),
            packet.data(),
            packet.size(),
            0,
            reinterpret_cast<sockaddr*>(&destAddr_),
            sizeof(destAddr_)
        );

        if (sentBytes == -1)
        {
            throw std::system_error(errno, std::system_category(), "Something went wrong while sending packet.");
        }

    }

    UdpSender(const UdpSender& other) = delete;
    UdpSender& operator=(const UdpSender& other) = delete;
    UdpSender(UdpSender&& other) = delete;
    UdpSender& operator=(UdpSender&& other) = delete;

private:
    FileDescriptor socketfd_;
    sockaddr_in destAddr_ {};
};
