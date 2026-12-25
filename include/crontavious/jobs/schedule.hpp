#pragma once

#include <chrono>
#include <optional>
#include <set>
#include <variant>

// When a job's schedule fires: on a recurring cron pattern, or once at a
// fixed point in time.
namespace crontavious::jobs {

using Clock = std::chrono::system_clock;
using TimePoint = Clock::time_point;

// Allowed values for one field of a cron expression (minute, hour, and so
// on). `std::nullopt` means the field is a wildcard and matches anything,
// otherwise only the listed values match.
using CronField = std::optional<std::set<int>>;

// A recurring schedule, the five standard cron fields: minute, hour,
// day of month, month, and day of week. Weekday numbering follows
// std::chrono::weekday, Sunday is 0. Fields are matched against the system's
// local time. If days_of_month and days_of_week are both set, a date only has
// to match one of them.
struct CronSchedule {
    CronField minutes;
    CronField hours;
    CronField days_of_month;
    CronField months;
    CronField days_of_week;

    // Finds the next point in time strictly after `after` that matches this
    // schedule. Returns nullopt if nothing matches within a nine year
    // lookahead, which in practice means the fields describe a date that
    // can never occur, like day 31 of February. A time skipped by a daylight
    // saving change fires late by the size of the jump, and a repeated time
    // fires only the first time around.
    [[nodiscard]] std::optional<TimePoint> next_after(TimePoint after) const;
};

// A schedule that fires exactly once at a fixed point in time.
struct OnceSchedule {
    TimePoint fire_at;

    // Returns fire_at if it's still ahead of `after`, otherwise nullopt.
    // A once schedule has no state of its own, whether it already "fired"
    // is just a question of whether fire_at is in the past.
    [[nodiscard]] std::optional<TimePoint> next_after(TimePoint after) const;
};

using Schedule = std::variant<CronSchedule, OnceSchedule>;

// Dispatches to whichever schedule type is held, so callers don't need to
// std::visit at every call site.
[[nodiscard]] std::optional<TimePoint> next_after(const Schedule& schedule, TimePoint after);

}  // namespace crontavious::jobs
