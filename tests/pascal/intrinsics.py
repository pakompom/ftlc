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


def test_argument_vector(compiler, work):
    check(compiler, work, """
program CommandLine;
var Args: PPAnsiChar; Temp: PChar;
begin
  Args := System.ArgV;
  Temp := Args[1];
  Args[1] := Args[2];
  Args[2] := Temp;
  WriteLn(ArgC, ' ', ParamStr(1), ' ', ParamStr(2), ' ', ArgV[ArgC] = nil)
end.
""", "3 two one TRUE\n", args=("one", "two"))


def test_format_qualifier_order(compiler, work):
    check(compiler, work, """
program Qualifiers;
{$mode delphi}
var Trace, Width: Integer; S: array[0..1] of string; Field: function: Integer;
function Step(Id, Value: Integer): Integer;
begin Trace := 10*Trace + Id; Result := Value end;
function Number: Double;
begin Width := 6; Result := Step(1, 2) end;
function Digits: Integer;
begin Result := Step(3, 2) end;
begin
  Field := Digits;
  Write('[', Number:Step(2, 6):Field, ']');
  Writeln(Trace);
  Trace := 0;
  Str(Number:Step(2, 6):Digits, S[Step(4, 1)]);
  Writeln('[', S[1], ']', Trace);
  Width := 0;
  Writeln('[', Number:Width:2, ']')
end.
""", "[  2.00]123\n[  2.00]4321\n[  2.00]\n")


def test_write_str(compiler, work):
    source = """
program OutStr;
{$mode objfpc}{$H+}{$codepage utf8}
uses cwstring;
type TColor = (red, Green, Blue);
var Wide: UnicodeString; Dest: string; Col: TColor; T: string[6]; Trace: integer; A: array[0..1] of string;
function Step(I,V:Integer): Integer;
begin Trace := Trace*10+I; Result := V end;
function Number: Double;
begin Result := Step(2,7) end;
function Mutate: Integer;
begin Dest := 'new'; Result := Step(5,3) end;
begin
  Dest := 'old'; Col := Green;
  System.WriteStr(Dest, '[', Dest, '][', Col:8, '][', 42:5, '][', 2.5:5:2,']',False);
  Writeln(Dest);
  WriteStr(T, 'abc',42,'zdef'); Writeln('[',T,']');
  WriteStr(A[Step(1,1)], Number:Step(3,5):Step(4,2), Mutate);
  Writeln('[',A[1],'] ',Trace);
  Dest := 'old'; WriteStr(Dest, 'A', Dest, Mutate, Dest, 'B');
  Writeln(Dest);
  Wide := 'Ω'; WriteStr(Wide,Wide:3,'|',#$3B2:3);
  Writeln('[',Wide,']');
  Writeln('[','Ω':3,']')
end.
"""
    expected = """[old][Green   ][   42][ 2.50]FALSE
[abc42z]
[ 7.003] 12345
Aold3newB
[  Ω|  β]
[  Ω]
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, expected, flags=flags)


def test_intrinsic_values(compiler, work):
    check(compiler, work, """
program Values;
type TColor = (red, green, blue); TColors = set of TColor;
var Colors: TColors; Letters: set of Char; C: Char; N: Integer;
    Fixed: array[1..3] of Char = ('a', #0, 'b');
    Buffer: array[0..2] of Char = ('a', #0, 'b');
begin
  Val('42', N);
  Include(Colors, green);
  C := Chr(200);
  Include(Letters, C);
  Writeln(N, ' ', Low(TColors), ' ', High(Colors), ' ', green in Colors, ' ', C in Letters);
  Exclude(Letters, C);
  if C in Letters then Halt(1);
  Writeln('[', Fixed, '] [', Buffer, ']')
end.
""", "42 red blue TRUE TRUE\n[a\0b] [a]\n")


def test_intrinsic_argument_diagnostics(compiler, work):
    # These must fail before lowering, with a span in the original call.
    for call, bad, message in (
        ("WriteLn(Integer)", "Integer", "expected a value"),
        ("WriteLn(5:'x')", "'x'", "field width must be an integer"),
        ("WriteLn(5.5:6:False)", "False", "precision must be an integer"),
        ("WriteLn(F:8)", ":", "a file argument cannot"),
        ("DumpExceptionBacktrace(I)", "I", "'dumpexceptionbacktrace' requires a text file variable"),
        ("ReadLn(I:3)", ":", "formatting is only allowed"),
        ("Str(1, S:3)", ":", "formatting is only allowed"),
        ("WriteStr(S:3, 1)", ":", "formatting is only allowed"),
        ("WriteStr(I, 1)", "I", "WriteStr requires a string destination"),
        ("Call(5:12)", ":", "formatting is only allowed"),
        ("I := Succ(2:2)", ":", "formatting is only allowed"),
        ("I := Integer(2:4)", ":", "formatting is only allowed"),
        ("F := Default(TextFile)", "TextFile", "Default does not support"),
        ("{$C-} Assert(1)", "1", "Assert requires a Boolean"),
        ("{$C-} Assert(True, 2)", "2", "incompatible types"),
        ("{$C+} Assert('text')", "'text'", "Assert requires a Boolean"),
        ("SetLength(S, True)", "True", "'setlength' requires an integer"),
        ("Inc(I, 1.5)", "1.5", "'inc' requires an integer"),
        ("I := Random(False)", "False", "'random' requires an integer"),
        ("I := SarLongInt(1, True)", "True", "'sarlongint' requires an integer"),
        ("Include(A, other)", "other", "incompatible types"),
        ("Move(I, I, 1.5)", "1.5", "'move' requires an integer"),
        ("Delete(I, 1, 1)", "I", "Delete requires a string"),
        ("UniqueString(I)", "I", "UniqueString requires a managed string"),
    ):
        reject(compiler, work, f"""program Invalid;
type TFirst = (first, last); TSecond = (other, second);
var I: Integer; A: set of TFirst; F: TextFile; S: string;
procedure Call(X: Integer); begin end;
begin
  {call}
end.
""", f"main.pas:6:{3 + call.rindex(bad)}: error: {message}", flags=("--emit-cpp",))


def test_default_record_file(compiler, work):
    source = """program Defaults;
type TData = record F: TextFile end;
     TOuter = record Value: Integer; Items: array[1..2] of TData end;
var State: TOuter;
begin State := Default(TOuter); Writeln(State.Value) end.
"""
    check(compiler, work, source, "0\n", flags=("-Mdelphi",))
    reject(compiler, work, source, "Default does not support 'TOuter'", flags=("-Mobjfpc",))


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


def test_typed_input(compiler, work):
    reader = """
unit Reader;
interface
type Color = (Red, Green, Blue);
procedure ReadFields(var F: Text);
implementation
procedure ReadFields(var F: Text);
var A, B, C, D: Integer; K: Byte; V: Double; H: Color; W: WideChar; Ch: Char;
    Fixed: array[1..3] of Char; Buffer: array[0..2] of Char;
begin
  Read(F, A, B, C, D, K, V, H);
  WriteLn(A,' ',B,' ',C,' ',D,' ',K,' ',V:0:2,' ',H);
  WriteLn(Eoln(F), ' ', SeekEoln(F), ' ', Eoln(F));
  if SeekEof(F) then Halt(1);
  ReadLn(F, Fixed, Buffer, Ch);
  WriteLn('[', Fixed, '] [', Buffer, '] ', Ch);
  ReadLn(F, W, Ch);
  WriteLn(Ord(W), ' ', Ch, ' ', Eof(F));
  Read(F, Ch, A);
  WriteLn(Ord(Ch), ' ', A)
end;
end.
"""
    source = """
program TypedInput;
uses cwstring, Reader;
var F: Text;
begin
  Assign(F, 'fields.txt');
  Reset(F);
  ReadFields(F);
  Close(F)
end.
"""
    files = {"Reader.pas": reader,
             "fields.txt": "$ff %101 &7 0xAB 258 1.25e1 grEEn \t\r\n\n  abcdxyz\réQ\n"}
    for flags in ((), ("--separate",)):
        check(compiler, work, source,
              "255 5 7 171 2 12.50 Green\nFALSE TRUE TRUE\n[abc] [dx] z\n233 Q TRUE\n26 0\n",
              files=files, flags=flags)


def test_wide_input_initialization(compiler, work):
    reader = """
unit BeforeReader;
interface
procedure ShowInput;
implementation
procedure ShowInput;
var F: Text; W: WideChar; C: Char;
begin
  Assign(F,'letters.txt');
  Reset(F);
  Read(F,W,C);
  Close(F);
  WriteLn(Ord(W),' ',Ord(C))
end;
initialization
  ShowInput
end.
"""
    check(compiler, work, """
program Ordering;
uses BeforeReader, {$ifdef darwin}IOSXWStr{$else}CWString{$endif};
begin ShowInput end.
""", "195 169\n233 33\n", flags=("--separate",),
          files={"beforereader.pas": reader, "letters.txt": "é!"})


def test_input_status(compiler, work):
    check(compiler, work, """
program Status;
uses SysUtils;
var F: Text; I, J, Code: Integer; B: Byte; Done: Boolean; N: Int64;
begin
  Assign(F,'data.txt');
  {$I-}
  Flush(F);
  Code := IOResult;
  WriteLn(Code);
  Rewrite(F);
  WriteLn(F, '42xyz 7');
  WriteLn(F, '256');
  WriteLn(F, 'x y');
  Done := Eof(F);
  Code := IOResult;
  WriteLn(Done, ' ', Code);
  Reset(F);
  Write(F, 66);
  Close(F);
  Code := IOResult;
  WriteLn(Code);
  I := 1; J := 2;
  ReadLn(F,I,J);
  Code := IOResult;
  WriteLn(I,' ',J,' ',Code);
  ReadLn(F,I);
  WriteLn(I);
  {$I+}{$R+}
  B := 17;
  try ReadLn(F,B); Halt(1) except on ERangeError do WriteLn('range ',B) end;
  I := 42; N := 42;
  try Read(F,I) except on E:EInOutError do WriteLn(I, ' ', E.ErrorCode) end;
  try Read(F,N) except on E:EInOutError do WriteLn(N, ' ', E.ErrorCode) end;
  {$I-} Flush(F); {$I+}
  try ReadLn(F) except on E:EInOutError do WriteLn(E.ErrorCode, ' ', IOResult, ' ', SizeOf(IOResult)) end;
  Close(F)
end.
""", "103\nTRUE 104\n105\n0 0 106\n7\nrange 17\n42 106\n0 106\n105 0 2\n")
    reject(compiler, work, "var B: Boolean; begin Read(B) end.", "cannot read value of type")
    reject(compiler, work, "var F: File; begin SeekEof(F) end.", "requires a text file variable")


def test_word_memory(compiler, work):
    check(compiler, work, """
program WordMemory;
var A, B: array[0..31] of Byte;
begin
  FillChar(A,SizeOf(A),0);
  FillByte(B,SizeOf(B),0);
  FillWord(A[1],3,$0100);
  FillDWord(B[1],1,$00ff00ff);
  WriteLn(CompareWord(A[1],B[1],2),' ',CompareByte(A[1],B[1],2),' ',CompareDWord(B[1],A[1],1));
  WriteLn(IndexWord(A[1],3,256),' ',IndexByte(A[1],6,1),' ',IndexByte(A[1],6,2));
  FillQWord(B[1],2,High(QWord));
  WriteLn(IndexQWord(B[1],3,0),' ',IndexWord(B[1],8,0),' ',IndexDWord(B[1],5,0));
  FillWord(B[4],2,65);
  WriteLn(IndexChar(B,SizeOf(B),'A'),' ',IndexChar(B,8,WideChar(65)));
  WriteLn(CompareChar(B,B,4),' ', CompareByte(B,B,0))
end.
""", "1 -1 -1\n0 1 -1\n2 -1 4\n4 2\n0 0\n")
    reject(compiler, work, "var W: Word; begin FillWord(W,1,True) end.", "incompatible types")
    reject(compiler, work, "var B: Byte; begin IndexByte(B,1,'X') end.", "incompatible types")


def test_exchange64(compiler, work):
    check(compiler, work, """
program Exchange64;
{$mode objfpc}{$R+}{$Q+}
var I: Int64; U: QWord; P: Pointer;
begin
  I := -123;
  WriteLn(InterlockedCompareExchange64(I,-1,124),' ',I);
  WriteLn(InterlockedCompareExchange64(I,-1,-123),' ',I);
  U := High(QWord);
  WriteLn(InterlockedIncrement64(U),' ',InterlockedDecrement64(U));
  WriteLn(InterlockedExchange64(U,5),' ',InterlockedExchangeAdd64(U,7),' ',U);
  WriteLn(InterlockedCompareExchange64(U,High(QWord),12),' ',U);
  P := @I;
  WriteLn(InterlockedCompareExchangePointer(P,@U,nil)=@I,' ',P=@I);
  WriteLn(InterlockedCompareExchangePointer(P,nil,@I)=@I,' ',P=nil)
end.
""", """-123 -123
-123 -1
0 18446744073709551615
18446744073709551615 5 12
12 18446744073709551615
TRUE TRUE
TRUE TRUE
""")


def test_index_sentinel(compiler, work):
    check(compiler, work, """
program Search;
var Buf: array[0..63] of Byte;
procedure Check(N: SizeInt);
begin
  WriteLn(IndexByte(Buf[1],N,42),' ',IndexWord(Buf[1],N,42),' ',
          IndexDWord(Buf[1],N,42),' ',IndexQWord(Buf[1],N,42));
  WriteLn(IndexChar(Buf[1],N,'*'),' ',IndexChar(Buf[1],N,WideChar(42)))
end;
begin
  FillChar(Buf,SizeOf(Buf),0);
  Buf[17] := 42;
  Check(3); Check(-1);
  WriteLn(IndexByte(PByte(nil)^,0,42))
end.
""", """-1 -1 -1 2
-1 -1
16 8 4 2
16 8
-1
""")


def test_constructor_bounds(compiler, work):
    check(compiler, work, """
program Bounds;
type Color = (Red, Green, Blue); Index = 2..5;
     Fixed = array[Index] of Byte; Subset = set of Green..Blue;
const Colors = [Green, Blue];
var S: string[15];
function Element: Integer;
begin Halt(99) end;
begin
  WriteLn(High([1,2]),' ',High([1..3]),' ',Low([1,2]),' ',Length([Element,Element]));
  WriteLn(High([]),' ', Low([]),' ', Length([]),' ',Length([1,1]));
  WriteLn(High([Red,Blue]),' ',High([Red..Green]),' ',Low(Colors),' ',Low(Subset));
  WriteLn(SizeOf(High(Fixed)), SizeOf(High([1,2])), SizeOf(High([1..3])), SizeOf(Length(S)))
end.
""", "1 255 0 2\n-1 0 0 2\n1 Blue Red Green\n1411\n")
    reject(compiler, work, "begin WriteLn(Length([1..3])) end.", "invalid argument for 'length'")


def test_unaligned(compiler, work):
    check(compiler, work, """
program PackedAccess;
{$mode objfpc}{$H+}
type
  TPair = packed record X,Y: Word end;
  PPair = ^TPair;
var
  Buf: array[0..11] of Byte;
  Writes: Integer;
  Pair: TPair;
function AtOffset: PLongWord;
begin
  Inc(Writes);
  Result := @Buf[1]
end;
begin
  FillChar(Buf,SizeOf(Buf),0);
  Unaligned(AtOffset^) := $12345678;
  Inc(Unaligned(PLongWord(@Buf[1])^));
  WriteLn(Writes, ' ', Unaligned(PWord(@Buf[1])^), ' ', Unaligned(PWord(@Buf[3])^));
  Pair := Unaligned(PPair(@Buf[1])^);
  Unaligned(PPair(@Buf[5])^) := Pair;
  WriteLn(Pair.X, ' ', Pair.Y, ' ', Unaligned(PLongWord(@Buf[5])^));
end.
""", "1 22137 4660\n22137 4660 305419897\n")
    reject(compiler, work, "program Bad; var I: Integer; begin Write(Unaligned(I+1)) end.",
           "Unaligned requires a variable")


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
procedure Unevaluated;
begin Halt(99) end;
begin
  WriteLn(TypeInfo(TAlias) = TypeInfo(Double), ' ', TypeInfo(TDistinct) = TypeInfo(Double));
  info := TypeInfo(TDistinct);
  WriteLn(info^.Kind, ' ', info^.Name);
  WriteLn(GetTypeName(TypeInfo(TPoint)), ' ', GetTypeName(TypeInfo(Integer)));
  WriteLn(PTypeInfo(TypeInfo(CodePointer))^.Kind);
  info := TypeInfo(Unevaluated);
  WriteLn(info^.Kind, ' ', info^.Name, ' ', SizeOf(Unevaluated()))
end.
""", "TRUE FALSE\ntkFloat TDistinct\nTPoint LongInt\ntkPointer\ntkInteger $void 0\n")


def test_utf8_codepoint_length(compiler, work):
    check(compiler, work, """
program PointLen;
{$mode objfpc}{$H+}
procedure Check(const S: RawByteString);
var P: PAnsiChar;
begin
  P := PAnsiChar(S);
  WriteLn(Utf8CodePointLen(P,Length(S),False), ' ', Utf8CodePointLen(P,Length(S),True))
end;
begin
  Check('');
  Check(#0);
  Check('e'#$cc#$81#$e2#$83#$a3'!');
  Check(#$e0#$a4#$95#$e0#$a4#$be);
  Check(#$f0#$9f#$91#$8d'B');
  Check(#$c2#$a2#$cc);
  Check(#$f0#$90);
  Check(#$f0#$90'x');
  Check(#$e0#$80#$80);
  Check(#$f4#$90#$80#$80);
  Check(#$80)
end.
""", "0 0\n1 1\n1 6\n3 6\n4 4\n2 0\n0 0\n-3 -3\n-3 -3\n-4 -4\n-1 -1\n")


def test_utf8_pointer_conversions(compiler, work):
    check(compiler, work, """
program Convert;
{$mode objfpc}
var
  Buf: array[0..3] of WideChar;
  Text: array[0..7] of AnsiChar;
  S: PAnsiChar;
  N: SizeInt;
begin
  S := 'A'#$C3#$A9#0'Z';
  WriteLn(Utf8ToUnicode(nil, S, 0), ' ', Utf8ToUnicode(@Buf[0], nil, 1));
  N := Utf8ToUnicode(@Buf[0], S, 1);
  WriteLn(N, ' ', Ord(Buf[0]));
  N := Utf8ToUnicode(@Buf[0], S, Length(Buf));
  WriteLn(N, ' ', Ord(Buf[1]), ' ', Ord(Buf[2]));
  N := UnicodeToUtf8(@Text[0], @Buf[0], Length(Text));
  WriteLn(N, ' ', Ord(Text[1]), ' ', Ord(Text[2]), ' ', Ord(Text[3]))
end.
""", "3 0\n1 0\n3 233 0\n4 195 169 0\n")


def test_character_pointers(compiler, work):
    check(compiler, work, """
program CharacterPointers;
{$codepage utf8}
uses SysUtils;
var p: PWideChar; buf: array[0..3] of WideChar = 'A🌍';
    narrow: array[0..3] of Char = 'abc';
    w: WideString; s: AnsiString; i: Integer;
begin
  p := PWideChar('A🌍'#0'z');
  for i := 1 to 128 do w := WideString('reuse');
  WriteLn(WideCharToString(p), ' ', Ord(p[1]), ' ', Ord(p[2]), ' ', p[4]);
  WriteLn(Length(WideString('🌍')), ' ', Length('🌍'), ' ', Length(AnsiString('🌍')));
  WriteLn(StrLen(p), ' ', StrLen(buf), ' ', StrLen(narrow), ' ', StrLen('abc'));
  WriteLn(StrComp(p, buf), ' ', StrComp('abc', 'abc'));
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


def test_type_inquiries_read_nothing(compiler, work):
    check(compiler, work, """program Inquiries;
{$mode objfpc}{$H+}
uses TypInfo;
procedure Run;
var S: string; N: Integer; P: PInteger;
begin
  WriteLn(IsManagedType(S), Ord(GetTypeKind(N)), SizeOf(N), IsManagedType(P^), Low(N) < 0)
end;
begin Run end.
""", "TRUE14FALSETRUE\n", flags=("-Werror",))


def test_integer_halves(compiler, work):
    check(compiler, work, """
program Halves;
{$if not declared(Lo) or not declared(Hi)}{$fatal missing intrinsic}{$endif}
const Tag = Lo($FFFA); A = Hi(Byte(25)); B = Lo(25);
      C = Hi(LongWord($12345678)); D = Lo(QWord($123456789A));
var X: Byte; Y: ShortInt; Z: Int64; N: Integer; F: function: Word;
function ReadWord: Word;
begin Inc(N); Result := $1234 end;
begin
  WriteLn(Tag, ' ', A, ' ', B, ' ', C, ' ', D);
  X := $AB; Y := -2; Z := -4;
  WriteLn(Lo(X), ' ', Hi(X), ' ', Lo(Y), ' ', Hi(Y), ' ', Lo(Z), ' ', Hi(Z));
  F := ReadWord;
  WriteLn(Lo(F), ' ', Hi(ReadWord), ' ', N)
end.
""", "250 1 25 4660 878082202\n11 10 254 255 4294967292 4294967295\n52 18 2\n")
    reject(compiler, work, "program bad; begin writeln(Lo('A')) end.", "expected an integer value")
