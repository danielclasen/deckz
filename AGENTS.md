# Contributor notes (agents and humans)

## Documentation

Keep README.md focused on what works and how to get started. Update the
relevant guide in the same PR as a behavior change.

* docs/USAGE.md owns controls, protocols and troubleshooting.
* docs/HARDWARE.md owns verified combinations, wiring and power limits.
* docs/BUILDING.md owns setup, flashing and test procedures.
* docs/ARCHITECTURE.md owns task boundaries, USB assumptions and profiles.

## Working style

Use a worktree per change, for example
`git worktree add .claude/worktrees/<topic> -b <topic> origin/main`.
Keep changes focused. Read the affected code first and preserve unrelated
work. Prefer small patches and explicit ownership over new abstractions.
Use plain language and explain the reason for hardware workarounds.

## Invariants

* Keep board options in boards/ and network selection in the entry file.
* Keep USB callbacks short. Do network and JPEG work outside callbacks.
* Keep the descriptor adjustment specific to a tested VID and PID.
* Preserve exclusive Companion routing, including during reconnects.
* Never commit credentials, device IDs, build output or deployment logs.
  Use synthetic data and reserved example domains in fixtures and docs.
* Do not flash hardware without the operator's approval. Distinguish a
  successful compile from a physical test.

## Build and test

Run `tools/check native` for protocol changes. Add a failing case for
each parser or framing fix. Run `tools/check config` and
`tools/check compile` after component, YAML or dependency changes.
Follow docs/BUILDING.md for tool versions and hardware smoke tests.
Report what ran and what still needs a device.

## Commits and reviews

Use Conventional Commits with an imperative subject up to 72 characters,
for example `fix(usb): release held keys on detach`. Wrap the body at
72 columns and explain the durable reason for the change. Omit automation
trailers. Review the staged diff, author and committer before pushing.
Prefer squash merges with a clear final message.
