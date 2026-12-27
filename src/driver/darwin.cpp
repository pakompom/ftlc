// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// A system library can be in dyld's cache alone. The SDK's text stub is
// the link input and carries the install name to write into the executable.
static void darwin_sdk(DarwinHeaders& h) {
    if (h.sdk.empty())
        if (const char* sdk = getenv("SDKROOT"); sdk && *sdk == '/') h.sdk = sdk;
    if (h.sdk.empty()) {
        const char* dev = getenv("DEVELOPER_DIR");
        String xcode = String(dev ? dev : "/Applications/Xcode.app/Contents/Developer")
                       + "/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk";
        const char* cli = "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk";
        if (!dev && access(cli, F_OK) == 0) h.sdk = cli;
        else if (access(xcode.c_str(), F_OK) == 0) h.sdk = std::move(xcode);
    }
    h.frameworks.push_back("/Library/Frameworks");
    h.frameworks.push_back(h.sdk + "/System/Library/Frameworks");
}

static bool darwin_library_path(StringView s) {
    if (s.ends_with(".dylib") || s.ends_with(".tbd")) return true;
    usize p = s.rfind(".framework/");
    if (p == StringView::npos) return false;
    usize start = s.rfind('/', p) + 1;
    return s.substr(start, p - start) == s.substr(s.rfind('/') + 1);
}

// dyld rejects duplicate LC_RPATH load commands.
static void add_rpath(Options& o, const String& path) {
    if (!contains(o.rpaths, path)) o.rpaths.push_back(path);
}

// Accept the same sequence of linker arguments whether grouped after -Wl,
// or passed one at a time by a build system using -Xlinker.
static void darwin_link_option(Options& o, String& pending, const String& arg) {
    if (!pending.empty()) {
        if (pending == "-framework") o.libs.push_back({o.inputs.size(), arg, LinkLibrary::Framework});
        else if (pending == "-rpath") add_rpath(o, arg);
        else if (pending == "-syslibroot") o.headers.sdk = arg;
        else if (pending == "-l") o.libs.push_back({o.inputs.size(), arg});
        else (pending == "-F" ? o.headers.frameworks : o.lib_dirs).push_back(arg);
        pending.clear();
    } else if (arg == "-framework" || arg == "-rpath" || arg == "-syslibroot"
               || arg == "-l" || arg == "-L" || arg == "-F") pending = arg;
    else if (arg.starts_with("-l")) o.libs.push_back({o.inputs.size(), arg.substr(2)});
    else if (arg.starts_with("-L")) o.lib_dirs.push_back(arg.substr(2));
    else if (arg.starts_with("-F")) o.headers.frameworks.push_back(arg.substr(2));
    else if (darwin_library_path(arg)) o.libs.push_back({o.inputs.size(), arg, LinkLibrary::File});
    else if (arg.starts_with("--export=") || arg.starts_with("--stack-size="))
        option_error("'%s': unsupported linker option for macOS", arg.c_str());
}

bool runtime_library(StringView name);
static void darwin_libraries(Options& opt) {
    if (opt.libs.empty()) return;
    Vec<LinkLibrary> archives;
    auto resolve = [&](const LinkLibrary& lib) -> String {
        const String& name = lib.name;
        if (lib.kind == LinkLibrary::File) {
            if (file_exists(name)) return name;
            if (name.starts_with("/usr/lib/") || name.starts_with("/System/Library/")) {
                String stub = opt.headers.sdk + (name.ends_with(".dylib") ? drop_ext(name) : name) + ".tbd";
                if (file_exists(stub)) return stub;
            }
            Ftl::fatal("cannot open library '{}'", name);
        }
        if (lib.kind == LinkLibrary::Framework) {
            for (const String& d : opt.headers.frameworks) {
                String path = d + "/" + name + ".framework/" + name;
                if (file_exists(path + ".tbd")) return path + ".tbd";
                if (file_exists(path)) return path;
            }
            Ftl::fatal("cannot find framework '{}'", name);
        }
        if (runtime_library(name)) return {};
        auto search = [&](const String& d) -> String {
            if (name.starts_with(':')) {
                String path = d + "/" + name.substr(1);
                return file_exists(path) ? path : String();
            }
            String base = d + "/lib" + name;
            for (const char* suffix : {".tbd", ".dylib", ".a"})
                if (String path = base + suffix; file_exists(path)) return path;
            return {};
        };
        for (const String& d : opt.lib_dirs)
            if (String path = search(d); !path.empty()) return path;
        if (String path = search(opt.headers.sdk + "/usr/lib"); !path.empty()) return path;
        Ftl::fatal("cannot find -l{}", name);
    };
    struct stat output{};
    bool existing = stat(opt.output.c_str(), &output) == 0;
    for (auto& lib : opt.libs) {
        String path = resolve(lib);
        if (path.empty() || path.ends_with(".a")) archives.push_back(std::move(lib));
        else if (!contains(opt.dylibs, path)) {
            if (struct stat input{}; existing && !stat(path.c_str(), &input)
                && input.st_dev == output.st_dev && input.st_ino == output.st_ino)
                Ftl::fatal("input library '{}' is the same as output file", path);
            if (Ftl::Track::on())
                Ftl::Track::add(Ftl::Track::Read, path, "@" + Ftl::Track::stat_sig(path.c_str(), false));
            opt.dylibs.push_back(std::move(path));
        }
    }
    opt.libs = std::move(archives);
}
