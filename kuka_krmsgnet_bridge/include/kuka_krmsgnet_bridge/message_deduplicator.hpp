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

#ifndef KRMSGNET_BRIDGE__MESSAGE_DEDUPLICATOR_HPP_
#define KRMSGNET_BRIDGE__MESSAGE_DEDUPLICATOR_HPP_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <tuple>

namespace kuka_krmsgnet_bridge
{

class MessageDeduplicator
{
public:
  bool accept(
    const std::string & controller, const std::string & robot, std::int32_t number,
    std::uint8_t event_type);

private:
  using Key = std::tuple<std::string, std::string, std::int32_t, std::uint8_t>;
  static constexpr std::size_t CAPACITY = 100;
  std::deque<Key> history_;
};

}  // namespace kuka_krmsgnet_bridge

#endif  // KRMSGNET_BRIDGE__MESSAGE_DEDUPLICATOR_HPP_
