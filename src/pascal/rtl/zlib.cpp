// MIT License, see LICENSE
#include "pascal/pascal.h"

namespace Ftl::Pascal {

// The stream is passed by reference to the native zlib linked with -lz.
// In particular, totals and the checksum use C unsigned long, and the
// allocator callbacks stay in the record for the entire stream lifetime.
String zlib_unit(StringView name) {
    if (name == "zbase") return R"pas(
unit ZBase;
{$PACKRECORDS C}
interface
uses CTypes;
const
  Z_NO_FLUSH = 0;
  Z_PARTIAL_FLUSH = 1;
  Z_SYNC_FLUSH = 2;
  Z_FULL_FLUSH = 3;
  Z_FINISH = 4;
  Z_BLOCK = 5;
  Z_OK = 0;
  Z_STREAM_END = 1;
  Z_NEED_DICT = 2;
  Z_ERRNO = -1;
  Z_STREAM_ERROR = -2;
  Z_DATA_ERROR = -3;
  Z_MEM_ERROR = -4;
  Z_BUF_ERROR = -5;
  Z_VERSION_ERROR = -6;
  Z_NO_COMPRESSION = 0;
  Z_BEST_SPEED = 1;
  Z_BEST_COMPRESSION = 9;
  Z_DEFAULT_COMPRESSION = -1;
type
  alloc_func = function(opaque: Pointer; items, size: cuint): Pointer; cdecl;
  free_func = procedure(opaque, address: Pointer); cdecl;
  z_stream = record
    next_in: PByte;
    avail_in: cuint;
    total_in: culong;
    next_out: PByte;
    avail_out: cuint;
    total_out: culong;
    msg: PAnsiChar;
    state: Pointer;
    zalloc: alloc_func;
    zfree: free_func;
    opaque: Pointer;
    data_type: cint;
    adler, reserved: culong;
  end;
  z_streamp = ^z_stream;
function zlibVersion: PAnsiChar; cdecl; external 'z' name 'zlibVersion';
implementation
end.
)pas";

    if (name == "zdeflate") return R"pas(
unit ZDeflate;
interface
uses ZBase;
function deflateInit(var strm: z_stream; level: Integer): Integer;
function deflate(var strm: z_stream; flush: Integer): Integer; cdecl; external 'z' name 'deflate';
function deflateEnd(var strm: z_stream): Integer; cdecl; external 'z' name 'deflateEnd';
implementation
function deflateInit_(var strm: z_stream; level: Integer; version: PAnsiChar;
                      streamSize: Integer): Integer; cdecl; external 'z' name 'deflateInit_';
function deflateInit(var strm: z_stream; level: Integer): Integer;
begin
  Result := deflateInit_(strm, level, zlibVersion(), SizeOf(z_stream))
end;
end.
)pas";

    if (name == "zinflate") return R"pas(
unit ZInflate;
interface
uses ZBase;
function inflateInit(var strm: z_stream): Integer;
function inflate(var strm: z_stream; flush: Integer): Integer; cdecl; external 'z' name 'inflate';
function inflateEnd(var strm: z_stream): Integer; cdecl; external 'z' name 'inflateEnd';
implementation
function inflateInit_(var strm: z_stream; version: PAnsiChar;
                      streamSize: Integer): Integer; cdecl; external 'z' name 'inflateInit_';
function inflateInit(var strm: z_stream): Integer;
begin
  Result := inflateInit_(strm, zlibVersion(), SizeOf(z_stream))
end;
end.
)pas";

    return {};
}

} // namespace Ftl::Pascal
