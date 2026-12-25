#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "crontavious/jobs/job.hpp"

namespace crontavious::config {

struct ParseError {
    std::string message;
    std::size_t line;
};

[[nodiscard]] std::expected<std::vector<jobs::Job>, ParseError> parse(std::string_view source);

// Reads a jobs file from disk and parses it. Line 0 in the returned error
// means the failure happened before parsing started, such as the file not
// opening at all.
[[nodiscard]] std::expected<std::vector<jobs::Job>, ParseError> load_file(
    const std::filesystem::path& path);

}  // namespace crontavious::config
