from pascal.support import check, reject


def test_declaration_groups(compiler, work):
    check(compiler, work, """
program Groups;
type
  PNode = ^TNode;
  TKind = (Small = 2, Medium = Small + 1, Large);
  TCounts = array[Small..Large] of Integer;
  TNode = record
    Next: PNode;
    Counts: TCounts;
  end;
const Initial: TCounts = (11, 21, 31);
var A, B: TNode;
begin
  A.Next := @B;
  B.Counts := Initial;
  writeln(A.Next^.Counts[Medium] + B.Counts[Large])
end.
""", "52\n")


def test_forward_pointer_shadows_import(compiler, work):
    check(compiler, work, """
program ForwardReference;
uses Prior;
type
  PCell = ^TCell;
  TSlots = array[0..1] of PCell;
  TCell = record First, Extra: Integer end;
var Slots: TSlots; Cell: TCell;
begin
  Cell.Extra := 42;
  Slots[1] := @Cell;
  writeln(Slots[1]^.Extra, ' ', SizeOf(Slots[1]^))
end.
""", "42 8\n", files={"prior.pas": """
unit Prior;
interface
type TCell = record First: Integer end;
implementation
end.
"""})


def test_nested_declarations(compiler, work):
    check(compiler, work, """
program Inner;
const Offset = 5;
function Pair(A, B: Integer; C: Integer = 1): Integer;
type TPair = record Left, Right: Integer end;
var P: TPair;
  procedure Fill(var T: TPair; X, Y: Integer);
  const Offset = 2;
  begin
    T.Left := X + Offset;
    T.Right := Y
  end;
begin
  Fill(P, A, B);
  Result := P.Left + P.Right + C + Offset
end;
begin writeln(Pair(11, 23)) end.
""", "42\n")


def test_static_initializers(compiler, work):
    check(compiler, work, """
program Initializers;
type
  TKind = (First, Last);
  TPair = record Left, Spare, Right: Integer end;
  TPairs = array[TKind] of TPair;
  TReader = function: Integer;
const
  Selected = case Last of First: 1; Last: Round(Sqrt(16)) end;
  Pairs: TPairs = ((Left: 10; Right: 20), (Right: Selected));
var
  Count: Integer = 8;
  C: Char;
  Location: PInteger = @Count;
  Alias: Integer absolute Pairs[Last].Right;
  Bound: PInteger = @Alias;
function ReadCount: Integer;
begin Result := Location^ end;
const ReadIt: TReader = @ReadCount;
      CharLength = Length(C);
begin
  WriteLn(Pairs[First].Left + Pairs[First].Right + Bound^ + ReadIt(),
          ' ', Pairs[First].Spare, ' ', Assigned(Default(PInteger)));
  WriteLn(CharLength, ' ', Ord(Low('a')), ' ', Ord(High('a')))
end.
""", "42 0 FALSE\n1 0 255\n")


def test_default_arguments(compiler, work):
    check(compiler, work, """
program Defaults;
const Answer = 42;
type TRead = function(X: Integer = 7): Integer;
function Read(X: Integer = Answer): Integer; forward;
function Read(X: Integer): Integer;
begin Result := X end;
procedure Print(A: Integer = Default(Integer); const S: string = 'ok');
begin WriteLn(A, ' ', S) end;
procedure Run;
const Answer = 13;
var Fn: TRead;
begin
  Fn := @Read;
  WriteLn(Read, ' ', Fn());
  Print
end;
begin Run end.
""", "42 7\n0 ok\n")


def test_repeated_defaults(compiler, work):
    check(compiler, work, """
program ForwardDefaults;
type TBits = set of Byte;
const
  Bits = [1..4] - [2,3];
  N = Ord(4 in Bits) + Ord(Bits = [4,1]) + Ord(Assigned(Pointer(1)));
procedure Print(A: TBits = Bits; const Text: string = 'ok'; P: Pointer = nil);
forward;
procedure Print(A: TBits = [1] + [4]; const Text: string = 'o' + 'k'; P: Pointer = Pointer(0));
begin
  if (1 in A) and (4 in A) and not Assigned(P) then WriteLn(N, ' ', Text)
end;
begin Print end.
""", "3 ok\n")


def test_ordinal_constant_width(compiler, work):
    check(compiler, work, """
program Bounds;
const AboveByte = Succ(High(Byte));
      BelowByte = Pred(Low(Byte));
      AboveCardinal = Succ(High(Cardinal));
var B: Byte;
begin
  B := High(Byte);
  WriteLn(AboveByte, ' ', BelowByte, ' ', AboveCardinal, ' ', Succ(B));
  WriteLn(SizeOf(AboveByte), ' ', SizeOf(BelowByte), ' ', SizeOf(AboveCardinal));
  WriteLn(Ord(Chr(256)) = 0, ' ', Ord(Chr(-1)) = 255)
end.
""", "256 -1 4294967296 0\n2 1 8\nTRUE TRUE\n")


def test_invalid_declarations(compiler, work):
    template = """
program Invalid;
type TKind = (First, Last);
     TPair = record X, Y: Integer end;
var N: Integer; Items: array[0..1] of Integer;
function Next: Integer;
begin Inc(N); Result := N end;
%s;
begin end.
"""
    for declaration, diagnostic in (
        ("const C = N + 1", "expected a constant expression"),
        ("const C = Next()", "expected a constant expression"),
        ("const C = if True then 1 else Next", "expected a constant expression"),
        ("var X: Integer = case N of 0: 1; else 2 end", "expected a constant expression"),
        ("var X: Integer = Next", "expected a constant expression"),
        ("var A, B: Integer = 1", "only one variable"),
        ("threadvar T: Integer = 1", "cannot initialize a thread variable"),
        ("var X: Integer = Later; const Later = 1", "unknown identifier 'Later'"),
        ("const P: Pointer = @Later; var Later: Integer", "unknown identifier 'Later'"),
        ("var X: Integer absolute X", "cannot refer to itself"),
        ("var X: Integer absolute Items[N]", "fixed storage location"),
        ("const C: TPair = (X: Next)", "expected a constant expression"),
        ("const C: TPair = (Y: 2; X: 1)", "declaration order"),
        ("const C: TPair = (X: 1; X: 2)", "declaration order"),
        ("const C = Succ(Last)", "constant outside range"),
        ("const C = Pred(False)", "constant outside range"),
        ("const C = Ord(2.5)", "expected an ordinal value"),
        ("const C = Abs(True)", "expected a numeric value"),
        ("const C = Assigned(1)", "Assigned requires"),
        ("procedure F(X: Integer = Next); begin end", "expected a constant expression"),
        ("procedure F(X: Integer = True); begin end", "incompatible types"),
        ("procedure F(var X: Integer = 1); begin end", "cannot have a default"),
        ("procedure F(X, Y: Integer = 1); begin end", "only one parameter"),
        ("procedure F(X: Integer = 1; Y: Integer); begin end", "expected a default value"),
        ("procedure F(X: Integer = 1); forward; procedure F(X: Integer = 2); begin end",
         "default value differs"),
        ("procedure F(X: Single = 1.000000001); forward; procedure F(X: Single = 1.000000002); begin end",
         "default value differs"),
        ("type TBits = set of Byte; procedure F(X: TBits = [1,2]); forward;"
         " procedure F(X: TBits = [2,3]); begin end", "default value differs"),
    ):
        reject(compiler, work, template % declaration, diagnostic)


def test_qualified_names(compiler, work):
    check(compiler, work, """
program Qualified;
type
  TGrid = class
    public type TCell = record Value: Integer end;
    public
      Cell: TCell;
      function Total(const A: TCell): Integer;
  end;
  TGrid2 = class(TGrid);
  TShade = (Green = 2, Blue, Red);
  TColors = array[TShade.Green..TShade.Red] of TGrid.TCell;
function TGrid.Total(const A: TCell): Integer;
begin Result := Cell.Value + A.Value end;
var C: TColors; G: TGrid2;
begin
  C[TShade.Red].Value := 2;
  G := TGrid2.Create;
  G.Cell.Value := 40;
  writeln(G.Total(C[Red]));
  G.Free
end.
""", "42\n")


def test_scoped_enum(compiler, work):
    source = """
program Scoped;
{$SCOPEDENUMS ON}
type TColor = (Red, Green);
     TLight = (Green, Yellow, Red);
begin writeln(Ord(TColor.Green), Ord(TLight.Green)) end.
"""
    check(compiler, work, source, "10\n")
    reject(compiler, work, source.replace("TColor.Green", "Green"), "unknown identifier")


def test_missing_declaration_type(compiler, work):
    reject(compiler, work, "program Bad; var X, Y: ; begin end.", "expected type")


def test_unresolved_pointer(compiler, work):
    reject(compiler, work, "program Bad; type P = ^Unknown; begin end.", "unknown pointer target")


def test_circular_inheritance(compiler, work):
    reject(compiler, work, "program Bad; type T = class(T) end; begin end.", "circular inheritance")


def test_unresolved_class(compiler, work):
    reject(compiler, work, "program Bad; type T = class; var V: T; begin end.", "incomplete type")


def test_forward_metaclass(compiler, work):
    check(compiler, work, """
program Metaclass;
type TFactory = class of TProduct;
     TProduct = class end;
var F: TFactory; P: TProduct;
begin
  F := TProduct;
  P := F.Create;
  WriteLn(P.ClassName);
  P.Free
end.
""", "TProduct\n")
    reject(compiler, work, "program Bad; type T = class of Integer; begin end.", "expected a class type")


def test_record_helpers(compiler, work):
    check(compiler, work, """
program Helpers;
type
  TIntHelper = record helper for Integer
    procedure Add(A, B: Integer);
  end;
  TPair = record
    Left, Right: Integer;
    function Total: Integer;
  end;
  TPairHelper = record helper for TPair
    function Sum: Integer;
    function Total: Integer;
  end;
procedure TIntHelper.Add(A, B: Integer);
begin Inc(Self, A+B) end;
function TPair.Total: Integer;
begin Result := 1 end;
function TPairHelper.Sum: Integer;
begin Result := Left + Self.Right end;
function TPairHelper.Total: Integer;
begin Result := Sum end;
var N: Integer; P: TPair;
begin
  N := 10;
  N.Add(20, 12);
  P.Left := 20;
  P.Right := 22;
  writeln(N, ' ', P.Sum, ' ', P.Total, ' ', SizeOf(P))
end.
""", "42 42 42 8\n")


def test_helper_scope(compiler, work):
    files = {}
    for unit, value in (("First", 1), ("Second", 2)):
        files[unit + ".pas"] = f"""
unit {unit};
interface
type THelper = record helper for Integer
  function Addend: Integer;
end;
implementation
function THelper.Addend: Integer;
begin Result := Self + {value} end;
end.
"""
    check(compiler, work, """
program Precedence;
uses First, Second;
var I: Integer;
begin
  I := 40;
  WriteLn(I.Addend)
end.
""", "42\n", files=files)


def test_type_helpers(compiler, work):
    check(compiler, work, """
program Helpers;
{$mode objfpc}{$H+}
uses Bits;
var B: TBits; A: TNumbers; Obj: TCounter;
begin
  B := TBits.Make(258);
  WriteLn(B.Value);
  B.Value := 9;
  WriteLn(B);
  A.Append(17);
  A.Append(B.Value);
  WriteLn(A.Last, ' ', Length(A));
  Obj := TCounter.Create;
  Obj.N := 7;
  WriteLn(Obj.DoubleValue);
  Obj.Free
end.
""", "2\n265\n9 2\n14\n", flags=("--separate",), files={"bits.pas": """
unit Bits;
{$mode objfpc}{$H+}
{$modeswitch typehelpers}
interface
type
  TBits = type LongWord;
  TBitsHelper = type helper for TBits
    class function Make(N: LongWord): TBits; static;
  private
    function GetByte: Byte;
    procedure SetByte(N: Byte);
  public
    property Value: Byte read GetByte write SetByte;
  end;
  TNumbers = array of Integer;
  TNumberHelper = type helper for TNumbers
    procedure Append(N: Integer);
    function Last: Integer;
  end;
  TCounter = class N: Integer end;
  TCounterHelper = type helper for TCounter
    function DoubleValue: Integer;
  end;
implementation
class function TBitsHelper.Make(N: LongWord): TBits;
begin Result := N end;
function TBitsHelper.GetByte: Byte;
begin Result := Self and $ff end;
procedure TBitsHelper.SetByte(N: Byte);
begin Self := (Self and $ffffff00) or N end;
procedure TNumberHelper.Append(N: Integer);
begin SetLength(Self, Length(Self) + 1); Self[High(Self)] := N end;
function TNumberHelper.Last: Integer;
begin Result := Self[High(Self)] end;
function TCounterHelper.DoubleValue: Integer;
begin Result := Self.N + N end;
end.
"""})
    reject(compiler, work, """
program NoHelpers;
{$mode objfpc}{$push}{$modeswitch typehelpers}{$pop}
type TExtra = type helper for Integer end;
begin end.
""", "type helper requires modeswitch typehelpers")
    reject(compiler, work, """
program BadTarget;
{$mode delphi}{$modeswitch typehelpers}
type TExtra = type helper for Integer end;
     TMore = type helper for TExtra end;
begin end.
""", "cannot be extended by a helper")


def test_helper_fields(compiler, work):
    reject(compiler, work, """
program Bad;
type THelper = record helper for Integer
  Extra: Byte;
end;
begin end.
""", "helper cannot add fields")


def test_record_composition(compiler, work):
    check(compiler, work, """
program Compose;
{$modeswitch recordcomposition}
type
  TCounter = record
    Value: Integer;
    procedure Add(N: Integer);
  end;
  TNamed = record Tag: Integer; contains Child: TCounter end;
  TAlias = record Item: TNamed; contains alias Item end;
  TAnonymous = record Leading: Integer; contains TCounter end;
  TUnion = record
    case Boolean of
      True: (contains Counter: TCounter);
      False: (Raw: Integer)
  end;
procedure TCounter.Add(N: Integer);
begin Inc(Value, N) end;
var A: TAlias; B: TAnonymous; C: TUnion;
begin
  A.Tag := 10; A.Add(20); A.Value := A.Value + 2;
  B.Leading := 5; B.Add(8);
  C.Add(7);
  writeln(A.Item.Child.Value, ' ', A.Tag, ' ', B.Leading, ' ', B.Value, ' ', C.Raw);
  writeln(SizeOf(A), ' ', SizeOf(B), ' ', SizeOf(C))
end.
""", "22 10 5 8 7\n8 8 4\n")
    reject(compiler, work, """
program Bad;
{$modeswitch recordcomposition}
type TBad = record contains alias Missing; end;
begin end.
""", "expected an existing field")


def test_type_inquiry(compiler, work):
    check(compiler, work, """
program Inquiry;
{$mode objfpc}
{$DELPHIINTEGER32 ON}
{$R+}
var N, I: Integer; Data: array[0..1] of Byte;
function ReadOne: Word;
begin Inc(N); Result := 9 end;
type
  TElement = type of Data[I];
  TAnswer = type of ReadOne;
  PAnswer = ^type of ReadOne;
  TSum = type of (ReadOne + ReadOne);
var V: TAnswer; P: PAnswer;
begin
  I := 99; P := @V; P^ := 1025;
  writeln(SizeOf(TElement), ' ', SizeOf(TAnswer), ' ', SizeOf(TSum));
  writeln(SizeOf(type of Data[I]), ' ', type of Data[I](V), ' ', N)
end.
""", "1 2 4\n1 1 0\n")
    reject(compiler, work, """
program Bad;
{$mode delphi}
var A: Integer; B: type of A;
begin end.
""", "requires modeswitch typeinquiry")
    reject(compiler, work, """
program Bad;
{$mode objfpc}
var A: type of Integer;
begin end.
""", "expected a typed expression")


def test_conditional_expressions(compiler, work):
    check(compiler, work, """
program Selection;
{$mode delphi}
type TChoice = (First, Middle, Last);
var N: Integer; S: string; C: TChoice;
    Initial: Integer = case Last of First, Middle: 0; Last: 1 end;
function Mark(V: Integer): Integer;
begin N := 10*N + V; Result := V end;
begin
  C := Middle;
  writeln(if Mark(Initial) = 1 then Mark(2) else Mark(3));
  writeln(case Mark(4) of 0, 2: Mark(5); 3..7: Mark(6); else Mark(7) end);
  S := case C of
    First: 'first'; Middle: if N=1246 then 'ok' else 'x'; Last: 'last'
  end;
  writeln(N, ' ', S)
end.
""", "2\n6\n1246 ok\n")
    reject(compiler, work, """
program Bad;
var B: Boolean; I: Integer;
begin I := case B of True: 1 end end.
""", "not exhaustive")
    reject(compiler, work, """
program Bad;
var S: string;
begin S := if True then 'text' else 1 end.
""", "incompatible types")


def test_subrange_kinds(compiler, work):
    check(compiler, work, """
program OrdinalRanges;
type
  TColor = (Red, Green, Blue);
  TVisible = Green..Blue;
  TLetters = 'b'..'y';
var C: TVisible; L: TLetters;
begin
  C := Green; L := 'k';
  writeln(C, ' ', L, ' ', Low(TLetters), ' ', High(TVisible))
end.
""", "Green k b Blue\n")


def test_strict_private(compiler, work):
    source = """
program Visibility;
{$modeswitch recordcomposition}
type
  TChild = record Answer: Integer end;
  TCounter = record
  strict private
    Child: TChild;
    function GetValue: Integer;
  public
    contains alias Child;
    property Value: Integer read GetValue;
  end;
function TCounter.GetValue: Integer;
begin Result := Child.Answer end;
var C: TCounter;
begin C.Answer := 42; WriteLn(C.Value) end.
"""
    check(compiler, work, source, "42\n")
    for private in ("C.Child.Answer", "C.GetValue"):
        reject(compiler, work, source.replace("C.Value", private), "strict private member")
    reject(compiler, work, source.replace("public", "strict private"), "strict private member")


def test_qualified_visibility(compiler, work):
    files = {
        "dependency.pas": """
unit Dependency;
interface
type TCount = Integer;
const Amount = 40;
implementation
end.
""",
        "provider.pas": """
unit Provider;
interface
uses Dependency;
type TTotal = Dependency.TCount;
function Total: TTotal;
implementation
const Extra = 2;
function Total: Provider.TTotal;
begin Result := Dependency.Amount + Provider.Extra end;
end.
""",
    }
    source = """
program Client;
uses Provider;
var N: Provider.TTotal;
begin N := Provider.Total; System.WriteLn(N) end.
"""
    check(compiler, work, source, "42\n", files=files)
    for value in ("Provider.Amount", "Provider.Extra", "Dependency.Amount", "Provider.Length('x')"):
        reject(compiler, work, source.replace("Provider.Total", value), "unknown identifier", files=files)
    reject(compiler, work, source.replace("Provider.TTotal", "Dependency.TCount"),
           "unknown unit", files=files)
    reject(compiler, work, source.replace("Provider.TTotal", "Provider.TCount"),
           "unknown type", files=files)


def test_namespaced_unit(compiler, work):
    check(compiler, work, """
program Client;
uses Shapes.Geometry;
var P: Shapes.Geometry.TGrid.TPoint;
begin
  P.X := Shapes.Geometry.Width;
  writeln(P.X)
end.
""", "42\n", files={"shapes.geometry.pas": """
unit Shapes.Geometry;
interface
type TGrid = class
  public type TPoint = record X: Integer end;
end;
const Width = 42;
implementation
end.
"""})


def test_noreturn(compiler, work):
    check(compiler, work, """
program NoReturnCalls;
uses SysUtils;
procedure Stop; noreturn; forward;
procedure Fail;
begin
  raise Exception.Create('caught')
end;
procedure Stop;
begin
  try
    Fail
  except
    on E: Exception do begin writeln(E.Message); Halt(7) end
  end
end;
begin
  Stop;
  writeln('unreachable')
end.
""", "caught\n", status=7)
    for statement in ("exit", ""):
        check(compiler, work, f"""
program BrokenContract;
procedure Stop; noreturn;
begin {statement} end;
begin Stop; writeln('unreachable') end.
""", status=255, stderr="noreturn routine Stop returned\n")


def test_noreturn_errors(compiler, work):
    reject(compiler, work, """
program BadRaise;
procedure Stop; noreturn;
begin raise TObject.Create end;
begin Stop end.
""", "unprotected raise")
    reject(compiler, work, """
program BadForward;
procedure Stop; forward;
procedure Stop; noreturn;
begin Halt(0) end;
begin Stop end.
""", "noreturn missing from previous declaration")
    reject(compiler, work, """
program BadVirtual;
type T = class procedure Stop; virtual; noreturn; end;
begin end.
""", "noreturn is not allowed")
