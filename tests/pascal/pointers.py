from pascal.support import check, reject


MODES = ("-Mdelphi", "-Mobjfpc")


def test_pointer_string_mode(compiler, work):
    check(compiler, work, """
program StringPointers;
{$mode objfpc}{$H-}
type PLocal = ^String;
const Buffer: String = 'short';
      Addr: PLocal = PLocal(@Buffer);
{$H+}
type PLong = ^String;
var Text: String; Ptr: PLong;
begin
  Text := 'long'; Ptr := @Text;
  WriteLn(SizeOf(Addr^), ' ', Addr^, ' ', SizeOf(Ptr^), ' ', Ptr^);
  Addr^[1] := 'S';
  WriteLn(Buffer)
end.
""", "256 short 8 long\nShort\n")


def test_pointer_switches(compiler, work):
    files = {"cells.pas": """
unit Cells;
interface
type
  {$POINTERMATH OFF}
  PPlain = ^Integer;
  {$POINTERMATH ON}
  PCell = ^Integer;
implementation
end.
"""}
    source = """
program Index;
uses Cells;
{$POINTERMATH OFF}
type PAlias = PCell;
var
  A: array[0..3] of Integer;
  P: PAlias;
  Q: PPlain;
begin
  Q := @A[0];
  Inc(Q);
  Q^ := 2;
  {$PUSH}{$POINTERMATH ON}
  Q[1] := 4;
  Q := 2 + Q;
  {$POP}
  Q^ := 8;
  P := @A[0];
  P[0] := 1;
  P := P + 3;
  WriteLn((P - 3)^, ' ', P[-2], ' ', P[-1], ' ', P^)
end.
"""
    for mode in MODES:
        check(compiler, work, source, "1 2 4 8\n", files=files, flags=[mode, "--separate"])
        for expr in ("Q + 1", "1 + Q", "Q - 1", "Q[0]"):
            reject(compiler, work, source.replace("Q^ := 8", f"WriteLn(SizeOf({expr}))"),
                   "requires {$POINTERMATH ON}", files=files, flags=[mode])
    defaults = """
program DefaultMath;
type PValue = ^Integer;
var A: array[0..1] of Integer; P: PValue;
begin P := @A[0]; P[1] := 42; WriteLn((P + 1)^) end.
"""
    reject(compiler, work, defaults, "requires {$POINTERMATH ON}", flags=["-Mdelphi"])
    check(compiler, work, defaults, "42\n", flags=["-Mobjfpc"])


def test_pointer_relations(compiler, work):
    source = """
program Compare;
type
  {$POINTERMATH ON}
  PLeft = ^Integer;
  PRight = ^Word;
  {$POINTERMATH OFF}
var A: array[0..1] of Integer; P: PLeft; Q: PRight;
begin
  P := @A[0]; Q := PRight(@A[1]);
  if (P < Q) and (P <= Q) and (Q > P) and (Q >= P) then WriteLn(42)
end.
"""
    one = source.replace("PRight =", "{$POINTERMATH OFF} PRight =")
    active = one.replace("begin", "begin {$POINTERMATH ON}")
    check(compiler, work, source, "42\n", flags=["-Mdelphi"])
    check(compiler, work, active, "42\n", flags=["-Mdelphi"])
    reject(compiler, work, one, "incompatible operands for '<'", flags=["-Mdelphi"])
    reject(compiler, work, active, "incompatible operands for '<'", flags=["-Mobjfpc"])
    for mode in MODES:
        for op in ("=", "<>", "-"):
            expr = f"WriteLn(P {op} Q)"
            reject(compiler, work, active.split("  if")[0] + expr + " end.",
                   f"incompatible operands for '{op}'", flags=[mode])


def test_pointer_difference(compiler, work):
    source = """
program Distance;
{$POINTERMATH ON}
var A: array[1..4] of Integer; P: PInteger; Q: Pointer;
begin
  P := @A[1]; Q := @A[4];
  WriteLn(P - Q, ' ', Q - P, ' ', (P + 3) - P);
  {$T-}
  WriteLn(@A[4] - @A[1], ' ', P - @A[4], ' ', @A[4] - P);
  WriteLn(PtrInt(@A[1] + 1) - PtrInt(P), ' ', PtrInt(PInteger(@A[1]) + 1) - PtrInt(P));
  {$T+}
  WriteLn(@A[4] - @A[1], ' ', P - @A[4], ' ', @A[4] - P);
  WriteLn(PtrInt(@A[1] + 1) - PtrInt(P));
  WriteLn(PInteger(16) - nil, ' ', nil - PInteger(16), ' ', nil - nil)
end.
"""
    for mode in MODES:
        check(compiler, work, source, "-12 3 3\n12 -12 3\n1 4\n3 -3 3\n4\n16 -4 0\n", flags=[mode])
        for expr in ("Q[0]", "(@A[1])[0]"):
            reject(compiler, work, source.replace("{$T-}", "{$T-} WriteLn(" + expr + ");"),
                   "cannot index an untyped pointer", flags=[mode])


def test_function_result_address(compiler, work):
    check(compiler, work, """
program ResultAddress;
{$mode objfpc}
type TCell = class Value: Integer end;
var C: TCell; P,Q: PInteger;
function Cell: TCell;
begin Result := C end;
function Slot: PInteger;
begin Result := @C.Value end;
begin
  C := TCell.Create;
  P := @Cell.Value;
  Q := @Slot^;
  P^ := 37;
  WriteLn(Q^,' ',P = Q);
  C.Free
end.
""", "37 TRUE\n")


def test_pointer_dereference(compiler, work):
    template = """
program Columns;
%s
{$POINTERMATH ON}
type
  TRow = array[1..3] of Integer;
  PRow = ^TRow;
  TPoint = record X: Integer end;
var A: array[0..1] of TRow; P: PRow; R: ^TPoint; Point: TPoint;
begin
  P := @A[0]; R := @Point;
  %s
  WriteLn(SizeOf(P[1]), ' ', A[0,2], ' ', A[1,2], ' ', Point.X)
end.
"""
    auto = "P[2] := 5; R.X := 7;"
    explicit = "P[1,2] := 6; R^.X := 8;"
    for mode in MODES:
        on = "" if mode == "-Mdelphi" else "{$MODESWITCH AUTODEREF}"
        off = "{$MODESWITCH AUTODEREF-}" if mode == "-Mdelphi" else ""
        check(compiler, work, template % (on, auto), "4 5 0 7\n", flags=[mode])
        check(compiler, work, template % (off, explicit), "12 0 6 8\n", flags=[mode])
        reject(compiler, work, template % (off, "R.X := 7;"), "unknown member", flags=[mode])


def test_pointer_exceptions(compiler, work):
    source = """
program Characters;
{$POINTERMATH OFF}
type PCode = ^Char; PWide = ^WideChar;
var A: array[0..1] of Char; W: array[0..1] of WideChar;
    P: PCode; Q: PWide; B: PByte;
begin
  P := @A[0]; Q := @W[0]; B := PByte(P);
  P[0] := 'a'; (P + 1)^ := 'b'; Q[1] := WideChar(99);
  WriteLn(P[1], ' ', Ord(Q[1]), ' ', B[0])
end.
"""
    for mode in MODES:
        check(compiler, work, source, "b 99 97\n", flags=[mode])
        for expr in ("P + 1", "P - P", "P < P"):
            reject(compiler, work, "program Ops; {$X-} var P: PInteger; begin "
                   f"WriteLn(SizeOf({expr})) end.", "requires extended syntax", flags=[mode])


def test_nil_checks(compiler, work):
    files = {"Access.pas": """
unit Access;
{$mode objfpc}
interface
function ReadInt(P: PInteger): Integer;
implementation
function ReadInt(P: PInteger): Integer; begin Result := P^ end;
end.
"""}
    source = """
program NilAccess;
{$mode objfpc}{$H+}
uses SysUtils, Access;
type
  TObj = class
    X: Integer;
    function Safe: Boolean;
    function Get: Integer; virtual;
  end;
  PNode = ^TNode;
  TNode = record X,Y: Integer; Next: PNode end;
function TObj.Safe: Boolean; begin Result := Self = nil end;
function TObj.Get: Integer; begin Result := X end;
var P: PInteger; O: TObj; R: PNode; N: Integer; Proc: procedure;
function Produce: Integer; begin P := @N; Result := 77 end;
function Rhs: Integer; begin Write('rhs '); Result := 1 end;
begin
  P := PInteger(PtrUInt(ParamCount)); O := TObj(P); R := PNode(P);
  WriteLn(@P^ = nil, ' ', PtrUInt(@R^.Y), ' ', PtrUInt(@P[3]), ' ', O.Safe);
  O.Free;
  try
    try WriteLn(ReadInt(P)) finally Write('clean ') end
  except on E:EAccessViolation do WriteLn(E.Message) end;
  try P^ := Rhs except on E:EAccessViolation do WriteLn('write') end;
  try WriteLn(P[3]) except on E:EAccessViolation do WriteLn('index') end;
  try WriteLn(PtrUInt(@R^.Next^.Y)) except on E:EAccessViolation do WriteLn('nested') end;
  try WriteLn(O.X) except on E:EAccessViolation do WriteLn('field') end;
  try WriteLn(O.Get) except on E:EAccessViolation do WriteLn('virtual') end;
  try Proc() except on E:EAccessViolation do WriteLn('proc') end;
  FillChar(P^, 0, 0); Move(P^, P^, 0); WriteLn(IndexByte(P^, 0, 42));
  try FillChar(P^, 1, 0) except on E:EAccessViolation do WriteLn('fill') end;
  P^ := Produce;
  WriteLn(N, ' ', ReadInt(P))
end.
"""
    expected = ("TRUE 4 12 TRUE\nclean Access violation\nrhs write\nindex\nnested\n"
                "field\nvirtual\nproc\n-1\nfill\n77 77\n")
    for flags in (("--check-nil",), ("--check-nil", "--separate")):
        check(compiler, work, source, expected, files=files, flags=flags)


def test_nil_without_sysutils(compiler, work):
    check(compiler, work, "program NilRead; var P: PInteger; begin WriteLn(P^) end.",
          flags=("--check-nil",), status=216, stderr="Access violation\n")


def test_nil_address_and_access(compiler, work):
    source = """
program Addresses;
{$mode delphi}{$delphiorder on}{$pointermath on}
uses SysUtils;
type TNode = record
  X,Y: Integer;
  Fixed: array[1..3] of Integer;
  Data: array of Integer;
end;
var P: PInteger; R: ^TNode; Calls: Integer;
function Index: Integer; begin Inc(Calls); Result := 1 end;
begin
  P := PInteger(PtrUInt(ParamCount)); R := Pointer(P);
  WriteLn(PtrUInt(@P[Index]), ' ', PtrUInt(@R^.Fixed[Index]), ' ', Calls);
  try WriteLn(PtrUInt(@R^.Data[1])) except on E:EAccessViolation do WriteLn('handle') end;
  try FillChar(R^.Y, 1, 0) except on E:EAccessViolation do WriteLn('offset') end;
  try WriteLn(InterlockedIncrement(P^)) except on E:EAccessViolation do WriteLn('atomic') end
end.
"""
    check(compiler, work, source, "4 8 2\nhandle\noffset\natomic\n", flags=("--check-nil",))


def test_pointer_constants(compiler, work):
    source = """
program Positions;
const
  Limit = PtrInt(PInteger(16) + 1);
  Before = Ord(Pointer(-1) < Pointer(16));
  Equal = Ord(PInteger(16) + 2 = PInteger(24));
type TBuffer = array[Before..Limit - Equal] of Byte;
begin WriteLn(SizeOf(TBuffer)) end.
"""
    for mode in MODES:
        check(compiler, work, source, "20\n", flags=[mode])
        reject(compiler, work, source.replace("PtrInt(PInteger(16) + 1)", "PInteger(16) - nil"),
               "expected a constant expression", flags=[mode])


def test_pointer_array_argument(compiler, work):
    source = """
program Data;
procedure Use(P: PInteger); overload;
begin WriteLn(P^) end;
procedure Use(N: Integer); overload;
begin WriteLn(N) end;
var A: array[0..2] of Integer; Q: PInteger;
begin
  Q := A;
  Q^ := 42;
  Use(A)
end.
"""
    for mode in MODES:
        check(compiler, work, source, "42\n", flags=[mode])
        invalid = source.replace("0..2", "1..2")
        reject(compiler, work, invalid, "incompatible types", flags=[mode])
        reject(compiler, work, invalid.replace("Q := A", "Q := @A[1]"),
               "no matching overload", flags=[mode])


def test_string_pointer_casts(compiler, work):
    # Cross-width pointer casts expose raw storage. Only same-width casts
    # replace nil with a pointer to a terminator.
    source = """
program Casts;
type
  PBytes = ^TBytes;
  TBytes = array[0..15] of Byte;
  TName = type WideString;
const
  Fixed: WideString = 'Hull';
var
  W, E: WideString;
  U: UnicodeString;
  A, B: AnsiString;
  N: TName;

procedure Dump(P: Pointer; Count: Integer);
var
  I: Integer;
begin
  for I := 0 to Count - 1 do Write(PBytes(P)^[I], ' ');
  WriteLn;
end;

function Get: WideString;
begin
  Result := W + 'x';
end;

function Same(P, Q: PAnsiChar; Count: Integer): Boolean;
begin
  while (Count > 0) and (P^ = Q^) do begin Inc(P); Inc(Q); Dec(Count) end;
  Result := Count = 0;
end;

begin
  W := 'Hull'; U := W; A := 'Hull'; N := W; E := ''; B := '';
  Dump(PAnsiChar(W), 10);
  Dump(PAnsiChar(U), 10);
  Dump(PAnsiChar(N), 10);
  Dump(PAnsiChar(Fixed), 10);
  Dump(PAnsiChar(Get), 12);
  Dump(PAnsiChar(WideString(A)), 10);
  Dump(PAnsiChar(AnsiString(W)), 5);
  Dump(PAnsiChar('Hull'), 5);
  Dump(PWideChar(W), 10);
  Dump(PWideChar(A), 5);
  WriteLn(Same(PAnsiChar(W), PAnsiChar(Fixed), 8), ' ', Same(PAnsiChar(W), PAnsiChar(A), 4));
  WriteLn(PAnsiChar(E) = nil, ' ', PWideChar(E) = nil, ' ', PWideChar(B) = nil, ' ', PAnsiChar(B) = nil);
end.
"""
    wide = "72 0 117 0 108 0 108 0 "
    narrow = "72 117 108 108 0 \n"
    expected = (wide + "0 0 \n") * 4 + wide + "120 0 0 0 \n" + wide + "0 0 \n" + narrow * 2 \
        + wide + "0 0 \n" + narrow + "TRUE FALSE\nTRUE FALSE TRUE FALSE\n"
    for mode in MODES:
        check(compiler, work, source, expected, flags=(mode,))
    reject(compiler, work, """
program Short;
var
  S: ShortString;
  P: PAnsiChar;
begin
  S := 'Hull';
  P := PAnsiChar(S)
end.
""", "expected 'pchar' but got 'shortstring'")


def test_library_routine_address(compiler, work):
    # Calling through a variable requires the exact parameter and result types.
    source = """
program LibraryAddress;
{$mode objfpc}{$H+}
uses SysUtils, DateUtils, Math;
type
  TParse = function(const S: AnsiString; out I: LongInt): Boolean;
  TTime = function(const Value: TDateTime; UTC: Boolean): Int64;
  TMakeDate = function(Y,M,D: Word; out Value: TDateTime): Boolean;
  TFloatTest = function(const V: Single): Boolean;
var Parse: TParse; ToTime: TTime; MakeDate: TMakeDate; IsBad: TFloatTest;
    I: LongInt; Stamp: TDateTime;
begin
  Parse := @TryStrToInt;
  ToTime := @DateTimeToUnix;
  MakeDate := @TryEncodeDate;
  IsBad := @IsNan;
  if Parse('42',I) and MakeDate(1970,1,2,Stamp) then
    WriteLn(I,' ',ToTime(Stamp,True),' ',IsBad(0.5))
end.
"""
    check(compiler, work, source, "42 86400 FALSE\n")
    check(compiler, work, source.replace("objfpc", "delphi"), "42 86400 FALSE\n", flags=("--separate",))


def test_addr(compiler, work):
    check(compiler, work, """
program Addresses;
{$mode objfpc}{$T+}
type TStep = function(X: Integer): Integer;
var A: array[0..1] of Integer; Step: TStep;
procedure Pick(P: Pointer); overload;
begin Write('P') end;
procedure Pick(P: PInteger); overload;
begin Write('I') end;
function Next(X: Integer): Integer; far; forward;
function Call(X: Integer): Integer; near;
begin Result := Next(X) end;
function Next(X: Integer): Integer;
begin Result := X+1 end;
procedure Shadow;
  function Addr(X: Integer): Integer;
  begin Result := X+2 end;
begin WriteLn(Addr(8)) end;
begin
  A[1] := 40;
  Pick(@A[1]);
  Pick(Addr(A[1]));
  Step := System.Addr(Call);
  WriteLn(' ', Step(PInteger(Addr(A[1]))^));
  Shadow
end.
""", "IP 41\n10\n")
    reject(compiler, work, "program Bad; begin WriteLn(Addr(3)) end.", "expected addressable expression")


def test_handle_casts(compiler, work):
    source = """
program Transfer;
{$mode objfpc}{$H+}
var
  A, B: AnsiString;
  Wide: UnicodeString;
  Items: array of Integer;
  P: Pointer;
procedure Take(var X: Pointer);
begin P := X; X := nil end;
begin
  A := Copy(ParamStr(1), 2, 4);
  Take(Pointer(A));
  Pointer(B) := P;
  WriteLn(Length(A), ' ', B);
  Wide := 'ok';
  P := Pointer(Wide);
  Pointer(Wide) := nil;
  Write(Length(Wide), ' ');
  Pointer(Wide) := P;
  WriteLn(Wide);
  SetLength(Items,2);
  Items[1] := 42;
  P := Pointer(Items);
  Pointer(Items) := nil;
  Write(Length(Items), ' ');
  Pointer(Items) := P;
  WriteLn(Items[1])
end.
"""
    check(compiler, work, source, "0 bcde\n0 ok\n0 42\n", args=("abcdef",))
    reject(compiler, work, source.replace("Pointer(B) := P", "PChar(B) := nil"),
           "expected writable assignment target")
    reject(compiler, work, source.replace("Pointer(B) := P", "Pointer(Copy(B, 1, 2)) := nil"),
           "expected writable assignment target")


def test_untyped_address_dereference(compiler, work):
    source = """
program Unaligned;
{$mode objfpc}{$T+}
var B: array[0..9] of Byte;
begin
  Int64(Addr(B[2])^) := $1234567876543210;
  WriteLn(B[2], ' ', B[9], ' ', Int64(Addr(B[2])^))
end.
"""
    expected = "16 18 1311768466852950544\n"
    check(compiler, work, source, expected)
    typed = source.replace("Addr(B[2])", "(@B[2])")
    reject(compiler, work, typed, "expected writable assignment target")
    check(compiler, work, typed.replace("$T+", "$T-"), expected)


def test_pointer_to_pchar(compiler, work):
    check(compiler, work, """
{$mode objfpc}
var Text: PChar; P: PPChar;
begin
  P := @Text;
  P^ := 'abc';
  WriteLn(Text, ' ', P^[1])
end.
""", "abc b\n")


def test_property_address(compiler, work):
    source = """
program PropertyAddr;
{$mode objfpc}{$H+}
type
 TCell = class
 private
   FValue: Integer;
   function GetValue: Integer;
 public
   property Value: Integer read FValue;
   property Other: Integer read GetValue;
 end;
function TCell.GetValue: Integer;
begin Result := FValue end;
var A: array[0..1] of TCell; P: PInteger;
begin
  A[1] := TCell.Create;
  P := @A[1].Value;
  P^ := 42;
  if P <> @(A[1].Value) then Halt(1);
  WriteLn(A[1].Value);
  A[1].Free
end.
"""
    check(compiler, work, source, "42\n")
    for expr in ("@A[1].Other", "@(-A[1].Value)"):
        reject(compiler, work, source.replace("@A[1].Value", expr), "expected addressable expression")
    reject(compiler, work, source.replace("P := @A[1].Value", "Inc(A[1].Value)"),
           "'inc' requires a variable")


def test_nested_property_write(compiler, work):
    check(compiler, work, """
program PropertyField;
{$mode objfpc}{$H+}{$modeswitch advancedrecords}
type
 TRecord = record
    X: Integer;
    property Value: Integer read X write X;
 end;
 TCell = class
 private
   FItem: TRecord;
 public
   property Item: TRecord read FItem;
 end;
var A: TCell;
begin
  A := TCell.Create;
  A.Item.Value := 42;
  WriteLn(A.Item.Value);
  A.Free
end.
""", "42\n")


def test_pointer_as_string(compiler, work):
    check(compiler, work, """
program PStringHandle;
{$mode objfpc}{$H+}
var S,T: AnsiString; P: Pointer;
procedure Grow(var A:Pointer);
begin SetLength(AnsiString(A),7); UniqueString(AnsiString(A)) end;
begin
  S := 'ab'#0'X';
  P := Pointer(S);
  T := AnsiString(P);
  WriteLn(Length(T));
  Pointer(S) := nil;
  Grow(P);
  Pointer(S) := P;
  WriteLn(Length(S),' ',Length(T));
end.
""", "4\n7 4\n")


def test_managed_storage_casts(compiler, work):
    source = """
program Handles;
{$mode objfpc}{$H+}
type TNames = array of AnsiString;
var Names, Shared, Saved: TNames; P: Pointer;
function Fetch: Pointer;
begin Result := P end;
procedure Replace(var Value);
begin AnsiString(Value)[1] := 'B' end;
begin
  SetLength(Names,1);
  Names[0] := 'box';
  P := Pointer(Names);
  Pointer(Names) := nil;
  Shared := P;
  Saved := TNames(Fetch());
  Replace(TNames(P)[0]);
  SetLength(TNames(P),2);
  TNames(P)[0] := 'new';
  Pointer(Names) := P;
  WriteLn(Length(Names), ' ', Names[0], ' ', Shared[0], ' ', Saved[0])
end.
"""
    check(compiler, work, source, "2 new Box Box\n")
    reject(compiler, work, source.replace("Shared := P", "Shared := PByte(P)"), "incompatible types")


def test_integer_handle_casts(compiler, work):
    source = """
program HandleBits;
{$mode objfpc}{$H+}
uses Types;
var A: TSingleDynArray; S: AnsiString; Saved: PtrUInt;
function Get: TSingleDynArray;
begin Result := A end;
begin
  S := 'hello';
  SetLength(A, 1);
  A[0] := 2.5;
  Saved := PtrUInt(A);
  WriteLn(PtrUInt(S) = PtrUInt(@S[1]), ' ', PtrInt(Get) = PtrInt(@A[0]));
  PtrUInt(A) := 0;
  WriteLn(Length(A));
  PtrUInt(A) := Saved;
  WriteLn(SizeOf(A[0]), ' ', A[0] * 2:0:0)
end.
"""
    check(compiler, work, source, "TRUE TRUE\n0\n4 5\n")
    reject(compiler, work, source.replace("Saved := PtrUInt(A)", "Saved := DWord(A)"), "incompatible types")


def test_string_alias_storage(compiler, work):
    check(compiler, work, """
program TextAliases;
{$mode objfpc}{$H+}
type TLabel = type ShortString;
     TText = type UnicodeString;
var LabelValue: ShortString; S, CopyOfS: UnicodeString;
begin
  LabelValue := 'one';
  TLabel(LabelValue)[1] := 'O';
  S := 'input';
  CopyOfS := S;
  TText(S)[1] := 'I';
  SetLength(TText(S), 2);
  WriteLn(LabelValue, ' ', S, ' ', CopyOfS)
end.
""", "One In input\n")


def test_string_handle_index(compiler, work):
    source = """
program IndexHandle;
{$mode objfpc}{$H+}
var S, T: AnsiString; P: Pointer; Calls: Integer;
function Slot: PPointer;
begin Inc(Calls); Result := @P end;
procedure Replace(var C: AnsiChar);
begin C := '!' end;
begin
  S := 'abc';
  UniqueString(S);
  P := Pointer(S);
  Pointer(S) := nil;
  T := AnsiString(P);
  AnsiString(Slot^)[1] := 'x';
  Replace(AnsiString(Slot^)[3]);
  Pointer(S) := P;
  P := nil;
  WriteLn(S, ' ', T, ' ', Calls)
end.
"""
    check(compiler, work, source, "xb! abc 2\n")
    checked = source.replace("{$H+}", "{$H+}{$R+}").replace("AnsiString", "UnicodeString").replace("AnsiChar", "WideChar")
    check(compiler, work, checked, "xb! abc 2\n", flags=("--separate",))
