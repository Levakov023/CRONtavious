# Roadmap

Windows only. Each step should end with something that works and is tested.

## 1. Build and CI (done)

- [x] Build with MSVC, run the tests in Debug and Release on every push
- [x] Cron and once schedules in local time, with daylight saving covered

## 2. Run one action

- [ ] Launch commands with `CreateProcessW`, each `HANDLE` owned by an RAII type
- [ ] Capture exit codes, return launch failures through `std::expected`
- [ ] Correct argument quoting and UTF-8 to UTF-16 conversion
- [ ] Support quoted arguments in `run`, so paths with spaces work
- [ ] Open URLs with `ShellExecuteExW`

## 3. Scheduler

- [ ] Min-heap of next fire times, one timing thread
- [ ] Sleep on a waitable timer, wake early for reload or stop
- [ ] Decide what happens to jobs missed while the PC was asleep
- [ ] Pass the clock in, so tests don't have to wait

## 4. Thread pool

- [ ] Hand written with `std::jthread`, `stop_token`, and a condition variable
- [ ] Job timeouts, using Job Objects to kill whole process trees
- [ ] Clean shutdown without losing running jobs

## 5. Command line (v1)

- [ ] `run --foreground`
- [ ] `status` and `reload`, over a named pipe
- [ ] Log every run with its start time, duration, and exit code
- [ ] Release workflow: a version tag builds a zip and publishes it on GitHub

## 6. Background

- [ ] `install` and `uninstall`, starting at logon through Task Scheduler
- [ ] Toast notifications

Not a Windows service: services run in an isolated session, so they can't
directly open a browser or show notifications on the desktop. A service with a
small helper in the user's session is a stretch goal.

## 7. Polish

- [ ] README demo and architecture diagram
- [ ] Fuzz the parser
- [ ] Benchmark the scheduler with 10,000 jobs

## Not before v1

GUI, plugin system, file watching.
