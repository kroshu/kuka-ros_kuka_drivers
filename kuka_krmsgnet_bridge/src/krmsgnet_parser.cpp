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

#include "kuka_krmsgnet_bridge/krmsgnet_parser.hpp"

#include <array>
#include <charconv>
#include <optional>

namespace kuka_krmsgnet_bridge
{
using kuka_driver_interfaces::msg::KRMsgNetEvent;

namespace
{

constexpr std::string_view SEPARATOR = "; ";

std::string normalize_value(std::string_view value)
{
  constexpr std::string_view whitespace = " \t\r\n";
  const auto first = value.find_first_not_of(whitespace);
  if (first == std::string_view::npos)
  {
    return {};
  }
  value = value.substr(first, value.find_last_not_of(whitespace) - first + 1);
  if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
  {
    value = value.substr(1, value.size() - 2);
  }
  return std::string(value);
}

std::optional<std::array<std::string, 8>> split_fields(std::string_view payload)
{
  std::array<std::string, 8> fields;
  size_t position = 0;

  // Parse the first four fields normally.
  for (size_t index = 0; index < 4; ++index)
  {
    const auto separator = payload.find(SEPARATOR, position);
    if (separator == std::string_view::npos)
    {
      return std::nullopt;
    }
    fields[index] = normalize_value(payload.substr(position, separator - position));
    position = separator + SEPARATOR.size();
  }

  const auto message_start = position;
  auto end = payload.size();
  // Parse the trailing fields backwards to handle message text with SEPARATOR.
  for (size_t index = fields.size() - 1; index > 4; --index)
  {
    const auto separator = payload.substr(0, end).rfind(SEPARATOR);
    if (separator == std::string_view::npos || separator < message_start)
    {
      return std::nullopt;
    }
    const auto value_start = separator + SEPARATOR.size();
    fields[index] = normalize_value(payload.substr(value_start, end - value_start));
    end = separator;
  }
  fields[4] = normalize_value(payload.substr(message_start, end - message_start));
  return fields;
}

}  // namespace

ParseResult KRMsgNetParser::parse(std::string_view payload)
{
  payload = payload.substr(0, payload.find('\0'));
  if (payload.empty())
  {
    return ParseError("UDP payload is empty");
  }

  const auto fields = split_fields(payload);
  if (!fields)
  {
    return ParseError("UDP payload does not match the KRMsgNet message format");
  }

  const auto & number_text = (*fields)[5];
  int32_t message_number = 0;
  const auto number_result =
    std::from_chars(number_text.data(), number_text.data() + number_text.size(), message_number);
  if (
    number_result.ec != std::errc{} ||
    number_result.ptr != number_text.data() + number_text.size() || message_number < 0)
  {
    return ParseError("MessageNo is not a valid non-negative int32");
  }

  const auto & message_type_text = (*fields)[6];
  uint8_t message_type;
  if (message_type_text == "INFO")
  {
    message_type = KRMsgNetEvent::MESSAGE_TYPE_INFO;
  }
  else if (message_type_text == "STATE")
  {
    message_type = KRMsgNetEvent::MESSAGE_TYPE_STATE;
  }
  else if (message_type_text == "EVENT")
  {
    message_type = KRMsgNetEvent::MESSAGE_TYPE_EVENT;
  }
  else if (message_type_text == "QUITT")
  {
    message_type = KRMsgNetEvent::MESSAGE_TYPE_QUITT;
  }
  else if (message_type_text == "UNKNOWN")
  {
    message_type = KRMsgNetEvent::MESSAGE_TYPE_UNKNOWN;
  }
  else
  {
    return ParseError("MessageType is not INFO, STATE, EVENT, QUITT, or UNKNOWN");
  }

  const auto & event_text = (*fields)[7];
  uint8_t event_type;
  if (event_text == "Add")
  {
    event_type = KRMsgNetEvent::EVENT_ADD;
  }
  else if (event_text == "Remove")
  {
    event_type = KRMsgNetEvent::EVENT_REMOVE;
  }
  else if (event_text == "GetAllMessages")
  {
    event_type = KRMsgNetEvent::EVENT_GET_ALL;
  }
  else
  {
    return ParseError("EventType is not Add, Remove, or GetAllMessages");
  }

  auto msg = std::make_unique<KRMsgNetEvent>();
  msg->controller_hostname = (*fields)[0];
  msg->robot_name = (*fields)[1];
  msg->source_time = (*fields)[2];
  msg->module_name = (*fields)[3];
  msg->message_text = (*fields)[4];
  msg->message_number = message_number;
  msg->message_type = message_type;
  msg->event_type = event_type;

  return msg;
}

}  // namespace kuka_krmsgnet_bridge
