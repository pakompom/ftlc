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
