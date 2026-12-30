// MIT License, see LICENSE
#include "pascal/model.h"

namespace Ftl::Pascal {

// The library is ordinary source: Pascal units in units/ and the C++ support
// code they call in runtime/. Add a unit by adding its file and an entry here.
namespace library {

constexpr char basemath[] = {
#embed "units/basemath.pas"
};
constexpr char baseunix[] = {
#embed "units/baseunix.pas"
};
constexpr char bufstream[] = {
#embed "units/bufstream.pas"
};
constexpr char classes[] = {
#embed "units/classes.pas"
};
constexpr char ctypes[] = {
#embed "units/ctypes.pas"
};
constexpr char custapp[] = {
#embed "units/custapp.pas"
};
constexpr char dateutils[] = {
#embed "units/dateutils.pas"
};
constexpr char dynlibs[] = {
#embed "units/dynlibs.pas"
};
constexpr char eventlog[] = {
#embed "units/eventlog.pas"
};
constexpr char fgl[] = {
#embed "units/fgl.pas"
};
constexpr char fpimage[] = {
#embed "units/fpimage.pas"
};
constexpr char fpwritejpeg[] = {
#embed "units/fpwritejpeg.pas"
};
constexpr char generics_collections[] = {
#embed "units/generics.collections.pas"
};
constexpr char generics_defaults[] = {
#embed "units/generics.defaults.pas"
};
constexpr char math[] = {
#embed "units/math.pas"
};
constexpr char numbertext[] = {
#embed "units/numbertext.pas"
};
constexpr char strings[] = {
#embed "units/strings.pas"
};
constexpr char strutils[] = {
#embed "units/strutils.pas"
};
constexpr char syncobjs[] = {
#embed "units/syncobjs.pas"
};
constexpr char sysctl[] = {
#embed "units/sysctl.pas"
};
constexpr char system[] = {
#embed "units/system.pas"
};
constexpr char sysutils[] = {
#embed "units/sysutils.pas"
};
constexpr char types[] = {
#embed "units/types.pas"
};
constexpr char typinfo[] = {
#embed "units/typinfo.pas"
};
constexpr char unix[] = {
#embed "units/unix.pas"
};
constexpr char unixtype[] = {
#embed "units/unixtype.pas"
};
constexpr char uriparser[] = {
#embed "units/uriparser.pas"
};
constexpr char variants[] = {
#embed "units/variants.pas"
};
constexpr char vorbis[] = {
#embed "units/vorbis.pas"
};
constexpr char zbase[] = {
#embed "units/zbase.pas"
};
constexpr char zdeflate[] = {
#embed "units/zdeflate.pas"
};
constexpr char zinflate[] = {
#embed "units/zinflate.pas"
};

constexpr char prelude[] = {
#embed "runtime/prelude.h" suffix(,)
#embed "runtime/heap.h" suffix(,)
#embed "runtime/values.h" suffix(,)
#embed "runtime/numbers.h" suffix(,)
#embed "runtime/objects.h" suffix(,)
#embed "runtime/intrinsics.h" suffix(,)
#embed "runtime/rtti.h" suffix(,)
#embed "runtime/library.h" suffix(,)
#embed "runtime/platform.h" suffix(,)
#embed "runtime/generic.h" suffix(,)
};
constexpr char variant_storage[] = {
#embed "runtime/variants.h"
};
constexpr char jpeg_writer[] = {
#embed "runtime/images.h"
};

struct Unit { StringView name, text; };
#define UNIT(name) {#name, {name, sizeof name}}
constexpr Unit units[] = {
    UNIT(basemath), UNIT(baseunix), UNIT(bufstream), UNIT(classes), UNIT(ctypes), UNIT(custapp),
    UNIT(dateutils), UNIT(dynlibs), UNIT(eventlog), UNIT(fgl), UNIT(fpimage), UNIT(fpwritejpeg),
    UNIT(math), UNIT(numbertext), UNIT(strings), UNIT(strutils), UNIT(syncobjs), UNIT(sysctl), UNIT(system), UNIT(sysutils),
    UNIT(types), UNIT(typinfo), UNIT(unix), UNIT(unixtype), UNIT(uriparser), UNIT(variants), UNIT(vorbis),
    {"generics.collections", {generics_collections, sizeof generics_collections}},
    {"generics.defaults", {generics_defaults, sizeof generics_defaults}},
    UNIT(zbase), UNIT(zdeflate), UNIT(zinflate),
};
#undef UNIT

} // namespace library

StringView library_unit(StringView name) {
    // The runtime always has native threads and UTF-8 conversion enabled.
    if (name == "cthreads") return "unit cthreads; interface implementation end.";
    if (name == "cwstring") return "unit cwstring; interface implementation end.";
    if (name == "sysctl" && !target_os_macos) return {};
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

// This prelude is compiled with the program. No runtime source search path
// or Pascal installation is consulted when the compiler is run.
StringView runtime() { return {library::prelude, sizeof library::prelude}; }
StringView variant_runtime() { return {library::variant_storage, sizeof library::variant_storage}; }
StringView image_runtime() { return {library::jpeg_writer, sizeof library::jpeg_writer}; }

} // namespace Ftl::Pascal
