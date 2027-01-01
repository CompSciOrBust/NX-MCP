#define CATCH_CONFIG_MAIN
#include <catch2/catch.hpp>
#include "../../services/keep_awake_core.hpp"

namespace {
constexpr long long kInterval = 1000;
constexpr long long kStep = 250;
}  // namespace

TEST_CASE("State is disabled and awake by default") {
  keep_awake::State state;
  REQUIRE_FALSE(state.enabled());
  REQUIRE_FALSE(state.suspended());
  REQUIRE_FALSE(state.ShouldPing());
}

TEST_CASE("State pings only when enabled") {
  keep_awake::State state;
  state.SetEnabled(true);
  REQUIRE(state.ShouldPing());
  state.SetEnabled(false);
  REQUIRE_FALSE(state.ShouldPing());
}

TEST_CASE("State stops pinging while suspended and resumes after") {
  keep_awake::State state;
  state.SetEnabled(true);
  state.SetSuspended(true);
  REQUIRE_FALSE(state.ShouldPing());
  state.SetSuspended(false);
  REQUIRE(state.ShouldPing());
}

TEST_CASE("Suspending does not change the enabled flag") {
  keep_awake::State state;
  state.SetEnabled(true);
  state.SetSuspended(true);
  REQUIRE(state.enabled());
}

TEST_CASE("Schedule pings immediately on the first allowed tick") {
  keep_awake::PingSchedule schedule(kInterval);
  REQUIRE(schedule.Tick(kStep, true));
}

TEST_CASE("Schedule waits a full interval between pings") {
  keep_awake::PingSchedule schedule(kInterval);
  REQUIRE(schedule.Tick(kStep, true));
  REQUIRE_FALSE(schedule.Tick(kStep, true));
  REQUIRE_FALSE(schedule.Tick(kStep, true));
  REQUIRE_FALSE(schedule.Tick(kStep, true));
  REQUIRE(schedule.Tick(kStep, true));
}

TEST_CASE("Schedule never pings while not allowed") {
  keep_awake::PingSchedule schedule(kInterval);
  for (int i = 0; i < 20; i++) REQUIRE_FALSE(schedule.Tick(kStep, false));
}

TEST_CASE("Schedule pings right away once pings become allowed again") {
  keep_awake::PingSchedule schedule(kInterval);
  REQUIRE(schedule.Tick(kStep, true));
  REQUIRE_FALSE(schedule.Tick(kStep, true));
  REQUIRE_FALSE(schedule.Tick(kStep, false));
  REQUIRE(schedule.Tick(kStep, true));
}
