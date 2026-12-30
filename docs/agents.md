# Triac for coding agents

## Build and diagnose

- Check `triac --version` for the [target](targets.md) and compiler build.
  Use the project's existing flags. An unknown `-f` option is an error.
- For repeated edits, keep the same output path with
  [`--separate --time=json`](command-line.md#incremental-builds).
  Compare `compiled` with `inputs` to see how much rebuilt.
- Read [JSON diagnostics and exit codes](diagnostics.md#json) from the
  compiler. Preview suggested edits with `--fix-dry-run` before using `--fix`.
- Check [library compatibility](command-line.md#libraries) before adding
  prebuilt dependencies. For generated source, check the
  [differences from GCC and Clang](differences.md). A [plugin](plugins.md)
  can turn a schema or data file into type-checked C++ at build time.

## Report a problem

For an optimization-dependent result, `triac --diff-opt prog.c` compares
runs at `-O0` and `-O3`. Include the smallest reproducer, command,
`triac --version`, expected result and observed result. Reproduce with
unmodified FTLC before filing upstream.
