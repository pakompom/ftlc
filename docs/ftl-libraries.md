# FTL libraries

Triac includes the experimental C++ libraries introduced in FTLC 0.6.0.
Include the header in a C++23 source file. They need no separate installation
or linker flags. Their interfaces may change.

| Header | Namespace | Features |
|---|---|---|
| `<ftl/json.h>` | `ftl::json` | Read and write JSON values and C++ structs |
| `<ftl/compress.h>` | `ftl::compress` | Compress and decompress gzip and Zstandard streams |
| `<ftl/crypto.h>` | `ftl::crypto` | SHA-2, HMAC, HKDF, authenticated encryption, key exchange, signature verification and random bytes |
| `<ftl/tls.h>` | `ftl::tls` | TLS 1.3 and certificate handling, independent of the transport |
| `<ftl/web.h>` | `ftl::web` | HTTP/1.1 client and server with HTTPS |
| `<ftl/jit.h>` | `ftl::jit` | Compile and call C++ functions at run time on x86-64 and arm64 Linux |

```cpp
#include <ftl/json.h>
#include <ftl/compress.h>
#include <print>

struct item { long id; std::string name; };

int main() {
    auto value = ftl::json::read<item>(R"({"id":7,"name":"Ada"})");
    if (!value) {
        std::println("{}", value.error());
        return 1;
    }
    auto packed = ftl::compress::zstd(ftl::json::write(*value));
    std::println("{} bytes", packed.size());
}
```

The JSON reader rejects duplicate keys, invalid UTF-8, comments and trailing
commas. Decompression limits the output size to 256 MB by default.

The HTTP server allows `request_timeout` for the request headers. Clients
that send a body or read a response at less than 250 bytes per second
can time out. The server counts client buffers and unshared queued responses
toward `max_memory`. Over that limit, it closes the connection being checked
if the connection holds more than 32 KiB.

The JIT runs `triac` from `PATH` unless you set `ftl::jit::options::compiler`.
Only compile trusted code. Loaded functions run inside the calling process.
See the [upstream library notes](https://github.com/rysana-os/ftlc/blob/0.6.2/docs/ftl-libraries.md)
for platform limits and cautions about the experimental cryptography and TLS APIs.
