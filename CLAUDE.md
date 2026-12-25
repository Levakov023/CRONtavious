# Coding guidelines

This file is for whoever (or whatever) is writing code in this repo, human
or Claude. It's the ground rules so we don't relitigate style every session.

## Language

C++23. Use the standard library over hand rolled equivalents wherever it
covers the need (`std::chrono` calendar types for date math, `std::expected`
for fallible operations, `std::jthread` and `stop_token` for cancellable
threads). Hand rolling is reserved for the pieces that are the actual point
of this project, the scheduler, the thread pool, the parser, not for things
the standard library already does well.

## Naming

- Types (classes, structs, enums, variant aliases): `PascalCase`
- Functions and methods: `snake_case`
- Member variables: `snake_case_` with a trailing underscore
- Constants: `kPascalCase`
- Namespaces: lowercase, matching the directory (`crontavious::jobs`,
  `crontavious::platform`)
- File names: `snake_case.hpp` / `snake_case.cpp`, matching the type or
  concept they hold

Names should be readable on their own. No abbreviations that need the
reader to guess (`sched` for `schedule` is not saving anyone time).

## Structure

- `include/crontavious/` is public headers, one directory per module,
  mirroring `src/`.
- Each module under `src/` builds as its own static library target with its
  own `CMakeLists.txt`, so dependencies between modules stay explicit and
  visible in the build files, not just implied by includes.
- Windows is the only target. Win32 code lives only under `src/platform`,
  nothing outside it includes an OS header directly.

## Design

- YAGNI. Build what the current step needs. No module, interface, option, or
  abstraction ahead of an actual second use case. Three similar lines beats a
  premature base class.
- No hacks or shortcuts. Fix the cause, not the symptom. If a proper fix is
  out of scope, say so instead of leaving a workaround behind.
- One responsibility per function and type. Pass dependencies such as the
  clock or time zone in, so logic can be tested without the real thing.
- Delete dead code, don't comment it out.

## Performance

- Pick the right algorithm and data structure first, then keep the code
  simple.
- Measure before optimizing further, in a Release build, and put the numbers
  in the commit message.
- Never block or do per job work in the timing loop. Wait on events and
  timers, don't poll.
- Avoid needless copies and allocations: `std::string_view` and `std::span`
  for read only parameters, move when transferring ownership.

## Comments

Keep them to a minimum. Clear names and small functions come first. Comment
only what the code can't say: a non obvious reason, a constraint, or an edge
case in a public contract. Never restate the code.

No em dashes anywhere, in code comments or in any docs in this repo. Use a
comma, a period, or rewrite the sentence.

## Error handling

- `std::expected` for anything in the scheduler's hot path or platform
  layer, process launch failures, timer errors, parse results.
- Exceptions are fine at the edges: config file loading, CLI argument
  handling, startup.
- Don't swallow errors silently. If a job fails to launch, that gets logged
  with enough detail to know which job and why.

## Memory and ownership

RAII everywhere, no raw `new`/`delete`. Prefer `std::unique_ptr` for owned
resources and pass by reference or raw pointer when not transferring
ownership. Ownership of a `Job` and its `Action` should be traceable by
reading the types, not by reading the whole call chain.

## Concurrency

- The scheduler's timing loop and the worker thread pool are separate
  concerns, don't mix job execution logic into the loop that decides what's
  due.
- Use `std::jthread` and `stop_token` for anything that needs clean
  cancellation instead of a hand rolled atomic flag.
- Shared state between the timing thread and worker threads goes behind a
  mutex or a condition variable, explicitly, no relying on implicit
  ordering.

## Style

- 4 space indent, no tabs.
- Opening brace on the same line as the declaration.
- `#pragma once` for header guards.
- Includes ordered: standard library first, then this project's headers,
  each group alphabetized.

## Testing

Catch2, one test file per module under `tests/`, mirroring the `src/`
layout. Pure logic (parsing, schedule math, job data types) should be
tested without touching any platform code. Every bug fix comes with a test
that fails without it. CI must be green on Windows before merging.
