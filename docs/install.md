# Install and update

After [building from source](build.md), run these commands from the checkout
to use the new compiler in the current shell.

```sh
export PATH="$PWD/build:$PATH"
triac --version
```

For a persistent installation, link `build/triac` into a directory on your
PATH. To update Triac, pull the latest source and rebuild. The link will
pick up the new compiler.

The inherited `triac upgrade` command downloads upstream FTLC releases.
Installing one replaces the Triac binary.
