#include "crontavious/config/parser.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace crontavious;
using namespace crontavious::config;

TEST_CASE("parses a job with a cron schedule and a run action", "[config]") {
    constexpr std::string_view source = R"(
        job "nightly-backup" {
          schedule: cron "0 22 * * *"
          action: run ["/usr/local/bin/backup.sh", "--full"]
        }
    )";

    const auto result = parse(source);
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 1);

    const auto& job = result->front();
    CHECK(job.name == "nightly-backup");

    const auto* schedule = std::get_if<jobs::CronSchedule>(&job.schedule);
    REQUIRE(schedule != nullptr);
    CHECK(schedule->minutes == jobs::CronField{std::set{0}});
    CHECK(schedule->hours == jobs::CronField{std::set{22}});
    CHECK_FALSE(schedule->days_of_month.has_value());

    const auto* action = std::get_if<jobs::RunCommandAction>(&job.action);
    REQUIRE(action != nullptr);
    CHECK(action->command == "/usr/local/bin/backup.sh");
    CHECK(action->args == std::vector<std::string>{"--full"});
}

TEST_CASE("parses a once schedule and an open-url action", "[config]") {
    constexpr std::string_view source = R"(
        job "morning-standup" {
          schedule: once "2026-08-28 09:00"
          action: open-url "https://meet.google.com/abc-defg-hij"
        }
    )";

    const auto result = parse(source);
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 1);

    const auto& job = result->front();
    CHECK(std::holds_alternative<jobs::OnceSchedule>(job.schedule));

    const auto* action = std::get_if<jobs::OpenUrlAction>(&job.action);
    REQUIRE(action != nullptr);
    CHECK(action->url == "https://meet.google.com/abc-defg-hij");
}

TEST_CASE("parses a notify action", "[config]") {
    constexpr std::string_view source = R"(
        job "reminder" {
          schedule: cron "*/30 9-17 * * 1-5"
          action: notify "Stand up and stretch"
        }
    )";

    const auto result = parse(source);
    REQUIRE(result.has_value());

    const auto* action = std::get_if<jobs::NotifyAction>(&result->front().action);
    REQUIRE(action != nullptr);
    CHECK(action->message == "Stand up and stretch");
}

TEST_CASE("cron field lists, ranges, and steps expand into the right value sets", "[config]") {
    constexpr std::string_view source = R"(
        job "reminder" {
          schedule: cron "*/30 9-17 * * 1-5"
          action: notify "stretch"
        }
    )";

    const auto result = parse(source);
    REQUIRE(result.has_value());

    const auto* schedule = std::get_if<jobs::CronSchedule>(&result->front().schedule);
    REQUIRE(schedule != nullptr);
    CHECK(schedule->minutes == jobs::CronField{std::set{0, 30}});
    CHECK(schedule->hours == jobs::CronField{std::set{9, 10, 11, 12, 13, 14, 15, 16, 17}});
    CHECK(schedule->days_of_week == jobs::CronField{std::set{1, 2, 3, 4, 5}});
    CHECK_FALSE(schedule->days_of_month.has_value());
    CHECK_FALSE(schedule->months.has_value());
}

TEST_CASE("parses every job in a file with several of them", "[config]") {
    constexpr std::string_view source = R"(
        job "a" {
          schedule: cron "0 9 * * 1-5"
          action: open-url "https://meet.google.com/abc-defg-hij"
        }

        job "b" {
          schedule: once "2026-08-28 22:00"
          action: run ["/usr/local/bin/backup.sh"]
        }

        job "c" {
          schedule: cron "*/30 9-17 * * 1-5"
          action: notify "Stand up and stretch"
        }
    )";

    const auto result = parse(source);
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 3);
    CHECK((*result)[0].name == "a");
    CHECK((*result)[1].name == "b");
    CHECK((*result)[2].name == "c");
}

TEST_CASE("a '#' starts a line comment", "[config]") {
    constexpr std::string_view source = R"(
        # this whole file is one reminder job
        job "reminder" {
          schedule: cron "0 9 * * *"  # every day at nine
          action: notify "stretch"
        }
    )";

    const auto result = parse(source);
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 1);
}

TEST_CASE("rejects a cron expression without exactly five fields", "[config]") {
    constexpr std::string_view source = R"(
        job "bad" {
          schedule: cron "0 9 *"
          action: notify "x"
        }
    )";

    CHECK_FALSE(parse(source).has_value());
}

TEST_CASE("rejects a cron field value outside its valid range", "[config]") {
    constexpr std::string_view source = R"(
        job "bad" {
          schedule: cron "0 25 * * *"
          action: notify "x"
        }
    )";

    CHECK_FALSE(parse(source).has_value());
}

TEST_CASE("rejects a job missing its closing brace", "[config]") {
    constexpr std::string_view source = R"(
        job "bad" {
          schedule: cron "0 9 * * *"
          action: notify "x"
    )";

    CHECK_FALSE(parse(source).has_value());
}

TEST_CASE("rejects a job missing a schedule entry", "[config]") {
    constexpr std::string_view source = R"(
        job "bad" {
          action: notify "x"
        }
    )";

    CHECK_FALSE(parse(source).has_value());
}

TEST_CASE("rejects an unknown action kind", "[config]") {
    constexpr std::string_view source = R"(
        job "bad" {
          schedule: cron "0 9 * * *"
          action: teleport "x"
        }
    )";

    CHECK_FALSE(parse(source).has_value());
}

TEST_CASE("rejects a malformed once datetime", "[config]") {
    constexpr std::string_view source = R"(
        job "bad" {
          schedule: once "not-a-date"
          action: notify "x"
        }
    )";

    CHECK_FALSE(parse(source).has_value());
}

TEST_CASE("rejects a run action with an empty command", "[config]") {
    constexpr std::string_view source = R"(
        job "bad" {
          schedule: cron "0 9 * * *"
          action: run [""]
        }
    )";

    CHECK_FALSE(parse(source).has_value());
}

TEST_CASE("reports a couldn't-open error for a missing file", "[config]") {
    const auto result = load_file("/no/such/path/jobs.ctv");
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().line == 0);
}

TEST_CASE("rejects a once datetime that isn't on the calendar or clock", "[config]") {
    for (const std::string text : {"2026-13-01 09:00", "2026-02-30 09:00", "2026-00-10 09:00",
                                   "2026-08-28 24:00", "2026-08-28 09:60", "2026-08-28 -1:00"}) {
        CAPTURE(text);
        const auto result =
            parse("job \"bad\" {\n schedule: once \"" + text + "\"\n action: notify \"x\"\n}");
        REQUIRE_FALSE(result.has_value());
        CHECK(result.error().line == 2);
    }
    CHECK(parse(R"(job "leap" { schedule: once "2028-02-29 23:59" action: notify "x" })").has_value());
}

TEST_CASE("a step after a single value runs to the end of the field", "[config]") {
    const auto result = parse(R"(job "a" { schedule: cron "5/15 * * * *" action: notify "x" })");
    REQUIRE(result.has_value());

    const auto* schedule = std::get_if<jobs::CronSchedule>(&result->front().schedule);
    REQUIRE(schedule != nullptr);
    CHECK(schedule->minutes == jobs::CronField{std::set{5, 20, 35, 50}});
}

TEST_CASE("a step larger than the field selects only the first value", "[config]") {
    const auto result = parse(R"(job "a" { schedule: cron "0 0 */2147483647 * *" action: notify "x" })");
    REQUIRE(result.has_value());

    const auto* schedule = std::get_if<jobs::CronSchedule>(&result->front().schedule);
    REQUIRE(schedule != nullptr);
    CHECK(schedule->days_of_month == jobs::CronField{std::set{1}});
}

TEST_CASE("run keeps spaces and backslashes inside each argument", "[config]") {
    const auto result = parse(R"(
        job "backup" {
          schedule: cron "0 22 * * *"
          action: run ["C:\Program Files\Backup\backup.exe", "--output", "D:\My Backups\", ""]
        }
    )");
    REQUIRE(result.has_value());

    const auto* action = std::get_if<jobs::RunCommandAction>(&result->front().action);
    REQUIRE(action != nullptr);
    CHECK(action->command == R"(C:\Program Files\Backup\backup.exe)");
    CHECK(action->args == std::vector<std::string>{"--output", R"(D:\My Backups\)", ""});
}

TEST_CASE("rejects a malformed run list", "[config]") {
    for (const std::string list : {R"("app.exe")", R"([])", R"(["app.exe",])", R"(["app.exe" "--full"])",
                                   R"(["app.exe")", R"([app.exe])"}) {
        CAPTURE(list);
        const auto result =
            parse("job \"bad\" {\n schedule: cron \"0 9 * * *\"\n action: run " + list + "\n}");
        CHECK_FALSE(result.has_value());
    }
}
