unit ZDeflate;
{$mode objfpc}{$H+}

interface
uses ZBase;
function deflateInit(var strm: z_stream; level: Integer): Integer;
function deflateInit2(var strm: z_stream; level, method, windowBits, memLevel, strategy: Integer): Integer;
function deflate(var strm: z_stream; flush: Integer): Integer; cdecl; external 'z' name 'deflate';
function deflateEnd(var strm: z_stream): Integer; cdecl; external 'z' name 'deflateEnd';
implementation
function deflateInit2_(var strm: z_stream; level, method, windowBits, memLevel, strategy: Integer;
                       version: PAnsiChar; streamSize: Integer): Integer; cdecl; external 'z' name 'deflateInit2_';
function deflateInit2(var strm: z_stream; level, method, windowBits, memLevel, strategy: Integer): Integer;
begin
  Result := deflateInit2_(strm, level, method, windowBits, memLevel, strategy, zlibVersion(), SizeOf(z_stream))
end;
function deflateInit(var strm: z_stream; level: Integer): Integer;
begin
  Result := deflateInit2(strm, level, Z_DEFLATED, MAX_WBITS, DEF_MEM_LEVEL, Z_DEFAULT_STRATEGY)
end;
end.
