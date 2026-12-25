#include "crontavious/jobs/schedule.hpp"

#include <ctime>
#include <mutex>

// Cron field matching and the search for a schedule's next fire time, all
// done in the system's local time zone.
namespace crontavious::jobs {

namespace {

// Leap days are at most eight years apart (2096 to 2104, since 2100 isn't a
// leap year), so nine years is enough to prove a date can never occur.
constexpr std::chrono::years kMaxLookahead{9};

// True if a cron field is a wildcard or contains the given value.
bool field_matches(const CronField& field, int value) {
    return !field.has_value() || field->contains(value);
}

// True if the schedule can fire on the given date. When day of month and day
// of week are both restricted, matching either one is enough, as in standard
// cron.
bool date_matches(const CronSchedule& schedule, std::chrono::year_month_day date) {
    if (!field_matches(schedule.months, static_cast<int>(unsigned(date.month())))) {
        return false;
    }

    const std::chrono::weekday weekday{std::chrono::sys_days{date}};
    const bool day_matches =
        field_matches(schedule.days_of_month, static_cast<int>(unsigned(date.day())));
    const bool weekday_matches =
        field_matches(schedule.days_of_week, static_cast<int>(weekday.c_encoding()));

    if (schedule.days_of_month.has_value() && schedule.days_of_week.has_value()) {
        return day_matches || weekday_matches;
    }
    return day_matches && weekday_matches;
}

// Converts a point in time to the local wall clock. std::chrono time zones
// aren't available in every standard library we target, so this uses
// std::localtime, with a mutex because its result is a shared buffer.
std::chrono::local_seconds to_local(TimePoint time) {
    static std::mutex localtime_mutex;
    const std::time_t as_time_t = Clock::to_time_t(time);

    const std::scoped_lock lock{localtime_mutex};
    const std::tm& tm = *std::localtime(&as_time_t);
    const std::chrono::year_month_day date{std::chrono::year{tm.tm_year + 1900},
                                           std::chrono::month(static_cast<unsigned>(tm.tm_mon + 1)),
                                           std::chrono::day(static_cast<unsigned>(tm.tm_mday))};
    return std::chrono::local_days{date} + std::chrono::hours{tm.tm_hour} +
           std::chrono::minutes{tm.tm_min} + std::chrono::seconds{tm.tm_sec};
}

// Converts a wall clock time to a point in time with std::mktime.
TimePoint from_local(std::chrono::local_seconds local) {
    const auto day_point = std::chrono::floor<std::chrono::days>(local);
    const std::chrono::year_month_day date{day_point};
    const std::chrono::hh_mm_ss time_of_day{local - day_point};

    std::tm tm{};
    tm.tm_year = static_cast<int>(date.year()) - 1900;
    tm.tm_mon = static_cast<int>(unsigned(date.month())) - 1;
    tm.tm_mday = static_cast<int>(unsigned(date.day()));
    tm.tm_hour = static_cast<int>(time_of_day.hours().count());
    tm.tm_min = static_cast<int>(time_of_day.minutes().count());
    tm.tm_isdst = -1;  // let the C library figure out daylight saving
    return Clock::from_time_t(std::mktime(&tm));
}

// Finds when a scheduled wall clock time fires, exactly once even around a
// clock change. A repeated time uses its first occurrence, a skipped time
// fires late by the size of the jump. `anchor` is noon the day before, which
// is safely clear of any clock change on the day itself.
TimePoint resolve_fire_time(std::chrono::local_seconds local, std::chrono::local_seconds local_anchor,
                            TimePoint anchor) {
    const TimePoint by_elapsed_time = anchor + (local - local_anchor);
    if (to_local(by_elapsed_time) == local) {
        return by_elapsed_time;
    }
    const TimePoint by_wall_clock = from_local(local);
    return to_local(by_wall_clock) == local ? by_wall_clock : by_elapsed_time;
}

// Finds the first time on one local day that matches the schedule's hour and
// minute fields and is strictly after `after`.
std::optional<TimePoint> next_on_day(const CronSchedule& schedule, std::chrono::local_days day,
                                     TimePoint after) {
    const std::chrono::local_seconds local_anchor = day - std::chrono::hours{12};
    const TimePoint anchor = from_local(local_anchor);

    for (int hour = 0; hour < 24; ++hour) {
        if (!field_matches(schedule.hours, hour)) continue;
        for (int minute = 0; minute < 60; ++minute) {
            if (!field_matches(schedule.minutes, minute)) continue;
            const auto local = day + std::chrono::hours{hour} + std::chrono::minutes{minute};
            const TimePoint fire_time = resolve_fire_time(local, local_anchor, anchor);
            if (fire_time > after) {
                return fire_time;
            }
        }
    }
    return std::nullopt;
}

}  // namespace

std::optional<TimePoint> CronSchedule::next_after(TimePoint after) const {
    namespace chrono = std::chrono;

    const auto first_day = chrono::floor<chrono::days>(to_local(after));
    const auto last_day = first_day + chrono::ceil<chrono::days>(kMaxLookahead);

    // Only days whose date matches get searched minute by minute, so even an
    // impossible date is cheap to rule out.
    for (auto day = first_day; day <= last_day; day += chrono::days{1}) {
        if (!date_matches(*this, chrono::year_month_day{day})) continue;
        if (const auto fire_time = next_on_day(*this, day, after)) {
            return fire_time;
        }
    }

    return std::nullopt;
}

std::optional<TimePoint> OnceSchedule::next_after(TimePoint after) const {
    // No state to track here, a once schedule has already fired exactly
    // when fire_at is no longer ahead of `after`.
    if (fire_at > after) {
        return fire_at;
    }
    return std::nullopt;
}

std::optional<TimePoint> next_after(const Schedule& schedule, TimePoint after) {
    return std::visit(
        [after](const auto& concrete_schedule) { return concrete_schedule.next_after(after); },
        schedule);
}

}  // namespace crontavious::jobs
