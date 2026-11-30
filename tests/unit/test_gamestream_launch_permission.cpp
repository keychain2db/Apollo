#include <gtest/gtest.h>

#include "src/nvhttp.h"

using nvhttp::required_launch_permission;

TEST(GameStreamLaunchPermissionTest, EndingAnAppRequiresLaunchPermission) {
  using crypto::PERM;
  EXPECT_EQ(required_launch_permission(true, false), PERM::launch);
  EXPECT_EQ(required_launch_permission(true, true), PERM::launch);
  EXPECT_EQ(required_launch_permission(false, false), PERM::launch);
  EXPECT_EQ(required_launch_permission(false, true), PERM::_allow_view);
}
