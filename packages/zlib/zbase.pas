unit ZBase;
{$mode objfpc}{$H+}
{$packrecords c}
{$ifdef Linux}
  {$linklib libz.so.1}
{$else}
  {$linklib z}
{$endif}

interface
uses CTypes;
const
  MAX_WBITS = 15;
  DEF_WBITS = MAX_WBITS;
  MAX_MEM_LEVEL = 9;
  DEF_MEM_LEVEL = 8;
  Z_DEFLATED = 8;
  Z_DEFAULT_STRATEGY = 0;
  Z_FILTERED = 1;
  Z_HUFFMAN_ONLY = 2;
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
  { Match zlib.h, including C unsigned long for the totals and checksum. }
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
function zError(err: Integer): string;
implementation
function NativeError(err: cint): PAnsiChar; cdecl; external 'z' name 'zError';
function zError(err: Integer): string;
begin
  { zlib indexes its message table without checking the code. }
  if (err >= Z_VERSION_ERROR) and (err <= Z_NEED_DICT) then
    Result := NativeError(err)
  else begin
    Str(err, Result);
    Result := 'Unknown zlib error ' + Result
  end
end;
end.
