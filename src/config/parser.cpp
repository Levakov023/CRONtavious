#include "crontavious/config/parser.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <ctime>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <utility>

// The actual scanner and parser: Lexer turns jobs.ctv text into tokens,
// Parser turns those tokens into Job objects.
namespace crontavious::config {

namespace {

// Splits a string on a delimiter. Always returns at least one piece, an
// empty input gives back one empty string.
std::vector<std::string> split(const std::string& text, char delimiter) {
    std::vector<std::string> parts;
    std::string current;
    for (const char c : text) {
        if (c == delimiter) {
            parts.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    parts.push_back(current);
    return parts;
}

// Parses a whole string as a base 10 integer, rejecting anything with
// trailing junk instead of silently truncating it.
std::expected<int, ParseError> parse_int(std::string_view text, std::size_t line) {
    int value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
        return std::unexpected(ParseError{"'" + std::string(text) + "' is not a valid number", line});
    }
    return value;
}

// Parses one comma separated piece of a cron field: a single value, a
// range ("A-B"), or a stepped range ("*/N", "A-B/N", or "A/N", which runs
// from A to the end of the field).
std::expected<std::vector<int>, ParseError> parse_cron_field_item(const std::string& item,
                                                                    int min_value, int max_value,
                                                                    std::size_t line) {
    std::string range_part = item;
    int step = 1;
    bool has_step = false;

    if (const auto slash = item.find('/'); slash != std::string::npos) {
        range_part = item.substr(0, slash);
        auto step_result = parse_int(item.substr(slash + 1), line);
        if (!step_result) {
            return std::unexpected(step_result.error());
        }
        if (*step_result <= 0) {
            return std::unexpected(ParseError{"step in '" + item + "' must be positive", line});
        }
        step = *step_result;
        has_step = true;
    }

    int range_start = min_value;
    int range_end = max_value;
    if (range_part != "*") {
        if (const auto dash = range_part.find('-'); dash != std::string::npos) {
            auto start_result = parse_int(range_part.substr(0, dash), line);
            auto end_result = parse_int(range_part.substr(dash + 1), line);
            if (!start_result) return std::unexpected(start_result.error());
            if (!end_result) return std::unexpected(end_result.error());
            range_start = *start_result;
            range_end = *end_result;
        } else {
            auto value_result = parse_int(range_part, line);
            if (!value_result) return std::unexpected(value_result.error());
            range_start = *value_result;
            range_end = has_step ? max_value : range_start;
        }
    }

    if (range_start < min_value || range_end > max_value || range_start > range_end) {
        return std::unexpected(ParseError{"'" + item + "' is out of range, expected values between " +
                                               std::to_string(min_value) + " and " + std::to_string(max_value),
                                           line});
    }

    // A step past the end of the range selects only the first value, capping
    // it keeps a huge step from overflowing.
    step = std::min(step, range_end - range_start + 1);

    std::vector<int> values;
    for (int v = range_start; v <= range_end; v += step) {
        values.push_back(v);
    }
    return values;
}

// Parses one full cron field, minute, hour, and so on, into a CronField.
// A bare "*" stays a wildcard, anything else expands to the concrete set
// of matching values.
std::expected<jobs::CronField, ParseError> parse_cron_field(const std::string& field, int min_value,
                                                              int max_value, std::size_t line) {
    if (field == "*") {
        return jobs::CronField{std::nullopt};
    }

    std::set<int> values;
    for (const auto& item : split(field, ',')) {
        auto item_values = parse_cron_field_item(item, min_value, max_value, line);
        if (!item_values) {
            return std::unexpected(item_values.error());
        }
        values.insert(item_values->begin(), item_values->end());
    }

    if (values.empty()) {
        return std::unexpected(ParseError{"cron field '" + field + "' has no values", line});
    }
    return jobs::CronField{std::move(values)};
}

// Parses a full five field cron expression, "minute hour day-of-month
// month day-of-week", into a CronSchedule.
std::expected<jobs::Schedule, ParseError> parse_cron_schedule(const std::string& text, std::size_t line) {
    std::vector<std::string> fields;
    std::istringstream stream{text};
    std::string field;
    while (stream >> field) {
        fields.push_back(field);
    }

    if (fields.size() != 5) {
        return std::unexpected(ParseError{
            "cron expression needs 5 fields (minute hour day-of-month month day-of-week), got " +
                std::to_string(fields.size()),
            line});
    }

    auto minutes = parse_cron_field(fields[0], 0, 59, line);
    if (!minutes) return std::unexpected(minutes.error());
    auto hours = parse_cron_field(fields[1], 0, 23, line);
    if (!hours) return std::unexpected(hours.error());
    auto days_of_month = parse_cron_field(fields[2], 1, 31, line);
    if (!days_of_month) return std::unexpected(days_of_month.error());
    auto months = parse_cron_field(fields[3], 1, 12, line);
    if (!months) return std::unexpected(months.error());
    auto days_of_week = parse_cron_field(fields[4], 0, 6, line);
    if (!days_of_week) return std::unexpected(days_of_week.error());

    return jobs::Schedule{jobs::CronSchedule{
        .minutes = std::move(*minutes),
        .hours = std::move(*hours),
        .days_of_month = std::move(*days_of_month),
        .months = std::move(*months),
        .days_of_week = std::move(*days_of_week),
    }};
}

// Parses a fixed width "YYYY-MM-DD HH:MM" string into a time point, using
// the system's local time zone. Checks the fields itself, since std::mktime
// would silently turn something like month 13 into a different date.
std::expected<jobs::TimePoint, ParseError> parse_once_datetime(const std::string& text, std::size_t line) {
    if (text.size() != 16 || text[4] != '-' || text[7] != '-' || text[10] != ' ' || text[13] != ':') {
        return std::unexpected(ParseError{"'" + text + "' doesn't look like 'YYYY-MM-DD HH:MM'", line});
    }

    const std::string_view view{text};
    auto year = parse_int(view.substr(0, 4), line);
    auto month = parse_int(view.substr(5, 2), line);
    auto day = parse_int(view.substr(8, 2), line);
    auto hour = parse_int(view.substr(11, 2), line);
    auto minute = parse_int(view.substr(14, 2), line);
    if (!year || !month || !day || !hour || !minute) {
        return std::unexpected(ParseError{"'" + text + "' doesn't look like 'YYYY-MM-DD HH:MM'", line});
    }

    const std::chrono::year_month_day date{std::chrono::year{*year},
                                           std::chrono::month(static_cast<unsigned>(*month)),
                                           std::chrono::day(static_cast<unsigned>(*day))};
    if (*year < 0 || *month < 1 || *day < 1 || !date.ok() || *hour < 0 || *hour > 23 || *minute < 0 ||
        *minute > 59) {
        return std::unexpected(ParseError{"'" + text + "' is not a valid date and time", line});
    }

    std::tm tm{};
    tm.tm_year = *year - 1900;
    tm.tm_mon = *month - 1;
    tm.tm_mday = *day;
    tm.tm_hour = *hour;
    tm.tm_min = *minute;
    tm.tm_isdst = -1;  // let the C library figure out daylight saving

    const std::time_t as_time_t = std::mktime(&tm);
    if (as_time_t == -1) {
        return std::unexpected(ParseError{"'" + text + "' is not a valid date and time", line});
    }
    return std::chrono::system_clock::from_time_t(as_time_t);
}

// Splits a run command's text on whitespace into a command and its
// arguments. Doesn't understand quoting, an argument containing a space
// can't be expressed yet, a known limitation for v1.
std::expected<jobs::Action, ParseError> parse_run_action(const std::string& text, std::size_t line) {
    std::istringstream stream{text};
    std::string command;
    if (!(stream >> command)) {
        return std::unexpected(ParseError{"'run' action needs a non-empty command", line});
    }

    jobs::RunCommandAction action{.command = command};
    std::string arg;
    while (stream >> arg) {
        action.args.push_back(arg);
    }
    return jobs::Action{std::move(action)};
}

// The kinds of tokens the lexer can produce.
enum class TokenType { Identifier, String, LBrace, RBrace, Colon, EndOfFile };

// One lexical token: what kind it is, its text, and the line it came from,
// so a parse error can point back at the right spot in the file.
struct Token {
    TokenType type;
    std::string text;
    std::size_t line;
};

// True for a character allowed to start a bare identifier like job, cron,
// or run.
bool is_identifier_start(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}

// True for a character allowed anywhere else in an identifier, letters,
// digits, underscore, or hyphen, so names like open-url work too.
bool is_identifier_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-';
}

// Turns raw jobs.ctv text into a flat token stream. Understands bare
// identifiers (job, schedule, cron, open-url, ...), double quoted string
// literals, braces, colons, and '#' line comments.
class Lexer {
public:
    explicit Lexer(std::string_view source) : source_(source) {}

    std::expected<std::vector<Token>, ParseError> tokenize() {
        std::vector<Token> tokens;
        while (true) {
            skip_whitespace_and_comments();
            if (at_end()) {
                tokens.push_back({TokenType::EndOfFile, "", line_});
                break;
            }

            const char c = peek();
            if (c == '{') {
                tokens.push_back({TokenType::LBrace, "{", line_});
                advance();
            } else if (c == '}') {
                tokens.push_back({TokenType::RBrace, "}", line_});
                advance();
            } else if (c == ':') {
                tokens.push_back({TokenType::Colon, ":", line_});
                advance();
            } else if (c == '"') {
                auto string_token = read_string();
                if (!string_token) return std::unexpected(string_token.error());
                tokens.push_back(std::move(*string_token));
            } else if (is_identifier_start(c)) {
                tokens.push_back(read_identifier());
            } else {
                return std::unexpected(
                    ParseError{"unexpected character '" + std::string(1, c) + "'", line_});
            }
        }
        return tokens;
    }

private:
    // The character the cursor is currently on.
    char peek() const { return source_[pos_]; }
    // True once the cursor has consumed the whole source.
    bool at_end() const { return pos_ >= source_.size(); }
    // Moves the cursor forward one character.
    void advance() { ++pos_; }

    void skip_whitespace_and_comments() {
        while (!at_end()) {
            const char c = peek();
            if (c == '\n') {
                ++line_;
                advance();
            } else if (std::isspace(static_cast<unsigned char>(c))) {
                advance();
            } else if (c == '#') {
                while (!at_end() && peek() != '\n') advance();
            } else {
                break;
            }
        }
    }

    std::expected<Token, ParseError> read_string() {
        const std::size_t start_line = line_;
        advance();  // consume opening quote
        std::string value;
        while (!at_end() && peek() != '"') {
            if (peek() == '\n') {
                return std::unexpected(
                    ParseError{"string literal is not closed before end of line", start_line});
            }
            value += peek();
            advance();
        }
        if (at_end()) {
            return std::unexpected(ParseError{"unterminated string literal", start_line});
        }
        advance();  // consume closing quote
        return Token{TokenType::String, std::move(value), start_line};
    }

    Token read_identifier() {
        const std::size_t start_line = line_;
        std::string value;
        while (!at_end() && is_identifier_char(peek())) {
            value += peek();
            advance();
        }
        return Token{TokenType::Identifier, std::move(value), start_line};
    }

    std::string_view source_;
    std::size_t pos_ = 0;
    std::size_t line_ = 1;
};

// Recursive descent parser over the token stream produced by Lexer,
// building the list of Job values the grammar describes.
class Parser {
public:
    explicit Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

    std::expected<std::vector<jobs::Job>, ParseError> parse_document() {
        std::vector<jobs::Job> result;
        while (!check(TokenType::EndOfFile)) {
            auto job = parse_job();
            if (!job) return std::unexpected(job.error());
            result.push_back(std::move(*job));
        }
        return result;
    }

private:
    // Parses one "job "name" { schedule: ... action: ... }" block.
    std::expected<jobs::Job, ParseError> parse_job() {
        if (auto kw = expect_identifier("job"); !kw) return std::unexpected(kw.error());

        auto name_token = expect(TokenType::String, "a job name string");
        if (!name_token) return std::unexpected(name_token.error());

        if (auto brace = expect(TokenType::LBrace, "'{'"); !brace) return std::unexpected(brace.error());

        std::optional<jobs::Schedule> schedule;
        std::optional<jobs::Action> action;

        while (!check(TokenType::RBrace)) {
            if (check(TokenType::EndOfFile)) {
                return std::unexpected(ParseError{"unterminated job block, missing '}'", current().line});
            }

            const Token keyword = current();
            if (keyword.type != TokenType::Identifier) {
                return std::unexpected(ParseError{"expected 'schedule' or 'action'", keyword.line});
            }

            if (keyword.text == "schedule") {
                if (schedule.has_value()) {
                    return std::unexpected(ParseError{"duplicate 'schedule' entry", keyword.line});
                }
                advance();
                if (auto colon = expect(TokenType::Colon, "':'"); !colon) return std::unexpected(colon.error());
                auto value = parse_schedule_value();
                if (!value) return std::unexpected(value.error());
                schedule = std::move(*value);
            } else if (keyword.text == "action") {
                if (action.has_value()) {
                    return std::unexpected(ParseError{"duplicate 'action' entry", keyword.line});
                }
                advance();
                if (auto colon = expect(TokenType::Colon, "':'"); !colon) return std::unexpected(colon.error());
                auto value = parse_action_value();
                if (!value) return std::unexpected(value.error());
                action = std::move(*value);
            } else {
                return std::unexpected(ParseError{
                    "unknown field '" + keyword.text + "', expected 'schedule' or 'action'", keyword.line});
            }
        }
        advance();  // consume '}'

        if (!schedule.has_value()) {
            return std::unexpected(
                ParseError{"job '" + name_token->text + "' is missing a 'schedule' entry", name_token->line});
        }
        if (!action.has_value()) {
            return std::unexpected(
                ParseError{"job '" + name_token->text + "' is missing an 'action' entry", name_token->line});
        }

        return jobs::Job{.name = name_token->text, .schedule = std::move(*schedule), .action = std::move(*action)};
    }

    // Parses the value after "schedule:", either "cron "<expr>"" or
    // "once "<datetime>"".
    std::expected<jobs::Schedule, ParseError> parse_schedule_value() {
        const Token kind = current();
        if (kind.type != TokenType::Identifier) {
            return std::unexpected(ParseError{"expected 'cron' or 'once'", kind.line});
        }

        if (kind.text == "cron") {
            advance();
            auto text = expect(TokenType::String, "a cron expression string");
            if (!text) return std::unexpected(text.error());
            return parse_cron_schedule(text->text, text->line);
        }
        if (kind.text == "once") {
            advance();
            auto text = expect(TokenType::String, "a date and time string");
            if (!text) return std::unexpected(text.error());
            auto fire_at = parse_once_datetime(text->text, text->line);
            if (!fire_at) return std::unexpected(fire_at.error());
            return jobs::Schedule{jobs::OnceSchedule{.fire_at = *fire_at}};
        }

        return std::unexpected(
            ParseError{"unknown schedule kind '" + kind.text + "', expected 'cron' or 'once'", kind.line});
    }

    // Parses the value after "action:", one of "run "<command>"",
    // "open-url "<url>"", or "notify "<message>"".
    std::expected<jobs::Action, ParseError> parse_action_value() {
        const Token kind = current();
        if (kind.type != TokenType::Identifier) {
            return std::unexpected(ParseError{"expected 'run', 'open-url', or 'notify'", kind.line});
        }

        if (kind.text == "run") {
            advance();
            auto text = expect(TokenType::String, "a command string");
            if (!text) return std::unexpected(text.error());
            return parse_run_action(text->text, text->line);
        }
        if (kind.text == "open-url") {
            advance();
            auto text = expect(TokenType::String, "a URL string");
            if (!text) return std::unexpected(text.error());
            return jobs::Action{jobs::OpenUrlAction{.url = text->text}};
        }
        if (kind.text == "notify") {
            advance();
            auto text = expect(TokenType::String, "a notification message string");
            if (!text) return std::unexpected(text.error());
            return jobs::Action{jobs::NotifyAction{.message = text->text}};
        }

        return std::unexpected(ParseError{
            "unknown action kind '" + kind.text + "', expected 'run', 'open-url', or 'notify'", kind.line});
    }

    // The token the cursor is currently on.
    const Token& current() const { return tokens_[pos_]; }
    // True if the current token is of the given type.
    bool check(TokenType type) const { return current().type == type; }
    // Moves the cursor forward one token, staying put once we hit EndOfFile.
    void advance() {
        if (pos_ + 1 < tokens_.size()) ++pos_;
    }

    // Consumes the current token if it's the given type, otherwise fails
    // with an error naming what was expected.
    std::expected<Token, ParseError> expect(TokenType type, std::string_view what) {
        if (!check(type)) {
            return std::unexpected(ParseError{"expected " + std::string(what), current().line});
        }
        Token token = current();
        advance();
        return token;
    }

    // Consumes the current token if it's an identifier with exactly this
    // text, otherwise fails with an error naming what was expected.
    std::expected<Token, ParseError> expect_identifier(std::string_view value) {
        if (current().type != TokenType::Identifier || current().text != value) {
            return std::unexpected(ParseError{"expected '" + std::string(value) + "'", current().line});
        }
        Token token = current();
        advance();
        return token;
    }

    std::vector<Token> tokens_;
    std::size_t pos_ = 0;
};

}  // namespace

std::expected<std::vector<jobs::Job>, ParseError> parse(std::string_view source) {
    Lexer lexer{source};
    auto tokens = lexer.tokenize();
    if (!tokens) {
        return std::unexpected(tokens.error());
    }

    Parser parser{std::move(*tokens)};
    return parser.parse_document();
}

std::expected<std::vector<jobs::Job>, ParseError> load_file(const std::filesystem::path& path) {
    std::ifstream file{path, std::ios::binary};
    if (!file) {
        return std::unexpected(ParseError{"couldn't open '" + path.string() + "'", 0});
    }

    std::ostringstream contents;
    contents << file.rdbuf();
    return parse(contents.str());
}

}  // namespace crontavious::config
