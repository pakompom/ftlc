from pascal.support import check
from separate_support import macos


def test_zlib_streams(compiler, work):
    check(compiler, work, """
program Streams;
uses ZBase, ZDeflate, ZInflate;
var
  Stream: z_stream;
  Source, Encoded, Restored: array[0..511] of Byte;
  I, Count: Integer;
begin
  for I := 0 to High(Source) do Source[I] := I mod 31;
  FillChar(Stream, SizeOf(Stream), 0);
  Stream.next_in := @Source[0];
  Stream.avail_in := SizeOf(Source);
  Stream.next_out := @Encoded[0];
  Stream.avail_out := SizeOf(Encoded);
  if deflateInit(Stream, Z_BEST_SPEED) <> Z_OK then Halt(1);
  if deflate(Stream, Z_FINISH) <> Z_STREAM_END then Halt(2);
  Count := Stream.total_out;
  if deflateEnd(Stream) <> Z_OK then Halt(3);
  FillChar(Stream, SizeOf(Stream), 0);
  Stream.next_in := @Encoded[0];
  Stream.avail_in := Count;
  Stream.next_out := @Restored[0];
  Stream.avail_out := SizeOf(Restored);
  if inflateInit(Stream) <> Z_OK then Halt(4);
  if inflate(Stream, Z_FINISH) <> Z_STREAM_END then Halt(5);
  if Stream.total_in <> Count then Halt(6);
  if Stream.total_out <> SizeOf(Source) then Halt(7);
  if inflateEnd(Stream) <> Z_OK then Halt(8);
  for I := 0 to High(Source) do
    if Source[I] <> Restored[I] then Halt(9);
  WriteLn(Restored[511])
end.
""", "15\n", flags=("-lz" if macos else "-l:libz.so.1",))


def test_zlib_raw_streams(compiler, work):
    import zlib

    check(compiler, work, """
program RawStreams;
uses ZBase, ZDeflate, ZInflate;
const Raw: array[0..10] of Byte = (51,52,50,54,49,53,51,183,176,4,0);
var
  S: z_stream;
  Decoded: array[1..9] of Byte;
  Encoded: array[0..127] of Byte;
  F: File;
  I: Integer;
begin
  S.next_in := @Raw[0];
  S.avail_in := SizeOf(Raw);
  S.next_out := @Decoded[1];
  S.avail_out := SizeOf(Decoded);
  if inflateInit2(S, -MAX_WBITS) <> Z_OK then Halt(1);
  if inflate(S, Z_FINISH) <> Z_STREAM_END then Halt(2);
  if inflateEnd(S) <> Z_OK then Halt(3);
  for I := 1 to 9 do Write(Chr(Decoded[I]));
  WriteLn;
  FillChar(S, SizeOf(S), 0);
  S.next_in := @Decoded[1];
  S.avail_in := SizeOf(Decoded);
  S.next_out := @Encoded[0];
  S.avail_out := SizeOf(Encoded);
  if deflateInit2(S, Z_BEST_SPEED, Z_DEFLATED, -MAX_WBITS, MAX_MEM_LEVEL, Z_DEFAULT_STRATEGY) <> Z_OK then Halt(4);
  if deflate(S, Z_FINISH) <> Z_STREAM_END then Halt(5);
  if deflateEnd(S) <> Z_OK then Halt(6);
  Assign(F, 'encoded');
  Rewrite(F, 1);
  BlockWrite(F, Encoded, S.total_out);
  Close(F);
  WriteLn(zError(Z_DATA_ERROR), ' ', zError(10))
end.
""", "123456789\ndata error Unknown zlib error 10\n", flags=("-lz" if macos else "-l:libz.so.1",))
    assert zlib.decompress((work / "encoded").read_bytes(), -15) == b"123456789"


def test_zlib_native_declaration(compiler, work):
    native = """
extern "C" const char *zlibVersion(void);
extern "C" const char *native_version(void) { return zlibVersion(); }
"""
    check(compiler, work, """
{$mode objfpc}{$H+}
uses ZBase;
function NativeVersion: PAnsiChar; cdecl; external name 'native_version';
begin
  WriteLn((zlibVersion() <> nil) and (zlibVersion() = NativeVersion()))
end.
""", "TRUE\n", flags=("version.cpp", "-lz" if macos else "-l:libz.so.1"), files={"version.cpp": native})
