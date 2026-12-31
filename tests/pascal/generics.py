from pascal.support import check, reject


def test_real_specializations(compiler, work):
    source = """
program RealBoxes;
{$mode objfpc}{$H+}
type
  generic TBox<T> = class
    X: T;
    function Twice: T;
  end;
  TDoubleBox = specialize TBox<Double>;
  TExtendedBox = specialize TBox<Extended>;
function TBox.Twice: T;
begin Result := X+X end;
var A: TDoubleBox; B: TExtendedBox;
begin
  A := TDoubleBox.Create;
  B := TExtendedBox.Create;
  A.X := 0.5;
  B.X := 1.5;
  WriteLn(Trunc(A.Twice),' ',Trunc(B.Twice));
  A.Free;
  B.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "1 3\n", flags=flags)


def test_generic_records_and_arrays(compiler, work):
    source = """
program GenericValues;
{$mode delphi}
type
  TBox<T> = record Value: T end;
  TArray<T> = array of T;
  TOuter<T> = record
    Inner: TBox<T>;
    Items: TArray<T>;
    Fixed: array[0..1] of T;
    Count: TBox<Integer>;
  end;
  TNumber = TBox<Integer>;
  TOther = TBox<Integer>;
var A: TNumber; B: TOther; O: TOuter<Integer>; S: TBox<String>;
procedure Put(var V: TBox<Integer>);
begin V.Value := V.Value + 1 end;
begin
  A.Value := 41; Put(A); B := A; O.Inner := B;
  SetLength(O.Items, 2); O.Items[1] := 6; O.Fixed[1] := 7;
  S.Value := 'bound';
  O.Count := B;
  Writeln(O.Inner.Value, ' ', O.Items[1], ' ', O.Fixed[1], ' ',
    S.Value, ' ', SizeOf(TBox<Byte>), ' ', SizeOf(TBox<Int64>))
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42 6 7 bound 1 8\n", flags=flags)


def test_objfpc_generic_classes_and_recursion(compiler, work):
    source = """
program GenericObjects;
{$mode objfpc}
type
  generic TCell<T> = class
    FValue: T;
    Next: specialize TCell<T>;
    property Value: T read FValue write FValue;
  end;
  generic TNode<T> = record
    Value: T;
    Next: ^TNode;
  end;
  TIntCell = specialize TCell<Integer>;
  TIntNode = specialize TNode<Integer>;
var A, B: TIntCell; First, Last: TIntNode;
begin
  A := TIntCell.Create; B := specialize TCell<Integer>.Create;
  A.Next := B; B.Value := 42;
  Last.Value := 8; First.Next := @Last;
  Writeln(A.Next.Value, ' ', First.Next^.Value);
  B.Free; A.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42 8\n", flags=flags)


def test_generic_unit_identity_and_binding(compiler, work):
    files = {
        "boxes.pas": """
unit Boxes;
{$mode delphi}
interface
type
  TSize = Byte;
  TBox<T> = record Value: T; Size: TSize end;
  TIntBox = TBox<Integer>;
procedure Put(var B: TIntBox);
implementation
procedure Put(var B: TIntBox);
begin B.Value := 42; B.Size := 3 end;
end.
""",
        "consumer.pas": """
unit Consumer;
{$mode delphi}
interface
uses Boxes;
type TSize = Int64; TIntBox = Boxes.TBox<Integer>;
procedure Show;
implementation
procedure Show;
var B: TIntBox;
begin Put(B); Writeln(B.Value, ' ', B.Size, ' ', SizeOf(B.Size)) end;
end.
""",
    }
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program GenericUnits;
uses Boxes, Consumer;
type TSize = Word;
var B: Boxes.TBox<Integer>;
begin Put(B); Show; Writeln(B.Value, ' ', SizeOf(B.Size)) end.
""", "42 3 1\n42 1\n", files=files, flags=flags)


def test_generic_delimiters(compiler, work):
    check(compiler, work, """
program Angles;
{$mode delphi}
type Generic = Integer;
     TBox<T>=record Value: T end;
var Specialize: TBox<TBox<Generic>>;
begin
  Specialize.Value.Value := 84;
  if Specialize.Value.Value >= 42 then Writeln(Specialize.Value.Value >> 1)
end.
""", "42\n")


def test_generic_class_ancestors(compiler, work):
    source = """
program Fieldless;
{$mode delphi}
type
  TCache = class
    ID: Integer;
  end;
  TCache<T,U> = class(TCache)
    Key: T;
    Data: U;
    function AsBase: TCache;
    function GetKey: T; virtual;
  end;
  TCache<T> = class(TCache<T,Integer>);
  TNameCache = class(TCache<String>);
function TCache<T,U>.AsBase: TCache;
begin Result := Self end;
function TCache<T,U>.GetKey: T;
begin Result := Key end;
var C: TNameCache;
begin
  C := TNameCache.Create;
  C.Key := 'ready';
  C.Data := 40;
  C.ID := 2;
  WriteLn(C.GetKey, ' ', C.AsBase.ID + C.Data);
  C.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "ready 42\n", flags=flags)
    check(compiler, work, """
program ForwardClass;
{$mode delphi}
type
  TNode<T> = class;
  TNumberNode = TNode<Integer>;
  TNode<T> = class
    Value: T;
    Next: TNumberNode;
  end;
var A: TNode<String>; B: TNumberNode;
begin
  A := TNode<String>.Create;
  B := TNumberNode.Create;
  A.Next := B;
  B.Value := 42;
  WriteLn(A.Next.Value);
  B.Free;
  A.Free
end.
""", "42\n")


def test_late_generic_class_numbering(compiler, work):
    # A late subclass extends one class ID range and shifts the next after both tests bind.
    source = """
program Late;
{$mode delphi}
type
  TBase = class end;
  TDerived<T> = class(TBase) X: T end;
  TOther = class end;
  TMore = class(TOther) end;
function WasBase(O: TObject): Boolean;
begin Result := O is TBase end;
function WasOther(O: TObject): Boolean;
begin Result := O is TOther end;
var O: TObject;
begin
  O := TDerived<Integer>.Create;
  Writeln(WasBase(O), ' ', WasOther(O));
  O.Free;
  O := TMore.Create;
  Writeln(WasBase(O), ' ', WasOther(O));
  O.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "TRUE FALSE\nFALSE TRUE\n", flags=flags)


def test_invalid_generic_types(compiler, work):
    for declaration, use, diagnostic in (
        ("TBox<T> = record Value: T end;", "TBox<Integer, Byte>", "wrong number of generic type arguments"),
        ("TBox<T> = record Value: T end;", "TBox", "generic type requires type arguments"),
        ("TBox = Integer;", "TBox<Integer>", "type is not generic"),
        ("TBox<T, T> = record Value: T end;", "Integer", "duplicate identifier"),
        ("TBox<T> = record Value: Missing end;", "TBox<Integer>", "unknown type 'Missing'"),
        ("TBox<T: class> = class end;", "TBox<Integer>", "does not satisfy the constraint of 'T', expected a class"),
        ("TBox<const N: Integer> = class end;", "TBox<Integer>", "expected a constant generic argument"),
    ):
        reject(compiler, work, f"program Invalid; type {declaration} var X: {use}; begin end.", diagnostic)
    reject(compiler, work, """
program Distinct;
type TBox<T> = record Value: T end;
var A: TBox<Integer>; B: TBox<Byte>;
begin A := B end.
""", "incompatible")
    reject(compiler, work, """
program MissingSpecialize;
{$mode objfpc}
type generic TBox<T> = record Value: T end;
var A: TBox<Integer>;
begin end.
""", "generic type requires specialize")


def test_generic_class_methods(compiler, work):
    source = """
program GenericMethods;
{$mode delphi}
type
  TBox<T> = class
    FValue: T;
    constructor Create(const X: T);
    procedure SetValue(const X: T);
    function GetValue: T; virtual;
    function Copy: TBox<T>;
    class function ItemSize: Integer; static;
    property Value: T read GetValue write SetValue;
  end;
  TChild<T> = class(TBox<T>)
    function GetValue: T; override;
  end;
  TIntChild = TChild<Integer>;
constructor TBox<T>.Create(const X: T);
begin FValue := X end;
procedure TBox<T>.SetValue(const X: T);
var Temp: T;
begin Temp := X; FValue := Temp end;
function TBox<T>.GetValue: T;
  function Local: T;
  begin Result := FValue end;
begin Result := Local end;
function TBox<T>.Copy: TBox<T>;
begin Result := TBox<T>.Create(FValue) end;
class function TBox<T>.ItemSize: Integer;
const Zero = 0; Fixed = SizeOf(TBox<Integer>);
var Extra: Integer = 0;
begin Result := SizeOf(T) + Zero + Extra + Fixed - SizeOf(Pointer) end;
function TChild<T>.GetValue: T;
begin Result := inherited GetValue + FValue end;
var C: TIntChild; B, D: TBox<Integer>;
begin
  C := TIntChild.Create(20); B := C; C.Value := 21; D := C.Copy;
  Writeln(B.Value, ' ', D.Value); D.Free; C.Free;
  Writeln(TBox<Byte>.ItemSize, ' ', TBox<Int64>.ItemSize)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42 21\n1 8\n", flags=flags)


def test_objfpc_generic_record_methods(compiler, work):
    source = """
program GenericRecordMethods;
{$mode objfpc}{$modeswitch advancedrecords}
type
  generic TBox<T> = record
    Value: T;
    function ReadValue: T;
    function Copy: TBox;
  end;
  TStringBox = specialize TBox<String>;
function TBox.ReadValue: T;
var Temp: T;
begin Temp := Value; Result := Temp end;
function TBox.Copy: TBox;
begin Result.Value := ReadValue end;
var A, B: TStringBox;
begin A.Value := 'bound'; B := A.Copy; Writeln(B.ReadValue) end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "bound\n", flags=flags)


def test_generic_method_binding_across_units(compiler, work):
    files = {
        "prior.pas": """
unit Prior;
interface
const Offset = 1;
implementation
end.
""",
        "boxes.pas": """
unit Boxes;
{$mode delphi}
interface
uses Prior;
type TBox<T> = class
  Value: T;
  function ReadValue: T;
  class function Width: Integer; static;
end;
implementation
function TBox<T>.ReadValue: T;
begin Result := Value + Offset end;
class function TBox<T>.Width: Integer;
begin Result := SizeOf(T) end;
end.
""",
        "first.pas": """
unit First;
interface
uses Boxes;
function Width: Integer;
implementation
function Width: Integer;
begin Result := TBox<Int64>.Width end;
end.
""",
        "second.pas": """
unit Second;
interface
uses Boxes;
function Width: Integer;
implementation
function Width: Integer;
begin Result := TBox<Int64>.Width end;
end.
""",
    }
    source = """
program GenericBinding;
uses Boxes, First, Second;
const Offset = 200;
var B: TBox<Integer>;
begin
  B := TBox<Integer>.Create; B.Value := 41;
  Writeln(B.ReadValue, ' ', First.Width, ' ', Second.Width);
  B.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42 8 8\n", files=files, flags=flags)


def test_invalid_generic_methods(compiler, work):
    reject(compiler, work, """
program Invalid;
type TBox<T> = class procedure Put(X: T); end;
procedure TBox<U>.Put(X: U);
begin end;
begin end.
""", "generic method owner parameters differ")
    reject(compiler, work, """
program Invalid;
type TBox<T> = class
  procedure Put(X: T); overload;
  procedure Put(X: Integer); overload;
end;
var B: TBox<Integer>;
begin end.
""", "duplicate routine 'put'")
    reject(compiler, work, """
program Invalid;
type TBox<T> = class procedure Put(X: T); end;
var B: TBox<Integer>;
begin end.
""", "missing body of 'put'")


def test_generic_record_operator(compiler, work):
    source = """
program BoxSum;
{$mode delphi}
type TBox<T> = record
  Value: T;
  class operator Add(A, B: TBox<T>): TBox<T>;
end;
class operator TBox<T>.Add(A, B: TBox<T>): TBox<T>;
begin Result.Value := A.Value + B.Value end;
var A, B, C: TBox<Integer>;
begin A.Value := 22; B.Value := 20; C := A + B; Writeln(C.Value) end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42\n", flags=flags)


def test_generic_method_expansion_limit(compiler, work):
    reject(compiler, work, """
program Expand;
{$mode delphi}
type TDepth<T> = class
  class procedure Grow; static;
end;
class procedure TDepth<T>.Grow;
begin TDepth<TDepth<T>>.Grow end;
begin TDepth<Integer>.Grow end.
""", "generic specialization nesting exceeds")


def test_delphi_type_overloads(compiler, work):
    files = {"sizedboxes.pas": """
unit SizedBoxes;
{$mode delphi}
interface
type
  TCell<T> = class
    class function Width: Integer; static;
  end;
  TCell = record Value: Byte end;
  TCell<T, U> = class
    class function Width: Integer; static;
  end;
  PCell = ^TCell;
implementation
class function TCell<T>.Width: Integer;
begin Result := SizeOf(T) end;
class function TCell<T, U>.Width: Integer;
begin Result := SizeOf(T) + SizeOf(U) end;
end.
"""}
    source = """
program UseBoxes;
{$mode delphi}
uses SizedBoxes;
var B: TCell; P: PCell;
begin
  B.Value := 42; P := @B;
  Writeln(P^.Value, ' ', TCell<Word>.Width, ' ', SizedBoxes.TCell<Integer, Byte>.Width,
          ' ', TCell<TCell<Byte, Byte>>.Width)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42 2 5 8\n", files=files, flags=flags)
    reject(compiler, work, """
program Duplicate;
{$mode delphi}
type TBox<T> = record end; TBox<U> = class end;
begin end.
""", "duplicate identifier 'TBox'")
    reject(compiler, work, """
program Pointer;
{$mode objfpc}
type generic TBox<T> = record end; PBox = ^TBox;
begin end.
""", "generic type requires type arguments")


def test_dependent_members_and_routines(compiler, work):
    # Specialize nested declarations and layouts, including methods with their own type parameters.
    source = """
program Collections;
{$mode delphi}
type
  TList<T> = class
  public type
    TItems = array of T;
    TEnum = record
      List: TList<T>; Pos: Integer;
      function MoveNext: Boolean;
      function GetCurrent: T;
      property Current: T read GetCurrent;
    end;
    PItem = ^T;
  private
    FItems: TItems;
    class var Made: Integer;
    const Width = SizeOf(T);
    var FCount: Integer;
  public
    constructor Create;
    function Add(const X: T): Integer;
    function GetEnumerator: TEnum;
    function Map<U>(F: Integer; const X: U): U;
    property Items: TItems read FItems;
  end;
  TPair<K, V> = record Key: K; Value: V end;
  TMap<K, V: class> = class
    Pairs: TList<TPair<K, V>>;
  end;
  TBuf<T; const N: Integer> = record
    Data: array[0..N-1] of T;
    function Len: Integer;
  end;
  TUtil = class
    class function Max<T>(A, B: T): T; static;
    function Id<T>(A: T): T;
  end;
constructor TList<T>.Create; begin Inc(Made) end;
function TList<T>.Add(const X: T): Integer;
const Zero: T = Default(T);
begin SetLength(FItems, FCount + 1); FItems[FCount] := X; Result := FCount; Inc(FCount) end;
function TList<T>.GetEnumerator: TEnum; begin Result.List := Self; Result.Pos := -1 end;
function TList<T>.Map<U>(F: Integer; const X: U): U; begin WriteLn(F, ' ', SizeOf(T), SizeOf(U)); Result := X end;
function TList<T>.TEnum.MoveNext: Boolean; begin Inc(Pos); Result := Pos < List.FCount end;
function TList<T>.TEnum.GetCurrent: T; begin Result := List.FItems[Pos] end;
function TBuf<T, N>.Len: Integer; begin Result := N end;
class function TUtil.Max<T>(A, B: T): T; begin if A > B then Result := A else Result := B end;
function TUtil.Id<T>(A: T): T; begin Result := A end;
procedure Swap<T>(var A, B: T); var C: T; begin C := A; A := B; B := C end;
function Sum<T>(const A: array of T): T; var X: T; begin Result := Default(T); for X in A do Result := Result + X end;
var L: TList<string>; S: string; B: TBuf<Word, 5>; I, J: Integer; U: TUtil; LI: TList<Integer>; P: TPair<Integer, string>;
begin
  L := TList<string>.Create; L.Add('a'); L.Add('bc');
  for S in L do Write(S, ';'); WriteLn(TList<string>.Made, TList<Integer>.Made, L.Width);
  WriteLn(L.Map<Byte>(4, 7));
  WriteLn(B.Len, SizeOf(B));
  I := 1; J := 2; Swap<Integer>(I, J); WriteLn(I, J); Swap(I, J); WriteLn(I, J);
  WriteLn(TUtil.Max<Double>(1.5, 2.5):0:1, TUtil.Max(4, 9), TUtil.Max('a', 'c'));
  WriteLn(U.Id<string>('x'), U.Id(12));
  WriteLn(Sum<Integer>([1,2,3]), Sum<string>(['q','w']));
  LI := TList<Integer>.Create; LI.Add(5); for I in LI do WriteLn(I);
  P.Key := 1; P.Value := 'v'; WriteLn(P.Key, P.Value)
end.
"""
    expected = ("a;bc;108\n4 81\n7\n510\n21\n12\n2.59c\nx12\n6qw\n5\n1v\n")
    for flags in ((), ("--separate",)):
        check(compiler, work, source, expected, flags=flags)


def test_objfpc_generic_routines(compiler, work):
    source = """
program Routines;
{$mode objfpc}
{$modeswitch implicitfunctionspecialization}
type
  generic TBox<T: class> = class
    V: T;
    generic function Conv<U>(X: U): U;
    generic function Width<U>: Integer;
  end;
  TO1 = class(TObject) end;
  TOB = specialize TBox<TO1>;
generic function Max<T>(A, B: T): T;
begin if A > B then Exit(A); Result := B end;
generic procedure Show<T>(X: T); forward;
generic procedure Show<T>(X: T);
begin WriteLn(X) end;
generic function TBox.Width<U>: Integer;
begin Result := SizeOf(U) end;
generic function TBox.Conv<U>(X: U): U;
begin Result := X end;
var B: TOB;
begin
  WriteLn(specialize Max<Integer>(3, 4), MAX(7, 6));
  specialize Show<string>('s'); Show(True);
  B := TOB.Create; WriteLn(B.specialize conv<Integer>(8));
  WriteLn(B.specialize Width<Byte>, ' ', B.specialize Width<Int64>); B.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "47\ns\nTRUE\n8\n1 8\n", flags=flags)


def test_specializations_requested_by_bodies(compiler, work):
    # Independent specializations must share type identity, class storage
    # and initialization. The explicitly declared class initializes first
    # and finalizes last.
    boxes = """
unit boxes;
{$mode delphi}
interface
type
  TBox<T> = class
    type TNode = record V: T; N: Integer; end;
    class var Made: Integer; Last: T; Log: string;
    var Node: TNode;
    class constructor Create;
    class destructor Destroy;
    constructor Create(const V: T);
    function Show: string; virtual;
  end;
implementation
function Mark(N: Integer): string; begin Str(N, Result); Result := '#' + Result end;
class constructor TBox<T>.Create; begin Made := 100; Log := 'log' end;
class destructor TBox<T>.Destroy; begin WriteLn('closed ', Made, Log) end;
constructor TBox<T>.Create(const V: T); begin Node.V := V; Inc(Made); Last := V; Node.N := Made end;
function TBox<T>.Show: string; begin Result := Mark(Node.N) + Log end;
end.
"""
    left = """
unit left;
{$mode delphi}
interface
function Make(N: Integer): TObject;
implementation
uses boxes;
function Make(N: Integer): TObject; begin Result := TBox<Integer>.Create(N) end;
end.
"""
    right = """
unit right;
{$mode delphi}
interface
procedure Use(O: TObject);
implementation
uses boxes;
procedure Use(O: TObject);
var S: TBox<string>;
begin
  WriteLn(O is TBox<Integer>, ' ', O is TBox<string>, ' ', TBox<Integer>(O).Show, ' ', TBox<Integer>.Made, ' ', TBox<Integer>.Last);
  S := TBox<string>.Create('q'); WriteLn(S.Show, S.Last); S.Free
end;
end.
"""
    source = """
program main;
{$mode delphi}
uses left, right, boxes;
var O: TObject; B: TBox<Integer>;
  P: reference to procedure(X: Integer);
begin
  O := Make(5); Use(O); O.Free;
  P := procedure(X: Integer)
    type TPair = record A, B: Integer; end;
    var R: TPair; L: TBox<TPair>;
    begin R.A := X; R.B := X * 2; L := TBox<TPair>.Create(R); WriteLn(L.Node.V.B, L.Made); L.Free end;
  P(4);
  B := TBox<Integer>.Create(8); WriteLn(B.Show, B.Made); B.Free
end.
"""
    expected = """\
TRUE FALSE #101log 101 5
#101logq
8101
#102log102
closed 101log
closed 101log
closed 102log
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, expected, files={"boxes.pas": boxes, "left.pas": left, "right.pas": right}, flags=flags)
    # Rebuild every object containing the edited generic body.
    boxes = boxes.replace("'#' + Result", "'@' + Result")
    check(compiler, work, source, expected.replace("#", "@"),
          files={"boxes.pas": boxes, "left.pas": left, "right.pas": right}, flags=("--separate",))


def test_constants_from_bodies(compiler, work):
    # An inline variable specializes its type while First is being bound.
    # Later routines read the same constants.
    source = """
program BodyConstants;
{$mode delphi}
uses SysUtils;
type
  TShade = (Red, Green, Blue);
  TBuf<T; const N: Integer; const S: String> = record
    const
      Twice = N * 2;
      Mask = [N, N + 3];
      Name: String = S + '!';
    type
      TSize = (Small = N, Large = N + 100);
    function Text(A: Integer = N * 10): String;
    function Has(I: Integer): Boolean;
  end;
function TBuf<T, N, S>.Text(A: Integer): String;
begin Result := Name + IntToStr(A + Twice + Ord(High(TSize))) end;
function TBuf<T, N, S>.Has(I: Integer): Boolean;
begin Result := I in Mask end;
procedure First;
begin
  var B: TBuf<Byte, 7, 'first'>;
  const Local = 'inline' + '-' + 'text';
  WriteLn(B.Text, ' ', Local, ' ', B.Has(10));
end;
procedure Filler(A, B, C: Integer);
begin WriteLn(((A + B) * (C - A)) div (B + 1), ' ', (A shl 3) or (B and C), ' ', IntToStr(A) + '/' + IntToStr(B)) end;
procedure Second;
begin
  var B: TBuf<Byte, 7, 'first'>;
  var C: TBuf<TShade, 9, 'second'>;
  WriteLn(B.Text, ' ', B.Twice, ' ', Ord(B.TSize.Small), ' ', B.Has(7), B.Has(8));
  WriteLn(C.Text(1), ' ', C.Twice, ' ', C.Has(12));
end;
begin First; Filler(3, 4, 11); Second end.
"""
    check(compiler, work, source, """first!191 inline-text TRUE
11 24 3/4
first!191 14 7 TRUEFALSE
second!128 18 TRUE
""")


def test_interface_types_before_implementation_uses(compiler, work):
    check(compiler, work, """
program Main;
uses Handles;
begin WriteLn(SizeOf(Open(3)), ' ', Open(3)) end.
""", "8 4\n", files={"Handles.pas": """
unit Handles;
interface
type THandle = Int64;
function Open(Value: THandle): THandle;
implementation
uses Narrow;
function Open(Value: THandle): THandle;
begin Result := Value + SizeOf(Narrow.THandle) div 2 end;
end.
""", "Narrow.pas": """
unit Narrow;
interface
type THandle = Word;
implementation
end.
"""})


def test_array_type_identity(compiler, work):
    # Identical array layouts can have distinct type identities.
    files = {"Defs.pas": """
unit Defs;
{$mode delphi}
interface
type
  TZero = array[0..1] of Integer;
  TOne = array[1..2] of Integer;
  TState<T> = class
    class var N: Integer;
  end;
implementation
end.
""", "Other.pas": """
unit Other;
{$mode delphi}
interface
procedure Update;
implementation
uses Defs;
procedure Update;
begin TState<TOne>.N := 2 end;
end.
"""}
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program Main;
{$mode delphi}
uses Defs, Other;
begin
  TState<TZero>.N := 1;
  Update;
  WriteLn(TState<TZero>.N);
  WriteLn(TypeInfo(TZero) = TypeInfo(TOne))
end.
""", "1\nFALSE\n", files=files, flags=flags)


def test_generic_class_constructor_order(compiler, work):
    config = """
unit Config;
{$mode delphi}
interface
var Seed: Integer;
implementation
initialization Seed := 42
finalization Seed := -1
end.
"""
    source = """
program Main;
{$mode delphi}
uses Config;
type
  TCache<T> = class
    class var N: Integer;
    class constructor Init;
    class destructor Done;
  end;
class constructor TCache<T>.Init;
begin N := Seed end;
class destructor TCache<T>.Done;
begin WriteLn(Seed) end;
begin WriteLn(TCache<Integer>.N) end.
"""
    # Compare body-only specialization with an explicit declaration.
    alias = source.replace("begin WriteLn(TC", "type TIntCache = TCache<Integer>;\nbegin WriteLn(TC")
    assert alias != source
    for text in (source, alias):
        for flags in ((), ("--separate",)):
            check(compiler, work, text, "42\n42\n", files={"Config.pas": config}, flags=flags)


def test_unused_generics(compiler, work):
    # Check nondependent names in unused generics.
    header = """
program Unused;
{$mode delphi}
type
  TBase = class
    procedure Greet;
  end;
  TBox<T> = class
    Value: T;
    procedure Put(const X: T);
  end;
  TPair<K: class; V: TBase> = record
    Key: K;
    Item: V;
    procedure Go;
  end;
  TLine<const N: Integer> = record
    Items: array[1..N] of Integer;
    function Sum: Integer;
  end;
procedure TBase.Greet; begin end;
"""
    box = "procedure TBox<T>.Put(const X: T); begin %s end;\n"
    pair = "procedure TPair<K, V>.Go; begin %s end;\n"
    line = "function TLine<N>.Sum: Integer; var I: %s; begin Result := 0; for I := 1 to N do Inc(Result, Items[I]) end;\n"
    swap = "function Swap<T>(A: T): T; begin %s end;\n"
    good = [box % "Value := X", pair % "Item.Greet; Key.Free", line % "Integer", swap % "Result := A"]
    for flags in ((), ("--separate",)):
        # Defer argument-dependent checks until specialization.
        dependent = [box % "Value.Missing(X); with X do Anything; Value := X + 1",
                     pair % "WriteLn(Key.Size); Item.Greet", line % "Integer", swap % "Result := A.Next^[0]"]
        for bodies in (good, dependent):
            check(compiler, work, header + "".join(bodies) + "begin WriteLn('ok') end.\n", "ok\n", flags=flags)
        for i, bad, name in ((0, box % "Vaule := X", "identifier 'Vaule'"),
                             (1, pair % "Item.Greet; WriteLn(Kye.ClassName)", "identifier 'Kye'"),
                             (2, line % "Integr", "type 'Integr'"),
                             (3, swap % "Result := B", "identifier 'B'")):
            reject(compiler, work, header + "".join(good[:i] + [bad] + good[i + 1:]) + "begin end.\n",
                   "error: unknown " + name, flags=flags)


def test_late_constructor_order(compiler, work):
    # Late specializations initialize in first-use order and finalize in reverse.
    source = """
program Order;
{$mode delphi}
type
  TBox<T> = class
    class constructor Init;
    class destructor Done;
    class var N: Integer;
  end;
%sclass constructor TBox<T>.Init; begin Write('i', SizeOf(T), ' ') end;
class destructor TBox<T>.Done; begin Write('f', SizeOf(T), ' ') end;
begin
  TBox<Byte>.N := 9; TBox<Integer>.N := 100; TBox<Int64>.N := 1;
  Write('run ')
end.
"""
    for names in "", "TA = TBox<Byte>; TB = TBox<Integer>; TC = TBox<Int64>;\n":
        for flags in ((), ("--separate",)):
            check(compiler, work, source % names, "i1 i4 i8 run f8 f4 f1 ", flags=flags)


def test_equal_constant_arguments(compiler, work):
    # The same value selects the same specialization, however it is written.
    files = {"Boxes.pas": """
unit Boxes;
{$mode delphi}
interface
type
  TText<const S: string> = class class var X: Integer; end;
  TReal<const R: Double> = class class var X: Integer; end;
implementation
end.
""", "Setter.pas": """
unit Setter;
{$mode delphi}
interface
procedure Fill;
implementation
uses Boxes;
const Name = UnicodeString('hello'); Half = 1 / 2;
procedure Fill; begin TText<Name>.X := 42; TReal<Half>.X := 7 end;
end.
"""}
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program Main;
{$mode delphi}
uses Setter, Boxes;
begin Fill; WriteLn(TText<'hello'>.X, ' ', TReal<0.5>.X, ' ', TText<'other'>.X) end.
""", "42 7 0\n", files=files, flags=flags)
