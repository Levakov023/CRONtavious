#pragma once

#include <chrono>
#include <optional>
#include <set>
#include <variant>

namespace crontavious::jobs {

using Clock = std::chrono::system_clock;
using TimePoint = Clock::time_point;

// Allowed values for one field of a cron expression (minute, hour, and so
// on). `std::nullopt` means the field is a wildcard and matches anything,
// otherwise only the listed values match.
using CronField = std::optional<std::set<int>>;

// Converts a wall clock time to a point in time. A time skipped by a daylight
// saving change lands late by the size of the jump, a repeated time resolves to
// its first occurrence.
[[nodiscard]] TimePoint to_time_point(
    std::chrono::local_seconds local,
    const std::chrono::time_zone& zone = *std::chrono::current_zone());

// A recurring schedule, the five standard cron fields: minute, hour,
// day of month, month, and day of week. Weekday numbering follows
// std::chrono::weekday, Sunday is 0. Fields are matched against
// local time. If days_of_month and days_of_week are both set, a date only has
// to match one of them.
struct CronSchedule {
    CronField minutes;
    CronField hours;
    CronField days_of_month;
    CronField months;
    CronField days_of_week;

    // Strictly after `after`, or nullopt if the fields describe a date that can
    // never occur, like day 31 of February.
    [[nodiscard]] std::optional<TimePoint> next_after(
        TimePoint after, const std::chrono::time_zone& zone = *std::chrono::current_zone()) const;
};

struct OnceSchedule {
    TimePoint fire_at;

    [[nodiscard]] std::optional<TimePoint> next_after(TimePoint after) const;
};

using Schedule = std::variant<CronSchedule, OnceSchedule>;

[[nodiscard]] std::optional<TimePoint> next_after(
    const Schedule& schedule, TimePoint after,
    const std::chrono::time_zone& zone = *std::chrono::current_zone());

}  // namespace crontavious::jobs
