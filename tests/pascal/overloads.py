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
uses Types;
type
  TI = TIntegerDynArray;
  TD = TDoubleDynArray;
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
    # Integer arguments prefer Currency over floating-point overloads.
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


# Expected overloads from running the same calls with Free Pascal.
RANKING = """
program Ranking;
{$mode %s}{$H+}
type
  TBase = class end;
  TChild = class(TBase) end;
  TSmall = 0..200;
  TSub = 1..10;
  TInts = array of Integer;
  TObjA = object X: Integer end;
  TObjB = object(TObjA) Y: Integer end;
  TFar = class
    class procedure Near(N: Integer); overload;
    class procedure Near(var N: Byte); overload;
  end;
  TNear = class(TFar)
    class procedure Near(N: Int64); overload;
  end;
procedure A(X: Cardinal; Y, Z: Single); overload; begin Write('single ') end;
procedure A(X: Integer; Y, Z: Double); overload; begin Write('double ') end;
procedure B(X: Integer; Y, Z: Double); overload; begin Write('double ') end;
procedure B(X: Cardinal; Y, Z: Single); overload; begin Write('single ') end;
procedure C(X: Byte); overload; begin Write('byte ') end;
procedure C(X: Double); overload; begin Write('double ') end;
procedure C(const X); overload; begin Write('untyped ') end;
procedure D(X: UnicodeString; Y: AnsiString); overload; begin Write('wide ') end;
procedure D(X: AnsiString; Y: ShortString); overload; begin Write('short ') end;
procedure D(X: PAnsiChar; Y: UnicodeString); overload; begin Write('pointer ') end;
procedure E(const X: TInts); overload; begin Write('dynamic ') end;
procedure E(const X: array of Int64); overload; begin Write('open ') end;
procedure E(const X: array of Double); overload; begin Write('reals ') end;
procedure F(X: Int64); overload; begin Write('int64 ') end;
procedure F(var X: Byte); overload; begin X := 250; Write('var ') end;
procedure G(X: TSub); overload; begin Write('part ') end;
procedure G(X: Integer); overload; begin Write('integer ') end;
procedure G(X: ShortInt); overload; begin Write('hidden ') end;
procedure H(X: TObjA); overload; begin Write('copy ') end;
procedure H(var X: TObjA; Y: Integer = 0); overload; begin Write('object ') end;
procedure I(X: TBase); overload; begin Write('class ') end;
procedure I(X: PInteger); overload; begin Write('pointer ') end;
procedure I(X: Pointer; Y: Integer); overload; begin Write('two ') end;
class procedure TFar.Near(N: Integer); begin Write('far ') end;
class procedure TFar.Near(var N: Byte); begin Write('byte ') end;
class procedure TNear.Near(N: Int64); begin Write('near ') end;
var
  W: Word; S: Single; R: Double; K: Integer; L: Int64; Q: Pointer; T: TSmall; O: TObjB;
  Ch: TChild; P: PInteger; U: Byte;
begin
  A(W, S, R); B(W, S, R); A(W, S, S); A(K, S, S); WriteLn;
  C(K); C(L); C(S); C(Ch); C('ab'); WriteLn;
  D('ab', 'cd'); E([1, 2]); E([1.5]); E(TInts(nil)); WriteLn;
  F(T); Write(PByte(@T)^, ' '); F(200); G(5); G(W); H(O); WriteLn;
  I(Ch); I(P); I(nil, 1); TNear.Near(K); TNear.Near(U); TNear.Near(W); TNear.Near(L); WriteLn
end.
"""


def test_overload_ranking(compiler, work):
    expected = ("double double single double \nbyte byte double untyped untyped \n"
                "short open reals dynamic \nvar 250 int64 integer integer object \n"
                "class pointer two far byte far near \n")
    for mode in ("objfpc", "delphi"):
        for flags in ([], ["--separate"]):
            check(compiler, work, RANKING % mode, expected, flags=flags)


def test_nil_ranking(compiler, work):
    source = """program Empty;
{$mode %s}
type TBase = class end;
procedure Pick(X: TBase); overload; begin WriteLn('class') end;
procedure Pick(X: PInteger); overload; begin WriteLn('pointer') end;
begin Pick(nil) end.
"""
    check(compiler, work, source % "delphi", "pointer\n")
    reject(compiler, work, source % "objfpc", "ambiguous call to 'Pick' matches")


def test_aliased_handle_arguments(compiler, work):
    source = """
program Snapshots;
{$mode objfpc}{$H+}
type TText = type AnsiString;
     TList = array of Integer;
     TVector = array of Integer;
var S: AnsiString; V, Keep: TList; P: Pointer;
procedure Change(const Before: TText; var After: AnsiString);
begin After := 'B'; WriteLn(Before, After) end;
procedure Take(const Before: AnsiString; var After: Pointer);
begin P := After; After := nil; WriteLn(Before) end;
procedure Resize(const Before: TList; var After: TVector);
begin SetLength(After,3); WriteLn(Length(Before), ' ', Length(After)) end;
procedure ResetList(const Before: TList; out After: TList);
begin SetLength(After,2); WriteLn(Length(Before), ' ', Length(After)) end;
begin
  S := 'A';
  Change(S,S);
  Take(S,Pointer(S));
  Pointer(S) := P;
  SetLength(V,1);
  Keep := V;
  Resize(V,V);
  ResetList(V,V);
  WriteLn(Length(Keep))
end.
"""
    check(compiler, work, source, "AB\nB\n1 3\n0 2\n1\n")


def test_storage_arguments(compiler, work):
    # Pointers, characters and subranges that supply storage of another type.
    check(compiler, work, """
program Storage;
{$mode objfpc}{$H+}
type
  TProc = procedure;
  TChars = array[0..3] of AnsiChar;
  TInts = array[0..3] of Integer;
  TSmall = 0..200;
procedure Hi; begin WriteLn('hi') end;
procedure Show(const A: array of AnsiChar);
var C: AnsiChar;
begin Write(High(A), ':'); for C in A do Write(' ', Ord(C)); WriteLn end;
procedure Chars(A: TChars); begin WriteLn(Ord(A[0]), ' ', Ord(A[1])) end;
procedure Address(P: Pointer); begin WriteLn(P = @Hi) end;
procedure Clear(var P: Pointer); begin P := nil end;
procedure Reset(var P: PInteger); begin P := nil end;
procedure Fill(var B: Byte); begin B := 250 end;
var
  V: TProc; C: AnsiChar; I: Integer; P: PInteger; Q: Pointer; S, T: TInts; N: TSmall;
begin
  Show('ab'); Show('x'); C := 'q'; Show(C); Chars(C);
  V := @Hi; Address(V); Q := V; WriteLn(Q = @Hi);
  P := @I; Clear(P); WriteLn(P = nil);
  Q := @I; Reset(Q); WriteLn(Q = nil);
  S[2] := 9; P := @S; T := P; WriteLn(T[2]);
  Fill(N); WriteLn(PByte(@N)^)
end.
""", "1: 97 98\n0: 120\n0: 113\n113 0\nTRUE\nTRUE\nTRUE\nTRUE\n9\n250\n")


def test_distinct_type_ranking(compiler, work):
    # Strong aliases support distinct overloads and assignment-compatible arguments.
    check(compiler, work, """
program Distinct;
{$mode objfpc}{$H+}
type
  TNumber = type Integer;
  TReal = type Double;
  TLetter = type WideChar;
  TName = type AnsiString;
  TFlag = type Boolean;
procedure P(X: TNumber); overload; begin Write('new ') end;
procedure P(X: Integer); overload; begin Write('old ') end;
procedure P(X: Double); overload; begin Write('old ') end;
procedure P(X: TReal); overload; begin Write('new ') end;
procedure P(X: WideChar); overload; begin Write('old ') end;
procedure P(X: TLetter); overload; begin Write('new ') end;
procedure P(X: AnsiString); overload; begin Write('old ') end;
procedure P(X: TName); overload; begin Write('new ') end;
procedure P(X: Boolean); overload; begin Write('old ') end;
procedure P(X: TFlag); overload; begin Write('new ') end;
procedure Q(var X: Integer); overload; begin Inc(X); Write('var ') end;
procedure Q(X: Int64); overload; begin Write('int64 ') end;
var
  A: TNumber; B: Integer; C: TReal; D: Double; E: TLetter; F: WideChar; G: TName; H: AnsiString; I: TFlag; J: Boolean;
begin
  P(A); P(B); P(C); P(D); P(E); P(F); P(G); P(H); P(I); P(J); WriteLn;
  A := 4; Q(A); WriteLn(A)
end.
""", "new old new old new old new old new old \nvar 5\n")


def test_direct_callback_overload(compiler, work):
    check(compiler, work, """
program Choice;
{$mode objfpc}{$modeswitch functionreferences}
type TCode = procedure;
     TMethod = procedure of object;
     TClosure = reference to procedure;
     TObj = class
       procedure Fire;
     end;
procedure Accept(F:TClosure); overload;
begin Write('closure '); F end;
procedure Accept(F:TMethod); overload;
begin Write('method '); F end;
procedure Accept(F:TCode); overload;
begin Write('plain '); F end;
procedure TObj.Fire;
begin WriteLn('event') end;
procedure FreeProc;
begin WriteLn('proc') end;
var A: TObj; C:TClosure;
begin
  A := TObj.Create;
  Accept(@A.Fire);
  Accept(@FreeProc);
  C:=@A.Fire;
  Accept(C);
  A.Free
end.
""", "method event\nplain proc\nclosure event\n")
