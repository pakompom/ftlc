from pascal.support import check, reject


MODES = ("-Mdelphi", "-Mobjfpc")


def test_member_visibility(compiler, work):
    files = {"owners.pas": """
unit Owners;
interface
type
  TBase = class
  private
    Data: Integer;
    type TElement = Integer;
  strict private
    Key: Integer;
  protected
    Limit: Integer;
  strict protected
    Count: Integer;
  public
    property Value: Integer read Data write Data;
  end;
procedure Init(B: TBase);
implementation
procedure Init(B: TBase);
begin B.Data := 3; B.Limit := 4 end;
end.
"""}
    source = """
program Access;
uses Owners;
type
  TChild = class(TBase)
    procedure Update(B: TBase);
  end;
  TPeer = class(TBase);
procedure TChild.Update(B: TBase);
begin
  Count := B.Limit + B.Value;
  B.Count := Count + 1;
  B.Value := B.Count
end;
var C: TChild; Base: TBase;
begin
  C := TChild.Create;
  Base := C;
  Init(C);
  C.Update(Base);
  WriteLn(C.Limit, ' ', C.Value);
  C.Free
end.
"""
    for mode in MODES:
        check(compiler, work, source, "4 8\n", files=files, flags=[mode])
        for expr, level in (("C.Data", "private"), ("C.Key", "strict private"),
                            ("Base.Limit", "protected"), ("C.Count", "strict protected"),
                            ("SizeOf(TBase.TElement)", "private")):
            reject(compiler, work, source.replace("WriteLn(C.Limit", "WriteLn(" + expr),
                   f"cannot access {level} member", files=files, flags=[mode])
        reject(compiler, work, source.replace("B.Count := Count", "B.Count := TPeer(B).Count"),
               "cannot access strict protected member", files=files, flags=[mode])


def test_hidden_candidates(compiler, work):
    files = {"owners.pas": """
unit Owners;
interface
type
  TBox = class
  private
    Total: Integer;
    function Pick(X: Integer): Integer; overload;
  public
    function Pick(X: Int64): Integer; overload;
    function Choose(X: Int64): Integer; overload;
  strict private
    function Choose(X: Integer): Integer; overload;
    function Fetch(I: Integer): Integer;
    property Items[I: Integer]: Integer read Fetch; default;
  end;
implementation
function TBox.Pick(X: Integer): Integer; begin Result := 1 end;
function TBox.Pick(X: Int64): Integer; begin Result := 2 end;
function TBox.Choose(X: Integer): Integer; begin Result := 3 end;
function TBox.Choose(X: Int64): Integer; begin Result := 4 end;
function TBox.Fetch(I: Integer): Integer; begin Result := I end;
end.
"""}
    source = """
program Candidates;
uses Owners;
var Total: Integer;
type
  TChild = class(TBox)
    procedure Add;
  end;
procedure TChild.Add;
begin Total := Total + 1 end;
var B: TChild;
begin
  B := TChild.Create;
  with B do Total := 8;
  B.Add;
  WriteLn(Total, ' ', B.Pick(Integer(42)), ' ', B.Choose(Integer(42)), ' ', B[5]);
  B.Free
end.
"""
    for mode in MODES:
        check(compiler, work, source, "9 2 4 5\n", files=files, flags=[mode])
        reject(compiler, work, source.replace("B[5]", "B.Items[5]"),
               "cannot access strict private member", files=files, flags=[mode])
        prefix = "@" if mode == "-Mobjfpc" else ""
        check(compiler, work, f"""
program MethodPointers;
uses Owners;
type TCallback = function(X: Integer): Integer of object;
var B: TBox; F: TCallback;
begin
  B := TBox.Create;
  F := {prefix}B.Pick; WriteLn(F(0));
  F := {prefix}B.Choose; WriteLn(F(0));
  B.Free
end.
""", "1\n3\n", files=files, flags=[mode])


def test_inherited_accessors(compiler, work):
    files = {"owners.pas": """
unit Owners;
interface
type
  TState = record N: Integer end;
  TBase = class
  private
    FValue: Integer;
    State: TState;
    function GetValue: Integer;
  protected
    function GetCode: Integer; virtual;
  public
    property Value: Integer read FValue write FValue;
    property Old: Integer read GetValue;
    property Code: Integer read GetCode;
    property N: Integer read State.N write State.N;
  end;
implementation
function TBase.GetValue: Integer; begin Result := FValue end;
function TBase.GetCode: Integer; begin Result := 3 end;
end.
"""}
    source = """
program Properties;
uses Owners;
type TChild = class(TBase)
  FValue: Integer;
  function GetValue: Integer;
  function GetCode: Integer; override;
end;
function TChild.GetValue: Integer; begin Result := 8 end;
function TChild.GetCode: Integer; begin Result := 9 end;
var C: TChild;
begin
  C := TChild.Create;
  C.FValue := 7;
  C.Value := 42;
  C.N := 12;
  WriteLn(C.FValue, ' ', C.Value, ' ', C.Old, ' ', C.Code, ' ', C.N);
  C.Free
end.
"""
    for mode in MODES:
        check(compiler, work, source, "7 42 42 9 12\n", files=files, flags=[mode])
        private = {"owners.pas": files["owners.pas"].replace("protected", "private")}
        reject(compiler, work, source, "no matching virtual method", files=private, flags=[mode])


def test_property_index_specifier(compiler, work):
    files = {"grid.pas": """
unit Grid;
interface
type
  TChannel = (Left, Right);
  TBase = class
  private
    FValue: Integer;
    function Fetch(I: Integer): Integer; overload;
    procedure Put(const I: Integer; Value: Integer); overload;
    procedure Put(Row: Integer; Channel: TChannel; Value: Integer); overload;
  protected
    function Fetch(Row: Integer; Channel: TChannel): Integer; overload; virtual;
  public
    property X: Integer index Byte(2) read Fetch write Put;
    property Y: Integer index 1-3 read Fetch write Put;
    property Raw: Integer index 0 read FValue;
    property Items[Row: Integer]: Integer index Right read Fetch write Put; default;
  end;
implementation
function TBase.Fetch(I: Integer): Integer;
begin Result := FValue+I end;
function TBase.Fetch(Row: Integer; Channel: TChannel): Integer;
begin Result := Row*10+Ord(Channel)+FValue end;
procedure TBase.Put(const I: Integer; Value: Integer);
begin FValue := I*10+Value end;
procedure TBase.Put(Row: Integer; Channel: TChannel; Value: Integer);
begin FValue := Row*100+Ord(Channel)*10+Value end;
end.
"""}
    source = """
program Mixed;
uses Grid;
type TChild = class(TBase)
  function Fetch(Row: Integer; Channel: TChannel): Integer; override;
end;
function TChild.Fetch(Row: Integer; Channel: TChannel): Integer;
begin Result := inherited Fetch(Row,Channel)+7 end;
var A: TChild;
begin
  A := TChild.Create;
  A.X := 5;
  WriteLn(A.Raw, ' ', A.X, ' ', A.Y);
  A.Y := 3;
  WriteLn(A.Raw);
  A[2] := 5;
  WriteLn(A.Raw, ' ', A.Items[3], ' ', A[1]);
  A.Free
end.
"""
    for flags in (("-Mdelphi",), ("-Mobjfpc", "--separate")):
        check(compiler, work, source, "25 27 23\n-17\n215 253 233\n", files=files, flags=flags)


def test_indexed_accessor_overloads(compiler, work):
    files = {"properties.pas": """
unit Properties;
{$mode objfpc}{$H+}
interface
type TTable = class
private
  function ReadValue(A: Integer): Integer; overload;
  function ReadValue(A, B: Integer): Integer; overload;
  procedure WriteValue(A, V: Integer); overload;
  procedure WriteValue(A, B, V: Integer); overload;
public
  property Row[A: Integer]: Integer read ReadValue write WriteValue;
private
  function ReadValue(S: string): Integer; overload;
public
  property Cell[A, B: Integer]: Integer read ReadValue write WriteValue;
end;
implementation
function TTable.ReadValue(A: Integer): Integer;
begin Result := A end;
function TTable.ReadValue(A, B: Integer): Integer;
begin Result := A*10+B end;
function TTable.ReadValue(S: string): Integer;
begin Result := Length(S) end;
procedure TTable.WriteValue(A, V: Integer);
begin Writeln(A,' ',V) end;
procedure TTable.WriteValue(A, B, V: Integer);
begin Writeln(A,' ',B,' ',V) end;
end.
"""}
    source = """
program Test;
{$mode objfpc}{$H+}
uses Properties;
var T: TTable;
begin
  T := TTable.Create;
  WriteLn(T.Row[1,2], ' ', T.Cell[3]);
  WriteLn(T.Row['foo']);
  T.Row[4,5] := 6;
  T.Cell[7] := 8;
  T.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "12 3\n3\n4 5 6\n7 8\n", files=files, flags=flags)
    reject(compiler, work, source.replace("T.Row[1,2]", "T.ReadValue(1,2)"),
           "cannot access private member", files=files)


def test_invalid_property_index(compiler, work):
    source = """program WrongIndex;
var V: Integer;
type TBase = class
  function Fetch(N: Integer): Integer; virtual; abstract;
  property X: Integer index %s read Fetch;
end;
begin end.
"""
    for value in ("2.5", "Int64(1)", "4294967296"):
        reject(compiler, work, source % value, "main.pas:5:29: error: property index must be an ordinal constant")
    reject(compiler, work, source % "V", "main.pas:5:29: error: expected a constant expression")
    reject(compiler, work, source % "True", "incompatible property accessor 'Fetch'")
    reject(compiler, work, source.replace("N: Integer", "var N: Integer") % "1", "incompatible property accessor")
    reject(compiler, work, source.replace("read Fetch;", "read Fetch; default;") % "1",
           "default property must be indexed")


def test_property_order(compiler, work):
    source = """
program Order;
{$DELPHIORDER ON}
type TBox = class
  F: Integer;
  property Value: Integer read F;
end;
var Box: TBox; Trace: Integer;
function Step(I: Integer): Integer;
begin Trace := 10 * Trace + I; Result := I end;
function Obj(I: Integer): TBox;
begin Step(I); Result := Box end;
procedure Show(A, B: Integer);
begin WriteLn(Trace, ' ', A, ' ', B); Trace := 0 end;
begin
  Box := TBox.Create;
  Box.F := 9;
  Show(Step(1), Obj(2).F);
  Show(Step(1), Obj(2).Value);
  Box.Free
end.
"""
    for mode in MODES:
        check(compiler, work, source, "21 1 9\n21 1 9\n", flags=[mode])


def test_member_declarations(compiler, work):
    shadow = """
program Shadow;
type TBase = class N: Integer end;
     TChild = class(TBase) N: Integer end;
var C: TChild;
begin
  C := TChild.Create;
  C.N := 7; TBase(C).N := 9;
  WriteLn(C.N, ' ', TBase(C).N);
  C.Free
end.
"""
    check(compiler, work, shadow, "7 9\n", flags=["-Mdelphi"])
    reject(compiler, work, shadow, "duplicate identifier", flags=["-Mobjfpc"])
    for mode in MODES:
        reject(compiler, work, """
program Override;
type
  TFirst = (First, Last);
  TSecond = (Left, Right);
  TBase = class procedure Act(X: TFirst); virtual; abstract; end;
  TChild = class(TBase) procedure Act(X: TSecond); override; end;
procedure TChild.Act(X: TSecond); begin end;
begin end.
""", "no matching virtual method", flags=[mode])
        for members, message in (
                ("property V: Integer read F; public F: Integer;", "unknown property accessor"),
                ("F: Cardinal; property V: Integer read F;", "incompatible property field"),
                ("F: Integer; property V: Integer read F; default;", "default property must be indexed"),
                ("function Get(I: Integer): Integer; property V: Integer read Get;", "incompatible property accessor"),
                ("procedure Put(var I: Integer); property V: Integer write Put;", "incompatible property accessor"),
                ("function Get(I: Word): Integer; property V[I: Integer]: Integer read Get;",
                 "incompatible property accessor"),
                ("function Get(I: Integer): Integer; property V[var I: Integer]: Integer read Get;",
                 "incompatible property accessor"),
                ("function Get(I: Integer): Integer; property V[I: Integer = 1]: Integer read Get;",
                 "property index cannot have a default"),
                ("class function Get: Integer; static; property V: Integer read Get;",
                 "incompatible property accessor"),
                ("function Get(I: Integer): Integer; property V[I: Integer]: Integer read Get; default; "
                 "property W[I: Integer]: Integer read Get; default;", "duplicate default property")):
            reject(compiler, work, f"program Test; type TBox = class {members} end; begin end.",
                   message, flags=[mode])


def test_class_reference_access(compiler, work):
    source = """
program ClassAccess;
type
  TBox = class
    N: Integer;
    function Get: Integer;
    class function Start: Integer;
    property Value: Integer read Get;
  end;
  TFactory = class of TBox;
function TBox.Get: Integer; begin Result := N end;
class function TBox.Start: Integer; begin Result := 12 end;
var Factory: TFactory; B: TBox;
begin
  Factory := TBox;
  B := Factory.Create;
  B.N := Factory.Start;
  WriteLn(B.Value);
  B.Free
end.
"""
    for mode in MODES:
        check(compiler, work, source, "12\n", flags=[mode])
        for receiver in ("Factory", "TBox"):
            for name, kind in (("N", "field"), ("Value", "property"), ("Get", "method")):
                reject(compiler, work, source.replace("B.Value", f"{receiver}.{name}"),
                       f"instance {kind} requires an object", flags=[mode])


def test_method_headers(compiler, work):
    abbreviated = """
program Methods;
type TBox = class
  function Twice(X: Integer): Integer;
end;
function TBox.Twice;
begin Result := 2 * X end;
var B: TBox;
begin B := TBox.Create; WriteLn(B.Twice(21)); B.Free end.
"""
    check(compiler, work, abbreviated, "42\n", flags=["-Mdelphi"])
    reject(compiler, work, abbreviated, "missing function result type", flags=["-Mobjfpc"])
    for mode in MODES:
        for header, body in (("class procedure Run", "procedure TBox.Run"),
                             ("procedure Run", "constructor TBox.Run"),
                             ("constructor Run", "destructor TBox.Run"),
                             ("function Run: Integer", "procedure TBox.Run")):
            reject(compiler, work, f"program Test; type TBox = class {header}; end; "
                   f"{body}; begin end; begin end.", "routine kind differs", flags=[mode])
        for method, message in (("constructor Run", "no matching virtual method"),
                                ("procedure Run; cdecl", "calling convention differs")):
            reject(compiler, work, f"""
program Overrides;
type
  TBase = class procedure Run; virtual; abstract; end;
  TChild = class(TBase) {method}; override; end;
{method.replace('Run', 'TChild.Run')};
begin end;
begin end.
""", message, flags=[mode])


def test_class_method_pointer(compiler, work):
    source = """
program ClassMethod;
type
  TBox = class
    class function Get(X: Integer): Integer;
    function Instance(X: Integer): Integer;
  end;
  TCallback = function(X: Integer): Integer of object;
class function TBox.Get(X: Integer): Integer;
begin if Self = TBox then Result := X else Result := 0 end;
function TBox.Instance(X: Integer): Integer;
begin Result := X end;
var B: TBox; Fn: TCallback;
begin
  B := TBox.Create;
  Fn := %s;
  WriteLn(Fn(42));
  B.Free
end.
"""
    for mode in MODES:
        prefix = "@" if mode == "-Mobjfpc" else ""
        check(compiler, work, source % (prefix + "B.Get"), "42\n", flags=[mode])
        check(compiler, work, source.replace("Self = TBox", "Self = nil") % (prefix + "TBox(nil).Get"),
              "42\n", flags=[mode])
        reject(compiler, work, source % (prefix + "TBox.Instance"), "incompatible signature", flags=[mode])


def test_republished_properties(compiler, work):
    files = {"items.pas": """
unit Items;
interface
type TBase = class
strict private
  FValue: Integer;
  function GetItem(I: Integer): Integer;
  procedure SetItem(I, N: Integer);
  property Secret: Integer read FValue;
protected
  property Value: Integer read FValue write FValue;
  property Item[I: Integer]: Integer read GetItem write SetItem; default;
  property First: Integer index 0 read GetItem write SetItem;
end;
implementation
function TBase.GetItem(I: Integer): Integer;
begin Result := FValue + I end;
procedure TBase.SetItem(I, N: Integer);
begin FValue := N - I end;
end.
"""}
    # Replacing the writer must preserve the original reader's access
    # rights, even across a unit boundary. Both index forms survive.
    source = """
program Published;
uses Items;
type TDerived = class(TBase)
private
  procedure SetValue(N: Integer);
public
  property Value write SetValue;
  property Item;
  property First;
end;
procedure TDerived.SetValue(N: Integer);
begin First := N + 1 end;
var X: TDerived;
begin
  X := TDerived.Create; X.Value := 41;
  Writeln(X.Value, ' ', X[1], ' ', X.Item[2]);
  X[7] := 23; Writeln(X.First);
  X.Free
end.
"""
    for mode in MODES:
        for flags in ((), ("--separate",)):
            check(compiler, work, source, "42 43 44\n16\n", flags=(mode, *flags), files=files)
        for name, message in (("Unknown", "no inherited property"), ("Secret", "cannot access strict private")):
            reject(compiler, work, f"program Bad; uses Items; type T = class(TBase) property {name}; end; begin end.",
                   message, files=files, flags=(mode,))


def test_empty_member_sections(compiler, work):
    check(compiler, work, """
program Sections;
{$mode objfpc}
type
  TCounter = class
  private const
    {$if declared(Extra)} Limit = 7; {$endif}
  private type
  protected var
  public class var
  public
    Count: Integer;
  end;
var C: TCounter;
begin
  C := TCounter.Create;
  C.Count := 42;
  WriteLn(C.Count);
  C.Free
end.
""", "42\n")
    reject(compiler, work, "program Empty; type T = class const end; begin end.",
           "expected constant declaration")


def test_local_routine_hides_inherited_member(compiler, work):
    source = """
program LocalRoutine;
{$mode objfpc}
type
  TBase = class
    function ReadValue: Integer;
  end;
  TChild = class(TBase)
    procedure Show;
  end;
function TBase.ReadValue: Integer;
begin Result := 40 end;
procedure TChild.Show;
  function ReadValue(N: Integer = 2): Integer;
  begin Result := N end;
begin WriteLn(Self.ReadValue() + ReadValue()) end;
var X: TChild;
begin
  X := TChild.Create;
  X.Show;
  X.Free
end.
"""
    check(compiler, work, source, "42\n")
    reject(compiler, work, source.replace("procedure Show;", "procedure Show; function ReadValue: Integer;"),
           "duplicate identifier 'ReadValue'")
    reject(compiler, work, source.replace("procedure Show;", "procedure Show(ReadValue: Integer);"),
           "duplicate identifier 'ReadValue'")
