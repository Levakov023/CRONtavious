#include "crontavious/jobs/schedule.hpp"

namespace crontavious::jobs {

namespace {

// Leap days are at most eight years apart (2096 to 2104, since 2100 isn't a
// leap year), so nine years is enough to prove a date can never occur.
constexpr std::chrono::years kMaxLookahead{9};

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

std::optional<TimePoint> next_on_day(const CronSchedule& schedule, std::chrono::local_days day,
                                     TimePoint after, const std::chrono::time_zone& zone) {
    for (int hour = 0; hour < 24; ++hour) {
        if (!field_matches(schedule.hours, hour)) continue;
        for (int minute = 0; minute < 60; ++minute) {
            if (!field_matches(schedule.minutes, minute)) continue;
            const auto local = day + std::chrono::hours{hour} + std::chrono::minutes{minute};
            const TimePoint fire_time = to_time_point(local, zone);
            if (fire_time > after) {
                return fire_time;
            }
        }
    }
    return std::nullopt;
}

}  // namespace

TimePoint to_time_point(std::chrono::local_seconds local, const std::chrono::time_zone& zone) {
    // For a skipped or repeated time, `first` is the offset before the change.
    return std::chrono::sys_seconds{local.time_since_epoch() - zone.get_info(local).first.offset};
}

std::optional<TimePoint> CronSchedule::next_after(TimePoint after,
                                                  const std::chrono::time_zone& zone) const {
    namespace chrono = std::chrono;

    const auto first_day = chrono::floor<chrono::days>(zone.to_local(after));
    const auto last_day = first_day + chrono::ceil<chrono::days>(kMaxLookahead);

    for (auto day = first_day; day <= last_day; day += chrono::days{1}) {
        if (!date_matches(*this, chrono::year_month_day{day})) continue;
        if (const auto fire_time = next_on_day(*this, day, after, zone)) {
            return fire_time;
        }
    }

    return std::nullopt;
}

std::optional<TimePoint> OnceSchedule::next_after(TimePoint after) const {
    if (fire_at > after) {
        return fire_at;
    }
    return std::nullopt;
}

std::optional<TimePoint> next_after(const Schedule& schedule, TimePoint after,
                                    const std::chrono::time_zone& zone) {
    if (const auto* cron = std::get_if<CronSchedule>(&schedule)) {
        return cron->next_after(after, zone);
    }
    return std::get<OnceSchedule>(schedule).next_after(after);
}

}  // namespace crontavious::jobs
