# Contributing

- Keep private project names, local paths and machine-specific details out of
  tracked files and commit messages.
- Explain the behavior and its cause in the commit. For compiler changes, add
  a regression that checks the program's result.

## FPC references

These rules apply only when the user asks you to develop this project's
Pascal frontend, including research for that work.

- You may read upstream FPC compiler, RTL, and package source to understand
  behavior, algorithms, and design choices. Use documentation, tests,
  diagnostics, headers, and interface declarations as references too.
- Write the implementation in the project's own style. You may implement the
  same algorithms and reproduce compatible interfaces, layouts, and standard
  mappings. Do not copy, translate, or closely adapt protected upstream code,
  comments, or tables without permission compatible with this project's license.
- You may use, copy, and adapt implementation code we wrote in our FPC fork.
  In mixed files, this exception covers only our contributions. Check the
  fork's history and diff against upstream if the origin is unclear.
- Prior reading or matching behavior alone does not warrant a rewrite. If
  you find concrete evidence of copying, flag the specific passages before
  starting any licensing-related rewrite.
