#pragma once

#include <string>
#include <variant>
#include <vector>

namespace crontavious::jobs {

struct RunCommandAction {
    std::string command;
    std::vector<std::string> args;
};

struct OpenUrlAction {
    std::string url;
};

struct NotifyAction {
    std::string message;
};

using Action = std::variant<RunCommandAction, OpenUrlAction, NotifyAction>;

}  // namespace crontavious::jobs
