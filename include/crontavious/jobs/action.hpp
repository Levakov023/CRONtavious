#pragma once

#include <string>
#include <variant>
#include <vector>

// What a job can actually do when its schedule fires: run a command, open
// a URL, or fire a notification.
namespace crontavious::jobs {

// Runs an arbitrary command with arguments, via fork/exec on macOS or
// CreateProcess on Windows.
struct RunCommandAction {
    std::string command;
    std::vector<std::string> args;
};

// Opens a URL in the system default handler, `open` on macOS or
// ShellExecute/start on Windows. Used for things like joining a
// recurring meeting link.
struct OpenUrlAction {
    std::string url;
};

// Fires a desktop notification through the OS notification API. Doesn't
// spawn a process at all, unlike the other two actions.
struct NotifyAction {
    std::string message;
};

// The closed set of things a job can do when it fires. Deliberately not
// open for extension via a plugin system, add a new alternative here if a
// real fourth case shows up.
using Action = std::variant<RunCommandAction, OpenUrlAction, NotifyAction>;

}  // namespace crontavious::jobs
