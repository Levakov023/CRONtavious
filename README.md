# CRONtavious

A job scheduler for Windows, written in C++23. Like cron, but it can also open
URLs and show notifications.

Work in progress: schedules and the job file parser work, running jobs doesn't
yet.

## Job file

```
job "standup" {
  schedule: cron "0 9 * * 1-5"
  action: open-url "https://meet.google.com/abc-defg-hij"
}

job "backup" {
  schedule: once "2026-08-28 22:00"
  action: run ["C:\Program Files\Backup\backup.exe", "--full"]
}

job "stretch" {
  schedule: cron "*/30 9-17 * * 1-5"
  action: notify "Stand up and stretch"
}
```

`run` takes a list: the program, then its arguments. Backslashes need no
escaping.

Times are local. If daylight saving skips a time, the job runs late by the size
of the jump. If a time repeats, it runs once.

## Build

Needs Visual Studio 2022 and CMake 3.25 or newer.

```
cmake -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```
