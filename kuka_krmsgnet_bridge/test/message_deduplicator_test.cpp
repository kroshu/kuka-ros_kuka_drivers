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

#include "kuka_krmsgnet_bridge/message_deduplicator.hpp"

namespace
{

using kuka_krmsgnet_bridge::MessageDeduplicator;

TEST(MessageDeduplicatorTest, AcceptsFirstKeyAndRejectsRepeats)
{
  MessageDeduplicator filter;
  EXPECT_TRUE(filter.accept("host", "robot", 1, 0));
  EXPECT_FALSE(filter.accept("host", "robot", 1, 0));
  EXPECT_FALSE(filter.accept("host", "robot", 1, 0));
}

TEST(MessageDeduplicatorTest, DistinguishesControllerRobotNumberAndEventType)
{
  MessageDeduplicator filter;
  EXPECT_TRUE(filter.accept("host", "robot", 1, 0));
  EXPECT_TRUE(filter.accept("other", "robot", 1, 0));
  EXPECT_TRUE(filter.accept("host", "other", 1, 0));
  EXPECT_TRUE(filter.accept("host", "robot", 2, 0));
  EXPECT_TRUE(filter.accept("host", "robot", 1, 1));
  EXPECT_FALSE(filter.accept("other", "robot", 1, 0));
  EXPECT_FALSE(filter.accept("host", "other", 1, 0));
  EXPECT_FALSE(filter.accept("host", "robot", 2, 0));
  EXPECT_FALSE(filter.accept("host", "robot", 1, 1));
}

TEST(MessageDeduplicatorTest, EvictsOldestAfter100KeysWithoutRefreshingDuplicates)
{
  MessageDeduplicator filter;
  for (std::int32_t number = 1; number <= 100; ++number) {
    ASSERT_TRUE(filter.accept("host", "robot", number, 0)) << number;
  }

  EXPECT_FALSE(filter.accept("host", "robot", 1, 0));
  EXPECT_TRUE(filter.accept("host", "robot", 101, 0));
  EXPECT_FALSE(filter.accept("host", "robot", 2, 0));
  EXPECT_TRUE(filter.accept("host", "robot", 1, 0));
  EXPECT_TRUE(filter.accept("host", "robot", 2, 0));
  EXPECT_FALSE(filter.accept("host", "robot", 101, 0));
}

}  // namespace
