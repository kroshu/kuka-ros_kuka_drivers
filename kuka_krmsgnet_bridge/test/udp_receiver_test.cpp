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

#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <chrono>
#include <future>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <unistd.h>

#include "kuka_krmsgnet_bridge/udp_receiver.hpp"

namespace
{

unsigned short find_available_udp_port()
{
  sockaddr_in port_probe{};
  port_probe.sin_family = AF_INET;
  port_probe.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  port_probe.sin_port = 0;
  const auto probe_socket = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (probe_socket < 0) {
    throw std::runtime_error("failed to create UDP port probe");
  }
  if (
    ::bind(
      probe_socket, reinterpret_cast<sockaddr *>(&port_probe), sizeof(port_probe)) != 0)
  {
    ::close(probe_socket);
    throw std::runtime_error("failed to bind UDP port probe");
  }
  socklen_t probe_length = sizeof(port_probe);
  if (
    ::getsockname(
      probe_socket, reinterpret_cast<sockaddr *>(&port_probe), &probe_length) != 0)
  {
    ::close(probe_socket);
    throw std::runtime_error("failed to read UDP port probe");
  }
  const auto port = ntohs(port_probe.sin_port);
  ::close(probe_socket);
  return port;
}

void send_udp_payload(unsigned short port, std::string_view payload)
{
  const auto socket_fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  ASSERT_GE(socket_fd, 0);

  sockaddr_in target{};
  target.sin_family = AF_INET;
  target.sin_port = htons(port);
  ASSERT_EQ(::inet_pton(AF_INET, "127.0.0.1", &target.sin_addr), 1);
  ASSERT_EQ(
    ::sendto(
      socket_fd, payload.data(), payload.size(), 0,
      reinterpret_cast<sockaddr *>(&target), sizeof(target)),
    static_cast<ssize_t>(payload.size()));
  ::close(socket_fd);
}

TEST(KRMsgNetBridgeTest, ReceivesOneCompleteUdpPayload)
{
  const auto port = find_available_udp_port();
  kuka_krmsgnet_bridge::UdpReceiver receiver("127.0.0.1", port, 512);
  std::promise<kuka_krmsgnet_bridge::UdpPayload> received_payload_promise;
  auto received_payload_future = received_payload_promise.get_future();

  receiver.start(
    [&received_payload_promise](const kuka_krmsgnet_bridge::UdpPayload & payload) {
      received_payload_promise.set_value(payload);
    },
    [](const std::string &) {});

  constexpr auto expected = "one complete payload";
  send_udp_payload(port, expected);

  ASSERT_EQ(
    received_payload_future.wait_for(std::chrono::seconds(1)),
    std::future_status::ready);
  const auto payload = received_payload_future.get();
  EXPECT_FALSE(payload.truncated);
  EXPECT_EQ(payload.payload, expected);

  receiver.stop();
}

TEST(KRMsgNetBridgeTest, MarksOversizedUdpPayloadAsTruncated)
{
  const auto port = find_available_udp_port();
  kuka_krmsgnet_bridge::UdpReceiver receiver("127.0.0.1", port, 8);
  std::promise<kuka_krmsgnet_bridge::UdpPayload> received_payload_promise;
  auto received_payload_future = received_payload_promise.get_future();

  receiver.start(
    [&received_payload_promise](const kuka_krmsgnet_bridge::UdpPayload & payload) {
      received_payload_promise.set_value(payload);
    },
    [](const std::string &) {});

  constexpr auto expected = "payload longer than eight bytes";
  send_udp_payload(port, expected);

  ASSERT_EQ(
    received_payload_future.wait_for(std::chrono::seconds(1)),
    std::future_status::ready);
  const auto payload = received_payload_future.get();
  EXPECT_TRUE(payload.truncated);
  EXPECT_EQ(payload.payload, std::string(expected, 8));

  receiver.stop();
}

}  // namespace
