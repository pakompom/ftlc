"""Records with the operators Initialize, Finalize, AddRef and Copy."""

from pascal.driver import _track_objects
from pascal.support import check, reject

BOTH = ((), ("--separate",))

HANDLES = """
program Handles;
{$mode objfpc}{$H+}
{$modeswitch advancedrecords}
uses SysUtils;
type
  THandle = record
    P: PInteger;
    S: string;
    class operator Initialize(var H: THandle);
    class operator Finalize(var H: THandle);
    class operator Copy(constref A: THandle; var B: THandle);
    class operator AddRef(var H: THandle);
  end;
  TPair = record A: THandle; L: array[1..2] of THandle; Z: string end;
  TPairs = array of TPair;
  TOwner = class H: TPair end;
  generic TBox<T> = record
    type PT = ^T;
    var V: PT;
    class operator Initialize(var B: TBox);
    class operator Finalize(var B: TBox);
    class operator Copy(constref A: TBox; var B: TBox);
  end;
  TIntBox = specialize TBox<Integer>;
var Live: Integer = 0;
class operator THandle.Initialize(var H: THandle); begin New(H.P); H.P^ := 0; Inc(Live) end;
class operator THandle.Finalize(var H: THandle); begin Dispose(H.P); H.P := nil; Dec(Live) end;
class operator THandle.Copy(constref A: THandle; var B: THandle); begin B.P^ := A.P^; B.S := A.S end;
class operator THandle.AddRef(var H: THandle);
var Q: PInteger;
begin New(Q); Q^ := H.P^; H.P := Q; Inc(Live) end;
class operator TBox.Initialize(var B: TBox); begin New(B.V); B.V^ := Default(T); Inc(Live) end;
class operator TBox.Finalize(var B: TBox); begin Dispose(B.V); Dec(Live) end;
class operator TBox.Copy(constref A: TBox; var B: TBox); begin B.V^ := A.V^ end;
function Make(I: Integer): THandle; begin Result.P^ := I; Result.S := IntToStr(I) end;
function Take(H: THandle): Integer; begin Result := H.P^; H.P^ := -1 end;
function Deep(N: Integer; H: THandle): Integer;
begin if N = 0 then Exit(Take(H)); Result := Deep(N - 1, H) + 1 end;
procedure Fill(out H: THandle; out P: TPair); begin H.P^ := 9; P.L[2].P^ := 8 end;
procedure Work;
var A, B: THandle; P, Q: TPair; D, E: TPairs; X, Y: TIntBox; O: TOwner; R: ^TPair; I: Integer; S: array of THandle;
begin
  A := Make(5); B := A; A.P^ := 77;
  WriteLn(Take(A), ' ', Take(B), ' ', B.S, ' ', Deep(3, B), ' ', Take(Make(12)));
  Fill(A, P); Q := P; WriteLn(Take(A), ' ', Take(Q.L[2]));
  SetLength(D, 3); D[2].A := Make(33); D[2].Z := 'z'; SetLength(D, 5);
  E := Copy(D, 1, 3); Delete(D, 0, 2); Insert(P, D, 1);
  WriteLn(Take(D[0].A), ' ', D[0].Z, ' ', Take(E[1].A), ' ', Length(D));
  E := Concat(D, E); D := E; SetLength(E, Length(E) - 1); WriteLn(Length(E), Length(D));
  SetLength(S, 2); S[0] := Make(4); Insert(S[0], S, 1); WriteLn(Take(S[0]), Take(S[1]));
  X.V^ := 6; Y := X; Inc(X.V^); WriteLn(X.V^, Y.V^);
  O := TOwner.Create; O.H := Q; WriteLn(Take(O.H.L[2])); O.Free;
  New(R); R^ := Q; Dispose(R);
  GetMem(R, SizeOf(TPair)); Initialize(R^); R^ := Q; Finalize(R^); FreeMem(R);
  for I := 1 to 3 do
    try
      A := Make(I);
      if I = 1 then Continue;
      raise Exception.Create('no')
    except WriteLn('caught ', Take(A)) end
end;
begin
  Work; WriteLn(Live)
end.
"""

TRACE = """
unit Traced;
{$mode objfpc}
{$modeswitch advancedrecords}
interface
type
  TItem = record
    Id: Integer;
    class operator Initialize(var R: TItem);
    class operator Finalize(var R: TItem);
  end;
var Shared: TItem;
implementation
var Next: Integer = 0;
class operator TItem.Initialize(var R: TItem); begin Inc(Next); R.Id := Next; Write('+', R.Id, ' ') end;
class operator TItem.Finalize(var R: TItem); begin Write('-', R.Id, ' ') end;
initialization
  Write('start ')
finalization
  Write('end ')
end.
"""


def test_record_lifetime(compiler, work):
    for flags in BOTH:
        check(compiler, work, HANDLES, "77 5 5 8 12\n9 8\n33 z 33 4\n67\n44\n76\n8\ncaught 2\ncaught 3\n0\n", flags=flags)


def test_record_copy_addresses(compiler, work):
    # Copy changes the pointer during the first field or element. The rest
    # of the assignment must still use the original source and destination.
    source = """
program CopyAddress;
{$mode delphi}
type
  TField = record
    N: Integer;
    class operator Copy(constref Src: TField; var Dst: TField);
  end;
  TRow = record First: TField; Last: Integer end;
  TItems = array[0..1] of TField;
var A, B, C: TRow; P: ^TRow;
    X, Y, Z: TItems; Q: ^TItems;
class operator TField.Copy(constref Src: TField; var Dst: TField);
begin Dst.N := Src.N; P := @C; Q := @Z end;
begin
  WriteLn(IsManagedType(TField), ' ', IsManagedType(TRow), ' ', IsManagedType(TItems));
  A.First.N := 5; A.Last := 10; C.Last := 20;
  P := @A; B := P^;
  WriteLn(B.First.N, ' ', B.Last);
  P := @A; B.Last := 30; P^ := B;
  WriteLn(A.Last, ' ', C.Last);
  X[0].N := 6; X[1].N := 11; Z[1].N := 21;
  Q := @X; Y := Q^;
  WriteLn(Y[0].N, ' ', Y[1].N);
  Q := @X; Y[1].N := 31; Q^ := Y;
  WriteLn(X[1].N, ' ', Z[1].N)
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "TRUE TRUE TRUE\n5 10\n30 20\n6 11\n31 21\n", flags=flags)


def test_temporary_finalizer_and_local_assignment(compiler, work):
    # A temporary's finalizer can reach the assignment destination through a pointer.
    check(compiler, work, """
program LocalAssignment;
{$mode objfpc}{$modeswitch advancedrecords}
type TItem = record
  Id: Integer;
  class operator Finalize(var R: TItem);
end;
var Target: ^Integer;
class operator TItem.Finalize(var R: TItem); begin Target^ := 99 end;
function Make: TItem; begin Result.Id := 3 end;
function Sum(const R: TItem; N: Integer): Integer; begin Result := R.Id + N end;
function Leave: Integer;
begin
  Target := @Result;
  with Make do Exit(Id)
end;
procedure Work;
var A, B: Integer;
begin
  A := 10; B := 4;
  Target := @A;
  A := Sum(Make, B);
  WriteLn(A)
end;
begin Work; WriteLn(Leave) end.
""", "7\n99\n")


def test_lifetime_order(compiler, work):
    # Unit globals outlive the finalization block. Locals finalize in declaration order.
    (work / "Traced.pas").write_text(TRACE)
    for flags in BOTH:
        check(compiler, work, """
program Order;
{$mode objfpc}
uses Traced;
var Global: TItem;
    Preset: TItem = (Id: 50);
procedure Work; var A, B: TItem; begin Write('work ') end;
begin
  Work; Write('main ')
end.
""", "+1 start +2 +3 +4 +5 work -4 -5 main -2 -50 end -1 ", flags=flags)


def test_lifetime_declarations(compiler, work):
    source = """program Wrong;
{$mode objfpc}{$modeswitch advancedrecords}
type T = record N: Integer; class operator %s end;
%sbegin end.
"""
    for header in ("Initialize(R: T);", "Finalize(var R: Integer);", "AddRef(var R: T; X: Integer);", "Copy(var A: T; var B: T);"):
        reject(compiler, work, source % (header, ""), "var parameter of the record type")
    reject(compiler, work, source % ("Initialize(var R: T): Integer;", ""), "has no result")
    reject(compiler, work, source % ("Initialize(var R: T);", "class operator T.Initialize(var R: T); begin end;\n"
           "type V = record case Byte of 0: (A: T); 1: (B: Byte) end;\n"), "a variant arm cannot contain managed fields")


def test_program_variable_rebuild(compiler, work):
    (work / "Traced.pas").write_text(TRACE)
    for name in ("A", "B", "C"):
        (work / f"{name}.pas").write_text(f"unit {name}; interface implementation initialization Write('{name} ') end.")
    build = _track_objects(compiler, work, 6)
    for compiled, value, extra in ((6, 50, 0), (1, 50, 1), (2, 60, 1)):
        (work / "main.pas").write_text(f"""program Main;
{{$mode objfpc}}
uses Traced, A, B, C;
var Preset: TItem = (Id: {value});
begin Write(Preset.Id + {extra}, ' ') end.
""")
        build(compiled, f"+1 start A B C +2 {value + extra} -{value} end -1 ")


def test_lifetime_rebuild(compiler, work):
    # Changing the lifetime operator invalidates record users. Editing only
    # its body invalidates the defining object.
    (work / "main.pas").write_text("program Main; {$mode objfpc} uses Store, Other;\n"
                                   "procedure Work; var R: TItem; begin WriteLn(R.N) end;\nbegin Work; Hello end.\n")
    (work / "Other.pas").write_text("unit Other; interface procedure Hello; implementation\n"
                                    "procedure Hello; begin WriteLn('hello') end; end.\n")
    build = _track_objects(compiler, work, 3)
    for count, name, value in (3, "Finalize", 0), (2, "Initialize", 7), (1, "Initialize", 8), (0, "Initialize", 8):
        (work / "Store.pas").write_text(f"""unit Store;
{{$mode objfpc}}{{$modeswitch advancedrecords}}
interface
type TItem = record N: Integer; class operator {name}(var R: TItem); end;
implementation
class operator TItem.{name}(var R: TItem); begin R.N := {value} end;
end.
""")
        build(count, f"{value}\nhello\n")


def test_variant_after_section(compiler, work):
    # A variant part can follow a var section, after methods.
    check(compiler, work, """
program Tagged;
{$mode objfpc}{$modeswitch advancedrecords}
type
  TTagged = record
    function Odd: Boolean;
    const Mask = 1;
    var
    case UInt32 of
      0: (Bits: PtrUInt);
      1: (Data: Pointer);
  end;
function TTagged.Odd: Boolean; begin Result := Bits and Mask <> 0 end;
var T: TTagged;
begin
  T.Data := Pointer(5);
  WriteLn(T.Odd, T.Bits, ' ', BitSizeOf(T), ' ', BitSizeOf(Word))
end.
""", "TRUE5 64 16\n")


def test_borrowed_array_elements(compiler, work):
    source = """
program DynCast;
{$mode objfpc}{$modeswitch advancedrecords}
uses SysUtils;
type
  TItem = record
    X: Integer;
    class operator Finalize(var Item: TItem);
  end;
  TItems = array of TItem;
var Items: TItems;
class operator TItem.Finalize(var Item: TItem);
begin WriteLn('finalize ',Item.X) end;
function Borrow: Pointer;
begin Result := Pointer(Items) end;
function MakeItems: TItems;
begin SetLength(Result,1); Result[0].X := 99 end;
procedure ReadItems;
var Alias: TItems; P: ^TItem;
begin
  SetLength(Items,1);
  Alias := Items;
  TItems(Borrow)[0].X := 42;
  WriteLn(Alias[0].X,' ',DynArrayRefCount(Pointer(Items)));
  Alias := nil;
  {$R+}
  WriteLn(TItems(Borrow)[0].X);
  try
    TItems(Borrow)[1].X := 0
  except
    on ERangeError do WriteLn('range')
  end;
  Items := nil;
  WriteLn('released');
  P := @MakeItems[0];
  WriteLn(P^.X)
end;
begin
  ReadItems
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "42 2\n42\nrange\nfinalize 42\nreleased\n99\nfinalize 99\n", flags=flags)


def test_array_property_lifetime(compiler, work):
    check(compiler, work, """
program FieldProp;
{$mode objfpc}
type
  TItems = array of Integer;
  TContainer = class
    Items: TItems;
    function GetItems: TItems;
    property View: TItems read Items;
    property Owned: TItems read GetItems;
  end;
function TContainer.GetItems: TItems;
begin Result := Items end;
var C: TContainer;
begin
  C := TContainer.Create;
  SetLength(C.Items,1);
  C.Items[0] := 42;
  WriteLn(C.View[0]);
  WriteLn(DynArrayRefCount(Pointer(C.View)));
  WriteLn(C.Owned[0]);
  WriteLn(DynArrayRefCount(Pointer(C.Items)));
  C.Free
end.
""", "42\n1\n42\n2\n")


def test_kept_temporaries(compiler, work):
    # A temporary lives at least as long as what points into it, and releasing
    # one never changes a result that depends on it.
    source = """
program Kept;
{$mode delphi}
{$pointermath on}
type
  TBytes = array of Byte;
  TText = class(TInterfacedObject) destructor Destroy; override; end;
  THolder = record Data: TBytes; Base: PtrUInt; Anchor: IInterface end;
  TItem = record
    Id: Integer;
    function Get: Integer;
    class operator Finalize(var R: TItem);
  end;
var Target: PInteger;
destructor TText.Destroy; begin WriteLn('release'); inherited end;
class operator TItem.Finalize(var R: TItem); begin if Target <> nil then Target^ := 99 end;
function TItem.Get: Integer; begin Result := Id end;
function Item(N: Integer): TItem; begin Result.Id := N end;
function Sum(A, B: Integer): Integer; begin Result := A + B end;
function Take(R: TItem): Integer; begin Result := R.Id end;
function Hold: THolder;
begin
  SetLength(Result.Data, 2); Result.Data[1] := 42;
  Result.Base := PtrUInt(@Result.Data[0]); Result.Anchor := TText.Create
end;
function Next: Integer; begin WriteLn('step'); Result := 1 end;
procedure See(P: PByte; Tag: Integer); begin WriteLn(P^, ' ', Tag) end;
procedure Finalizers;
var A, B: Integer; X: TItem;
begin
  Target := @A; B := 4; X.Id := 5;
  A := Item(3).Id; WriteLn(A); A := Sum(Item(3).Id, B); WriteLn(A); A := Item(3).Id + B; WriteLn(A);
  A := Item(3).Get; WriteLn(A); A := Take(X); WriteLn(A); A := Take(Item(6)) + 1; WriteLn(A);
  Target := nil
end;
procedure Pointers;
var P: PAnsiChar; S: AnsiString; I: Integer;
begin
  See(PByte(Hold.Base + 1), Next);
  S := 'text';
  for I := 1 to 2 do begin P := PAnsiChar(S + AnsiChar(Ord('0') + I)); SetLength(S, 4); WriteLn(P) end
end;
begin Finalizers; Pointers end.
"""
    for flags in BOTH:
        check(compiler, work, source, "3\n7\n7\n3\n5\n7\nstep\n42 1\ntext1\ntext2\nrelease\n", flags=flags)
    for constant in ("const P = PInteger(TA([10, 20]))", "I := TBox<PInteger(TA([10, 20]))>.N"):
        reject(compiler, work, """program Stored;
{$mode delphi}
type TA = array of Integer; TBox<const P: PInteger> = class class function N: Integer; static; end;
class function TBox<P>.N: Integer; begin Result := P^ end;
var I: Integer;
begin
  """ + constant + ";\nend.\n", "expected a constant expression")


def test_pointer_results(compiler, work):
    # A result can point into a temporary receiver or argument, which has to
    # last as long as the pointer can be used.
    source = """
program PointerResults;
{$mode delphi}{$H+}{$modeswitch typehelpers}
type THolder = record S: AnsiString; function Bytes: PAnsiChar; end;
  TTexts = array of AnsiString;
  TTextHelper = type helper for AnsiString function Raw: PAnsiChar; end;
  TTextsHelper = type helper for TTexts function Item(I: Integer): PAnsiChar; end;
  TView = record P: PAnsiChar; end;
function THolder.Bytes: PAnsiChar; begin Result := PAnsiChar(S) end;
function TTextHelper.Raw: PAnsiChar; begin Result := PAnsiChar(Self) end;
function TTextsHelper.Item(I: Integer): PAnsiChar; begin Result := PAnsiChar(Self[I]) end;
function Texts(C: AnsiChar): TTexts; begin SetLength(Result, 1); Result[0] := StringOfChar(C, 5000) end;
function Make(C: AnsiChar): THolder; begin Result.S := StringOfChar(C, 5000) end;
function Text(C: AnsiChar): AnsiString; begin Result := StringOfChar(C, 5000) end;
function Skip(const S: AnsiString): PAnsiChar; begin Result := PAnsiChar(S) + 1 end;
function Whole(S: AnsiString): PAnsiChar; begin Result := PAnsiChar(S) end;
function Field(const H: THolder): PAnsiChar; begin Result := PAnsiChar(H.S) end;
function View(const S: AnsiString): TView; begin Result.P := PAnsiChar(S) end;
procedure Split(const S: AnsiString; out P: PAnsiChar); begin P := PAnsiChar(S) + 1 end;
function Next: Integer; begin Text('z'); Result := 1 end;
procedure See(P: PAnsiChar; N: Integer); begin WriteLn(P[1], StrLen(P), ' ', N) end;
procedure Work;
var P: PAnsiChar; V: TView; I: Integer; F: function(const S: AnsiString): PAnsiChar;
begin
  See(Make('a').Bytes, Next);
  P := Make('b').Bytes; Next; See(P, 0);
  P := Skip(Text('c') + 'x'); Next; See(P, 0);
  P := Whole(Text('d')); Next; See(P, 0);
  P := Field(Make('e')); Next; See(P, 0);
  F := @Skip; P := F(Text('f')); Next; See(P, 0);
  V := View(Text('g')); Next; See(V.P, 0);
  Split(Text('h'), P); Next; See(P, 0);
  See(Text('i').Raw, Next);
  P := Texts('j').Item(0); Next; See(P, 0);
  for I := 1 to 3 do begin P := Skip(Text(AnsiChar(48 + I))); Next; See(P, I) end;
end;
begin Work end.
"""
    check(compiler, work, source, "a5000 1\nb5000 0\nc5000 0\nd5000 0\ne5000 0\nf4999 0\ng5000 0\nh4999 0\ni5000 1\nj5000 0\n"
                                  "14999 1\n24999 2\n34999 3\n")


def test_fixed_array_pointers(compiler, work):
    # A pointer to a local array can change another field of the same record.
    # A pointer into a returned array keeps its strings alive.
    source = """
program FixedArrayPointers;
{$mode delphi}{$delphiorder on}
type
  TNames = array[0..1] of AnsiString;
  TRow = record case Boolean of
    True: (X: Integer);
    False: (Items: array[0..0] of Integer)
  end;
var Link: PInteger;
function Bump: Integer;
begin Inc(Link^); Result := Link^ end;
procedure Show(A, B: Integer); cdecl;
begin WriteLn(A, ' ', B, ' ', Link^) end;
function Names: TNames;
begin SetLength(Result[0], 5000) end;
procedure Work;
var R: TRow; P: PAnsiString; Used: QWord;
begin
  R.X := 1; Link := R.Items; Show(Bump, R.X);
  Used := GetFPCHeapStatus.CurrHeapUsed;
  P := PAnsiString(Names);
  WriteLn((P <> nil) and (GetFPCHeapStatus.CurrHeapUsed > Used))
end;
begin Work end.
"""
    for flags in BOTH:
        check(compiler, work, source, "2 1 2\nTRUE\n", flags=flags)


def test_interface_in_array_of_const(compiler, work):
    check(compiler, work, """
program Borrow;
{$mode delphi}
type IChild = interface ['{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7AAA}'] end;
     TChild = class(TInterfacedObject, IChild) end;
procedure See(const A: array of const);
begin WriteLn(A[0].VInterface <> nil, ' ', A[1].VInterface = A[0].VInterface) end;
var I: IChild;
begin
  I := TChild.Create;
  See([I, IInterface(I)]);
  WriteLn(I <> nil)
end.
""", "TRUE TRUE\nTRUE\n")


def test_temporary_elements(compiler, work):
    # An element of a returned array or string is a value. A reference to it
    # must not outlive the array while later arguments are evaluated.
    source = """
program Elements;
{$mode delphi}{$delphiorder on}{$R%s}
type TR = record A, B: Integer; S: string[5]; T: AnsiString end;
  TF = array[3..4] of Integer; TS = array[0..1] of AnsiString; TA = array[0..1] of TR; TM = array[0..1, 0..1] of Integer; TShort = string[7];
var I: Integer;
function Next: Integer; begin Inc(I); Result := I end;
function F(X: Integer): TF; begin Result[3] := X; Result[4] := X + 1 end;
function S(C: AnsiChar): TS; begin Result[0] := StringOfChar(C, 40); Result[1] := StringOfChar(C, 41) end;
function R(X: Integer): TA; begin Result[0].A := X; Result[1].B := X + 1; Result[1].S := 'short'; Result[1].T := StringOfChar('t', 50) end;
function M(X: Integer): TM; begin Result[1][0] := X; Result[1][1] := X + 1 end;
function Sh: TShort; begin Result := 'abcdefg' end;
function L(X: Integer): AnsiString; begin Result := StringOfChar('l', 60) end;
procedure Ref(constref X: Integer; Y: Integer); begin WriteLn(X, ' ', Y) end;
procedure Str(constref X: AnsiString; Y: Integer); begin WriteLn(X, ' ', Y) end;
procedure Rec(const X: TR; Y: Integer); begin WriteLn(X.B, X.S, X.T, ' ', Y) end;
procedure Raw(const X; Y: Integer); begin WriteLn(PInteger(@X)^, ' ', Y) end;
procedure Chr1(constref C: AnsiChar; Y: Integer); begin WriteLn(C, ' ', Y) end;
procedure Work;
var K: Integer; V: AnsiString;
begin
  K := 1;
  Ref(F(88)[4], Next); Ref(F(8)[Next + 0 * K], Next);
end;
begin
  I := 0; Ref(F(88)[4], Next); I := 2; Ref(F(8)[Next], Next); Str(S('s')[1], Next); Rec(R(5)[1], Next); Ref(R(6)[1].B, Next); Str(R(7)[1].T, Next);
  Ref(M(9)[1][1], Next); Ref(M(9)[1, 0], Next); WriteLn(Sh[3], L(1)[Next], S('q')[1][2], R(1)[1].S[2]);
  I := 2; Work; WriteLn(S('z')[1] + S('y')[0] + L(Next));
end.
"""
    expected = """89 1
8 4
sssssssssssssssssssssssssssssssssssssssss 5
6shorttttttttttttttttttttttttttttttttttttttttttttttttttt 6
7 7
tttttttttttttttttttttttttttttttttttttttttttttttttt 8
10 9
9 10
clqh
89 3
9 5
zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyllllllllllllllllllllllllllllllllllllllllllllllllllllllllllll
"""
    for check_range in "+-":
        check(compiler, work, source % check_range, expected)
