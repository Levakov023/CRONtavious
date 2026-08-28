#pragma once

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "crontavious/jobs/job.hpp"

// Public surface for turning jobs.ctv text into Job objects.
namespace crontavious::config {

// Describes what went wrong while parsing a jobs file and the line it
// happened on, so a bad file points back at itself instead of just failing.
struct ParseError {
    std::string message;
    std::size_t line;
};

// Parses jobs.ctv syntax held in memory. Pure function, no file I/O, kept
// separate from load_file so the grammar and error messages are testable
// without touching disk.
[[nodiscard]] std::expected<std::vector<jobs::Job>, ParseError> parse(std::string_view source);

// Reads a jobs file from disk and parses it. Line 0 in the returned error
// means the failure happened before parsing started, such as the file not
// opening at all.
[[nodiscard]] std::expected<std::vector<jobs::Job>, ParseError> load_file(
    const std::filesystem::path& path);

}  // namespace crontavious::config
