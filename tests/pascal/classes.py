import subprocess

from pascal.support import check, reject


def test_class_ancestry(compiler, work):
    # Class ID ranges must include subclasses declared in separately compiled callers.
    code = """
program Hierarchy;
uses Tree;
type TLeaf = class(TLeft) end;
var Obj: TObject; Kind: TClass; Count: Integer;
function GetObject: TObject;
begin Inc(Count); Result := Obj end;
begin
  Obj := TLeaf.Create;
  Kind := TLeft;
  Show(Obj, Kind);
  WriteLn(GetObject is TLeaf, ' ', Count);
  WriteLn(Obj.ClassType.InheritsFrom(Kind), ' ', Obj.ClassParent = Kind);
  Obj.Free;
  Obj := TRight.Create;
  Show(Obj, Kind);
  WriteLn(Obj is TLeaf);
  Obj.Free;
  Obj := nil;
  Show(Obj, Kind);
  WriteLn(GetObject is TLeaf, ' ', Count)
end.
"""
    files = {"Tree.pas": """
unit Tree;
interface
type TRoot = class end;
     TLeft = class(TRoot) end;
     TRight = class(TRoot) end;
procedure Show(Obj: TObject; Kind: TClass);
implementation
procedure Show(Obj: TObject; Kind: TClass);
begin
  WriteLn(Obj is TRoot, ' ', Obj is TLeft, ' ', Obj is TRight, ' ', Obj is Kind)
end;
end.
"""}
    expected = ("TRUE TRUE FALSE TRUE\nTRUE 1\nTRUE TRUE\nTRUE FALSE TRUE FALSE\n"
                "FALSE\nFALSE FALSE FALSE FALSE\nFALSE 2\n")
    for flags in ((), ("--separate",)):
        check(compiler, work, code, expected, files=files, flags=flags)


def test_abstract_constructor(compiler, work):
    source = """
program Factory;
{$mode objfpc}
type
  TBase = class
    Value: Integer;
    constructor Create(N: Integer); virtual; abstract;
  end;
  TChild = class(TBase)
    constructor Create(N: Integer); override;
  end;
  TFactory = class of TBase;
constructor TChild.Create(N: Integer);
begin Value := N end;
var C: TFactory; Obj: TBase;
begin
  C := TChild;
  Obj := C.Create(42);
  WriteLn(Obj.Value);
  Obj.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42\n", flags=flags)


def test_virtual_methods_and_lifetime(compiler, work):
    check(compiler, work, """
program Dispatch;
type
  TBase = class
    Name: string;
    Value: Integer;
    constructor Create(N: Integer); virtual;
    function ReadValue: Integer; virtual;
    property Count: Integer read ReadValue;
    destructor Destroy; override;
  end;
  TChild = class(TBase)
    Extra: Integer;
    constructor Create(N: Integer); override;
    function ReadValue: Integer; override;
  end;
  TFactory = class of TBase;
constructor TBase.Create(N: Integer);
begin
  inherited Create;
  Name := ClassName;
  Value := N
end;
destructor TBase.Destroy;
begin
  WriteLn('closed ', Name);
  inherited Destroy
end;
function TBase.ReadValue: Integer;
begin Result := Value end;
constructor TChild.Create(N: Integer);
begin
  inherited Create(N);
  Extra := 2
end;
function TChild.ReadValue: Integer;
begin Result := inherited ReadValue + Extra end;
var Factory: TFactory; Obj: TBase;
begin
  Factory := TChild;
  Obj := Factory.Create(40);
  if not (Obj is TChild) then Halt(1);
  if Obj.ClassParent <> TBase then Halt(2);
  if (Obj as TChild).Extra <> 2 then Halt(3);
  WriteLn(Obj.Name, ' ', Obj.Count);
  Obj.Free;
  Obj := nil;
  Obj.Free
end.
""", "TChild 42\nclosed TChild\n")


def test_allocation_hooks(compiler, work):
    check(compiler, work, """
program Hooks;
type
  TTracker = class(TObject)
    class function NewInstance: TObject; override;
    procedure AfterConstruction; override;
    procedure BeforeDestruction; override;
    procedure FreeInstance; override;
  end;
class function TTracker.NewInstance: TObject;
begin Write('N'); Result := inherited NewInstance end;
procedure TTracker.AfterConstruction;
begin Write('A') end;
procedure TTracker.BeforeDestruction;
begin Write('B') end;
procedure TTracker.FreeInstance;
begin WriteLn('F'); inherited FreeInstance end;
var Tracker: TTracker;
begin
  Tracker := TTracker.Create;
  Tracker.Free
end.
""", "NABF\n")


def test_pooled_instances(compiler, work):
    source = """
program Pooled;
{$mode objfpc}{$H+}
type
  TGuard = class(TInterfacedObject)
    destructor Destroy; override;
  end;
  TBase = class
    S: AnsiString;
    Tag: Integer;
  end;
  TEntry = class(TBase)
    Guard: IInterface;
    procedure Populate; virtual;
    procedure FreeInstance; override;
  end;
  TChild = class(TEntry)
    Extra: IInterface;
    procedure Populate; override;
  end;
var Released: Integer;
destructor TGuard.Destroy;
begin Inc(Released); inherited Destroy end;
procedure TEntry.Populate;
begin Guard := TGuard.Create end;
procedure TChild.Populate;
begin
  inherited Populate;
  if Extra <> nil then Halt(2);
  Extra := TGuard.Create
end;
procedure TEntry.FreeInstance;
begin
  CleanupInstance;
  WriteLn(Tag, ' ', Length(S), ' ', Guard = nil, ' ', Released)
end;
var Storage: Pointer; C: TClass; E: TEntry; I: Integer;
begin
  GetMem(Storage, TChild.InstanceSize);
  FillChar(Storage^, TChild.InstanceSize, 255);
  for I := 1 to 3 do begin
    if I = 2 then C := TEntry else C := TChild;
    E := TEntry(C.InitInstance(Storage));
    if (Pointer(E) <> Storage) or (E.ClassType <> C) or (E.Tag <> 0) or (E.S <> '') then Halt(1);
    E.S := StringOfChar('x', 500);
    E.Populate;
    E.Tag := I;
    E.Free
  end;
  FreeMem(Storage)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "1 0 TRUE 2\n2 0 TRUE 3\n3 0 TRUE 5\n", flags=flags)


def test_inherited_object_cleanup(compiler, work):
    source = """
program ManagedFields;
{$mode objfpc}{$modeswitch advancedrecords}
type
  TGuard = class(TInterfacedObject)
    Id: Integer;
    destructor Destroy; override;
  end;
  TMarker = record
    Id: Integer;
    class operator Finalize(var R: TMarker);
  end;
  TParent = object
    First: IInterface;
  end;
  TChild = object(TParent)
    Marker: TMarker;
  end;
  TLeaf = object(TChild)
    Last: IInterface;
  end;
  TBase = class
    BaseGuard: IInterface;
  end;
  TEntry = class(TBase)
    Data: TLeaf;
  end;
destructor TGuard.Destroy;
begin Write(Id); inherited end;
procedure Guard(var Target: IInterface; Id: Integer);
var G: TGuard;
begin G := TGuard.Create; G.Id := Id; Target := G end;
class operator TMarker.Finalize(var R: TMarker);
begin Write(R.Id) end;
var X: TEntry;
begin
  X := TEntry.Create;
  Guard(X.BaseGuard, 4);
  Guard(X.Data.First, 1);
  X.Data.Marker.Id := 2;
  Guard(X.Data.Last, 3);
  X.Free;
  WriteLn
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "1234\n", flags=flags)


def test_failing_lifetime_hooks(compiler, work):
    check(compiler, work, """
program FailingHooks;
uses SysUtils;
type TItem = class
  constructor Create;
  procedure AfterConstruction; override;
  procedure BeforeDestruction; override;
  destructor Destroy; override;
  procedure FreeInstance; override;
end;
var Stage, Released: Integer; Item: TItem;
procedure Hook(N: Integer);
begin
  Write(N);
  if Stage = N then raise Exception.Create('stop')
end;
constructor TItem.Create;
begin inherited Create; Hook(1) end;
procedure TItem.AfterConstruction;
begin Hook(2) end;
procedure TItem.BeforeDestruction;
begin Hook(3) end;
destructor TItem.Destroy;
begin Hook(4); inherited Destroy end;
procedure TItem.FreeInstance;
begin Inc(Released); Write('F'); inherited FreeInstance end;
begin
  for Stage := 0 to 4 do begin
    Released := 0;
    try
      Item := TItem.Create;
      Item.Free
    except
      on Exception do begin
        Write('|');
        if (Stage >= 3) and (Released = 0) then Item.FreeInstance
      end
    end;
    if Released <> 1 then Halt(1);
    WriteLn
  end
end.
""", "1234F\n14F|\n1234F|\n123|F\n1234|F\n")


def test_method_variable(compiler, work):
    check(compiler, work, """
program Callback;
type
  TCalc = function(N: Integer): Integer of object;
  TCounter = class
    Base: Integer;
    function Step(N: Integer): Integer;
  end;
function TCounter.Step(N: Integer): Integer;
begin Inc(Base, N); Result := Base end;
var A: TCounter; Fn: TCalc;
begin
  A := TCounter.Create;
  Fn := A.Step;
  if SizeOf(Fn) <> 2 * SizeOf(Pointer) then Halt(1);
  if TMethod(Fn).Data <> Pointer(A) then Halt(2);
  if TMethod(Fn).Code <> @TCounter.Step then Halt(3);
  Writeln(Fn(11), ' ', A.Base);
  Fn := nil;
  A.Free
end.
""", "11 11\n")


def test_packed_variant(compiler, work):
    check(compiler, work, """
program VariantLayout;
type
  THeader = packed record
    Tag: Byte;
    case Integer of
      0: (Bits: Cardinal);
      1: (Lower, Upper: Word);
  end;
var H: THeader;
begin
  H.Tag := 1;
  H.Lower := 5;
  H.Upper := 2;
  Writeln(SizeOf(H), ' ', H.Bits, ' ', H.Tag)
end.
""", "5 131077 1\n")


def test_nested_variant_fields(compiler, work):
    source = """
program VariantStrings;
{$mode objfpc}{$H+}
uses TypInfo;
type
  TData = packed record
    case Byte of
      0: (Pad: Byte;
          case Byte of
            0: (Name: string[3]; Flags: Word);
            1: (Raw: array[1..6] of Byte));
      1: (Bytes: array[0..6] of Byte);
  end;
const Initial: TData = (Pad: 7; Name: 'abc'; Flags: $1234);
var V: TData; P: ^TData;
begin
  V := Initial;
  P := @V;
  WriteLn(SizeOf(V), ' ', V.Pad, ' ', P^.Raw[1], ' ', P^.Name);
  P^.Bytes[3] := Ord('X');
  WriteLn(V.Name, ' ', P^.Flags, ' ', V.Raw[6]);
  WriteLn(GetTypeData(TypeInfo(TData))^.TotalFieldCount)
end.
"""
    for flags in (), ("--separate",):
        check(compiler, work, source, "7 7 3 abc\naXc 4660 18\n5\n", flags=flags)


def test_covariant_override(compiler, work):
    check(compiler, work, """
program Narrower;
{$mode objfpc}{$H+}
type
  TBase = class
    function Identity: TBase; virtual;
  end;
  TLeaf = class(TBase)
    FValue: LongInt;
    function Identity: TLeaf; override;
  end;
function TBase.Identity: TBase;
begin Result := nil end;
function TLeaf.Identity: TLeaf;
begin Result := Self end;
var A: TBase; B: TLeaf;
begin
  B := TLeaf.Create;
  B.FValue := 42;
  A := B;
  WriteLn(A.Identity = B, ' ', B.Identity.FValue);
  B.Free
end.
""", "TRUE 42\n")
    reject(compiler, work, """
program Widen;
{$mode objfpc}
type
  TBase = class
    function Identity: TBase; virtual; abstract;
  end;
  TLeaf = class(TBase)
    function Identity: TObject; override; abstract;
  end;
begin end.
""", "no matching virtual method")


def test_bad_override(compiler, work):
    reject(compiler, work, """
program NoBase;
type TBad = class
  procedure Missing; override;
end;
procedure TBad.Missing;
begin end;
begin end.
""", "no matching virtual method")


def test_inherited_overloads(compiler, work):
    files = {"baseunit.pas": """
unit BaseUnit;
interface
type TBase = class
private
  function Pick(X: Byte): Integer; overload;
public
  function Pick(X: Integer): Integer; virtual; overload;
  function Pick(X, Y: Integer): Integer; overload;
end;
implementation
function TBase.Pick(X: Byte): Integer; begin Result := 0 end;
function TBase.Pick(X: Integer): Integer; begin Result := X end;
function TBase.Pick(X, Y: Integer): Integer; begin Result := X + Y end;
end.
"""}
    source = """
program Methods;
uses BaseUnit;
type
  TChild = class(TBase)
    function Pick(X: Integer): Integer; overload; override;
    function Pair: Integer;
  end;
  TPair = function(X, Y: Integer): Integer of object;
function TChild.Pick(X: Integer): Integer;
begin Result := inherited Pick(X) + 10 end;
function TChild.Pair: Integer;
begin Result := Pick(4, 5) end;
var C: TChild; B: TBase; F: TPair;
begin
  C := TChild.Create;
  B := C;
  F := %sC.Pick;
  WriteLn(C.Pick(Byte(2)), ' ', B.Pick(3), ' ', C.Pick(6, 7), ' ', C.Pair, ' ', F(8, 9));
  C.Free
end.
"""
    for mode in ("-Mdelphi", "-Mobjfpc"):
        program = source % ("@" if mode == "-Mobjfpc" else "")
        check(compiler, work, program, "12 13 13 9 17\n", files=files, flags=[mode, "--separate"])
        check(compiler, work, program.replace("overload; override;", "override;"),
              "12 13 13 9 17\n", files=files, flags=[mode])


def test_ancestor_overload_hiding(compiler, work):
    source = """
program Methods;
type
  TBase = class function Add(X: Integer = 4): Integer; end;
  TMiddle = class(TBase) function Add(X: Integer): Integer; overload; end;
  TChild = class(TMiddle) function Add(X, Y: Integer): Integer; overload; end;
function TBase.Add(X: Integer): Integer; begin Result := X end;
function TMiddle.Add(X: Integer): Integer; begin Result := X + 1 end;
function TChild.Add(X, Y: Integer): Integer; begin Result := X + Y end;
var C: TChild;
begin
  C := TChild.Create;
  WriteLn(C.Add(), ' ', C.Add(5), ' ', C.Add(3, 4));
  C.Free
end.
"""
    for mode in ("-Mdelphi", "-Mobjfpc"):
        check(compiler, work, source, "4 6 7\n", flags=[mode])
        hidden = source.replace("Add(X, Y: Integer): Integer; overload;", "Add(X, Y: Integer): Integer;")
        reject(compiler, work, hidden, "no matching overload", flags=[mode])


def test_interface_ownership(compiler, work):
    check(compiler, work, """
program Views;
type
  IRead = interface
    function GetValue: Integer;
    property Value: Integer read GetValue;
  end;
  IWrite = interface
    ['{43806C8B-7B4B-4ABC-BF05-EEFE3E9DA82E}']
    procedure SetValue(N: Integer);
  end;
  TStore = class(TInterfacedObject, IRead, IWrite)
    N: Integer;
    function GetValue: Integer;
    procedure SetValue(V: Integer);
    destructor Destroy; override;
  end;
function TStore.GetValue: Integer;
begin Result := N end;
procedure TStore.SetValue(V: Integer);
begin N := V end;
destructor TStore.Destroy;
begin Writeln('released'); inherited Destroy end;
var Reader, Other: IRead; Writer: IWrite;
begin
  Reader := TStore.Create;
  if Reader.QueryInterface(IWrite, Writer) <> 0 then Halt(1);
  Other := Reader;
  Reader := nil;
  Writer.SetValue(42);
  Writer := nil;
  Writeln(Other.Value);
  Other := nil;
  Writeln('done')
end.
""", "42\nreleased\ndone\n")


def test_cast_failure_and_construction_cleanup(compiler, work):
    check(compiler, work, """
program Failure;
uses SysUtils;
type
  TItem = class
    constructor Create(ShouldFail: Boolean);
    destructor Destroy; override;
  end;
  TOther = class(TObject);
constructor TItem.Create(ShouldFail: Boolean);
begin
  inherited Create;
  if ShouldFail then raise Exception.Create('init')
end;
destructor TItem.Destroy;
begin WriteLn('destroy'); inherited Destroy end;
var Obj: TObject; Other: TOther;
begin
  try
    Obj := TItem.Create(True)
  except
    on E: Exception do WriteLn(E.Message)
  end;
  Obj := TItem.Create(False);
  try
    Other := Obj as TOther;
    Halt(1)
  except
    on E: EInvalidCast do WriteLn(E.ClassName)
  end;
  Obj.Free
end.
""", "destroy\ninit\nEInvalidCast\ndestroy\n")


def test_class_virtual_and_instance_size(compiler, work):
    check(compiler, work, """
program ClassMethods;
type
  TBase = class
    S: string;
    N: Integer;
    class function Tag: Integer; virtual; abstract;
  end;
  TImpl = class(TBase)
    M: Integer;
    class function Tag: Integer; override;
  end;
  TRef = class of TBase;
class function TImpl.Tag: Integer;
begin Result := 42 end;
var Ref: TRef; Obj: TBase;
begin
  Ref := TImpl;
  Obj := Ref.Create;
  Writeln(Ref.Tag, ' ', Obj.Tag, ' ', TBase.InstanceSize, ' ', Obj.InstanceSize);
  Obj.Free
end.
""", "42 42 24 32\n")


def test_large_table_pointer(compiler, work):
    check(compiler, work, """
program Table;
type
  TNode = class end;
  PTable = ^TTable;
  TTable = array[0..$1ffffffe] of TNode;
var A: array[0..1] of TNode; P: PTable;
begin
  A[0] := TNode.Create;
  P := PTable(@A);
  P^[1] := P^[0];
  Writeln(SizeOf(TTable), ' ', P^[1].ClassName);
  A[0].Free
end.
""", "4294967288 TNode\n")


def test_record_method_receiver(compiler, work):
    check(compiler, work, """
program Receivers;
type TPair = record
  X, Y: Integer;
  function Sum: Integer;
  procedure Add(N: Integer);
end;
function TPair.Sum: Integer;
begin Result := X + Y end;
procedure TPair.Add(N: Integer);
begin Inc(Y, N) end;
function MakePair: TPair;
begin Result.X := 1; Result.Y := 2 end;
function Total(const Pair: TPair): Integer;
begin Result := Pair.Sum end;
var P: TPair;
begin
  P := MakePair;
  P.Add(39);
  Writeln(Total(P), ' ', MakePair.Sum)
end.
""", "42 3\n")


def test_virtual_result_types(compiler, work):
    check(compiler, work, """
program Mixed;
type
  TBounds = record X, Y, W, H: Integer end;
  TShape = class
    function Bounds: TBounds; virtual;
  end;
  TLabel = class
    function Caption: WideString; virtual;
  end;
function TShape.Bounds: TBounds;
begin Result.X:=1; Result.Y:=2; Result.W:=3; Result.H:=4 end;
function TLabel.Caption: WideString;
begin Result := 'caption' end;
var Shape: TShape; L: TLabel; B: TBounds;
begin
  Shape := TShape.Create;
  L := TLabel.Create;
  B := Shape.Bounds;
  Writeln(B.X, B.Y, B.W, B.H, ' ', L.Caption);
  Shape.Free;
  L.Free
end.
""", "1234 caption\n")
    # Syntax checking builds FTLC's indirect-call dispatchers for these slots.
    subprocess.run([compiler, "-fsyntax-only", "main.pas"], cwd=work, check=True)


def test_interfaces_with_one_guid(compiler, work):
    # Both declarations name one interface. The descendant implements it.
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program SameGuid;
{$mode delphi}
type
  IA = interface
    ['{DEADBEEF-1942-5948-A3AF-FF1900115544}']
    function Get: Integer;
  end;
  IB = interface
    ['{DEADBEEF-1942-5948-A3AF-FF1900115544}']
    function Get: Integer;
  end;
  TBase = class(TInterfacedObject, IA)
    function Get: Integer;
  end;
  TChild = class(TBase, IB)
    function Get: Integer; reintroduce;
  end;
function TBase.Get: Integer; begin Result := 1 end;
function TChild.Get: Integer; begin Result := 2 end;
var X: TChild; A: IA; B: IB;
begin
  X := TChild.Create;
  A := X as IA;
  B := X as IB;
  WriteLn(A.Get, ' ', B.Get)
end.
""", "2 2\n", flags=flags)


def test_corba_interfaces(compiler, work):
    # Unmanaged interface references do not affect object lifetime.
    source = """
program Corba;
{$mode objfpc}{$H+}
uses SysUtils;
type
  {$interfaces corba}
  IName = interface ['name']
    function Name: string;
  end;
  ISized = interface(IName) ['sized item']
    function Size: Integer;
  end;
  {$interfaces com}
  ICounted = interface
    procedure Hello;
  end;
  TItem = class(TObject, ISized, IName)
    FSize: Integer;
    destructor Destroy; override;
    function Name: string; virtual;
    function Size: Integer;
  end;
  TBig = class(TItem)
    function Name: string; override;
  end;
  TBoth = class(TInterfacedObject, ICounted, IName)
    destructor Destroy; override;
    procedure Hello;
    function Name: string;
  end;
destructor TItem.Destroy; begin WriteLn('free ', FSize); inherited end;
function TItem.Name: string; begin Result := 'item' end;
function TItem.Size: Integer; begin Result := FSize end;
function TBig.Name: string; begin Result := 'big' end;
destructor TBoth.Destroy; begin WriteLn('free both'); inherited end;
procedure TBoth.Hello; begin WriteLn('hello') end;
function TBoth.Name: string; begin Result := 'both' end;
procedure Show(const X: IName); begin WriteLn(X.Name) end;
var Item: TItem; Named: IName; Sized: ISized; Counted: ICounted; Both: TBoth;
begin
  Item := TBig.Create; Item.FSize := 7;
  Sized := Item; Named := Sized; Show(Named); Show(Item);
  WriteLn(Sized.Size, ' ', Assigned(Named), ' ', Named = nil, ' ', SizeOf(Named));
  Sized := nil; Named := nil; WriteLn('alive'); Item.Free;
  Both := TBoth.Create; Counted := Both; Named := Both; Named.Name; Named := nil;
  Counted.Hello; Counted := nil; WriteLn('done')
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source,
              "big\nbig\n7 TRUE FALSE 8\nalive\nfree 7\nhello\nfree both\ndone\n", flags=flags)


def test_dispatch_with_class_arguments(compiler, work):
    # Overrides take narrower class types and records through the same slot.
    source = """
program Dispatch;
{$mode objfpc}
type
  TSize = record W, H: Integer; Name: AnsiString end;
  TNode = class Tag: Integer; constructor Create(T: Integer); end;
  TLeaf = class(TNode) end;
  IScale = interface ['{5A1C5E0C-7F43-4C0B-9C6A-0D3E3D3F1A01}']
    function Scale(N: TNode; S: TSize; var Total: Integer): TNode;
  end;
  TBase = class(TInterfacedObject, IScale)
    function Scale(N: TNode; S: TSize; var Total: Integer): TNode; virtual;
    class function Make(N: TNode): TNode; virtual;
  end;
  TChild = class(TBase)
    function Scale(N: TNode; S: TSize; var Total: Integer): TNode; override;
    class function Make(N: TNode): TNode; override;
  end;
  TKind = class of TBase;
constructor TNode.Create(T: Integer); begin Tag := T end;
function TBase.Scale(N: TNode; S: TSize; var Total: Integer): TNode;
begin
  S.Name := S.Name + '!';
  Total := Total + S.W * S.H; N.Tag := N.Tag + Length(S.Name); Result := N
end;
class function TBase.Make(N: TNode): TNode; begin Result := N end;
function TChild.Scale(N: TNode; S: TSize; var Total: Integer): TNode;
begin Total := -Total; Result := inherited Scale(N, S, Total) end;
class function TChild.Make(N: TNode): TNode;
begin if N = nil then Result := TLeaf.Create(7) else Result := N end;
var B: TBase; I: IScale; K: TKind; N, M: TNode; S: TSize; T: Integer;
begin
  S.W := 3; S.H := 4; S.Name := 'ab'; T := 5;
  B := TChild.Create; I := B; K := TChild;
  N := K.Make(nil);
  M := B.Scale(N, S, T);
  Writeln(M is TLeaf, ' ', M.Tag, ' ', T, ' ', S.Name);
  M := I.Scale(K.Make(N), S, T);
  Writeln(M = N, ' ', M.Tag, ' ', T, ' ', S.Name);
  N.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "TRUE 10 7 ab\nTRUE 13 5 ab\n", flags=flags)


def test_dispatch_record_lifetime(compiler, work):
    # One interface variable, two fields and one by-value copy of each field.
    # Moving a second copy of TItem would also run Initialize and Finalize.
    source = """
program DispatchRecords;
{$mode objfpc}{$modeswitch advancedrecords}
type
  TPair = record Left, Right: IInterface end;
  TItem = record
    N: Integer;
    class operator Initialize(var R: TItem);
    class operator Finalize(var R: TItem);
  end;
  IProbe = interface
    procedure Check(P: TPair);
  end;
  TProbe = class(TInterfacedObject, IProbe)
    constructor Create(R: TItem); virtual;
    procedure Check(P: TPair); virtual;
    class procedure Show(R: TItem); virtual;
  end;
class operator TItem.Initialize(var R: TItem); begin R.N := 7; Writeln('init') end;
class operator TItem.Finalize(var R: TItem); begin Writeln('finish') end;
constructor TProbe.Create(R: TItem); begin Writeln(R.N) end;
procedure TProbe.Check(P: TPair); begin Writeln(RefCount) end;
class procedure TProbe.Show(R: TItem); begin Writeln(R.N) end;
procedure Run;
var A: TProbe; I: IProbe; P: TPair; R: TItem;
begin
  A := TProbe.Create(R); I := A; P.Left := I; P.Right := I;
  A.Check(P); I.Check(P); A.Show(R)
end;
begin Run end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "init\n7\nfinish\n5\n5\n7\nfinish\nfinish\n", flags=flags)


def test_nested_function_in_class_method(compiler, work):
    check(compiler, work, """
program Nested;
{$mode objfpc}{$H+}
type
  TThing = class
    class function F(const Prefix: string): string;
  end;
class function TThing.F(const Prefix: string): string;
  function G: string;
  begin Result := Prefix + ClassName end;
begin Result := G end;
begin WriteLn(TThing.F('type=')) end.
""", "type=TThing\n")


def test_class_method_from_static(compiler, work):
    # A static method has no Self, but its class can still receive a call.
    check(compiler, work, """
program StaticClass;
{$mode delphi}
type
  TBase = class
    class procedure Show(I: Integer); virtual;
    class procedure Run; static;
  end;
class procedure TBase.Show(I: Integer); begin WriteLn(ClassName, I) end;
class procedure TBase.Run; begin Show(7) end;
begin TBase.Run end.
""", "TBase7\n")


def test_const_record_method_pointer(compiler, work):
    check(compiler, work, """
program ConstReceiver;
{$mode delphi}
type
  TRow = record X: Integer; function Twice: Integer; end;
  TGet = function: Integer of object;
function TRow.Twice: Integer; begin Result := X * 2 end;
function Call(const R: TRow; Get: TGet): Integer; begin Get := R.Twice; Result := Get() + R.Twice end;
var R: TRow; Get: TGet;
begin R.X := 4; WriteLn(Call(R, Get)) end.
""", "16\n")


def test_inherited_without_ancestor_method(compiler, work):
    source = """
program InheritedCall;
{$mode objfpc}
type
  TBase = class
    procedure Add(X: Integer); virtual;
  end;
  TChild = class(TBase)
    procedure Add(X: Integer); override;
  end;
procedure TBase.Add(X: Integer);
begin inherited; WriteLn(X) end;
procedure TChild.Add(X: Integer);
begin Inc(X); inherited end;
var C: TChild;
begin C := TChild.Create; C.Add(41); C.Free end.
"""
    check(compiler, work, source, "42\n")
    reject(compiler, work, source.replace("inherited; WriteLn", "inherited Add(X); WriteLn"),
           "unknown inherited method")
