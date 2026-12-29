from pascal.support import check


def test_image_jpeg(compiler, work):
    check(compiler, work, """
program SaveJPEG;
uses Classes, FPImage, FPWriteJPEG;
var
  Image: TFPMemoryImage;
  Writer: TFPWriterJPEG;
  Buffer: TMemoryStream;
  Output: TFileStream;
  X,Y: Integer;
  Pixel: TFPColor;
begin
  Image := TFPMemoryImage.Create(13,9);
  Writer := TFPWriterJPEG.Create;
  Buffer := TMemoryStream.Create;
  try
    for Y := 0 to Image.Height-1 do
      for X := 0 to Image.Width-1 do begin
        Pixel.Red := X * 4096;
        Pixel.Green := Y * 6144;
        Pixel.Blue := 257 * (X + Y);
        Pixel.Alpha := $FFFF;
        Image.Colors[X,Y] := Pixel
      end;
    Pixel := Image.Colors[11,7];
    WriteLn(Pixel.Red, ' ', Pixel.Green, ' ', Pixel.Blue);
    Writer.CompressionQuality := 100;
    Image.SaveToStream(Buffer,Writer);
    Buffer.Position := 0;
    Output := TFileStream.Create('test.jpg',fmCreate);
    try
      if Output.CopyFrom(Buffer,0) <> Buffer.Size then Halt(1)
    finally
      Output.Free
    end
  finally
    Buffer.Free;
    Writer.Free;
    Image.Free
  end
end.
""", "45056 43008 4626\n")
    data = (work / "test.jpg").read_bytes()
    assert data.startswith(b"\xff\xd8") and data.endswith(b"\xff\xd9")
    pos = 2
    markers = {}
    while data[pos:pos + 2] != b"\xff\xda":
        assert data[pos] == 0xff
        end = pos + 2 + int.from_bytes(data[pos + 2:pos + 4], "big")
        assert pos + 4 <= end < len(data)
        markers[data[pos + 1]] = data[pos + 4:end]
        pos = end
    # Baseline, 8-bit precision, 9 rows, 13 columns, 3 components.
    assert markers[0xc0][:6] == bytes([8, 0, 9, 0, 13, 3])
    assert markers[0xdb][1:65] == bytes([1]) * 64  # quality 100
    assert 0xc4 in markers
