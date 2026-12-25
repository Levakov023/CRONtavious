# CRONtavious

A small job scheduler for Windows, built in C++23. Think cron, but it also
knows how to open a URL or fire a desktop notification, not just run shell
commands. It's meant to run quietly in the background, not as a script you
leave in a terminal.

This is also a project I'm using to get hands on with systems programming
topics I want to be sharp on for interviews: process creation, scheduling,
thread pools, synchronization, and how Windows handles background processes. So don't be surprised if
some things are built by hand instead of pulled in from a library, that's the
point.

## Status

Early. `jobs` and `config` work and are tested, `platform`, `scheduler`, and
`cli` are still a plan. It can't run a job yet. See [ROADMAP.md](ROADMAP.md) for
what's next.

## How it's organized

The core idea is to keep Win32 calls in one place, so the scheduler, the
parser, and the job logic can be tested without them.

```
crontavious/
  CMakeLists.txt
  include/crontavious/     public headers
  src/
    platform/                Win32 code: launching processes, timers, notifications
    config/                  parser for the job file format, turns text into Job structs
    scheduler/               thread pool, the timer heap, the wake up loop
    jobs/                    Job, Action (run a command, open a url, notify), Schedule (cron or one-shot)
    cli/                     entrypoint and subcommands
  tests/                     mirrors src/, using Catch2
```

`config` and `jobs` don't touch any OS specific code. `scheduler` sits on top
of them and `platform`.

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
  action: run "C:\Tools\backup.exe"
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
crontavious install          start automatically at logon
crontavious uninstall
crontavious run --foreground run in the terminal, useful while developing
crontavious status
crontavious reload           tell a running daemon to re-read jobs.ctv
```

## Building

Requires Visual Studio 2022 or newer and CMake 3.25 or newer.

```bash
cmake -B build
cmake --build build --config Release
ctest --test-dir build -C Release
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
