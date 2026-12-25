# CRONtavious

A small, cross platform job scheduler, built in C++23. Think cron, but it also
knows how to open a URL or fire a desktop notification, not just run shell
commands. Target platforms are macOS and Windows, and it's meant to run as a
proper background service on both, not just a script you leave in a terminal.

This is also a project I'm using to get hands on with systems programming
topics I want to be sharp on for interviews: process creation, scheduling,
thread pools, synchronization, and the annoying but real differences between
how macOS and Windows handle background processes. So don't be surprised if
some things are built by hand instead of pulled in from a library, that's the
point.

## Status

Early. Right now this repo is just a CMake stub. The layout below is the
plan, not a description of what exists yet. I'll update this as pieces land.

## How it's organized

The core idea is to keep anything platform specific behind an interface, so
the scheduler, the parser, and the job logic don't need to know or care
whether they're running on macOS or Windows.

```
crontavious/
  CMakeLists.txt
  include/crontavious/     public headers
  src/
    platform/
      iface/                interfaces: IProcessLauncher, IWaiter, ITimerSource, IServiceHost
      posix_mac/             macOS implementations (launchd, kqueue, fork/exec)
      windows/                Windows implementations (SCM, waitable timers, CreateProcess)
    config/                  parser for the job file format, turns text into Job structs
    scheduler/               thread pool, the timer heap, the wake up loop
    jobs/                    Job, Action (run a command, open a url, notify), Schedule (cron or one-shot)
    cli/                     entrypoint and subcommands
  tests/                     mirrors src/, using Catch2
```

`platform/iface` is the layer everything else builds on, so that's where
work starts. Once that's stable, `config` and `jobs` can be built and tested
without touching any OS specific code at all, and `scheduler` sits on top of
both.

## Job file format

Jobs live in a plain text file, `~/.crontavious/jobs.ctv` by default. No
YAML or TOML dependency, just a small format that's easy to hand parse:

```
job "morning-standup" {
  schedule: cron "0 9 * * 1-5"
  action: open-url "https://meet.google.com/abc-defg-hij"
}

job "nightly-backup" {
  schedule: once "2026-08-28 22:00"
  action: run "/usr/local/bin/backup.sh"
}

job "reminder" {
  schedule: cron "*/30 9-17 * * 1-5"
  action: notify "Stand up and stretch"
}
```

All times are in the system's local time zone. A cron time skipped by a
daylight saving change fires late by the size of the jump, and a repeated
time fires only the first time around. When both day of month and day of
week are set, a job runs on days that match either one, like standard cron.

For v1 the file is read at startup and on an explicit reload, there's no
file watching yet. That might come later once the core scheduler is solid.

## Command line

```
crontavious install          register with launchd (macOS) or the SCM (Windows)
crontavious uninstall
crontavious run --foreground run in the terminal, no service registration, useful while developing
crontavious status
crontavious reload           tell a running daemon to re-read jobs.ctv
```

## Building

Requires a C++23 compiler and CMake.

```bash
cmake -B build
cmake --build build
```

Tests use Catch2, pulled in through CMake's FetchContent so there's nothing
to install manually.

## Design notes, for anyone poking around the code

- Platform specific code stays inside `platform/`. Nothing else in the
  codebase should include an OS header directly.
- Comments explain why, not what. If a line needs a comment to say what it
  does, the code should probably be clearer instead.
- No abstractions ahead of need. The action types are a closed set on
  purpose, this isn't trying to be a plugin system.
- Error handling in the scheduler's hot path uses `std::expected` rather
  than exceptions. Exceptions are fine at the edges, like config parsing.
