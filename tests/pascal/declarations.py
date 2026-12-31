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


def test_record_pointer_cycle(compiler, work):
    source = """
program Family;
type
  PNode = ^TNode;
  TLinks = record Children: array of PNode end;
  TNode = record
    Links: array[0..1] of TLinks;
    Name: AnsiString
  end;
var A, B: TNode;
begin
  SetLength(A.Links[0].Children, 1);
  A.Links[0].Children[0] := @B;
  B.Name := 'child';
  WriteLn(A.Links[0].Children[0]^.Name)
end.
"""
    check(compiler, work, source, "child\n")
    check(compiler, work, source, "child\n", flags=['--separate'])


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


def test_declaration_point(compiler, work):
    check(compiler, work, """
program Earlier;
uses Prior;
{$i early.inc}
const Value = 5;
type TNumber = LongWord;
var Prior: Integer = 8;
function Length(S: String): Integer;
begin Result := 7 end;
begin Show; Write(Value, SizeOf(TNumber), Length('abc'), Prior) end.
""", "333135478", files={
        "prior.pas": """
unit Prior;
interface
const Value = 3;
type TNumber = Byte;
implementation
end.
""",
        "early.inc": """
{$if SizeOf(TNumber) <> 1}{$fatal bad-size}{$endif}
procedure Show(X: Integer = Value);
begin Write(X, Value, Prior.Value, SizeOf(TNumber), Length('abc')) end;
""",
    })


def test_nested_binding(compiler, work):
    check(compiler, work, """
program Nested;
const K = 1;
procedure Outer;
  procedure Later; forward;
  procedure Early;
  begin Write(K); Later end;
  const K = 2;
  procedure Later;
  begin Write(K) end;
begin Early end;
begin Outer end.
""", "12")


def test_overload_scope(compiler, work):
    check(compiler, work, """
program Imports;
uses First, Second;
procedure Early;
begin Write(Pick(Integer(2)), Second.Pick(Integer(2))) end;
function Pick(X: Integer): Integer; overload;
begin Result := 7 end;
begin Early; Write(Pick(Integer(2)), Pick(Int64(2))) end.
""", "3575", files={
        "first.pas": """
unit First;
interface
function Pick(X: Integer): Integer;
implementation
function Pick(X: Integer): Integer;
begin Result := 3 end;
end.
""",
        "second.pas": """
unit Second;
interface
function Pick(X: Int64): Integer; overload;
implementation
function Pick(X: Int64): Integer;
begin Result := 5 end;
end.
""",
    })
    reject(compiler, work, """
program Callback;
uses First, Second;
type TInt = function(X: Integer): Integer;
var F: TInt;
begin F := Pick end.
""", "incompatible signature")


def test_implementation_overloads(compiler, work):
    check(compiler, work, """
program Client;
uses Provider;
begin Early; Late; Write(Pick(Int64(2))) end.
""", "3353", flags=("--separate",), files={"provider.pas": """
unit Provider;
interface
function Pick(X: Int64): Integer; overload;
procedure Early;
procedure Late;
implementation
procedure Early;
begin Write(Provider.Pick(Integer(2))) end;
function Pick(X: Integer): Integer; overload;
begin Result := 5 end;
function Pick(X: Int64): Integer;
begin Result := 3 end;
procedure Late;
begin Write(Pick(Int64(2)), Provider.Pick(Integer(2))) end;
end.
"""})


def test_handler_with_scope(compiler, work):
    check(compiler, work, """
program Handler;
type TFailure = class X: Integer end;
     TData = record E: Integer end;
var R: TData; E: Integer = 9;
procedure Show;
begin
  with R do
    try raise TFailure.Create
    except
      on E: TFailure do begin
        E.X := 6;
        Write(E.X);
        with R do begin E := 3; Write(E) end;
        Write(E.X)
      end
    end;
  Write(E)
end;
begin Show end.
""", "6369")


def test_future_names(compiler, work):
    for declarations, message in (
        ("procedure Early; begin Write(K) end; var K: Integer;", "unknown identifier 'K'"),
        ("procedure Outer; procedure Early; begin Later end; procedure Later; begin end; begin Early end;",
         "unknown identifier 'Later'"),
        ("(*$if\n   SizeOf(TNumber) <> 1*){$fatal bad-size}{$endif}\ntype TNumber = Byte;",
         "main.pas:2:11: error: unknown identifier 'TNumber'"),
        ("procedure F(X: Integer); forward; procedure F(Y: Integer); begin end;", "parameter name differs"),
        ("type TFailure = class end; procedure P; begin try raise TFailure.Create except "
         "on E: TAlias do Write(Assigned(E)) end end; type TAlias = TFailure;", "unknown type 'TAlias'"),
    ):
        reject(compiler, work, f"program Future; {declarations} begin end.", message)
    reject(compiler, work, "program Client; uses Provider; begin Early end.",
           "unknown identifier 'K'", files={"provider.pas": """
unit Provider;
interface
procedure Early;
implementation
procedure Early;
begin Write(Provider.K) end;
const K = 1;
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


def test_nested_frames(compiler, work):
    check(compiler, work, """
program Frames;
{$mode delphi}
uses SysUtils;
type TCounter = record
  Value: Integer;
  function Walk(var N: Integer; const Prefix: AnsiString): AnsiString;
end;
function TCounter.Walk(var N: Integer; const Prefix: AnsiString): AnsiString;
var Local: Integer;
    Alias: Integer absolute Local;
    State: AnsiString;
  procedure Step(K: Integer); forward;
  procedure Next(K: Integer);
    procedure Resume;
    begin
      Inc(Alias);
      Step(K - 1)
    end;
  begin
    if K > 0 then Resume
  end;
  procedure Step;
  begin
    Inc(Value, 10);
    if K > 0 then Next(K - 1)
  end;
  procedure Finish(var A: Integer);
    procedure WriteBack;
    begin
      Walk := Prefix + State + IntToStr(A) + '/' + IntToStr(Self.Value)
    end;
  begin
    try
      Inc(N);
      Inc(A, Local);
      State := '!';
      Exit
    finally
      WriteBack
    end
  end;
begin
  Local := 0;
  Step(4);
  Finish(N)
end;
var Counter: TCounter;
    Total: Integer;
begin
  Total := 7;
  Writeln(Counter.Walk(Total, 'A'));
  Writeln(Total, ' ', Counter.Value)
end.
""", "A!10/30\n10 30\n")


def test_nested_reentry(compiler, work):
    # Each recursive entry owns a separate open-array copy and local K.
    # Import the inline parent across an object boundary.
    check(compiler, work, """
program Reenter;
uses InnerUnit;
var A: array[0..1] of Integer;
begin
  A[0] := 2;
  Writeln(Outer(3, A), ' ', A[0])
end.
""", "78 2\n", flags=("--separate",), files={"InnerUnit.pas": """
unit InnerUnit;
{$mode delphi}
interface
function Outer(N: Integer; A: array of Integer): Integer; inline;
implementation
function Outer(N: Integer; A: array of Integer): Integer;
var K: Integer;
  function Inner(V: Integer): Integer;
  begin
    if V > 0 then Exit(Inner(V - 1) + 1);
    Result := K;
    if N > 1 then Inc(Result, Outer(N - 1, A));
    Inc(Result, A[0])
  end;
begin
  K := N * 10;
  Inc(A[0]);
  Result := Inner(N)
end;
end.
"""})


def test_nested_address(compiler, work):
    for decl, value in [("Pointer", "@Inner"), ("TCallback", "Inner")]:
        reject(compiler, work, f"""
program Escaping;
type TCallback = procedure;
procedure Outer;
var P: {decl}; N: Integer;
  procedure Inner; begin Inc(N) end;
begin P := {value} end;
begin Outer end.
""", "cannot take the address of a nested routine")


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


def test_open_short_strings(compiler, work):
    check(compiler, work, """
program OpenStrings;
{$mode objfpc}{$H-}
type
  TAlias = string[255];
  TName = string[8];
procedure Show(const V: array of string); forward;
procedure Show(const V: array of ShortString);
begin WriteLn(Length(V), ' ', V[1]) end;
var Words: array of TAlias;
begin
  Words := ['one','two'];
  Show(Words);
  WriteLn(TypeInfo(TAlias) = TypeInfo(ShortString), ' ', TypeInfo(TName) = TypeInfo(ShortString))
end.
""", "2 two\nTRUE FALSE\n")


def test_dynamic_array_initializers(compiler, work):
    check(compiler, work, """
program Tables;
{$mode objfpc}{$H+}
type
  TEntry = record Name: string; Values: array of Byte end;
  TGrid = array of array of Integer;
const
  Entries: array of TEntry = ((Name: 'left'; Values: (4,2)), (Name: 'right'; Values: ()));
var
  Empty: TGrid = ();
  Row: TGrid = (());
  Grid: TGrid = ((7), (), (8,9));
procedure Run;
var Names: array of string = ('first', 'second');
begin
  WriteLn(Length(Names), ' ', Names[0]);
  SetLength(Names, 3);
  Names[0] := 'changed'
end;
begin
  WriteLn(Length(Empty), ' ', Length(Row), ' ', Length(Row[0]));
  WriteLn(Grid[0][0], ' ', Length(Grid[1]), ' ', Grid[2][1]);
  WriteLn(Entries[0].Name, ' ', Entries[0].Values[1], ' ', Length(Entries[1].Values));
  Run;
  Run
end.
""", "0 1 0\n7 0 9\nleft 2 0\n2 first\n2 first\n")
    check(compiler, work, """
program Pairs;
{$mode delphi}
type TPair = record X, Y: Integer end;
const Data: array of TPair = [(X: 2; Y: 3), (X: 4; Y: 5)];
begin WriteLn(Data[0].Y + Data[1].X) end.
""", "7\n")
    reject(compiler, work, """
program Bad;
{$mode objfpc}
const A: array of Integer = (1, 'abc');
begin end.
""", "incompatible types")
    reject(compiler, work, """
program Bad;
const A: array[0..1] of Integer = (42);
begin end.
""", "incomplete array initializer")


def test_default_arguments(compiler, work):
    check(compiler, work, """
program Defaults;
const Answer = 42;
type TRead = function(X: Integer = 7): Integer;
function Read(X: Integer = Answer): Integer; forward;
function Read(X: Integer): Integer;
begin Result := X end;
procedure Print(A: Integer = Default(Integer); const S: string = 'abcdefghijklmnopqrstuvwxyz';
                Scale: Double = 1.5);
begin WriteLn(A, ' ', Copy(S, 25, 2), ' ', Round(Scale * 2)) end;
procedure Run;
const Answer = 13;
var Fn: TRead;
begin
  Fn := @Read;
  WriteLn(Read, ' ', Fn());
  Print; Print(2)
end;
begin Run end.
""", "42 7\n0 yz 3\n2 yz 3\n")


def test_forward_callback(compiler, work):
    # Calls and addresses bound before the implementation refer to its original declaration.
    check(compiler, work, """
program ForwardCallback;
{$mode objfpc}{$H+}
type TFormat = function(const Text: string; N: Integer): string;
function Format(const Text: string; N: Integer = 3): string; forward;
function Make: TFormat;
begin Result := @Format end;
function Before: string;
begin Result := Format('ab') end;
function Format(const Text: string; N: Integer): string;
begin
  if N = 0 then Result := '' else Result := Text + Format(Text, N - 1)
end;
var F: TFormat;
begin F := Make; WriteLn(Before, ' ', F('xy', 2), ' ', Format('z')) end.
""", "ababab xyxy zzz\n")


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
    # Every nil default is the same value, whatever compatible type names it.
    check(compiler, work, """
program NilDefaults;
{$mode delphi}
type
  TInts = array of Integer;
  TSame = array of Integer;
  IBase = interface end;
  INext = interface(IBase) end;
procedure List(X: TInts = TInts(nil)); forward;
procedure List(X: TInts = TSame(nil)); begin Write(Length(X), ' ') end;
procedure Item(X: IBase = IBase(nil)); forward;
procedure Item(X: IBase = INext(nil)); begin WriteLn(Assigned(X)) end;
begin List; Item end.
""", "0 FALSE\n")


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
        ("procedure F(X: Integer); begin end; procedure F(X: Int64); overload; begin end",
         "must specify overload"),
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


def test_result_identifier(compiler, work):
    source = """
program Storage;
type T = record N: Integer end;
operator + (A, B: T) Result: T;
begin Result.N := A.N + B.N end;
function F(Result: Integer): Integer;
  procedure Add;
  begin Inc(F, Result) end;
begin F := 1; Add end;
function G(X: Integer): Integer;
var Result: Integer;
begin Result := X * 2; Exit(Result + 1) end;
var A, B: T;
begin A.N := F(4); B.N := G(3); WriteLn(A.N, ' ', B.N, ' ', (A + B).N) end.
"""
    check(compiler, work, source, "5 7 12\n", flags=("-Mfpc",))
    check(compiler, work, "{$mode objfpc}{$modeswitch result-}" + source, "5 7 12\n", flags=("--separate",))
    implicit = "function F: Integer; begin Result := 3 end; begin Write(F) end."
    check(compiler, work, "{$mode fpc}{$modeswitch result+}" + implicit, "3")
    reject(compiler, work, "{$mode fpc}" + implicit, "unknown identifier 'Result'")


def test_variable_and_parameter_scope(compiler, work):
    check(compiler, work, """
program Binding;
type T = Integer;
procedure Print(T: T);
begin Write(T) end;
procedure Show;
var T: array[1..SizeOf(T)] of Word;
begin Print(SizeOf(T)) end;
begin Show end.
""", "2")
    for declarations, message in (
        ("type T = Byte; procedure P; var T: T; begin end;", "variable 'T' is not a type"),
        ("type T = Byte; procedure P; type T = array of T; begin end;", "incomplete type 'T'"),
        ("{$mode objfpc} var B: type of B;", "type of refers to an incomplete declaration"),
        ("const N = 3; procedure P; var I, N: array[1..N] of Byte; begin end;", "ordinal constants"),
        ("procedure P(A, a: Byte); begin end;", "duplicate identifier 'a'"),
        ("function F(Result: Byte): Byte; begin end;", "duplicate identifier 'Result'"),
        ("procedure P(A: Byte); var A: Integer; begin end;", "duplicate identifier 'A'"),
    ):
        reject(compiler, work, f"program Bad; {declarations} begin end.", message)
    shadow = """
program Shadow;
type T = class
  F: Integer;
  property Value: Integer read F;
  procedure Put(Value: Integer);
end;
procedure T.Put(Value: Integer);
begin F := Value end;
var Item: T;
begin Item := T.Create; Item.Put(7); Write(Item.Value); Item.Free end.
"""
    check(compiler, work, shadow, "7", flags=("-Mdelphi",))
    reject(compiler, work, shadow, "duplicate identifier 'Value'", flags=("-Mobjfpc",))


def test_unit_redeclarations(compiler, work):
    for api, impl, diagnostic in (
        ("uses Base;", "uses Base;", "duplicate unit"),
        ("", "uses Provider;", "duplicate unit"),
        ("const N = 1;", "var N: Integer;", "duplicate identifier"),
        ("var X: Integer;", "procedure X; begin end;", "duplicate identifier"),
        ("procedure P; forward;", "procedure P; begin end;", "forward is not allowed"),
        ("procedure P;", "procedure P; overload; begin end;", "overload missing"),
        ("procedure P;", "", "missing body"),
    ):
        reject(compiler, work, "program Client; uses Provider; begin end.", diagnostic, files={
            "base.pas": "unit Base; interface implementation end.",
            "provider.pas": f"unit Provider; interface {api} implementation {impl} end.",
        })


def test_routine_declarations(compiler, work):
    check(compiler, work, """
{$mode objfpc}
function Distance(A, B: Integer): Integer cdecl inline;
begin Result := A - B end;
procedure Show(N: Integer) cdecl;
begin WriteLn(N) end;
begin Show(Distance(45, 3)) end.
""", "42\n")
    for declaration, diagnostic in (
        ("procedure P cdecl begin end;", "expected ';'"),
        ("procedure P begin end;", "expected ';'"),
        ("procedure Outer; procedure Inner; external; begin end;", "nested routine cannot be external"),
        ("procedure P; external; procedure P; begin end;", "external routine is already defined"),
        ("procedure P; varargs; begin end;", "varargs requires"),
        ("procedure P; inline; noinline; begin end;", "inline conflicts"),
        ("type T = class procedure P; abstract; end;", "virtual method"),
        ("type T = class procedure P; virtual; abstract; end; procedure T.P; begin end;", "cannot have a body"),
        ("procedure P(var X: Integer); overload; begin end; "
         "procedure P(out X: Integer); overload; begin end;", "parameter passing modes differ"),
        ("procedure P(S: String[10]); begin end;", "named parameter"),
        ("procedure P(V: ^Integer); begin end;", "named parameter"),
        ("type T = function: array of Integer;", "named parameter"),
        ("type T = TextFile; procedure P(const F: T); begin end;", "file parameter"),
        ("function F: File; begin end;", "cannot return a file"),
    ):
        reject(compiler, work, f"program Bad; {declaration} begin end.", diagnostic)


def test_type_selectors(compiler, work):
    template = """
program Selectors;
type T = record Item: Byte end;
     P = ^T;
     A = array[1..3] of T;
procedure Use(const Data);
begin end;
var V: T;
begin %s end.
"""
    check(compiler, work, template % """
  Write(SizeOf(T.Item), SizeOf(P^), SizeOf(P^.Item), SizeOf(A[2].Item),
        High(A[1].Item), Low(P^.Item))
""", "11112550")
    for stmt, message in (
        ("V := A[1]", "expected a variable, got a type"),
        ("V := P^", "expected a variable, got a type"),
        ("V := T", "expected a value, got a type name"),
        ("Use(String)", "variable for untyped parameter"),
    ):
        reject(compiler, work, template % stmt, message)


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
    reject(compiler, work, "program Bad; type B = class; C = class(B) end; B = class end; begin end.",
           "incomplete ancestor type 'B'")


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


def test_helper_shadowing(compiler, work):
    check(compiler, work, """
program HelperShadow;
{$mode objfpc}{$modeswitch typehelpers}
type
  TPair = record X, Y: Integer end;
  THelper = record helper for TPair
    procedure SetValues(X: Integer);
  end;
procedure THelper.SetValues(X: Integer);
var Y: Integer;
begin
  Y := X + 1;
  Self.X := X;
  Self.Y := Y
end;
var P: TPair;
begin
  P.SetValues(5);
  Writeln(P.X, ' ', P.Y)
end.
""", "5 6\n")


def test_value_helper_constructor(compiler, work):
    source = """
program Ctor;
{$mode objfpc}{$H+}{$modeswitch typehelpers}
type
  TData = array of Integer;
  TMake = type helper for TData
    constructor Create(Count: Integer);
  end;
  TLabel = type helper for AnsiString
    constructor Create(N: Integer);
  end;
constructor TMake.Create(Count: Integer);
begin SetLength(Self, Count) end;
constructor TLabel.Create(N: Integer);
begin Self := StringOfChar('x', N) end;
var A: TData; S: AnsiString;
begin
  A := TData.Create(7);
  S := AnsiString.Create(4);
  WriteLn(Length(A),' ',S)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "7 xxxx\n", flags=flags)
    for params in ("", "(Count: Integer = 0)"):
        reject(compiler, work, source.replace("(Count: Integer);", params + ";", 1),
               "requires a non-default parameter")
    reject(compiler, work, source.replace("constructor Create(Count: Integer);", "class constructor Create;", 1),
           "cannot have a class constructor")


def test_pointer_helper(compiler, work):
    source = """
program PtrScalar;
{$mode delphi}
type
  HData = record helper for LongInt
    function Read: Integer;
  end;
  HPtr = record helper for PLongInt
    procedure Advance;
    function Slice: Integer;
  end;
function HData.Read: Integer; begin Result := Self end;
function HPtr.Slice: Integer; begin Result := Self^ + 10 end;
procedure HPtr.Advance; begin Inc(Self) end;
var A: array[0..1] of LongInt; P: PLongInt;
begin
  A[0] := 2; A[1] := 5; P := @A[0];
  WriteLn(P.Slice,' ',P^.Read);
  P.Advance;
  WriteLn(P.Slice)
end.
"""
    check(compiler, work, source, "12 2\n15\n")
    reject(compiler, work, source.replace("P^.Read", "P.Read"), "unknown member 'Read'")
    reject(compiler, work, source.replace("procedure Advance;", "class procedure Advance;"),
           "must be static")
    reject(compiler, work, source.replace("HPtr = record helper for PLongInt",
                                          "TProc = procedure; HPtr = record helper for TProc"),
           "cannot be extended by a helper")


def test_helper_receiver_storage(compiler, work):
    source = """
program WriteHelper;
{$mode objfpc}{$modeswitch typehelpers}
type H = type helper for LongInt
  procedure Add(Arg: LongInt);
end;
procedure H.Add(Arg: LongInt);
begin Inc(Self, Arg) end;
type HChar = type helper for AnsiChar
  procedure Put;
end;
procedure HChar.Put;
begin Self := 'X' end;
var A: AnsiString;
    N: LongWord; B: Byte; Calls: Integer;
function AddrN: PLongWord;
begin Inc(Calls); Result := @N end;
begin
  A := StringOfChar('a', 3);
  A[2].Put;
  WriteLn(A);
  N := 5; B := 5;
  LongInt(N).Add(2);
  LongInt(AddrN^).Add(3);
  LongInt(B).Add(4);
  WriteLn(N, ' ', B, ' ', Calls)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "aXa\n10 5 1\n", flags=flags)


def test_helper_literal_receivers(compiler, work):
    check(compiler, work, """
program Receivers;
{$mode objfpc}{$modeswitch typehelpers}
type
  HSmall = type helper for SmallInt function Value: Integer; end;
  HReal = type helper for Double function Value: Integer; end;
  HPtr = type helper for Pointer function Value: Integer; end;
function HSmall.Value: Integer; begin Result := 1000 + Self end;
function HReal.Value: Integer; begin Result := Round(Self) end;
function HPtr.Value: Integer; begin Result := Ord(Self <> nil) end;
var X: Extended; N: SmallInt;
begin
  N := 200; X := 12.6;
  WriteLn(-200.Value,' ',-N.Value,' ',X.Value,' ',-1.2e0.Value);
  WriteLn(nil.Value,' ',(@X).Value,' ',{$T+}(@N).Value)
end.
""", "800 -1200 13 -1\n0 1 1\n")


def test_literal_helper_modes(compiler, work):
    source = """
program TextModes;
{$mode objfpc}%s{$modeswitch typehelpers}
type
  HShort = type helper for ShortString function Kind: Integer; end;
  HAnsi = type helper for AnsiString function Kind: Integer; end;
  HWide = type helper for UnicodeString function Kind: Integer; end;
function HShort.Kind: Integer; begin Result := 100+Length(Self) end;
function HAnsi.Kind: Integer; begin Result := 200+Length(Self) end;
function HWide.Kind: Integer; begin Result := 300+Length(Self) end;
const Name = 'abc';
begin
  WriteLn('def'.Kind,' ',Name.Kind,' ',AnsiString('def').Kind)
end.
"""
    for mode, value in (("", 103), ("{$H+}", 203), ("{$H+}{$modeswitch unicodestrings}", 303)):
        check(compiler, work, source % mode, f"{value} {value} 203\n")
    check(compiler, work, (source % "").replace("for ShortString", "for String"), "103 103 203\n")
    reject(compiler, work, (source % "").replace("abc", "x" * 256), "exceeds the ShortString limit")


def test_helper_inheritance(compiler, work):
    check(compiler, work, """
program Inh;
{$mode delphi}
type
  TBase = class
    function Value: Integer;
  end;
  TMid = class(TBase) function Bonus: Integer; end;
  TLeaf = class(TMid)
    function Number: Integer;
  end;
  TFirst = class helper for TBase
    function Value: Integer;
    function Number: Integer;
  end;
  TNext = class helper(TFirst) for TLeaf
    function Sum: Integer;
  end;
function TMid.Bonus: Integer; begin Result := 500 end;
function TBase.Value: Integer; begin Result := 1 end;
function TLeaf.Number: Integer; begin Result := 20 end;
function TFirst.Value: Integer; begin Result := 3 end;
function TFirst.Number: Integer; begin Result := 40 end;
function TNext.Sum: Integer; begin Result := inherited Number + inherited Value + Bonus end;
var X: TLeaf;
begin
  X := TLeaf.Create;
  WriteLn(X.Sum);
  X.Free
end.
""", "523\n")
    aliases = """
program Chain;
{$mode objfpc}{$modeswitch typehelpers}
type
  TFirst = type LongInt;
  TSecond = type TFirst;
  HBase = type helper for LongInt function Twice: LongInt; end;
  HLeaf = type helper(HBase) for TSecond end;
function HBase.Twice: LongInt;
begin Result := 2 * Self end;
var X: TSecond;
begin X := 21; WriteLn(X.Twice) end.
"""
    check(compiler, work, aliases, "42\n")
    reject(compiler, work, aliases.replace("for LongInt", "for TSecond").replace("for TSecond end", "for LongInt end"),
           "helper must extend")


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


def test_nested_helper_visibility(compiler, work):
    files = {"Contained.pas": """
unit Contained;
{$mode delphi}
interface
type
  TData = record N: Integer end;
  TSecret = record N: Integer end;
  TTools = record
  private type
    THidden = record helper for TSecret
      function Hidden: Integer;
    end;
  public type
    TRead = record helper for TData
      function Read: Integer;
    end;
  end;
implementation
function TTools.TRead.Read: Integer;
begin Result := N + 1 end;
function TTools.THidden.Hidden: Integer;
begin Result := 0 end;
end.
"""}
    source = """
program Nested;
{$mode delphi}
uses Contained;
var D: TData;
begin
  D.N := 41;
  WriteLn(D.Read)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42\n", files=files, flags=flags)
    denied = source.replace("TData", "TSecret").replace("D.Read", "D.Hidden")
    reject(compiler, work, denied, "unknown member 'Hidden'", files=files)


def test_multi_helpers(compiler, work):
    source = """
program Many;
{$mode objfpc}{$H+}{$modeswitch multihelpers}
type
  TBase = class
    function Pick(N: Integer): Integer; overload;
  end;
  TFirst = class helper for TBase
    function Pick(const S: String): Integer; overload;
    function Seed: Integer;
  end;
  TSecond = class helper for TBase
    function Pick(B: Boolean): Integer; overload;
    function More: Integer;
  end;
function TBase.Pick(N: Integer): Integer; begin Result := N end;
function TFirst.Pick(const S: String): Integer; begin Result := Length(S) end;
function TFirst.Seed: Integer; begin Result := 17 end;
function TSecond.Pick(B: Boolean): Integer; begin Result := Ord(B) end;
function TSecond.More: Integer; begin Result := Seed + Self.Pick('aa') end;
var X: TBase;
begin
  X := TBase.Create;
  with X do WriteLn(Pick(5),' ',Pick('abc'),' ',X.Pick(True),' ',X.More);
  X.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "5 3 1 19\n", flags=flags)
    reject(compiler, work, source.replace("multihelpers}", "multihelpers-}"), "unknown identifier 'Seed'")


def test_multi_helper_units(compiler, work):
    files = {}
    for unit, value in (("Alpha", 2), ("Beta", 7)):
        files[unit + ".pas"] = f"""
unit {unit};
interface
type H = record helper for Integer
  function Rank: Integer;
  function From{unit}: Integer;
private
  function Hidden{unit}: Integer;
end;
implementation
function H.Rank: Integer; begin Result := {value} end;
function H.From{unit}: Integer; begin Result := Hidden{unit} end;
function H.Hidden{unit}: Integer; begin Result := Self + {value} end;
end.
"""
    source = """
program Both;
{$modeswitch multihelpers}
uses Alpha, Beta;
var N: Integer;
begin
  N := 10;
  WriteLn(N.Rank,' ',N.FromAlpha,' ',N.FromBeta)
end.
"""
    check(compiler, work, source, "7 12 17\n", files=files)
    check(compiler, work, source.replace("Alpha, Beta", "Beta, Alpha"), "2 12 17\n", files=files)
    reject(compiler, work, source.replace("FromAlpha", "HiddenAlpha"), "unknown member 'HiddenAlpha'", files=files)


def test_helper_declaration_point(compiler, work):
    check(compiler, work, """
program Helpers;
type TData = record X: Integer end;
     TFirst = record helper for TData function Get: Integer; end;
var R: TData;
function TFirst.Get: Integer;
begin Result := 3 end;
procedure Early;
begin Write(R.Get) end;
type TLast = record helper for TData function Get: Integer; end;
function TLast.Get: Integer;
begin Result := 5 end;
begin Early; Write(R.Get) end.
""", "35")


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


def test_class_helper_receiver(compiler, work):
    source = """
program ClassCallback;
{$mode delphi}
type
  TBase = class end;
  TChild = class(TBase) end;
  TExtra = class helper for TBase
    class procedure ShowName;
  end;
  TCallback = procedure of object;
class procedure TExtra.ShowName;
begin WriteLn(Self.ClassName) end;
var Display: TCallback = TChild.ShowName;
begin Display() end.
"""
    check(compiler, work, source, "TChild\n")
    reject(compiler, work, source.replace("TChild.ShowName", "TExtra.ShowName"),
           "select helper members through 'TBase'")


def test_static_helper_overload(compiler, work):
    source = """
program StaticHelper;
{$mode delphi}
type TIntHelper = record helper for Integer
  class function Twice: Integer; overload; static;
  class function Twice(N: Integer): Integer; overload; static;
end;
class function TIntHelper.Twice: Integer;
begin Result := Twice(21) end;
class function TIntHelper.Twice(N: Integer): Integer;
begin Result := N * 2 end;
begin WriteLn(Integer.Twice) end.
"""
    check(compiler, work, source, "42\n")
    check(compiler, work, source, "42\n", flags=("--separate",))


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
    property Count: Integer read Value write Value;
  end;
  TNamed = record Tag: Integer; contains Child: TCounter end;
  TAlias = record Item: TNamed; contains alias Item; end;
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
  A.Tag := 10; A.Add(20); A.Count := A.Count + 2;
  B.Leading := 5; B.Add(8);
  C.Add(7);
  writeln(A.Item.Child.Value, ' ', A.Tag, ' ', B.Leading, ' ', B.Count, ' ', C.Raw);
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


def test_unit_name_collision(compiler, work):
    source = """
program Client;
{$mode objfpc}
uses Match%s;
procedure Local;
var Match: TItem;
begin
  Match.Value := 7;
  WriteLn(Match.Value)
end;
var Item: Match.TItem;
begin
  Item.Value := Match.Match(2);
  WriteLn(Item.Value);
  Local
end.
"""
    files = {"match.pas": """
unit Match;
{$mode objfpc}
interface
type TItem = record Value: Integer end;
function Match(X: Integer): Integer;
implementation
function Match(X: Integer): Integer;
begin Result := 40 + X end;
end.
""", "other.pas": """
unit Other;
interface
type Match = Integer;
implementation
end.
"""}
    for imports in ("", ", Other"):
        check(compiler, work, source % imports, "42\n7\n", files=files)


def test_nested_types_in_separate_units(compiler, work):
    files = {"host.pas": """
unit Host;
{$mode objfpc}
interface
type TStore = class
  public type
    TEntry = record X: Integer end;
    TCallback = procedure(X: Integer) of object;
  public class var
    OnChange: TCallback;
end;
procedure Ping;
implementation
procedure Ping;
begin
  if Assigned(TStore.OnChange) then TStore.OnChange(17)
end;
end.
""", "client.pas": """
unit Client;
{$mode objfpc}
interface
procedure Run;
implementation
uses Host;
type TReceiver = class
  procedure Show(X: Integer);
end;
procedure TReceiver.Show(X: Integer);
var E: TStore.TEntry;
begin E.X := X; WriteLn(E.X) end;
procedure Run;
var R: TReceiver;
begin
  R := TReceiver.Create;
  TStore.OnChange := @R.Show;
  Ping;
  TStore.OnChange := nil;
  R.Free
end;
end.
"""}
    check(compiler, work, "program Demo; uses Client; begin Run end.", "17\n",
          files=files, flags=("--separate",))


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


def test_forward_class_declaration_scope(compiler, work):
    source = """
program ForwardScope;
{$mode objfpc}
type
  TProduct = class;
  TFactory = class of TProduct;
  TProducts = array[0..1] of TProduct;
  TAlias = TProduct;
const ReferenceSize = SizeOf(TProduct);
var Items: TProducts;
function PassThrough(Value: TAlias): TProduct;
begin Result := Value end;
function Factory: TFactory;
begin Result := TProduct end;
type
  TProduct = class
    Value: Integer;
  end;
  TContainer = class
  type
    TChild = class;
    TChildClass = class of TChild;
  type
    TChild = class end;
  end;
var Maker: TFactory; ChildMaker: TContainer.TChildClass;
    Child: TContainer.TChild;
begin
  Maker := Factory;
  Items[1] := Maker.Create;
  Items[1].Value := 42;
  WriteLn(PassThrough(Items[1]).Value, ' ', ReferenceSize);
  Items[1].Free;
  ChildMaker := TContainer.TChild;
  Child := ChildMaker.Create;
  WriteLn(Child <> nil);
  Child.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42 8\nTRUE\n", flags=flags)


def test_forward_class_incomplete_uses(compiler, work):
    for declarations, message in (
        ("type T = class; const N = 1; var V: T;", "incomplete type 'T'"),
        ("type T = class; const N = 1; type U = class(T) end; T = class end;",
         "incomplete ancestor type 'T'"),
        ("type T = class; const N = 1; type T = record end;", "duplicate identifier 'T'"),
        ("type TOuter = class type TInner = class; end; TInner = class end;",
         "incomplete type 'TInner'"),
        ("type T = class; procedure Early(V: T); begin V.Free end; type T = class end;",
         "unknown member 'Free'"),
        ("type T = class; procedure Early(V: T); begin V.Value := 1 end;"
         "type T = class Value: Integer end;", "unknown member 'Value'"),
        ("type T = class; procedure Early(V: T); var O: TObject; begin O := V end;"
         "type T = class end;", "incompatible types"),
    ):
        reject(compiler, work, "program Bad; {$mode objfpc} " + declarations + " begin end.", message)
    reject(compiler, work, "program Bad; uses ForwardUnit; begin end.", "incomplete type 'T'",
           files={"forwardunit.pas": """
unit ForwardUnit;
{$mode objfpc}
interface
type T = class;
implementation
type T = class end;
end.
"""})

    reject(compiler, work, "program Bad; {$mode delphi} type T = class; const N = 1;"
           "type T = class end; begin end.", "incomplete type 'T'")


def test_property_default_metadata(compiler, work):
    source = """
program PropertyDefaults;
type
  TChoice = (First, Second);
  TChoices = set of TChoice;
  TBox = class
    FValue: Integer;
    FChoice: TChoice;
    FChoices: TChoices;
    FEnabled: Boolean;
    property Value: Integer read FValue write FValue default 37;
    property Choice: TChoice read FChoice write FChoice default Second;
    property Choices: TChoices read FChoices write FChoices default [First, Second];
    property Enabled: Boolean read FEnabled write FEnabled default True;
    property Other: Integer read FValue write FValue nodefault;
  end;
var Box: TBox;
begin
  Box := TBox.Create;
  WriteLn(Box.Value, ' ', Ord(Box.Choice), ' ', Box.Choices = [], ' ', Box.Enabled);
  Box.Value := 42;
  Box.Choice := Second;
  Box.Choices := [First, Second];
  Box.Enabled := True;
  WriteLn(Box.Other, ' ', Ord(Box.Choice), ' ', Box.Choices = [First, Second], ' ', Box.Enabled);
  Box.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "0 0 TRUE FALSE\n42 1 TRUE TRUE\n", flags=flags)
    for typ, value, message in (
        ("String", "'text'", "property cannot have a default value"),
        ("Double", "1.0", "property cannot have a default value"),
        ("Boolean", "1", "incompatible types"),
        ("Integer", "Field", "expected a constant expression"),
        ("Int64", "4294967296", "property default must fit in 32 bits"),
    ):
        reject(compiler, work, "program Bad; type T = class Field: " + typ + ";"
               "property Value: " + typ + " read Field default " + value + "; end; begin end.", message)


def test_recursive_result_name(compiler, work):
    source = """
{$mode delphi}
type TItem = record Value: Integer end;
var Calls: Integer;
function ReadValue: Integer;
begin
  Inc(Calls);
  ReadValue := 1;
  if Calls = 3 then Exit(5);
  ReadValue := ReadValue + 1
end;
function ReadItem: TItem;
begin
  Inc(Calls);
  ReadItem.Value := 1;
  if Calls = 2 then ReadItem.Value := 42
  else ReadItem.Value := ReadItem.Value + 1
end;
begin
  WriteLn(ReadValue, ' ', Calls);
  Calls := 0;
  WriteLn(ReadItem.Value, ' ', Calls)
end.
"""
    check(compiler, work, source, "7 3\n43 2\n")
    check(compiler, work, source.replace("mode delphi", "mode objfpc"), "2 1\n2 1\n")


def test_nested_enum_scope(compiler, work):
    unit = """
unit Chart;
{$mode objfpc}
interface
type TChart = class
  public
    type TColor = (clBlue = 3, clRed);
    type TColors = set of TColor;
end;
implementation
end.
"""
    check(compiler, work, """
{$mode objfpc}
uses Chart;
var S: TChart.TColors;
begin
  S := [];
  Include(S, clBlue);
  WriteLn(Ord(Chart.clRed), ' ', TChart.TColor.clBlue in S)
end.
""", "4 TRUE\n", files={"chart.pas": unit})
