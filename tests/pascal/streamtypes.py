"""Stream overload resolution, storage and counted text encodings."""

from pascal.support import check


def test_stream_seek_overloads(compiler, work):
    check(compiler, work, """
program SeekDispatch;
{$mode objfpc}{$H+}
uses SysUtils, Classes;
type
  TLegacy = class(TStream)
    function Seek(Offset: LongInt; Origin: Word): LongInt; override;
  end;
  TModern = class(TStream)
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override;
  end;
function TLegacy.Seek(Offset: LongInt; Origin: Word): LongInt;
begin Result := 10+Offset+Origin end;
function TModern.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
begin Result := 30+Offset+Ord(Origin) end;
var S: TStream; Large: Int64;
begin
  Large := Int64(1) shl 33;
  S := TLegacy.Create;
  try
    WriteLn(S.Seek(5,soCurrent),' ',S.Seek(6,soFromEnd),' ',S.Position);
    try
      S.Seek(Large,soBeginning)
    except on ERangeError do WriteLn('range') end
  finally S.Free end;
  S := TModern.Create;
  try
    WriteLn(S.Seek(Large,soEnd),' ',S.Seek(3,soFromCurrent),' ',S.Position)
  finally S.Free end;
  S := TStream.Create;
  try
    try S.Seek(0,soCurrent) except on EStreamError do WriteLn('unsupported') end
  finally S.Free end
end.
""", "16 18 11\nrange\n8589934624 34 31\nunsupported\n")


def test_bytes_stream(compiler, work):
    check(compiler, work, """
program StreamBytes;
{$mode objfpc}{$H+}
uses SysUtils, Classes;
var B, Dest: TBytes; M: TBytesStream; N: TMemoryStream; S: TStream;
begin
  SetLength(B,4); B[0] := 1; B[1] := 2; B[2] := 3; B[3] := 4;
  M := TBytesStream.Create(B);
  try
    M.WriteByte(8);
    WriteLn(B[0], ' ', M.Seek(-1,soEnd));
    M.WriteByte(9);
    M.Write(B,1,2);
    WriteLn(M.Size,' ',M.Position,' ',Length(M.Bytes)>=M.Size,' ',B[3]);
    SetLength(Dest,8);
    M.Position := 0;
    WriteLn(M.Read(Dest,2,6),' ',Dest[2],' ',Dest[5],' ',Dest[7]);
    M.Size := 3;
    WriteLn(M.Size,' ',M.Position);
    M.SaveToFile('buffer.dat');
    N := TMemoryStream.Create;
    try
      N.LoadFromFile('buffer.dat');
      N.ReadBuffer(Dest,3);
      WriteLn(N.Size,' ',Dest[0],' ',Dest[1],' ',Dest[2]);
      N.Clear;
      S := N;
      S.WriteBuffer(Dest,1,2);
      S.Seek(0,soFromBeginning);
      WriteLn(S.ReadByte,' ',S.ReadByte)
    finally N.Free end;
    M.Clear;
    WriteLn(M.Size,' ',M.Position,' ',M.Memory=nil)
  finally M.Free end
end.
""", "8 3\n6 6 TRUE 9\n6 8 9 3\n3 3\n3 8 2 3\n2 3\n0 0 TRUE\n")


def test_partial_stream_io(compiler, work):
    check(compiler, work, """
program StreamIO;
{$mode objfpc}{$H+}
uses SysUtils, Classes;
type
  TSlowMemory = class(TMemoryStream)
    function Read(var Buffer; Count: Integer): Integer; override;
    function Write(const Buffer; Count: Integer): Integer; override;
  end;
function TSlowMemory.Read(var Buffer; Count: Integer): Integer;
begin
  if Count > 1 then Count := 1;
  Result := inherited Read(Buffer, Count)
end;
function TSlowMemory.Write(const Buffer; Count: Integer): Integer;
begin
  if Count > 1 then Count := 1;
  Result := inherited Write(Buffer, Count)
end;
var F: TFileStream; M: TMemoryStream; B: TBytes; X: string;
begin
  M := TSlowMemory.Create;
  try
    M.WriteAnsiString('abc');
    M.Position := 0;
    WriteLn(M.ReadAnsiString,' ',M.Size);
    M.Position := -2;
    WriteLn(M.Write(B,0),' ',M.Position);
    M.Position := 0;
    SetLength(B,4);
    try M.ReadBuffer(B,1,4) except on EStreamError do WriteLn('range') end
  finally M.Free end;
  F := TFileStream.Create('x.dat',fmCreate);
  try
    X := 'abcdef';
    F.WriteBuffer(X[1],6);
    if not F.Flush then Halt(1);
    F.Size := 3;
    WriteLn(F.Size,' ',F.Position,' ',F.Seek(-1,soEnd));
    WriteLn(F.ReadByte)
  finally F.Free end;
  F := TFileStream.Create('x.dat',Classes.fmOpenRead);
  try WriteLn(F.Read(B,2),' ',B[0],' ',B[1]) finally F.Free end
end.
""", "abc 7\n0 -2\nrange\n3 3 2\n99\n2 97 98\n")


def test_string_stream(compiler, work):
    source = """
program StreamStrings;
{$mode objfpc}{$H+}
uses {$ifdef unix}cwstring,{$endif} SysUtils, Classes;
var S: TStringStream; W: UnicodeString; B: TBytes;
begin
  S := TStringStream.Create('abc');
  WriteLn(S.Encoding=TEncoding.Default,' ',S.OwnsEncoding);
  S.Seek(1,soBeginning);
  S.WriteString('Z');
  WriteLn(S.DataString,' ',S.Position,' ',S.Size);
  S.Position := 0;
  WriteLn(S.ReadString(10),' ',S.Position,' ',Length(S.ReadString(1)));
  S.Free;
  W := 'A'#$03B2#0'Z';
  S := TStringStream.Create(W,TEncoding.UTF8);
  WriteLn(S.Encoding=TEncoding.UTF8,' ',S.OwnsEncoding,' ',S.Size,' ',S.Bytes[1],' ',S.Bytes[2]);
  WriteLn(S.UnicodeDataString=W,' ',S.Position);
  S.Free;
  S := TStringStream.Create(W,TEncoding.Unicode);
  WriteLn(S.Size,' ',S.Bytes[2],' ',S.Bytes[3],' ',S.UnicodeDataString=W);
  WriteLn(S.ReadUnicodeString(4)=Copy(W,1,2),' ',S.Position);
  S.Seek(0,soEnd);
  S.WriteUnicodeString('Q');
  WriteLn(S.Size,' ',S.Position,' ',S.UnicodeDataString=W+'Q');
  S.Free;
  S := TStringStream.Create(W);
  WriteLn(S.Encoding=TEncoding.Unicode,' ',S.Size);
  S.Free;
  S := TStringStream.Create(W,1201);
  WriteLn(S.Bytes[0],' ',S.Bytes[1],' ',S.OwnsEncoding,' ',S.UnicodeDataString=W);
  S.Free;
  B := TEncoding.UTF8.GetBytes(W);
  S := TStringStream.Create(B);
  WriteLn(S.Size,' ',S.UnicodeDataString=W);
  S.Free;
  S := TStringStream.Create;
  S.WriteString('a'#0'b');
  S.Position := 0;
  WriteLn(S.DataString='a'#0'b',' ',S.ReadString(1),' ',S.ReadString(2)=#0'b');
  S.Free
end.
"""
    expected = """TRUE FALSE
aZc 2 3
aZc 3 0
TRUE FALSE 5 206 178
TRUE 0
8 178 3 TRUE
TRUE 4
10 10 TRUE
TRUE 8
0 65 TRUE TRUE
5 TRUE
TRUE a TRUE
"""
    for flags in ([], ["--separate"]):
        check(compiler, work, source, expected, flags=flags)


def test_stream_reader(compiler, work):
    check(compiler, work, """
program Lines;
uses Classes, StreamEx;
var S: TStringStream; R: TStreamReader; Line: AnsiString;
begin
  S := TStringStream.Create('xyz'#13#10#10'abcd'#10#13'e'#13'g');
  R := TStreamReader.Create(S, 2, False);
  while not R.Eof do
  begin
    R.ReadLine(Line);
    Write('[', Line, ']')
  end;
  WriteLn('|', R.ReadLine, ' ', R.EndOfStream);
  R.Reset;
  WriteLn(R.ReadLine, ' ', R.Eof);
  R.Close;
  WriteLn(R.Eof, ' ', R.BaseStream = S);
  R.Free;
  S.Position := 0;
  R := TStreamReader.Create(S);
  WriteLn(R.OwnsStream, ' ', R.ReadLine);
  R.Free;
  S.Free;
  R := TStreamReader.Create('lines.txt');
  WriteLn(R.OwnsStream, ' ', R.ReadLine);
  R.Free
end.
""", "[xyz][][abcd][][e][g]| TRUE\nxyz FALSE\nTRUE TRUE\nFALSE xyz\nTRUE sample\n",
          files={"lines.txt": "sample\n"})


def test_stream_words(compiler, work):
    check(compiler, work, """
program StreamWords;
{$mode objfpc}{$H+}
uses Classes, StreamEx;
type
  TSigned = class helper(StreamEx.TStreamHelper) for TStream
    function ReadSigned: SmallInt;
  end;
function TSigned.ReadSigned: SmallInt;
begin Result := SmallInt(ReadWordBE) end;
var S: TMemoryStream;
begin
  S := TMemoryStream.Create;
  try
    S.WriteWord($3412);
    S.WriteDWord($87654321);
    S.WriteQWord(QWord($FEDCBA9876543210));
    S.WriteWordLE($80FF);
    S.WriteDWordBE($01020304);
    S.WriteQWordBE($1112131415161718);
    S.WriteWordBE($8081);
    S.WriteDWordLE($11121314);
    S.WriteQWordLE($0102030405060708);
    S.WriteSingle(-1.5);
    S.WriteDouble(0.125);
    S.Position := 0;
    WriteLn(S.ReadWord,' ',S.ReadDWord,' ',S.ReadQWord);
    WriteLn(S.ReadSigned,' ',S.ReadDWordLE,' ',S.ReadQWordLE);
    WriteLn(S.ReadWordLE,' ',S.ReadDWordBE,' ',S.ReadQWordBE);
    WriteLn(S.ReadSingle:0:1,' ',S.ReadDouble:0:3,' ',S.Position);
    S.Position := S.Size - 1;
    try S.ReadWord except on EReadError do WriteLn('short read') end
  finally S.Free end
end.
""", "13330 2271560481 18364758544493064720\n"
     "-128 67305985 1735880461161533969\n"
     "33152 336794129 578437695752307201\n"
     "-1.5 0.125 54\nshort read\n")


def test_aggregate_stream(compiler, work):
    source = """
program Aggregate;
{$mode objfpc}{$H+}
uses Classes, SysUtils;
type TPart = class(TStringStream)
  destructor Destroy; override;
end;
var F: TProxyAggregateStream; A,B: TPart; Released: Integer;
destructor TPart.Destroy;
begin Inc(Released); inherited Destroy end;
begin
  F := TProxyAggregateStream.Create;
  A := TPart.Create('ab');
  B := TPart.Create('cde');
  A.Position := 1;
  F.AddStream(A, True);
  F.AddStream(TPart.Create(''), True);
  F.AddStream(B);
  F.OwnsStream[2] := True;
  WriteLn(F.Count, ' ', F.Size, ' ', F.OwnsStream[2], ' ', F.Streams[0] = A);
  WriteLn(Chr(F.ReadByte), Chr(F.ReadByte), Chr(F.ReadByte), ' ', F.Position);
  WriteLn(F.Seek(-8,soCurrent), ' ', F.Seek(4,soEnd));
  F.Position := 1;
  WriteLn(Chr(F.ReadByte), Chr(F.ReadByte));
  F.RemoveStream(A);
  WriteLn(Released, ' ', F.Position, ' ', F.Size);
  F.RemoveStream(0);
  WriteLn(Released, ' ', Chr(F.ReadByte));
  try F.WriteByte(3) except on EStreamError do WriteLn('read only') end;
  F.Free;
  WriteLn(Released)
end.
"""
    for mode in ((), ("--separate",)):
        check(compiler, work, source, "3 5 TRUE TRUE\nabc 3\n0 5\nbc\n1 0 3\n2 c\nread only\n3\n", flags=mode)


def test_buffered_file_stream(compiler, work):
    source = """
program Buffered;
{$mode objfpc}{$H+}
uses SysUtils, Classes, BufStream;
var F:TBufferedFileStream; B:array[0..15] of Byte; I:Integer;
begin
  F:=TBufferedFileStream.Create('bf.dat',fmCreate);
  F.InitializeCache(16,2);
  for I:=0 to 99 do F.WriteByte(I);
  WriteLn(F.Size,' ',F.Position);
  F.Seek(-15,soCurrent);
  F.WriteWord($FFFF);
  F.Position:=80;
  F.ReadBuffer(B,16);
  WriteLn(B[4],' ',B[5],' ',B[6],' ',B[7],' ',F.Position);
  F.Flush;
  WriteLn(F.Position,' ',F.Size);
  F.Seek(0,soEnd);
  F.WriteByte(64);
  F.Free;
  F:=TBufferedFileStream.Create('bf.dat',fmOpenRead);
  WriteLn(F.Size,' ',F.Position);
  F.Position:=-1;
  WriteLn(F.Position,' ',F.Seek(-102,soEnd));
  F.Position:=95;
  WriteLn(F.Seek(-96,soCurrent),' ',F.Position);
  WriteLn(F.Read(B,16),' ',B[0],' ',B[2],' ',B[5]);
  WriteLn(F.Read(B,16),' ',F.Position);
  F.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "100 100\n84 255 255 87 96\n96 100\n101 0\n"
              "0 -1\n-1 95\n6 95 97 64\n0 101\n", flags=flags)


def test_stream_position_hooks(compiler, work):
    check(compiler, work, """
program StreamProperties;
{$mode objfpc}{$H+}
uses SysUtils, Classes;
type
  TSmall = class(TStream)
    procedure SetSize(Value: LongInt); override;
  end;
  TLarge = class(TStream)
    procedure SetSize(const Value: Int64); override;
    procedure SetPosition(const Value: Int64); override;
  end;
  TDirect = class(TLarge)
    procedure SetSize64(const Value: Int64); override;
  end;
  TInput = class(TStringStream)
    procedure Skip(Offset: Int64; Origin: TSeekOrigin);
  end;
procedure TSmall.SetSize(Value: LongInt);
begin WriteLn('small ',Value) end;
procedure TLarge.SetSize(const Value: Int64);
begin WriteLn('large ',Value) end;
procedure TLarge.SetPosition(const Value: Int64);
begin WriteLn('position ',Value) end;
procedure TDirect.SetSize64(const Value: Int64);
begin WriteLn('direct ',Value) end;
procedure TInput.Skip(Offset: Int64; Origin: TSeekOrigin);
begin FakeSeekForward(Offset,Origin,Position) end;
var S: TStream; InputStream: TInput;
begin
  S := TSmall.Create;
  S.Size := 11;
  try S.Size := Int64(1) shl 33 except on E: ERangeError do WriteLn('range') end;
  S.Free;
  S := TLarge.Create;
  S.Position := 14;
  S.Size := Int64(1) shl 33;
  S.Free;
  S := TDirect.Create;
  S.Size := 16;
  S.Free;
  InputStream := TInput.Create('abcde');
  InputStream.Skip(1,soCurrent);
  InputStream.Skip(3,soBeginning);
  WriteLn(Chr(InputStream.ReadByte));
  try InputStream.Skip(0,soBeginning) except on E: EStreamError do WriteLn('back') end;
  InputStream.Free
end.
""", "small 11\nrange\nposition 14\nlarge 8589934592\ndirect 16\nd\nback\n")


def test_windowed_stream(compiler, work):
    source = """
program StreamWindow;
{$mode objfpc}{$H+}
uses Classes, StreamEx;
var Base: TMemoryStream; Window: TWindowedStream; Data: array[0..7] of Byte;
begin
  Base := TMemoryStream.Create;
  Base.WriteDWordBE($11223344);
  Base.WriteWordBE($5566);
  Base.Position := 1;
  Window := TWindowedStream.Create(Base, 4, 10);
  WriteLn(Window.SourceOwner, ' ', Window.Position, ' ', Window.Size);
  WriteLn(Window.ReadByte);
  Base.Position := 0;
  WriteLn(Window.Read(Data, SizeOf(Data)), ' ', Data[0], ' ', Data[2]);
  WriteLn(Window.Read(Data, 1));
  try Window.WriteByte(0) except on EWriteError do WriteLn('end') end;
  try Window.Size := 5 except on EWriteError do WriteLn('fixed') end;
  Window.Seek(-2, soEnd);
  Window.WriteWordBE($ABCD);
  Window.Position := 10;
  WriteLn(Window.ReadDWordBE = $2233ABCD);
  Window.Free;
  Base.Position := 5;
  WriteLn(Base.ReadByte);
  Base.Free
end.
"""
    for flags in [(), ("--separate",)]:
        check(compiler, work, source, "FALSE 10 4\n34\n3 51 85\n0\nend\nfixed\nTRUE\n102\n", flags=flags)
