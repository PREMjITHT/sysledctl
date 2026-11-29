# Contributing to sysledctl

Thank you for contributing to `sysledctl` (`libsysled` + `sysledctl` CLI).

## Guidelines

- Keep `libsysled` hardware- and board-agnostic (no board IDs, hardcoded LED names, or project-specific device-tree assumptions).
- Keep CLI argument parsing and presentation inside `tools/sysledctl/` and reusable LED control logic inside `libsysled` (`include/sysled/` and `src/`).
- Target C11 (`-std=c11`) and ensure builds pass cleanly with `-Wall -Wextra -Werror -Wpedantic`.
- Run `make clean all` before opening a pull request.

## Branch & Commit Hygiene

- Keep changes focused on a single feature or refactor per branch/PR.
- Write concise, descriptive commit messages explaining *what* changed and *why*.
