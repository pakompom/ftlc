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
