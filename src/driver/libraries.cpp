// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#if defined(FTL_OS_MACOS)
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

static bool shared_library_path(StringView s) {
    if (s.ends_with(".dylib") || s.ends_with(".tbd")) return true;
    usize p = s.rfind(".framework/");
    if (p == StringView::npos) return false;
    usize start = s.rfind('/', p) + 1;
    return s.substr(start, p - start) == s.substr(s.rfind('/') + 1);
}
#else
static bool shared_library_path(StringView s) { return elf_library_path(s); }
#endif

// dyld rejects duplicate LC_RPATH load commands.
static void add_rpath(Options& o, const String& path) {
    if (!contains(o.rpaths, path)) o.rpaths.push_back(path);
}

#if defined(FTL_OS_MACOS)
static bool dylib_option(StringView flag) {
    return flag == "-install_name" || flag == "-current_version" || flag == "-compatibility_version";
}

static void set_dylib_option(Options& o, StringView flag, const String& arg) {
    if (arg.empty()) option_error("empty argument to '%s'", String(flag).c_str());
    if (flag == "-install_name") {
        o.install_name = arg;
        return;
    }
    // Mach-O packs major.minor.patch in 16:8:8 bits.
    u32 version = 0;
    usize at = 0;
    for (int shift = 16;; shift -= 8) {
        u32 part = 0;
        usize start = at;
        while (at < arg.size() && arg[at] >= '0' && arg[at] <= '9') {
            part = 10 * part + (arg[at++] - '0');
            if (part > (shift == 16 ? 65535u : 255u)) option_error("invalid dylib version '%s'", arg.c_str());
        }
        version |= part << shift;
        if (at > start && at == arg.size()) break;
        if (!shift || at == start || arg[at++] != '.') option_error("invalid dylib version '%s'", arg.c_str());
    }
    (flag == "-current_version" ? o.current_version : o.compatibility_version) = version;
}
#endif

// Accept the same sequence of linker arguments whether grouped after -Wl,
// or passed one at a time by a build system using -Xlinker.
static void native_link_option(Options& o, String& pending, const String& arg) {
    if (!pending.empty()) {
        if (pending == "-rpath" || pending == "--rpath") add_rpath(o, arg);
        else if (pending == "-l") o.libs.push_back({o.inputs.size(), arg});
        else if (pending == "-L") o.lib_dirs.push_back(arg);
#if defined(FTL_OS_MACOS)
        else if (dylib_option(pending)) set_dylib_option(o, pending, arg);
        else if (pending == "-framework") o.libs.push_back({o.inputs.size(), arg, LinkLibrary::Framework});
        else if (pending == "-syslibroot") o.headers.sdk = arg;
        else if (pending == "-F") o.headers.frameworks.push_back(arg);
#else
        else if (pending == "-dynamic-linker" || pending == "--dynamic-linker") o.interpreter = arg;
#endif
        pending.clear();
    } else if (arg == "-rpath" || arg == "--rpath" || arg == "-l" || arg == "-L" || arg == "-z") pending = arg;
    else if (arg.starts_with("-rpath=") || arg.starts_with("--rpath=")) add_rpath(o, arg.substr(arg.find('=') + 1));
    else if (arg.starts_with("-l")) o.libs.push_back({o.inputs.size(), arg.substr(2)});
    else if (arg.starts_with("-L")) o.lib_dirs.push_back(arg.substr(2));
#if defined(FTL_OS_LINUX)
    // Consume this before matching file operands: the loader is itself a .so.
    else if (arg == "-dynamic-linker" || arg == "--dynamic-linker") pending = arg;
    else if (arg.starts_with("-dynamic-linker=") || arg.starts_with("--dynamic-linker="))
        o.interpreter = arg.substr(arg.find('=') + 1);
#endif
#if defined(FTL_OS_MACOS)
    else if (arg == "-dylib" || arg == "-shared") o.dylib = true;
    else if (dylib_option(arg)) pending = arg;
#endif
    else if (shared_library_path(arg)) o.libs.push_back({o.inputs.size(), arg, LinkLibrary::File});
    else if (arg == "-shared" || arg == "--shared" || arg == "-Bshareable")
        option_error("'%s': Triac does not produce shared libraries", arg.c_str());
    else if (arg.starts_with("--export=") || arg.starts_with("--stack-size="))
        option_error("'%s': unsupported linker option for this target", arg.c_str());
#if defined(FTL_OS_MACOS)
    else if (arg == "-framework" || arg == "-syslibroot" || arg == "-F") pending = arg;
    else if (arg.starts_with("-F")) o.headers.frameworks.push_back(arg.substr(2));
#else
    else if (arg == "-static" || arg == "-static-pie") o.static_link = true, o.link.pie |= arg == "-static-pie";
    else if (arg == "-pie" || arg == "--pie" || arg == "-pic-executable"
             || arg == "--pic-executable") o.link.pie = true;
    else if (arg == "-no-pie" || arg == "--no-pie") o.link.pie = false;
#endif
}

bool runtime_library(StringView name);
static void native_libraries(Options& opt) {
    if (opt.libs.empty()) return;
    Vec<LinkLibrary> archives;
    auto resolve = [&](const LinkLibrary& lib) -> String {
        const String& name = lib.name;
        if (lib.kind == LinkLibrary::File) {
            if (file_exists(name)) return name;
#if defined(FTL_OS_MACOS)
            if (name.starts_with("/usr/lib/") || name.starts_with("/System/Library/")) {
                String stub = opt.headers.sdk + (name.ends_with(".dylib") ? drop_ext(name) : name) + ".tbd";
                if (file_exists(stub)) return stub;
            }
#endif
            Ftl::fatal("cannot open library '{}'", name);
        }
#if defined(FTL_OS_MACOS)
        if (lib.kind == LinkLibrary::Framework) {
            for (const String& d : opt.headers.frameworks) {
                String path = d + "/" + name + ".framework/" + name;
                if (file_exists(path + ".tbd")) return path + ".tbd";
                if (file_exists(path)) return path;
            }
            Ftl::fatal("cannot find framework '{}'", name);
        }
#endif
        bool libc = Ftl::target_os_linux && !opt.static_link && (name == "dl" || (opt.pascal_program && name == "c"));
        if (!libc && runtime_library(name)) return {};
        auto search = [&](const String& d) -> String {
            if (name.starts_with(':')) {
                String path = d + "/" + name.substr(1);
                return file_exists(path) ? path : String();
            }
            String base = d + "/lib" + name;
#if defined(FTL_OS_MACOS)
            for (const char* suffix : {".tbd", ".dylib", ".a"})
                if (String path = base + suffix; file_exists(path)) return path;
#else
            // New glibc distributions put the libdl entry points in libc.
            if (libc) return file_exists(d + "/libc.so.6") ? d + "/libc.so.6" : String{};
            if (!opt.static_link && file_exists(base + ".so")) return base + ".so";
            if (file_exists(base + ".a")) return base + ".a";
#endif
            return {};
        };
        for (const String& d : opt.lib_dirs)
            if (String path = search(d); !path.empty()) return path;
#if defined(FTL_OS_MACOS)
        if (String path = search(opt.headers.sdk + "/usr/lib"); !path.empty()) return path;
#else
        constexpr const char* multiarch = Ftl::target_is_x64 ? "/x86_64-linux-gnu" : "/aarch64-linux-gnu";
        for (const String& dir : {String("/usr/local/lib"), String("/usr/lib") + multiarch, String("/lib") + multiarch,
                                  String("/usr/lib64"), String("/lib64"), String("/usr/lib"), String("/lib")})
            if (String path = search(dir); !path.empty() && !path.ends_with(".a")) return path;
#endif
        Ftl::fatal("cannot find -l{}", name);
    };
    struct stat output{};
    bool existing = stat(opt.output.c_str(), &output) == 0;
    for (auto& lib : opt.libs) {
        String path = resolve(lib);
        if (path.empty() || path.ends_with(".a")) archives.push_back(std::move(lib));
        else if (none_of(opt.dylibs, [&](const auto& d) { return d.path == path; })) {
            if (opt.static_link) Ftl::fatal("cannot link shared library '{}' with -static", path);
            if (struct stat input{}; existing && !stat(path.c_str(), &input)
                && input.st_dev == output.st_dev && input.st_ino == output.st_ino)
                Ftl::fatal("input library '{}' is the same as output file", path);
            if (Ftl::Track::on())
                Ftl::Track::add(Ftl::Track::Read, path, "@" + Ftl::Track::stat_sig(path.c_str(), false));
            opt.dylibs.push_back({std::move(path), lib.kind == LinkLibrary::Named});
        }
    }
    opt.libs = std::move(archives);
}

static void pascal_libraries(Options& opt, Span<const Ftl::Pascal::Library> libraries) {
    if (libraries.empty()) return;
    Vec<LinkLibrary> archives = std::move(opt.libs);
    opt.libs.clear();
    for (const auto& lib : libraries) {
        String name = lib.name;
        auto kind = LinkLibrary::Named;
        if (lib.framework) kind = LinkLibrary::Framework;
        else if (name.find('/') != String::npos) kind = LinkLibrary::File;
        else if (Ftl::target_os_linux && name.find(".so.") != String::npos) name.insert(0, ":");
        else {
            if (name.starts_with("lib") && name.size() > 3) name.erase(0, 3);
            if (Ftl::target_os_macos && name.ends_with(".dylib")) name.resize(name.size() - 6);
            if (Ftl::target_os_linux && name.ends_with(".so")) name.resize(name.size() - 3);
            if (Ftl::target_os_macos && name == "c") name = "System";
        }
        opt.libs.push_back({opt.inputs.size(), std::move(name), kind});
    }
    native_libraries(opt);
    for (const auto& lib : opt.libs)
        if (!runtime_library(lib.name)) Ftl::fatal("$LINKLIB requires a shared library, found an archive for '{}'", lib.name);
    opt.libs = std::move(archives);
}
