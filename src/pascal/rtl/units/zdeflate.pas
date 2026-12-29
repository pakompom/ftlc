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
