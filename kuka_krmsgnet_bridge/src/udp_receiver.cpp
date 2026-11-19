// Copyright 2026 KUKA Hungaria Kft.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "kuka_krmsgnet_bridge/udp_receiver.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

namespace kuka_krmsgnet_bridge
{

UdpReceiver::UdpReceiver(
  const std::string & bind_address, unsigned short port, size_t receive_buffer_size)
: receive_buffer_size_(receive_buffer_size)
{
  socket_fd_ = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (socket_fd_ < 0) {
    throw std::runtime_error("failed to create UDP socket: " + std::string(std::strerror(errno)));
  }

  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(port);
  if (::inet_pton(AF_INET, bind_address.c_str(), &address.sin_addr) != 1) {
    ::close(socket_fd_);
    socket_fd_ = -1;
    throw std::runtime_error("bind_address is not a valid IPv4 address: " + bind_address);
  }

  if (::bind(socket_fd_, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
    const auto error = std::string(std::strerror(errno));
    ::close(socket_fd_);
    socket_fd_ = -1;
    throw std::runtime_error(
      "failed to bind UDP socket to " + bind_address + ":" + std::to_string(port) + ": " + error);
  }
}

UdpReceiver::~UdpReceiver()
{
  stop();
}

void UdpReceiver::start(PayloadHandler payload_handler, ErrorHandler error_handler)
{
  if (receiver_thread_.joinable()) {
    throw std::logic_error("UDP receiver is already running");
  }
  payload_handler_ = std::move(payload_handler);
  error_handler_ = std::move(error_handler);
  if (!payload_handler_) {
    throw std::invalid_argument("UDP payload handler must not be empty");
  }
  if (!error_handler_) {
    throw std::invalid_argument("UDP error handler must not be empty");
  }
  running_.store(true);
  receiver_thread_ = std::thread(&UdpReceiver::receive_loop, this);
}

void UdpReceiver::stop()
{
  running_.store(false);
  if (socket_fd_ >= 0) {
    ::shutdown(socket_fd_, SHUT_RDWR);
  }
  if (receiver_thread_.joinable()) {
    receiver_thread_.join();
  }
  if (socket_fd_ >= 0) {
    ::close(socket_fd_);
    socket_fd_ = -1;
  }
}

void UdpReceiver::receive_loop()
{
  std::string buffer(receive_buffer_size_, '\0');
  while (running_.load()) {
    sockaddr_in sender{};
    socklen_t sender_length = sizeof(sender);
    const auto received = ::recvfrom(
      socket_fd_, buffer.data(), buffer.size(), MSG_TRUNC,
      reinterpret_cast<sockaddr *>(&sender), &sender_length);

    if (!running_.load()) {
      break;
    }

    if (received < 0) {
      if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
        continue;
      }
      error_handler_("UDP receive failed: " + std::string(std::strerror(errno)));
      continue;
    }

    char sender_address[INET_ADDRSTRLEN]{};
    const auto * address = ::inet_ntop(
      AF_INET, &sender.sin_addr, sender_address, sizeof(sender_address));
    UdpPayload payload;
    payload.source_address = address ? sender_address : "<unknown>";
    payload.truncated = static_cast<size_t>(received) > buffer.size();
    const auto payload_size = payload.truncated ?
      buffer.size() : static_cast<size_t>(received);
    payload.payload.assign(buffer.data(), payload_size);
    payload_handler_(payload);
  }
}

}  // namespace kuka_krmsgnet_bridge
