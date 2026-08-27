#include "crontavious/jobs/schedule.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace crontavious::jobs;
using namespace std::chrono;
using namespace std::chrono_literals;

TEST_CASE("a fully wildcard cron schedule fires on the next minute boundary", "[schedule]") {
    const CronSchedule schedule{};  // every field is nullopt, matches anything

    const TimePoint after = sys_days{2026y / August / 27} + 10h + 30min + 15s;
    const auto result = schedule.next_after(after);

    REQUIRE(result.has_value());
    CHECK(*result == sys_days{2026y / August / 27} + 10h + 31min);
}

TEST_CASE("a cron schedule restricted to a specific hour and minute finds that time", "[schedule]") {
    CronSchedule schedule{};
    schedule.hours = std::set{9};
    schedule.minutes = std::set{0};

    const TimePoint after = sys_days{2026y / August / 27} + 8h;
    const auto result = schedule.next_after(after);

    REQUIRE(result.has_value());
    CHECK(*result == sys_days{2026y / August / 27} + 9h);
}

TEST_CASE("a cron schedule rolls over to the next day once today's slot has passed", "[schedule]") {
    CronSchedule schedule{};
    schedule.hours = std::set{9};
    schedule.minutes = std::set{0};

    const TimePoint after = sys_days{2026y / August / 27} + 10h;
    const auto result = schedule.next_after(after);

    REQUIRE(result.has_value());
    CHECK(*result == sys_days{2026y / August / 28} + 9h);
}

TEST_CASE("a cron schedule describing an impossible date never matches", "[schedule]") {
    CronSchedule schedule{};
    schedule.days_of_month = std::set{31};
    schedule.months = std::set{static_cast<int>(unsigned(April))};  // April has 30 days

    const TimePoint after = sys_days{2026y / January / 1};
    const auto result = schedule.next_after(after);

    CHECK_FALSE(result.has_value());
}

TEST_CASE("a once schedule fires only if fire_at is still ahead", "[schedule]") {
    const OnceSchedule schedule{.fire_at = sys_days{2026y / August / 27} + 12h};

    CHECK(schedule.next_after(sys_days{2026y / August / 27} + 10h).has_value());
    CHECK_FALSE(schedule.next_after(sys_days{2026y / August / 27} + 12h).has_value());
    CHECK_FALSE(schedule.next_after(sys_days{2026y / August / 27} + 13h).has_value());
}

TEST_CASE("the free next_after function dispatches to whichever schedule is held", "[schedule]") {
    const Schedule schedule = OnceSchedule{.fire_at = sys_days{2026y / August / 27} + 12h};
    const auto result = next_after(schedule, sys_days{2026y / August / 27} + 10h);

    REQUIRE(result.has_value());
    CHECK(*result == sys_days{2026y / August / 27} + 12h);
}
