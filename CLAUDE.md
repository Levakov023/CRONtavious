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
- Platform specific code lives only under `src/platform/posix_mac` and
  `src/platform/windows`. Nothing outside `platform/` includes an OS header
  directly, everything else talks to `platform/iface`.
- Don't add a module, interface, or abstraction ahead of an actual second
  use case. Three similar lines beats a premature base class.

## Comments

Every function and method gets a short comment above it explaining what it
does. Keep it to what the function is for, not a restatement of the code
line by line. If a function needs a paragraph to explain, it's probably
doing too much.

No em dashes anywhere, in code comments or in any docs in this repo. Use a
comma, a period, or rewrite the sentence.

## Error handling

- `std::expected` for anything in the scheduler's hot path or platform
  layer, fork/exec failures, timer errors, parse results.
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
tested without touching any platform code. Platform implementations get
tested separately, and it's fine if those tests only run on their own OS.
