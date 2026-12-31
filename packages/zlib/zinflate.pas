unit ZInflate;
{$mode objfpc}{$H+}

interface
uses ZBase;
function inflateInit(var strm: z_stream): Integer;
function inflateInit2(var strm: z_stream; windowBits: Integer): Integer;
function inflate(var strm: z_stream; flush: Integer): Integer; cdecl; external 'z' name 'inflate';
function inflateEnd(var strm: z_stream): Integer; cdecl; external 'z' name 'inflateEnd';
implementation
function inflateInit2_(var strm: z_stream; windowBits: Integer; version: PAnsiChar;
                       streamSize: Integer): Integer; cdecl; external 'z' name 'inflateInit2_';
function inflateInit2(var strm: z_stream; windowBits: Integer): Integer;
begin
  Result := inflateInit2_(strm, windowBits, zlibVersion(), SizeOf(z_stream))
end;
function inflateInit(var strm: z_stream): Integer;
begin
  Result := inflateInit2(strm, DEF_WBITS)
end;
end.
