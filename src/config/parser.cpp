#include "crontavious/config/parser.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>
#include <utility>

namespace crontavious::config {

namespace {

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

    return jobs::to_time_point(std::chrono::local_days{date} + std::chrono::hours{*hour} +
                               std::chrono::minutes{*minute});
}

enum class TokenType { Identifier, String, LBrace, RBrace, LBracket, RBracket, Colon, Comma, EndOfFile };

struct Token {
    TokenType type;
    std::string text;
    std::size_t line;
};

bool is_identifier_start(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
}

bool is_identifier_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-';
}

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
            } else if (c == '[') {
                tokens.push_back({TokenType::LBracket, "[", line_});
                advance();
            } else if (c == ']') {
                tokens.push_back({TokenType::RBracket, "]", line_});
                advance();
            } else if (c == ':') {
                tokens.push_back({TokenType::Colon, ":", line_});
                advance();
            } else if (c == ',') {
                tokens.push_back({TokenType::Comma, ",", line_});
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
    char peek() const { return source_[pos_]; }
    bool at_end() const { return pos_ >= source_.size(); }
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

    std::expected<jobs::Action, ParseError> parse_action_value() {
        const Token kind = current();
        if (kind.type != TokenType::Identifier) {
            return std::unexpected(ParseError{"expected 'run', 'open-url', or 'notify'", kind.line});
        }

        if (kind.text == "run") {
            advance();
            return parse_run_action();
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

    std::expected<jobs::Action, ParseError> parse_run_action() {
        if (auto bracket = expect(TokenType::LBracket, "'[' to start the command list"); !bracket) {
            return std::unexpected(bracket.error());
        }

        auto command = expect(TokenType::String, "a command string");
        if (!command) return std::unexpected(command.error());
        if (command->text.empty()) {
            return std::unexpected(ParseError{"'run' action needs a non-empty command", command->line});
        }

        std::vector<std::string> args;
        while (check(TokenType::Comma)) {
            advance();
            auto arg = expect(TokenType::String, "an argument string");
            if (!arg) return std::unexpected(arg.error());
            args.push_back(std::move(arg->text));
        }

        if (auto bracket = expect(TokenType::RBracket, "',' or ']' in the command list"); !bracket) {
            return std::unexpected(bracket.error());
        }
        return jobs::RunCommandAction{.command = std::move(command->text), .args = std::move(args)};
    }

    const Token& current() const { return tokens_[pos_]; }
    bool check(TokenType type) const { return current().type == type; }
    // Moves the cursor forward one token, staying put once we hit EndOfFile.
    void advance() {
        if (pos_ + 1 < tokens_.size()) ++pos_;
    }

    std::expected<Token, ParseError> expect(TokenType type, std::string_view what) {
        if (!check(type)) {
            return std::unexpected(ParseError{"expected " + std::string(what), current().line});
        }
        Token token = current();
        advance();
        return token;
    }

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
