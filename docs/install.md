# Install and update

After [building from source](build.md), run these commands from the checkout
to use the new compiler in the current shell.

```sh
export PATH="$PWD/build:$PATH"
ftlc --version
```

The version should include `pakompom fork`. For a persistent installation,
link `build/ftlc` into a directory on your PATH. Rebuild after updating the
checkout and the link will pick up the new compiler.

**`ftlc upgrade` can replace this build with an upstream release.**
Both that command and the [upstream installer](https://rysana.com/ftlc)
fetch Rysana binaries. `ftlc upgrade --check` only checks their availability.
