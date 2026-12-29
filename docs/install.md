# Installing and upgrading upstream FTLC

For this fork, [build from source](build.md). The installer and `ftlc upgrade`
fetch upstream releases from `https://rysana.com/ftlc/releases/<version>/`.

The release has binaries for x86-64 (2013+) Linux and, experimental, arm64 Linux, macOS on Apple silicon and x86-64 Windows,
and FTLC as a [WebAssembly module](targets/wasm.md) (`ftlc-wasm64-wasi.wasm`, `ftlc-wasm32-wasi.wasm`: experimental; the
installer does not fetch them). The
x86-64 `ftlc` needs a CPU with AVX2 and BMI2: Intel Haswell (2013) or AMD Excavator, or newer; the arm64 Linux one
runs on every ARMv8.0 CPU (Cortex-A53 and newer, Raspberry Pi 3 and newer).

```sh
curl -fsSL https://ftlc.sh | bash   # install the newest release in ~/.ftlc/bin
irm https://ftlc.sh/install.ps1 | iex   # Windows (PowerShell): in %LOCALAPPDATA%\ftlc\bin
```

```sh
ftlc upgrade --check   # check for an update
ftlc upgrade           # install the newest release
ftlc upgrade 0.5.5     # select a version, adding --force to reinstall it
```

```sh
rm -rf ~/.ftlc ~/.cache/ftlc   # remove FTLC and its compile cache
```

`curl -fsSL https://ftlc.sh | FTLC_INSTALL=<dir> bash` installs in `<dir>/bin` instead. The cache is in `$FTLC_CACHE_DIR`
when that is set, else in `$XDG_CACHE_HOME/ftlc` when that is.
