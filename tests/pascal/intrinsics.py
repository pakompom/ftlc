from pascal.support import check, reject


def test_bit_scans(compiler, work):
    check(compiler, work, """
program BitScans;
const Top = BsrQWord(QWord(1) shl 63); Empty = BsfWord(0);
var x: QWord; n: Integer;
function Value: QWord;
begin Inc(n); Result := x end;
begin
  x := (QWord(1) shl 63) or $40008010;
  if (BsrQWord(Value) <> Top) or (n <> 1) then Halt(1);
  if (BsfQWord(x) <> 4) or (BsrByte(x) <> 4) or (BsrWord(x) <> 15) then Halt(2);
  if (BsrDWord(x) <> 30) or (BsfDWord(x) <> 4) then Halt(3);
  x := 0;
  if (BsfByte(x) <> 255) or (BsrQWord(x) <> Empty) then Halt(4);
  Writeln(Top, ' ', Empty, ' ', SizeOf(BsfByte(x)), ' ', SizeOf(BsrWord(x)))
end.
""", "63 255 1 4\n")
    reject(compiler, work, "program bad; begin writeln(BsrByte(1.0)) end.", "bit scan requires an integer")


def test_write_and_args(compiler, work):
    check(compiler, work, """
program Formatted;
var f: Double;
begin
  f := 1.25;
  Write(ParamCount, ' ', ParamStr(1), ParamStr(99));
  WriteLn(' ', True, ' ', False, ' ', UpCase('q'));
  WriteLn(-42:5, '!', 'ab':4, '!', f:6:2, '!', 12:0);
  WriteLn('a'#0'b');
  WriteLn(High(QWord), ' ', Low(Int64))
end.
""", "1 two words TRUE FALSE Q\n  -42!  ab!  1.25!12\na\0b\n18446744073709551615 -9223372036854775808\n",
          args=("two words",))


def test_text_file(compiler, work):
    check(compiler, work, """
program TextIO;
var f: TextFile; line: AnsiString; n: Integer; a, b: string[3];
begin
  AssignFile(f, 'text.out');
  Rewrite(f);
  Writeln(f, 42, ' hello world');
  CloseFile(f);
  Append(f);
  Writeln(f, 'abcdefghi');
  Writeln(f, 'next');
  CloseFile(f);
  Reset(f);
  ReadLn(f, n, line);
  Writeln(n, ':', line);
  if Eof(f) then Halt(1);
  ReadLn(f, a, b);
  Writeln(a, ' ', b);
  ReadLn(f, line);
  Writeln(line, ' ', Eof(f));
  CloseFile(f)
end.
""", "42: hello world\nabc def\nnext TRUE\n")


def test_move(compiler, work):
    check(compiler, work, """
program Memory;
uses SysUtils;
var buf: PByte; n, resultValue: LongInt;
procedure WritePart(const source; var dest; count: Integer);
begin
  Move(source, dest, count)
end;
begin
  n := -1234567;
  GetMem(buf, 16);
  FillChar(buf^, 16, 0);
  Inc(buf);
  WritePart(n, buf^, SizeOf(n));
  Dec(buf);
  ReAllocMem(buf, 40);
  Move(buf[1], buf[2], SizeOf(n));
  Move(buf[2], resultValue, SizeOf(n));
  Writeln(resultValue, ' ', CompareMem(@resultValue, @n, SizeOf(n)));
  Move('abc', buf^, 3);
  Writeln(CompareByte(buf^, 'abc', 3), ' ', CompareByte(buf^, 'zzz', 3));
  FreeMem(buf)
end.
""", "-1234567 TRUE\n0 -1\n")


def test_pointer_and_mutex(compiler, work):
    check(compiler, work, """
program Sync;
var p: PInteger; lock: TRTLCriticalSection;
begin
  New(p);
  p^ := 4;
  InitCriticalSection(lock);
  EnterCriticalSection(lock);
  if TryEnterCriticalSection(lock) = 0 then Halt(1);
  Writeln(InterlockedIncrement(p^));
  Writeln(InterlockedDecrement(p^));
  Writeln(InterlockedCompareExchange(p^, 9, 2), ' ', p^);
  Writeln(InterlockedCompareExchange(p^, 9, 4), ' ', p^);
  LeaveCriticalSection(lock);
  LeaveCriticalSection(lock);
  DoneCriticalSection(lock);
  Dispose(p)
end.
""", "5\n4\n4 4\n4 9\n")


def test_untyped_file_records(compiler, work):
    check(compiler, work, """
program RecordIO;
var F: File; B: array[0..3] of Word; N: LongInt;
begin
  {$I-}Reset(F);{$I+}
  if IOResult <> 102 then Halt(1);
  Assign(F,'records.dat');
  Rewrite(F,SizeOf(Word));
  B[0] := 34; B[1] := 513; B[2] := 257;
  BlockWrite(F,B,3,N);
  WriteLn(N,' ',FileSize(F),' ',FilePos(F));
  Seek(F,1);
  B[1] := 101;
  BlockWrite(F,B[1],1);
  Close(F);
  FileMode := 0;
  Reset(F,2);
  WriteLn(FilePos(F),' ',FileSize(F),' ',Eof(F));
  Seek(F,1);
  BlockRead(F,B[0],4,N);
  WriteLn(N,' ',B[0],' ',B[1],' ',FilePos(F),' ',Eof(F));
  {$I-}BlockRead(F,B,1);{$I+}
  WriteLn(IOResult);
  Close(F);
  Reset(F);
  WriteLn(FileSize(F),' ',Eof(F));
  Close(F)
end.
""", "3 3 3\n0 3 FALSE\n2 101 257 3 TRUE\n100\n0 TRUE\n")
    reject(compiler, work, "var F: Text; begin FileSize(F) end.", "binary file")
    reject(compiler, work, "var F: File; begin BlockRead(F,0,1) end.", "requires a variable")


def test_ordinals(compiler, work):
    check(compiler, work, """
program Ordinals;
var c: Char; a: array[-3..1] of Integer;
begin
  c := Succ('A');
  Writeln(Ord(c), ' ', Pred(c), ' ', Chr(67), ' ', Odd(-5));
  Writeln(Low(a), ' ', High(a), ' ', Length(a), ' ', SizeOf(a));
  Writeln(Length('c'), ' ', Low(AnsiString), ' ', High(Byte))
end.
""", "66 A C TRUE\n-3 1 5 20\n1 1 255\n")


def test_invalid_builtin(compiler, work):
    reject(compiler, work, "program Invalid; begin Inc(1) end.", "requires a variable")


def test_index_bounds(compiler, work):
    check(compiler, work, """
program Bounds;
type TDay = (Sun, Mon, Tue);
var d: TDay; weekdays: array[Mon..Tue] of Byte; flags: array[Boolean] of Integer;
begin
  for d := Low(weekdays) to High(weekdays) do Writeln(d);
  Writeln(Low(flags), ' ', High(flags), ' ', Length(flags))
end.
""", "Mon\nTue\nFALSE TRUE 2\n")


def test_number_text(compiler, work):
    check(compiler, work, """
program Numbers;
var s: string; n, code: Integer; x: Double;
begin
  Val('  $2A', n, code);
  Str(n:4, s);
  WriteLn('[', s, '] ', code);
  Val('10x', n, code);
  WriteLn(code);
  Val('-1.25e1', x, code);
  Str(x:7:2, s);
  WriteLn('[', s, '] ', code)
end.
""", "[  42] 0\n3\n[ -12.50] 0\n")


def test_constant_rounding(compiler, work):
    check(compiler, work, """
program ConstantRounding;
{$LEGACYPC24 ON}
begin
  WriteLn(Trunc(-1.99999999999999999), ' ', Round(2.5000000000000000002));
  WriteLn(Frac(1.99999999999999999) < 1, ' ', Abs(-1.0000000000000000001) > 1)
end.
""", "-1 3\nTRUE TRUE\n")


def test_enum_text(compiler, work):
    check(compiler, work, """
program EnumText;
type TColor = (clRed, clGreen, clBlue);
var color: TColor; code: Integer;
begin
  Val('clgreen', color, code);
  Writeln('[', color:9, '] ', code, ' ', Succ(color))
end.
""", "[clGreen  ] 0 clBlue\n")


def test_checked_step(compiler, work):
    check(compiler, work, """
program CheckedStep;
{$R+}
uses SysUtils;
var b: Byte; c: Char;
begin
  b := High(Byte);
  try
    Inc(b);
    Halt(1)
  except
    on ERangeError do WriteLn(b)
  end;
  c := #0;
  try
    c := Pred(c);
    Halt(2)
  except
    on ERangeError do WriteLn(Ord(c))
  end
end.
""", "255\n0\n")


def test_pc24_exp_literal_range(compiler, work):
    check(compiler, work, """
program LiteralRange;
{$LEGACYPC24 ON}
uses Math;
begin
  Writeln(Exp(-1e400) = 0, ' ', IsInfinite(Exp(1e400)), ' ', Exp(1e-400) = 1)
end.
""", "TRUE TRUE TRUE\n")


def test_slice_and_shift(compiler, work):
    check(compiler, work, """
program Parts;
var data: array of Integer;
procedure Show(const a: array of Integer);
begin
  Writeln(Length(a), ' ', SarLongint(a[High(a)], 2))
end;
begin
  SetLength(data, 3);
  data[1] := -7;
  data[2] := 99;
  Show(Slice(data, 2));
  Writeln(SarInt64(-8), ' ', StdInputHandle, StdOutputHandle, StdErrorHandle)
end.
""", "2 -2\n-4 012\n")


def test_io_errors_and_assertions(compiler, work):
    check(compiler, work, """
program Errors;
uses SysUtils;
var f: TextFile; status: Integer;
function Unexpected: Boolean;
begin
  Halt(2);
  Result := False
end;
begin
  AssignFile(f, 'missing.txt');
  {$I-}
  Reset(f);
  status := IOResult;
  {$I+}
  Writeln(status, ' ', IOResult);
  try
    Reset(f)
  except
    on e: EInOutError do Writeln(e.ErrorCode)
  end;
  {$C-}
  Assert(Unexpected);
  {$C+}
  try
    Assert(False, 'check')
  except
    on e: EAssertionFailed do Writeln(e.Message)
  end
end.
""", "2 0\n2\ncheck\n")


def test_typeinfo(compiler, work):
    check(compiler, work, """
program Reflection;
uses TypInfo;
type
  TAlias = Extended;
  TDistinct = type Extended;
  TPoint = record X, Y: Integer end;
var info: PTypeInfo;
begin
  WriteLn(TypeInfo(TAlias) = TypeInfo(Double), ' ', TypeInfo(TDistinct) = TypeInfo(Double));
  info := TypeInfo(TDistinct);
  WriteLn(info^.Kind, ' ', info^.Name);
  WriteLn(GetTypeName(TypeInfo(TPoint)), ' ', GetTypeName(TypeInfo(Integer)));
  WriteLn(PTypeInfo(TypeInfo(CodePointer))^.Kind)
end.
""", "TRUE FALSE\ntkFloat TDistinct\nTPoint LongInt\ntkPointer\n")


def test_character_pointers(compiler, work):
    check(compiler, work, """
program CharacterPointers;
{$codepage utf8}
var p: PWideChar; buf: array[0..3] of WideChar = 'A🌍';
    narrow: array[0..2] of Char = 'abc';
    w: WideString; s: AnsiString; i: Integer;
begin
  p := PWideChar('A🌍'#0'z');
  for i := 1 to 128 do w := WideString('reuse');
  WriteLn(WideCharToString(p), ' ', Ord(p[1]), ' ', Ord(p[2]), ' ', p[4]);
  WriteLn(Length(WideString('🌍')), ' ', Length('🌍'), ' ', Length(AnsiString('🌍')));
  WriteLn(StrLen(p), ' ', StrLen(buf), ' ', StrLen(narrow), ' ', StrLen('abc'));
  WriteLn(StrComp(p, buf), ' ', StrComp(narrow, 'abc'));
  WriteLn(PWideChar(#$D83C#$DF0D), ' ', PChar(Chr(65)), ' ', UpCase('mixed Case'));
  WriteLn(Ord('Ж'), ' ', Ord(Succ('Ж')), ' ', StringOfChar('Ж', 2));
  SetString(w, PAnsiChar('Жмф'), 2);
  SetString(s, 'abc', 2);
  WriteLn(s, ' ', w);
  w := PWideChar(nil);
  s := PAnsiChar(nil);
  WriteLn(Length(w), ' ', Length(s), ' ', WideCharToString(nil) = '')
end.
""", "A🌍 55356 57101 z\n2 2 4\n3 3 3 3\n0 0\n🌍 A MIXED CASE\n1046 1047 ЖЖ\nab Ж\n0 0 TRUE\n")


def test_code_pages(compiler, work):
    check(compiler, work, """
program CodePages;
{$codepage utf8}
var raw, aliasName: AnsiString; w: UnicodeString; saved: TSystemCodePage;
begin
  saved := DefaultSystemCodePage;
  SetMultiByteConversionCodePage(1252);
  raw := #$D2#$E5#$F1#$F2;
  aliasName := raw;
  SetCodePage(RawByteString(raw), 1251, False);
  w := UnicodeString(raw);
  WriteLn(StringCodePage(raw), ' ', StringCodePage(aliasName), ' ', w);
  SetCodePage(raw, CP_UTF8);
  WriteLn(StringCodePage(raw), ' ', Length(raw), ' ', UTF8Encode(w) = raw);
  SetCodePage(raw, 1251);
  WriteLn(Length(raw), ' ', Ord(raw[1]), ' ', Ord(raw[4]));
  SetMultiByteConversionCodePage(saved)
end.
""", "1251 65001 Тест\n65001 8 TRUE\n4 210 242\n")


def test_random_int64(compiler, work):
    check(compiler, work, """
program WideRandom;
var n: Int64;
begin
  n := Int64(1) shl 32 + 1024;
  RandSeed := 33;
  WriteLn(SizeOf(Random(n)), ' ', Random(n));
  RandSeed := 33;
  WriteLn(SizeOf(Random(1024)), ' ', Random(1024))
end.
""", "8 36\n4 36\n")
