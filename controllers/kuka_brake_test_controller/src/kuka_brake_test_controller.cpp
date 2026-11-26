// Copyright 2026 KUKA Hungaria Kft.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "kuka_brake_test_controller/kuka_brake_test_controller.hpp"

#include <chrono>
#include <exception>
#include <functional>

#include "kuka_drivers_core/hardware_interface_types.hpp"
#include "lifecycle_msgs/msg/state.hpp"
#include "rclcpp/rclcpp.hpp"

namespace kuka_controllers
{

namespace
{

using BrakeTestState = kuka::external::control::kss::BrakeTestState;

}  // namespace

controller_interface::CallbackReturn KukaBrakeTestController::on_init()
{
  try
  {
    auto param_listener = std::make_shared<ParamListener>(get_node());
    params_ = param_listener->get_params();
  }
  catch (const std::exception & ex)
  {
    RCLCPP_ERROR(get_node()->get_logger(), "Failed to initialize parameters: %s", ex.what());
    return controller_interface::CallbackReturn::ERROR;
  }
  return controller_interface::CallbackReturn::SUCCESS;
}

std::string KukaBrakeTestController::ComposeInterfaceName(
  const std::string & interface_group, const std::string & interface_name) const
{
  return params_.robot_prefix.empty()
           ? interface_group + "/" + interface_name
           : params_.robot_prefix + "_" + interface_group + "/" + interface_name;
}

controller_interface::InterfaceConfiguration
KukaBrakeTestController::command_interface_configuration() const
{
  return controller_interface::InterfaceConfiguration{
    controller_interface::interface_configuration_type::INDIVIDUAL,
    {ComposeInterfaceName(
      hardware_interface::COMMAND_PREFIX, hardware_interface::BRAKE_TEST_REQUEST)}};
}

controller_interface::InterfaceConfiguration
KukaBrakeTestController::state_interface_configuration() const
{
  return controller_interface::InterfaceConfiguration{
    controller_interface::interface_configuration_type::INDIVIDUAL,
    {ComposeInterfaceName(hardware_interface::STATE_PREFIX, hardware_interface::EMERGENCY_STOP),
     ComposeInterfaceName(hardware_interface::STATE_PREFIX, hardware_interface::OPERATION_MODE),
     ComposeInterfaceName(
       hardware_interface::STATE_PREFIX, hardware_interface::BRAKE_TEST_STATE),
     ComposeInterfaceName(
       hardware_interface::STATE_PREFIX, hardware_interface::BRAKE_TEST_ERROR_CODE)}};
}

controller_interface::CallbackReturn KukaBrakeTestController::on_configure(
  const rclcpp_lifecycle::State &)
{
  brake_test_service_ = get_node()->create_service<BrakeTestService>(
    "~/brake_test",
    std::bind(
      &KukaBrakeTestController::HandleBrakeTestRequest, this, std::placeholders::_1,
      std::placeholders::_2));
  return controller_interface::CallbackReturn::SUCCESS;
}

controller_interface::CallbackReturn KukaBrakeTestController::on_activate(
  const rclcpp_lifecycle::State &)
{
  command_buffer_.store(false);
  if (!command_interfaces_.front().set_value(0.0))
  {
    RCLCPP_ERROR(get_node()->get_logger(), "Failed to reset brake-test command interface");
    return controller_interface::CallbackReturn::ERROR;
  }
  RCLCPP_INFO(get_node()->get_logger(), "Brake-test controller activated");
  return controller_interface::CallbackReturn::SUCCESS;
}

controller_interface::CallbackReturn KukaBrakeTestController::on_deactivate(
  const rclcpp_lifecycle::State &)
{
  command_buffer_.store(false);
  if (!command_interfaces_.front().set_value(0.0))
  {
    RCLCPP_ERROR(get_node()->get_logger(), "Failed to reset brake-test command interface");
    return controller_interface::CallbackReturn::ERROR;
  }
  RCLCPP_INFO(get_node()->get_logger(), "Brake-test controller deactivated");
  return controller_interface::CallbackReturn::SUCCESS;
}

controller_interface::return_type KukaBrakeTestController::update(
  const rclcpp::Time &, const rclcpp::Duration &)
{
  const auto previous_status = latest_status_.load();
  emergency_stop_.store(
    static_cast<bool>(state_interfaces_[0].get_optional().value_or(false)));
  operation_mode_.store(
    static_cast<kuka::external::control::OperationMode>(
      state_interfaces_[1].get_optional().value_or(
        static_cast<double>(
          kuka::external::control::OperationMode::UNSPECIFIED))));
  latest_status_.store({
    static_cast<BrakeTestState>(
      state_interfaces_[2].get_optional().value_or(static_cast<double>(previous_status.state))),
    static_cast<int32_t>(state_interfaces_[3]
                           .get_optional()
                           .value_or(static_cast<double>(previous_status.error_code)))});

  const double command_value = command_buffer_.load() ? 1.0 : 0.0;
  if (!command_interfaces_.front().set_value(command_value))
  {
    RCLCPP_ERROR(get_node()->get_logger(), "Failed to write brake-test command interface");
    return controller_interface::return_type::ERROR;
  }
  return controller_interface::return_type::OK;
}

void KukaBrakeTestController::HandleBrakeTestRequest(
  const std::shared_ptr<BrakeTestService::Request>,
  const std::shared_ptr<BrakeTestService::Response> response)
{
  const auto set_response =
    [response](const kuka::external::control::kss::BrakeTestStatus & status, std::string message)
    {
      response->state = static_cast<uint8_t>(status.state);
      response->error_code = status.error_code;
      response->message = message;
    };

  if (get_lifecycle_id() != lifecycle_msgs::msg::State::PRIMARY_STATE_ACTIVE)
  {
    set_response(latest_status_.load(), "Brake-test controller is inactive");
    return;
  }
  if (emergency_stop_.load())
  {
    set_response(latest_status_.load(), "Emergency stop is active");
    return;
  }
  if (operation_mode_.load() != kuka::external::control::OperationMode::EXT)
  {
    set_response(latest_status_.load(), "Robot is not in EXT operation mode");
    return;
  }
  if (kuka::external::control::kss::IsPending(latest_status_.load().state))
  {
    set_response(latest_status_.load(), "A brake test is already running");
    return;
  }

  rclcpp::Rate rate(50.0);
  command_buffer_.store(false);
  auto status = latest_status_.load();
  const auto deadline =
    std::chrono::steady_clock::now() + std::chrono::duration<double>(params_.timeout);

  while (
    status.state != BrakeTestState::IDLE &&
    get_lifecycle_id() == lifecycle_msgs::msg::State::PRIMARY_STATE_ACTIVE && rclcpp::ok())
  {
    if (std::chrono::steady_clock::now() >= deadline)
    {
      set_response(status, "Brake-test operation timed out while waiting for status reset");
      return;
    }
    status = latest_status_.load();
    rate.sleep();
  }

  if (get_lifecycle_id() != lifecycle_msgs::msg::State::PRIMARY_STATE_ACTIVE || !rclcpp::ok())
  {
    set_response(status, "Brake-test controller deactivated");
    return;
  }

  command_buffer_.store(true);

  while (
    get_lifecycle_id() == lifecycle_msgs::msg::State::PRIMARY_STATE_ACTIVE && rclcpp::ok())
  {
    status = latest_status_.load();
    if (kuka::external::control::kss::IsFinished(status.state))
    {
      break;
    }
    if (std::chrono::steady_clock::now() >= deadline)
    {
      command_buffer_.store(false);
      set_response(
        status,
        kuka::external::control::kss::IsPending(status.state)
          ? "Brake-test operation timed out while waiting for completion"
          : "Brake-test operation timed out while waiting for acknowledgement");
      return;
    }
    rate.sleep();
  }

  command_buffer_.store(false);
  set_response(
    status,
    get_lifecycle_id() == lifecycle_msgs::msg::State::PRIMARY_STATE_ACTIVE && rclcpp::ok()
      ? std::string{"Brake test "} +
          std::string{kuka::external::control::kss::BrakeTestStateToString(status.state)}
      : "Brake-test controller deactivated");
}

}  // namespace kuka_controllers

PLUGINLIB_EXPORT_CLASS(
  kuka_controllers::KukaBrakeTestController, controller_interface::ControllerInterface)
