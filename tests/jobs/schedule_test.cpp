#include "crontavious/jobs/schedule.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace crontavious::jobs;
using namespace std::chrono;
using namespace std::chrono_literals;

namespace {

const time_zone& eastern() {
    return *locate_zone("America/New_York");
}

TimePoint local(year_month_day date, seconds time_of_day = 0s) {
    return to_time_point(local_days{date} + time_of_day, eastern());
}

}  // namespace

TEST_CASE("a fully wildcard cron schedule fires on the next minute boundary", "[schedule]") {
    const CronSchedule schedule{};  // every field is nullopt, matches anything

    const TimePoint after = local(2026y / August / 27, 10h + 30min + 15s);
    const auto result = schedule.next_after(after, eastern());

    REQUIRE(result.has_value());
    CHECK(*result == local(2026y / August / 27, 10h + 31min));
}

TEST_CASE("a cron schedule restricted to a specific hour and minute finds that time", "[schedule]") {
    CronSchedule schedule{};
    schedule.hours = std::set{9};
    schedule.minutes = std::set{0};

    const TimePoint after = local(2026y / August / 27, 8h);
    const auto result = schedule.next_after(after, eastern());

    REQUIRE(result.has_value());
    CHECK(*result == local(2026y / August / 27, 9h));
}

TEST_CASE("a cron schedule rolls over to the next day once today's slot has passed", "[schedule]") {
    CronSchedule schedule{};
    schedule.hours = std::set{9};
    schedule.minutes = std::set{0};

    const TimePoint after = local(2026y / August / 27, 10h);
    const auto result = schedule.next_after(after, eastern());

    REQUIRE(result.has_value());
    CHECK(*result == local(2026y / August / 28, 9h));
}

TEST_CASE("a cron schedule describing an impossible date never matches", "[schedule]") {
    CronSchedule schedule{};
    schedule.days_of_month = std::set{31};
    schedule.months = std::set{static_cast<int>(unsigned(April))};  // April has 30 days

    const TimePoint after = local(2026y / January / 1);
    const auto result = schedule.next_after(after, eastern());

    CHECK_FALSE(result.has_value());
}

TEST_CASE("a once schedule fires only if fire_at is still ahead", "[schedule]") {
    const OnceSchedule schedule{.fire_at = local(2026y / August / 27, 12h)};

    CHECK(schedule.next_after(local(2026y / August / 27, 10h)).has_value());
    CHECK_FALSE(schedule.next_after(local(2026y / August / 27, 12h)).has_value());
    CHECK_FALSE(schedule.next_after(local(2026y / August / 27, 13h)).has_value());
}

TEST_CASE("the free next_after function dispatches to whichever schedule is held", "[schedule]") {
    const Schedule schedule = OnceSchedule{.fire_at = local(2026y / August / 27, 12h)};
    const auto result = next_after(schedule, local(2026y / August / 27, 10h));

    REQUIRE(result.has_value());
    CHECK(*result == local(2026y / August / 27, 12h));
}

TEST_CASE("cron fields are matched in local time, not UTC", "[schedule]") {
    const CronSchedule schedule{.minutes = std::set{0}, .hours = std::set{9}};

    CHECK(schedule.next_after(sys_days{2026y / August / 27}, eastern()) == sys_days{2026y / August / 27} + 13h);
    CHECK(schedule.next_after(sys_days{2026y / December / 1}, eastern()) == sys_days{2026y / December / 1} + 14h);
}

TEST_CASE("restricting day of month and day of week matches either one", "[schedule]") {
    const CronSchedule schedule{.minutes = std::set{0},
                                .hours = std::set{0},
                                .days_of_month = std::set{13},
                                .days_of_week = std::set{5}};

    // August 28 is a Friday, September 13 is a Sunday.
    CHECK(schedule.next_after(local(2026y / August / 27), eastern()) == local(2026y / August / 28));
    CHECK(schedule.next_after(local(2026y / September / 11), eastern()) == local(2026y / September / 13));
}

TEST_CASE("restricting only the day of week ignores the day of month", "[schedule]") {
    const CronSchedule schedule{
        .minutes = std::set{0}, .hours = std::set{0}, .days_of_week = std::set{5}};

    CHECK(schedule.next_after(local(2026y / August / 28), eastern()) == local(2026y / September / 4));
}

TEST_CASE("a leap day schedule finds the following leap day", "[schedule]") {
    const CronSchedule schedule{.minutes = std::set{0},
                                .hours = std::set{0},
                                .days_of_month = std::set{29},
                                .months = std::set{2}};

    CHECK(schedule.next_after(local(2028y / February / 29), eastern()) == local(2032y / February / 29));
    // 2100 is not a leap year, so this gap is eight years.
    CHECK(schedule.next_after(local(2096y / February / 29), eastern()) == local(2104y / February / 29));
}

TEST_CASE("a time skipped by daylight saving fires late, once", "[schedule]") {
    // Clocks jump from 2:00 to 3:00 on March 8, so 2:30 fires at 3:30 EDT.
    const CronSchedule schedule{.minutes = std::set{30}, .hours = std::set{2}};
    const TimePoint fired = sys_days{2026y / March / 8} + 7h + 30min;

    CHECK(schedule.next_after(local(2026y / March / 8), eastern()) == fired);
    CHECK(schedule.next_after(fired, eastern()) == local(2026y / March / 9, 2h + 30min));
}

TEST_CASE("a time repeated by daylight saving fires only the first time", "[schedule]") {
    // Clocks fall back from 2:00 to 1:00 on November 1, the first 1:30 is EDT.
    const CronSchedule schedule{.minutes = std::set{30}, .hours = std::set{1}};
    const TimePoint fired = sys_days{2026y / November / 1} + 5h + 30min;

    CHECK(schedule.next_after(local(2026y / November / 1), eastern()) == fired);
    CHECK(schedule.next_after(fired, eastern()) == sys_days{2026y / November / 2} + 6h + 30min);
}

TEST_CASE("a time after a daylight saving change fires at its wall clock time", "[schedule]") {
    const CronSchedule schedule{.minutes = std::set{0}, .hours = std::set{9}};

    CHECK(schedule.next_after(local(2026y / March / 8), eastern()) == sys_days{2026y / March / 8} + 13h);
    CHECK(schedule.next_after(local(2026y / November / 1), eastern()) == sys_days{2026y / November / 1} + 14h);
}
