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
#include <cerrno>
#include <array>

#include "configs/NetworkConfigs.h"

class UdpReceiver
{

public:
    UdpReceiver(const std::string& address, std::uint16_t port)
    :   socketfd_ { socket(AF_INET, SOCK_DGRAM, 0) }
    {
        if (socketfd_.get() == -1)
        {
            throw std::system_error(errno, std::system_category(), "Failed to open socket");
        }

        // Setup server address struct
        std::memset(&receiverAddr_, 0, sizeof(receiverAddr_));
        receiverAddr_.sin_family = AF_INET; // IPv4
        receiverAddr_.sin_port = htons(port);

        if (inet_pton(AF_INET, address.c_str(), &receiverAddr_.sin_addr) <= 0)
        {
            throw std::invalid_argument("Invalid IPv4 address");
        }

        if (bind(socketfd_.get(), reinterpret_cast<sockaddr*>(&receiverAddr_), sizeof(receiverAddr_)) == -1)
        {
            throw std::system_error(errno, std::system_category(), "Failed to bind to socket");
        }

        // Set timeout for socket
        if (setsockopt(socketfd_.get(), SOL_SOCKET, SO_RCVTIMEO, &receiverTimeoutConfig_, sizeof(receiverTimeoutConfig_)) == -1)
        {
            throw std::system_error(errno, std::system_category(), "Failed to set socket settings");
        }

        // Set socket buffer size
        if (setsockopt(socketfd_.get(), SOL_SOCKET, SO_RCVBUF, &receiverBufferSize_, sizeof(receiverBufferSize_)) == -1)
        {
            throw std::system_error(errno, std::system_category(), "Failed to set socket buffer size");
        }

        int actualBufferSize {};
        socklen_t optionLength = sizeof(actualBufferSize);
        if ( getsockopt(socketfd_.get(), SOL_SOCKET, SO_RCVBUF, &actualBufferSize, &optionLength) == -1)
        {
            throw std::system_error(errno, std::system_category(),
                                    "Failed to retrieve socket buffer size");
        }

        std::println("Actual socket receive buffer: {} bytes", actualBufferSize);
        std::println("UDP Server listening on port {} ...", port);
    }

    itch::Bytes receivePacket()
    {
        while (true)
        {
            // Receive packet
            const auto receivedBytes = recvfrom(socketfd_.get(),
                packetBuffer_.data(),
                packetBuffer_.size(),
                MSG_TRUNC,
                nullptr,
                nullptr);

            if (receivedBytes >= 0)
            {
                if (static_cast<std::size_t>(receivedBytes) > packetBuffer_.size())
                    throw std::runtime_error("Oversized UDP datagram");
                return itch::Bytes { packetBuffer_.data(), static_cast<std::size_t>(receivedBytes) };
            }

            if (errno == EINTR) { continue; }
            if (errno == EAGAIN || errno == EWOULDBLOCK) { throw std::runtime_error("UDP receive timeout"); }
            throw std::system_error(errno, std::system_category(), "UDP receive failed");
        }
    }

    UdpReceiver(const UdpReceiver& other) = delete;
    UdpReceiver& operator=(const UdpReceiver& other) = delete;
    UdpReceiver(UdpReceiver&& other) = delete;
    UdpReceiver& operator=(UdpReceiver&& other) = delete;

private:
    FileDescriptor socketfd_;
    std::array<std::byte, network::configs::kPacketBufferSize> packetBuffer_ {};
    sockaddr_in receiverAddr_ {};
    int receiverBufferSize_ { network::configs::kReceiverSocketBufferSize }; // Request 16 MB buffer to handle traffic
    timeval receiverTimeoutConfig_ = { .tv_sec = 10, .tv_usec = 0 }; // 10 seconds timeout
};
