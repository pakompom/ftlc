// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

namespace library {
struct Unit { StringView name, text; };
#include "pascal_embed.inc"
} // namespace library

StringView library_unit(StringView name) {
    // The runtime always has native threads and UTF-8 conversion enabled.
    if (name == "cthreads") return "unit cthreads; interface implementation end.";
    if (name == "cwstring") return "unit cwstring; interface implementation end.";
    if (!target_os_macos && (name == "sysctl" || name == "objc")) return {};
    for (const auto& unit : library::units)
        if (unit.name == name) return unit.text;
    return {};
}

// Delphi puts these units in a namespace, e.g. System.SysUtils.
StringView library_name(StringView name) {
    if (!name.starts_with("system.")) return name;
    StringView known = name.substr(7);
    return library_unit(known).empty() ? name : known;
}

// Embed the runtime prelude so compilation needs no external Pascal installation.
StringView runtime() { return {library::prelude, sizeof library::prelude - 1}; }
StringView variant_runtime() { return {library::variant_storage, sizeof library::variant_storage - 1}; }

} // namespace Ftl::Pascal
