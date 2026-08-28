#include "crontavious/jobs/schedule.hpp"

// Cron field matching and the brute force search for a schedule's next
// fire time.
namespace crontavious::jobs {

namespace {

// Four years is generously long enough to prove a cron expression is
// impossible, like day 31 of February, without searching forever.
constexpr std::chrono::years kMaxLookahead{4};

// True if a cron field is a wildcard or contains the given value.
bool field_matches(const CronField& field, int value) {
    return !field.has_value() || field->contains(value);
}

}  // namespace

std::optional<TimePoint> CronSchedule::next_after(TimePoint after) const {
    namespace chrono = std::chrono;

    // Cron fires on minute boundaries, so the search starts at the
    // beginning of the next full minute rather than at `after` itself.
    TimePoint candidate = chrono::floor<chrono::minutes>(after) + chrono::minutes{1};
    const TimePoint deadline = after + kMaxLookahead;

    // Brute force minute by minute. This is the same approach most real
    // cron implementations use, the search space per call is small enough
    // that a smarter field by field jump isn't worth the complexity here.
    while (candidate <= deadline) {
        const auto day_point = chrono::floor<chrono::days>(candidate);
        const chrono::year_month_day ymd{day_point};
        const chrono::weekday wd{day_point};

        const auto time_since_midnight = candidate - day_point;
        const auto hour_of_day = chrono::duration_cast<chrono::hours>(time_since_midnight);
        const auto minute_of_hour =
            chrono::duration_cast<chrono::minutes>(time_since_midnight - hour_of_day);

        const bool matches = field_matches(minutes, static_cast<int>(minute_of_hour.count())) &&
                              field_matches(hours, static_cast<int>(hour_of_day.count())) &&
                              field_matches(days_of_month, static_cast<int>(unsigned(ymd.day()))) &&
                              field_matches(months, static_cast<int>(unsigned(ymd.month()))) &&
                              field_matches(days_of_week, static_cast<int>(wd.c_encoding()));

        if (matches) {
            return candidate;
        }
        candidate += chrono::minutes{1};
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
