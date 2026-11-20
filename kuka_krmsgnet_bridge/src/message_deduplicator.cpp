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

#include "kuka_krmsgnet_bridge/message_deduplicator.hpp"

#include <algorithm>

namespace kuka_krmsgnet_bridge
{

bool MessageDeduplicator::accept(
  const std::string & controller, const std::string & robot, std::int32_t number,
  std::uint8_t event_type)
{
  const Key key{controller, robot, number, event_type};
  if (std::find(history_.begin(), history_.end(), key) != history_.end()) {
    return false;
  }

  history_.push_back(key);
  if (history_.size() > CAPACITY) {
    history_.pop_front();
  }
  return true;
}

}  // namespace kuka_krmsgnet_bridge
