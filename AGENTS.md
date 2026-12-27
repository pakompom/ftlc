# Contributing

- Keep private project names, local paths and machine-specific details out of
  tracked files and commit messages. Use repository-relative paths and small,
  self-contained examples. Check the staged diff before committing.
- Explain the behavior and its cause in the commit. For compiler changes, add
  a regression that checks the program's result. For incremental builds, also
  check which inputs rebuild after an edit.
- On Apple silicon, run `python3 -B tests/separate.py build/ftlc` with a
  compiler built from this checkout. See `docs/build.md` for the build steps.
