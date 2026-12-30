"""Overload selection and compatibility of actual arguments."""

from pascal.support import check, reject


def test_overload_distances(compiler, work):
    check(compiler, work, """
program Choices;
function Width(N: Byte): Integer; overload; begin Result := 1 end;
function Width(N: Word): Integer; overload; begin Result := 2 end;
function Width(N: SmallInt): Integer; overload; begin Result := 3 end;
function Width(N: Integer): Integer; overload; begin Result := 4 end;
function Width(N: Cardinal): Integer; overload; begin Result := 5 end;
function Width(N: Int64): Integer; overload; begin Result := 6 end;
function Sign(N: Integer): Integer; overload; begin Result := 1 end;
function Sign(N: Cardinal): Integer; overload; begin Result := 2 end;
function Precision(A, B: Double): Integer; overload; begin Result := 2 end;
function Precision(A, B: Single): Integer; overload; begin Result := 1 end;
var B: Byte; S: ShortInt; F: Single; D: Double;
begin
  WriteLn(Width(1), Width(127), Width(128), Width(256), Width(32768), Width(65536),
          Width(-1), Width(2147483648), Width(Int64(1)));
  WriteLn(Sign(B), Sign(S), Sign(Word(1)), Sign(SmallInt(1)));
  WriteLn(Precision(F,F), Precision(F,D), Precision(F,0.123456789), Precision(F,1), Precision(F,1.0))
end.
""", "331324356\n2121\n12211\n")


def test_overload_ambiguity(compiler, work):
    source = """program Ties;
procedure Pick(%s); overload; begin end;
procedure Pick(%s); overload; begin end;
begin Pick(%s) end.
"""
    for args in [("A: Integer; B: Int64", "A: Int64; B: Integer", "1, 1"),
                 ("P: PByte", "P: PInteger", "nil"),
                 ("N: Integer", "N: Integer; M: Integer = 0", "1")]:
        reject(compiler, work, source % args, "ambiguous call to 'Pick' matches")
    reject(compiler, work, source % ("I: Integer", "D: Double", "True"), "no matching overload")


def test_overload_declaring_scope(compiler, work):
    source = """
program Resolve;
uses First, Second;
procedure Split(const X: Single; var A,B: Single); overload;
begin A := X; B := 8 end;
var V: Integer; S,A,B: Single; D,C,E: Double;
begin
  V := 1;
  Write(Pair(V), Pair(1), Pick(nil), Second.Pick(nil), PublicPick);
  S := 4; D := 6;
  Split(S,A,B);
  Split(D,C,E);
  WriteLn(Trunc(A), Trunc(B), Trunc(C), Trunc(E))
end.
"""
    files = {"first.pas": """
unit First;
interface
function Pair(X: Integer): Integer; overload;
function Pick(X: PInteger): Integer; overload;
procedure Split(X: Single; out A,B: Single); overload;
procedure Split(X: Double; out A,B: Double); overload;
implementation
function Pair(X: Integer): Integer; begin Result := 1 end;
function Pick(X: PInteger): Integer; begin Result := 2 end;
procedure Split(X: Single; out A,B: Single); begin A := 0; B := 0 end;
procedure Split(X: Double; out A,B: Double); begin A := X; B := 9 end;
end.
""", "second.pas": """
unit Second;
interface
function Pair(var X: Integer): Integer; overload;
function Pick(X: PByte): Integer; overload;
function PublicPick: Integer;
implementation
function Pair(var X: Integer): Integer; begin Result := 3 end;
function Pick(X: PByte): Integer; begin Result := 5 end;
function Pick(X: PWord): Integer; overload; begin Result := 7 end;
function PublicPick: Integer; begin Result := Pick(nil) end;
end.
"""}
    check(compiler, work, source, "315554869\n", files=files)
    check(compiler, work, source.replace("First, Second", "Second, First"),
          "112554869\n", flags=("--separate", "-Mobjfpc"))
    # A third scope introduces the name but has no viable candidate.
    # The two units have equal distance, so neither pointer type wins.
    reject(compiler, work, """
program Tie;
uses First, Second;
function Pick(X, Y: Integer): Integer; overload;
begin Result := 1 end;
begin WriteLn(Pick(nil)) end.
""", "ambiguous call to 'Pick'")


def test_overload_addresses(compiler, work):
    check(compiler, work, """
program Addresses;
type TBase = class end; TChild = class(TBase) end;
function Ptr(P: PInteger): Integer; overload; begin Result := 1 end;
function Ptr(P: Pointer): Integer; overload; begin Result := 2 end;
function Kind(C: TClass): Integer; overload; begin Result := 3 end;
function Kind(C: TBase): Integer; overload; begin Result := 4 end;
var I: Integer; Child: TChild;
begin
  WriteLn(Ptr(nil), {$T-}Ptr(@I), {$T+}Ptr(@I), Kind(TChild), Kind(Child))
end.
""", "22134\n")


def test_overload_open_arrays(compiler, work):
    check(compiler, work, """
program Arrays;
function Pick(const A: array of Integer): Integer; overload; begin Result := A[0] end;
function Pick(const A: array of Double): Integer; overload; begin Result := Round(A[0]) end;
procedure Bump(var A: array of Integer); begin Inc(A[0]) end;
procedure CopyOnly(A: array of Integer); begin A[0] := 0 end;
var I: Integer;
begin
  I := 41;
  Bump(I);
  CopyOnly(I);
  WriteLn(Pick([1, 2]), Pick([2.4, 1.0]), ' ', Pick(I))
end.
""", "12 42\n")


def test_overload_callbacks(compiler, work):
    check(compiler, work, """
program Callbacks;
type TNum = procedure(I: Integer); TText = procedure(S: String);
     TGet = function: Integer;
procedure PutNumber(I: Integer); begin Write(I) end;
procedure PutText(S: String); begin Write(S) end;
procedure Put(F: TNum); overload; begin F(1) end;
procedure Put(F: TText); overload; begin F('A') end;
function ReadValue: Integer; begin Result := 21 end;
procedure Choose(I: Integer); overload; begin Write(I) end;
procedure Choose(F: TGet); overload; begin Write('F') end;
var G: TGet;
begin
  Put(PutNumber); Put(PutText);
  G := ReadValue;
  Choose(ReadValue); Choose(G);
  WriteLn(' ', G+G, ' ', G, ' ', @G = @ReadValue);
  G := nil;
  WriteLn(@G = nil)
end.
""", "1A21F 42 21 TRUE\nTRUE\n")


def test_callback_compatibility(compiler, work):
    source = """program Signatures;
type TFirst = (A, B); TSecond = (C, D);
     TOne = procedure(I: Integer); TTwo = procedure(I: Integer); cdecl;
     TEnum = procedure(Value: TFirst);
var Fn: TOne; ForeignFn: TTwo; EnumFn: TEnum; P: PInteger;
procedure Foreign(I: Integer); cdecl; begin Write(I) end;
procedure Local(I: Integer); begin Write(I) end;
procedure Other(Value: TSecond); begin end;
begin %s end.
"""
    check(compiler, work, source % "Fn := Local; ForeignFn := Foreign; Fn(4); ForeignFn(2)", "42")
    for stmt in ["Fn := Foreign", "ForeignFn := Local", "EnumFn := Other"]:
        reject(compiler, work, source % stmt, "incompatible signature")
    for stmt in ["Fn := ForeignFn", "Fn := P"]:
        reject(compiler, work, source % stmt, "incompatible types")


def test_array_constructor_overloads(compiler, work):
    check(compiler, work, """
program PickArray;
{$mode delphi}
type
  TI = array of Integer;
  TD = array of Double;
procedure Pick(const A: array of const); overload; begin WriteLn('variadic') end;
procedure Pick(const A: TI); overload; begin WriteLn('dynamic') end;
procedure Open(const A: TI); overload; begin WriteLn('dynamic') end;
procedure Open(const A: array of Integer); overload; begin WriteLn('open') end;
procedure Wide(const A: array of Int64); overload; begin WriteLn('open') end;
procedure Wide(const A: array of const); overload; begin WriteLn('variadic') end;
procedure Real(const A: TD); overload; begin WriteLn('real') end;
procedure Real(const A: TI); overload; begin WriteLn('integer') end;
begin
  Pick([1]); Pick([]); Pick(TI.Create(1));
  Open([1]); Wide([1]);
  Real([1]); Real([1.5])
end.
""", "variadic\nvariadic\ndynamic\nopen\nvariadic\ninteger\nreal\n")


def test_currency_ranking(compiler, work):
    # Integers prefer Currency to the real types, other reals do not.
    kinds = ("Currency", "Single", "Double", "Int64", "Integer", "QWord")
    expected = {
        ("Currency", "Single"): ("Currency", "Single", "Single", "Currency", "Currency", None),
        ("Currency", "Double"): ("Currency", "Double", "Double", "Currency", "Currency", "Currency"),
        ("Currency", "Int64"): ("Currency", "Currency", "Currency", "Int64", "Int64", None),
        ("Currency", "QWord"): ("Currency", "Currency", "Currency", "Currency", "Currency", "QWord"),
        ("Single", "Double"): ("Double", "Single", "Double", "Single", "Single", "Single"),
        ("Double", "Int64"): ("Double", "Double", "Double", "Int64", "Int64", "Int64"),
    }
    declarations, calls, output = [], [], ""
    for (a, b), results in expected.items():
        for t in (a, b):
            declarations.append(f"procedure {a}Or{b}(X: {t}); overload; begin Write('{t} ') end;")
        for kind, result in zip(kinds, results):
            if result:
                calls.append(f"{a}Or{b}(V{kind});")
                output += result + " "
    header = "program Ranks;\n{$mode objfpc}\nvar " + "".join(f"V{t}: {t} = 1; " for t in kinds) + "\n"
    header += "\n".join(declarations) + "\n"
    check(compiler, work, header + "begin " + "\n".join(calls) + " end.\n", output)
    reject(compiler, work, header + "begin CurrencyOrSingle(VQWord) end.\n", "ambiguous call")
