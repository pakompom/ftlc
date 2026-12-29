from pascal.support import check, reject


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


def test_late_generic_class_numbering(compiler, work):
    # The descendant first appears after both tests have been bound. It
    # changes the size of one interval and the starting ID of the other.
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
        ("TBox<T> = record Value: Missing end;", "Integer", "unknown type 'Missing'"),
        ("TBox<T: class> = class end;", "Integer", "generic type constraints are unsupported"),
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
""", "generic specialization produces duplicate method signatures")
    reject(compiler, work, """
program Invalid;
type TBox<T> = class procedure Put(X: T); end;
var B: TBox<Integer>;
begin end.
""", "missing body of 'put'")
    reject(compiler, work, """
program Invalid;
type TBox<T> = record Value: T end;
     TOuter<T> = record Bytes: array[0..SizeOf(TBox<T>)] of Byte end;
begin end.
""", "layout depends on a generic type parameter")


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
