#pragma once

#include <string>

#include "action.hpp"
#include "schedule.hpp"

namespace crontavious::jobs {

// A single entry from jobs.ctv: a name for logging and status output, when
// it should run, and what it should do when it does.
struct Job {
    std::string name;
    Schedule schedule;
    Action action;
};

}  // namespace crontavious::jobs
