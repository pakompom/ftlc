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
