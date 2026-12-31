"""Type compatibility at assignments, operators and call boundaries."""

from pascal.support import check, reject


def test_numeric_overload_and_hard_cast(compiler, work):
    check(compiler, work, """
program Numeric;
uses Math;
var x: Single; y: Double;
begin
  x := 0.375;
  y := EnsureRange(x, 0, 1);
  Writeln(Round(y*1000), ' ', Round(EnsureRange(x*2, 0, 1)*1000));
  Writeln(Integer(x), ' ', Int64(y));
  Integer(x) := $3F800000;
  Writeln(Round(x))
end.
""", "375 750\n1052770304 4600427019358961664\n1\n")


def test_invalid_scalar_conversions(compiler, work):
    source = """program Invalid;
type TOne = (First, Second); TOther = (C, D);
var i: Integer; x: Double; b: Boolean; ch: Char; t: TOne; u: TOther;
begin %s end.
"""
    for statement in ["i := x", "b := 1", "ch := 65", "i := b", "x := ch", "t := u",
                      "i := Integer(x)", "x := Double(b)"]:
        reject(compiler, work, source % statement, "incompatible types")
    for statement in ["i := b + 1", "b := ch = 65", "b := t = u", "i := i + Integer",
                      "b := t in [C,D]", "i := i div b", "b := b + b"]:
        reject(compiler, work, source % statement, "incompatible operands")


def test_var_parameter_identity(compiler, work):
    source = """program References;
procedure SetValue(var n: Integer);
begin n := 42 end;
var n: Cardinal; f: Single;
begin %s end.
"""
    check(compiler, work, source % "SetValue(Integer(n)); Writeln(n)", "42\n")
    for arg in ["f", "n"]:
        reject(compiler, work, source % ("SetValue(%s)" % arg), "wrong variable type")
    reject(compiler, work, source % "SetValue(0)", "writable variable")
    reject(compiler, work, """program ConstAlias;
procedure Invalid(const n: Integer);
begin Cardinal(n) := 1 end;
begin end.
""", "read-only")


def test_array_index_identity(compiler, work):
    source = """program Indices;
{$R+}
type TIndex = (First, Last);
var m: array[TIndex] of Integer; chars: array[Char] of Integer; c: Char;
begin %s end.
"""
    check(compiler, work, source % """
      c := Char(200);
      m[Last] := 42;
      chars[c] := m[High(m)];
      Writeln(chars[Char(200)])
    """, "42\n")
    reject(compiler, work, source % "m[0] := 8", "incompatible index")
    reject(compiler, work, source % "chars[False] := 8", "incompatible index")
    reject(compiler, work, """program Bounds;
type A = array[1..3] of Integer; B = array[1..3] of Integer;
var x: A; y: B;
begin x := y end.
""", "incompatible types")


def test_fixed_array_compatibility(compiler, work):
    check(compiler, work, """
program Shape;
{$mode objfpc}
type A = array[0..3] of Boolean;
     B = array[0..3] of Boolean;
var X: A; Y: B; Rows: array[1..3,0..3] of Boolean;
procedure SetBit(var V: B);
begin V[1] := True end;
procedure Show(const V: array of A);
begin WriteLn(Length(V), ' ', V[0,1], ' ', V[0,2]) end;
begin
  SetBit(X);
  Y := X;
  Y[2] := True;
  Rows[1] := Y;
  Show(Rows);
  Show(Y)
end.
""", "3 TRUE TRUE\n1 TRUE TRUE\n")
    for other in ("array[1..4] of Boolean", "array[0..3] of Byte", "array[TIndex] of Boolean"):
        reject(compiler, work, f"""
{{$mode objfpc}}
type TIndex = (First, Second, Third, Last);
var X: array[0..3] of Boolean; Y: {other};
begin X := Y end.
""", "incompatible types")


def test_strong_array_aliases(compiler, work):
    source = """
program Alias;
{$mode objfpc}
type TRow = array[1..2] of Integer;
     TLine = type TRow;
     TList = array of Integer;
     TNumbers = type TList;
procedure Pick(const A: TRow); overload; begin Write('row ') end;
procedure Pick(const A: TLine); overload; begin Write('line ') end;
procedure Pick(const A: TList); overload; begin Write('list ') end;
procedure Pick(const A: TNumbers); overload; begin Write('numbers ') end;
var R: TRow; L: TLine; V: TList; N: TNumbers;
begin
  R[1] := 42;
  L := R;
  SetLength(N,1);
  V := N;
  Pick(R); Pick(L); Pick(V); Pick(N);
  WriteLn(L[1])
end.
"""
    check(compiler, work, source, "row line list numbers 42\n")
    reject(compiler, work, source.replace("objfpc", "delphi"), "incompatible types")


def test_array_code_pages(compiler, work):
    source = """
program ByteStrings;
{$mode objfpc}{$H+}
type
  TWords = array of AnsiString;
  TBytes = array of RawByteString;
  TUtf = array of UTF8String;
var W: TWords; R: TBytes; U: TUtf;
procedure Change(var A: TWords);
begin A[0] := 'changed' end;
procedure Show(const A: array of AnsiString);
begin WriteLn(A[0]) end;
begin
  SetLength(R,1);
  W := R;
  Change(R);
  Show(R);
  U := R;
  U[0] := 'same';
  WriteLn(W[0],' ',Pointer(U) = Pointer(R))
end.
"""
    check(compiler, work, source, "changed\nsame TRUE\n")
    reject(compiler, work, source.replace("U := R", "U := W"), "incompatible types")


def test_dynamic_array_identity(compiler, work):
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program Matrices;
{$mode objfpc}{$H+}
type
  TRows = array of array of Integer;
  TTable = array of array of Integer;
  TNames = array of string[8];
  generic TState<T> = class class var N: Integer; end;
procedure SetFirst(var A: TRows);
begin A[0,0] := 12 end;
var X: array of array of Integer;
    Y: TRows;
    Z: TTable;
    A: TNames;
    B: array of string[8];
begin
  SetLength(X, 1, 1);
  Y := X;
  Z := Y;
  SetFirst(Z);
  A := ['abc', 'xyz'];
  B := A;
  WriteLn(X[0,0], ' ', B[1]);
  specialize TState<TRows>.N := 1;
  specialize TState<TTable>.N := 2;
  WriteLn(specialize TState<TRows>.N, ' ', specialize TState<TTable>.N)
end.
""", "12 xyz\n1 2\n", flags=flags)
    for left, right in [("string[8]", "string[9]"), ("array of Integer", "array of Cardinal"),
                        ("TFirst", "TSecond")]:
        reject(compiler, work, f"""
program Incompatible;
type TFirst = record X: Integer end;
     TSecond = record X: Integer end;
var A: array of {left}; B: array of {right};
begin A := B end.
""", "incompatible types")


def test_pointer_and_method_types(compiler, work):
    source = """program Pointers;
type TFirst = class end; TSecond = class end;
     TCallback = procedure(x: Integer);
var p: PInteger; q: PSingle; i: Integer; a: TFirst; b: TSecond; cb: TCallback;
procedure NoParams; begin end;
begin %s end.
"""
    check(compiler, work, source % "q := @i; p := PInteger(q); p^ := 9; Writeln(i)", "9\n")
    for statement in ["p := q", "a := b", "p := a", "{$T+} q := @i"]:
        reject(compiler, work, source % statement, "incompatible types")
    reject(compiler, work, source % "cb := NoParams", "incompatible signature")
    reject(compiler, work, source % "if TFirst is TFirst then Halt(1)", "incompatible operands")
    for expr in ["a = b", "a < nil", "TFirst = TSecond", "a is TSecond"]:
        reject(compiler, work, source % ("if " + expr + " then Halt(1)"), "incompatible operands")


def test_untyped_constref(compiler, work):
    check(compiler, work, """
program ReadOnly;
{$mode objfpc}
type TReader = function(constref Data): Byte;
function First(constref Data): Byte;
begin Result := PByte(@Data)^ end;
function ForwardData(constref Data; Read: TReader): Byte;
begin Result := Read(Data) end;
var B: Byte;
begin
  B := 47;
  WriteLn(First(B), ' ', ForwardData(B, @First))
end.
""", "47 47\n")


def test_literal_element_address(compiler, work):
    source = """
program LiteralBytes;
{$mode objfpc}{$H+}
const Boundary = '<~>';
var I: Integer;
procedure Show(const Data);
begin WriteLn(PChar(@Data)[0], PChar(@Data)[1]) end;
begin
  Show(Boundary[1]);
  {$R+}
  I := 2;
  Show(Boundary[I]);
  WriteLn(PChar(@Boundary[1])[1])
end.
"""
    for flags in [(), ("--separate",)]:
        check(compiler, work, source, "<~\n~>\n~\n", flags=flags)
    reject(compiler, work, source.replace("Show(Boundary[1])", "Boundary[1] := 'x'"), "read-only")


def test_pointer_conversion_boundaries(compiler, work):
    source = """program Pointers;
var P: PChar; S: String; Bytes: array of Byte; Raw: Pointer;
procedure Use(const Data); begin end;
begin %s end.
"""
    check(compiler, work, source % "S := 'abc'; P := PChar(S); Use(S); WriteLn(P)", "abc\n")
    reject(compiler, work, source % "P := S", "incompatible types")
    reject(compiler, work, source % "Use(42)", "expected a variable for untyped parameter")
    for expr in ["Bytes < nil", "Bytes = Raw"]:
        reject(compiler, work, source % ("if " + expr + " then Halt(1)"), "incompatible operands")
    # Nothing would keep the array behind this constant alive.
    reject(compiler, work, """program Borrowed;
type TInts = array of Integer;
const P = PInteger(TInts([10, 20]));
begin end.
""", "expected a constant expression")
    for name in ("New", "Dispose"):
        reject(compiler, work, "program Bad; var P: ^Integer; begin %s(P, 1) end." % name,
               "expected a constructor or destructor call")


def test_fixed_character_arrays(compiler, work):
    check(compiler, work, """
program FixedText;
{$modeswitch out}{$modeswitch result}{$modeswitch exceptions}
type TCode = array[1..3] of Char;
function Init(out Code: TCode; Last: Char): Integer;
begin
  Code[1] := 'x';
  Code[2] := #0;
  Code[3] := Last;
  Result := Length(String(Code))
end;
var A,B: TCode; C: array[0..2] of Char;
begin
  Init(A,'a');
  Init(B,'b');
  C[0] := 'x'; C[1] := #0; C[2] := 'c';
  WriteLn(A = B, ' ', A < B, ' ', A = 'x', ' ', C = 'x');
  WriteLn(Length(String(A)), ' ', Length(String(C)))
end.
""", "FALSE TRUE FALSE TRUE\n3 1\n")


def test_character_array_bytes(compiler, work):
    for flag in ("-funsigned-char", "-fsigned-char"):
        check(compiler, work, """
program HeaderBytes;
{$mode objfpc}{$H+}
const Header: array[0..3] of AnsiChar = #$ff#$d8#0;
begin
  WriteLn(Ord(Header[0]), ' ', Ord(Header[1]), ' ', Ord(Header[2]), ' ', Ord(Header[3]))
end.
""", "255 216 0 0\n", flags=(flag,))


def test_copy_character_buffer(compiler, work):
    check(compiler, work, """
program CopyText;
{$mode objfpc}{$H+}
var
  Buf: packed array[0..4] of AnsiChar = 'abc'#0'd';
  Code: array[1..4] of Char = 'xy'#0'z';
  Wide: array[0..2] of WideChar = 'xyz';
  Long: array[0..255] of AnsiChar;
  Dyn: array of Char = ('a', 'b', 'c');
  S: String;
  Short: String[3] = 'xyz';
procedure Show(const A: array of Char);
begin WriteLn(Copy(A, 1, 2)[0]) end;
begin
  S := Copy(Buf, 2, 4);
  WriteLn(S, ' ', Copy(Buf, 2, 2) = S, ' ', Length(Copy(Buf, 4, 1)));
  WriteLn(Length(Copy(Code, 1, 4)), ' ', Copy(Code, 4, 1), ' ', Copy(Wide, 2, 2));
  WriteLn(SizeOf(Copy(Buf, 1, 2)), ' ', SizeOf(Copy(Long, 1, 2)), ' ', SizeOf(Copy(Short, 2, 2)));
  WriteLn(Copy(Short, 2, 2), ' ', Copy(Dyn, 1, 2)[0]);
  Show(Buf)
end.
""", "bc TRUE 0\n4 z yz\n256 8 256\nyz b\nb\n")


def test_text_to_character_array(compiler, work):
    check(compiler, work, """program Characters;
{$mode objfpc}{$H+}
type TName = array[0..5] of Char; TWideName = array[1..4] of WideChar;
var a: TName; w: TWideName; s: string; r: record Name: TName end;
procedure Show(const n: TName);
begin Writeln(n, ' ', Ord(n[5])) end;
begin
  FillChar(a, SizeOf(a), 'x');
  a := 'abc';
  Writeln(a, ' ', Ord(a[3]), Ord(a[5]));
  s := 'hello world';
  a := s;
  Writeln(a);
  a := 'q';
  Writeln(a, Ord(a[1]));
  r.Name := 'zz';
  Writeln(r.Name);
  w := 'wide';
  Writeln(w[4], Ord(w[1]));
  Show('literal')
end.
""", "abc 00\nhello \nq0\nzz\ne119\nlitera 97\n")
    reject(compiler, work, "program Bad; var a: array[0..3] of Char; begin a := 65 end.", "incompatible types")


def test_sized_booleans(compiler, work):
    check(compiler, work, """{$mode objfpc}
type TFlag = type Boolean; TMask = type LongBool;
var a: Boolean16; b: Boolean64; c: QWordBool; d: Boolean32; e: Boolean; w: Word;
    Flag: TFlag; Mask: TMask;
procedure P(x: Boolean); begin Write(x,' ') end;
begin
  a := True; b := a; c := b; d := not c; e := d;
  WriteLn(a, b, c, d, e, SizeOf(a), SizeOf(b), SizeOf(c), SizeOf(d)); w := Word(a); WriteLn(w, ' ', Ord(b), ' ', Ord(c), ' ', Ord(High(Boolean16)), ' ', Ord(High(QWordBool)));
  P(a); P(b and d); a := 3 > 4; if a or b then WriteLn('or'); if a = e then WriteLn('eq'); WriteLn(a and b, a xor b, Ord(Succ(a)));
  Flag := not e; Mask := Flag;
  WriteLn(Ord(Flag), ' ', Ord(Mask), ' ', Flag and Mask);
end.
""", """TRUETRUETRUEFALSEFALSE2884
1 1 -1 1 9223372036854775807
TRUE FALSE or
eq
FALSETRUE1
1 -1 TRUE
""")


def test_wide_text_from_integers(compiler, work):
    # Numbers and ASCII literals are written as UTF-16 directly.
    source = """
program WideNumbers;
{$mode delphi}
{$codepage utf8}
uses SysUtils;
var W: UnicodeString; I: Integer; Calls: Integer;
function Next: Integer; begin Inc(Calls); Result := Calls end;
begin
  W := IntToStr(Low(Int64)); WriteLn(W, ' ', Length(W));
  W := IntToStr(High(UInt64)); WriteLn(W);
  I := -5; W := 'a' + IntToStr(I) + 'b' + IntToStr(0); WriteLn(W, ' ', Length(W));
  W := 'n'; W := W + (AnsiString('<') + IntToStr(Next) + ',' + IntToStr(Next) + '>'); WriteLn(W);
  W := 'x' + IntToStr(7) + 'é'; WriteLn(Length(W), ' ', Ord(W[3]));
  W := W + ('' + IntToStr(I)); WriteLn(Length(W), ' ', W[5])
end.
"""
    check(compiler, work, source, "-9223372036854775808 20\n18446744073709551615\na-5b0 5\nn<1,2>\n3 233\n5 5\n")


def test_byte_string_ordinal_cast(compiler, work):
    source = """
program FileTags;
{$mode objfpc}{$H+}{$R+}
const Magic = 'BM';
begin
  WriteLn(Word(Magic),' ',LongWord('RIFF'),' ',LongInt('A'#0'X'#$80));
  WriteLn(SmallInt('A'#$FF),' ',QWord('ABCDEFGH'),' ',Ord(WideChar('BM')));
  WriteLn(Word(#$FF#$FF),' ',Word('é'))
end.
"""
    check(compiler, work, source, "19778 1179011410 -2141716415\n-191 5208208757389214273 19778\n65535 233\n")
    for expr in ("Word('ABC')", "Word(AnsiString('BM'))", "Word('B'+'M')", "Cardinal(#$100#$114)"):
        reject(compiler, work, source.replace("Word(Magic)", expr), "incompatible types")


def test_fixed_array_scalar_cast(compiler, work):
    check(compiler, work, """
program HardCasts;
type TBytes = packed array[1..4] of Byte;
function Bytes: TBytes;
begin
  Result[1] := 12;
  Result[2] := 1;
  Result[3] := 0;
  Result[4] := 0
end;
procedure Bump(var Value: Cardinal);
begin Inc(Value) end;
var A: TBytes;
begin
  A := Bytes;
  Bump(Cardinal(A));
  WriteLn(Cardinal(A), ' ', Cardinal(Bytes));
  Cardinal(A) := $3F800000;
  WriteLn(A[4], ' ', A[3], ' ', Single(A):0:1)
end.
""", "269 268\n63 128 1.0\n")
    reject(compiler, work, """
program WrongSize;
var A: array[0..3] of Byte;
begin WriteLn(Word(A)) end.
""", "incompatible types")


def test_var_short_string_checks(compiler, work):
    source = """
program ShortVar;
{$mode objfpc}
type
  TData = packed record
    Name: string[4];
    Guard: Byte
  end;
procedure Change(var S: ShortString); overload;
begin
  WriteLn(High(S), ' ', S);
  S[1] := 'B';
  S := Copy(S,1,2)
end;
procedure Change(var I: LongInt); overload;
begin Halt(5) end;
var X: TData;
begin
  X.Name := 'abcd';
  X.Guard := 42;
  {$ifopt V+}Halt(1);{$endif}
  Change(X.Name);
  WriteLn(X.Name, ' ', X.Guard);
  {$push}{$varstringchecks on}{$ifopt V-}Halt(2);{$endif}{$pop}
  Change(X.Name)
end.
"""
    check(compiler, work, source, "255 abcd\nBb 42\n255 Bb\n")
    reject(compiler, work, """
program Strict;
{$mode objfpc}{$V+}
procedure Change(var S: ShortString);
begin S := 'x' end;
var X: string[4];
begin Change(X) end.
""", "wrong variable type")
