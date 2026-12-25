#pragma once

#include <string>

#include "action.hpp"
#include "schedule.hpp"

namespace crontavious::jobs {

struct Job {
    std::string name;
    Schedule schedule;
    Action action;
};

}  // namespace crontavious::jobs
