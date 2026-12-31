from pascal.support import check, reject


def test_delegated_interfaces(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
uses SysUtils;
type
  ITalk = interface ['{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7A01}']
    procedure Talk;
  end;
  ICount = interface ['{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7A02}']
    function Count: Integer;
  end;
  TVoice = class(TInterfacedObject, ITalk)
    Name: string;
    constructor Create(const AName: string);
    destructor Destroy; override;
    procedure Talk;
  end;
  { Delegate ITalk through class and interface properties. }
  TByClass = class(TInterfacedObject, ITalk, ICount)
    Voice: TVoice;
    function Count: Integer;
    property AsTalk: TVoice read Voice implements ITalk;
  end;
  TByInterface = class(TInterfacedObject, ITalk)
    Voice: ITalk;
    function GetVoice: ITalk;
    property AsTalk: ITalk read GetVoice implements ITalk;
  end;
  { TPart delegates reference counting to its owner. }
  TPart = class(TAggregatedObject, ITalk)
    procedure Talk;
    destructor Destroy; override;
  end;
  TWhole = class(TInterfacedObject, ITalk, ICount)
    Part: TPart;
    constructor Create;
    destructor Destroy; override;
    function Count: Integer;
    property AsTalk: TPart read Part implements ITalk;
  end;
constructor TVoice.Create(const AName: string);
begin Name := AName end;
destructor TVoice.Destroy;
begin WriteLn('gone ', Name); inherited end;
procedure TVoice.Talk;
begin WriteLn('talk ', Name) end;
function TByClass.Count: Integer;
begin Result := 7 end;
function TByInterface.GetVoice: ITalk;
begin WriteLn('get'); Result := Voice end;
procedure TPart.Talk;
begin WriteLn('part') end;
destructor TPart.Destroy;
begin WriteLn('part gone'); inherited end;
constructor TWhole.Create;
begin Part := TPart.Create(Self) end;
destructor TWhole.Destroy;
begin WriteLn('whole gone'); Part.Free; inherited end;
function TWhole.Count: Integer;
begin Result := RefCount end;

procedure ByClass;
var O: TByClass; T, U: ITalk; C: ICount;
begin
  O := TByClass.Create;
  C := O;
  O.Voice := TVoice.Create('one');
  T := O;
  T.Talk;
  O.Voice := TVoice.Create('two');
  T.Talk;
  if Supports(C, ITalk, U) then U.Talk;
  WriteLn(Supports(T, ICount), ' ', C.Count);
  T := nil;
  WriteLn('end');
end;
procedure ByInterface;
var O: TByInterface; T: ITalk; Keep: IInterface;
begin
  O := TByInterface.Create;
  Keep := O;
  O.Voice := TVoice.Create('inner');
  T := O as ITalk;
  Keep := nil;
  WriteLn('outer is gone');
  T.Talk;
end;
procedure Whole;
var O: TWhole; T: ITalk; C: ICount;
begin
  O := TWhole.Create;
  T := O;
  WriteLn(O.Count);
  C := T as ICount;
  T := nil;
  WriteLn('still here');
end;
begin
  ByClass;
  ByInterface;
  Whole;
end.
""", """talk one
talk one
talk two
FALSE 7
gone one
end
gone two
get
outer is gone
talk inner
gone inner
1
still here
whole gone
part gone
""")


def test_interface_methods(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
uses SysUtils;
type
  IRead = interface ['{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7A11}']
    function Next: Integer;
    procedure Close;
  end;
  IWrite = interface ['{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7A12}']
    procedure Next(Value: Integer);
    procedure Close;
  end;
  generic IBox<T> = interface
    function Get: T;
  end;
  { Resolve IRead.Close and IWrite.Close separately. }
  TBoth = class(TInterfacedObject, IRead, IWrite)
    procedure IRead.Close = CloseRead;
    procedure IWrite.Close = CloseWrite;
    function Next: Integer; overload;
    procedure Next(Value: Integer); overload;
    procedure CloseRead;
    procedure CloseWrite; virtual;
  end;
  TMore = class(TBoth)
    procedure CloseWrite; override;
  end;
  generic TBox<T> = class(TInterfacedObject, specialize IBox<T>)
    Value: T;
    function specialize IBox<T>.Get = Fetch;
    function Fetch: T;
  end;
  INode = interface
    function Link: INode;
  end;
  INodeEx = interface(INode)
    function Link: INodeEx;
  end;
  { Remap INodeEx.Link without changing INode.Link. }
  TNode = class(TInterfacedObject, INodeEx)
    function INodeEx.Link = LinkEx;
    function Link: INode;
    function LinkEx: INodeEx;
  end;
  IPair = interface
    procedure Put(Value: Integer);
    procedure Put(const Value: string);
  end;
  TPair = class(TInterfacedObject)
    procedure Put(Value: Integer); overload; virtual;
    procedure Put(const Value: string); overload; virtual;
  end;
  { The override hides the inherited string overload. }
  TPairEx = class(TPair, IPair)
    procedure Put(Value: Integer); override;
  end;
  TPut = procedure(Value: Integer) of object;
function TBoth.Next: Integer;
begin Result := 3 end;
procedure TBoth.Next(Value: Integer);
begin WriteLn('next ', Value) end;
procedure TBoth.CloseRead;
begin WriteLn('close read') end;
procedure TBoth.CloseWrite;
begin WriteLn('close write') end;
procedure TMore.CloseWrite;
begin WriteLn('close more') end;
function TBox.Fetch: T;
begin Result := Value end;
function TNode.Link: INode;
begin WriteLn('link'); Result := nil end;
function TNode.LinkEx: INodeEx;
begin WriteLn('link ex'); Result := nil end;
procedure TPair.Put(Value: Integer);
begin WriteLn('pair ', Value) end;
procedure TPair.Put(const Value: string);
begin WriteLn('pair ', Value) end;
procedure TPairEx.Put(Value: Integer);
begin WriteLn('pair ex ', Value) end;
var
  R: IRead;
  W: IWrite;
  B: specialize IBox<string>;
  Box: specialize TBox<string>;
  N: INode;
  E: INodeEx;
  P: IPair;
  Put: TPut;
begin
  R := TMore.Create;
  W := R as IWrite;
  WriteLn(R.Next);
  R.Close;
  W.Next(4);
  W.Close;
  Box := specialize TBox<string>.Create;
  Box.Value := 'boxed';
  B := Box;
  WriteLn(B.Get);
  E := TNode.Create;
  N := E;
  E.Link;
  N.Link;
  P := TPairEx.Create;
  P.Put(1);
  P.Put('two');
  Put := @W.Next;
  Put(5);
end.
""", """3
close read
next 4
close more
boxed
link ex
link
pair ex 1
pair two
next 5
""")


def test_interface_lifetimes(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
type
  IItem = interface ['{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7A21}']
    procedure Show;
    function Next: IItem;
  end;
  TItem = class(TInterfacedObject, IItem)
    Name: string;
    Kept: IItem;
    constructor Create(const AName: string);
    destructor Destroy; override;
    procedure Show;
    function Next: IItem;
    procedure Fields;
  end;
constructor TItem.Create(const AName: string);
begin Name := AName end;
destructor TItem.Destroy;
begin WriteLn('  gone ', Name); inherited end;
procedure TItem.Show;
begin WriteLn('  ', Name) end;
function TItem.Next: IItem;
begin Result := TItem.Create(Name + '+') end;
function Make(const Name: string): IItem;
begin Result := TItem.Create(Name) end;
procedure TItem.Fields;
begin
  WriteLn('field');
  Kept := Make('kept');
  Kept := nil;
  WriteLn('end')
end;
procedure Take(Item: IItem);
begin Item.Show end;
procedure Calls;
begin
  WriteLn('discarded');
  Make('a');
  WriteLn('receivers');
  Make('b').Show;
  Make('c').Next.Next.Show;
  WriteLn('argument');
  Take(Make('d'));
  WriteLn('compared');
  if Make('e') <> nil then WriteLn('end')
end;
procedure Uncounted;
var Item: TItem;
begin
  WriteLn('uncounted');
  Item := TItem.Create('f');
  { The first interface temporary must keep Item alive through the second cast. }
  (Item as IItem).Show;
  (Item as IItem).Show;
  WriteLn('end')
end;
procedure Variables;
var X: IItem;
begin
  WriteLn('variables');
  X := Make('g');
  X := Make('h');
  X := X.Next;
  X := nil;
  WriteLn('end')
end;
procedure Loop;
var I: Integer;
begin
  WriteLn('loop');
  for I := 1 to 3 do Make(Chr(Ord('0') + I)).Show;
  WriteLn('end')
end;
var Item: TItem;
begin
  Calls;
  Uncounted;
  Variables;
  Loop;
  Item := TItem.Create('main');
  Item.Fields;
  Item.Free;
end.
""", """discarded
  gone a
receivers
  b
  c++
argument
  d
compared
end
  gone e
  gone d
  gone c
  gone c+
  gone c++
  gone b
uncounted
  f
  f
end
  gone f
variables
  gone g
  gone h
end
  gone h+
loop
  1
  gone 1
  2
  gone 2
  3
end
  gone 3
field
end
  gone kept
  gone main
""")


def test_interface_queries(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
uses SysUtils;
type
  IOne = interface ['{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7Aaa}']
    procedure One;
  end;
  ITwo = interface(IOne) ['{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7A32}']
    procedure Two;
  end;
  {$interfaces corba}
  IText = interface ['some text']
    procedure One;
  end;
  {$interfaces com}
  { Queries must exclude the inherited IOne interface. }
  TTwo = class(TInterfacedObject, ITwo, IText)
    procedure One;
    procedure Two;
  end;
  { Custom QueryInterface without reference counting. }
  TOwn = class(TObject, IInterface, IOne)
    function QueryInterface(constref IID: TGUID; out Obj): LongInt; cdecl;
    function _AddRef: LongInt; cdecl;
    function _Release: LongInt; cdecl;
    procedure One;
  end;
const
  OneID: TGUID = '{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7Aaa}';
  AlsoOne = IOne;
  Named: ShortString = IText;
procedure TTwo.One;
begin WriteLn('one') end;
procedure TTwo.Two;
begin WriteLn('two') end;
function TOwn.QueryInterface(constref IID: TGUID; out Obj): LongInt; cdecl;
begin
  WriteLn('asked for ', GUIDToString(IID));
  if GetInterface(IID, Obj) then Result := S_OK else Result := E_NOINTERFACE
end;
function TOwn._AddRef: LongInt; cdecl;
begin Result := -1 end;
function TOwn._Release: LongInt; cdecl;
begin Result := -1 end;
procedure TOwn.One;
begin WriteLn('own') end;
procedure Check(const What: string; Found: Boolean);
begin WriteLn(What, ' ', Found) end;
var T: TTwo; Hold, Two: ITwo; One: IOne; Txt: IText; Own: TOwn; ID: TGUID; Plain: IInterface;
begin
  T := TTwo.Create;
  Hold := T;
  One := Hold;
  One.One;
  Check('listed', Supports(T, ITwo));
  Check('inherited', Supports(T, IOne));
  Check('class', Supports(TTwo, ITwo));
  Check('CORBA class', Supports(TTwo, IText));
  Check('CORBA', T.GetInterface(IText, Txt));
  Txt.One;
  Check('text', T.GetInterfaceByStr('{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7A32}', Two));
  Check('other text', T.GetInterfaceByStr('{0b0a3a38-7a52-4b0f-9c57-3e8c1d1b7a32}', Two));
  Own := TOwn.Create;
  (Own as IOne).One;
  Check('own', Supports(Own, ITwo));
  One := Own;
  One := nil;
  ID := IOne;
  Check('same', IsEqualGUID(ID, OneID) and IsEqualGUID(AlsoOne, StringToGUID(GUIDToString(OneID))));
  WriteLn(GUIDToString(ID), ' ', Named);
  if not TGUID.FromString(LowerCase(GUIDToString(OneID)),ID) or not IsEqualGUID(ID,OneID) then Halt(1);
  if TGUID.FromString('{0B0A3A3 -7A52-4B0F-9C57-3E8C1D1B7A32}',ID) then Halt(2);
  Check('bad', TryStringToGUID('{0B0A3A38}', ID));
  Plain := TInterfacedObject.Create;
  try
    Two := Plain as ITwo;
  except
    on E: EInvalidCast do WriteLn('no such interface')
  end
end.
""", """one
listed TRUE
inherited FALSE
class TRUE
CORBA class TRUE
CORBA TRUE
one
text TRUE
other text FALSE
asked for {0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7AAA}
own
asked for {0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7A32}
own FALSE
same TRUE
{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7AAA} some text
bad FALSE
no such interface
""")


def test_invalid_interfaces(compiler, work):
    source = """
{$mode objfpc}
type
  IOne = interface procedure One; end;
  ITwo = interface(IOne) procedure Two; end;
  TInner = class(TInterfacedObject) end;
  TTwo = class(TInterfacedObject, ITwo)
    Inner: TInner;
    Other: ITwo;
    procedure One;
    procedure Two;
  end;
procedure TTwo.One; begin end;
procedure TTwo.Two; begin end;
{$interfaces corba}
type IText = interface ['{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7A01}'] end;
var T: TTwo; One: IOne; Two: ITwo; ID: TGUID;
begin T := TTwo.Create; Two := T; One := Two; { here } end.
"""
    check(compiler, work, source)
    for statement, message in (
            ("One := T;", "expected 'IOne' but got 'TTwo'"),
            ("One := IOne(T);", "expected 'IOne' but got 'TTwo'"),
            ("Two := One;", "expected 'ITwo' but got 'IOne'"),
            ("Two := One as ITwo;", "interface 'ITwo' has no GUID"),
            ("WriteLn(T is ITwo);", "interface 'ITwo' has no GUID"),
            ("ID := ITwo;", "interface 'ITwo' has no GUID"),
            ("ID := IText;", "expected 'TGUID' but got"),
            ("ID := '{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7A01}';", "expected 'TGUID' but got")):
        reject(compiler, work, source.replace("{ here }", statement), message)
    for member, message in (
            ("property P: TInner read Inner implements ITwo;", "does not implement 'ITwo'"),
            ("property P: ITwo read Other implements IOne;", "does not list the interface 'IOne'"),
            ("procedure IOne.One = Two;", "does not list the interface 'IOne'"),
            ("procedure ITwo.Three = Two;", "unknown method 'Three' of interface 'ITwo'"),
            ("function ITwo.Two = Count; function Count: Integer;", "'Count' does not match the interface method")):
        reject(compiler, work, source.replace("procedure Two;\n  end;\nprocedure", "procedure Two; " + member + "\n  end;\nprocedure"), message)
    member = "property P: ITwo read Other implements ITwo; procedure ITwo.Two = One;"
    reject(compiler, work, source.replace("procedure Two;\n  end;\nprocedure", "procedure Two; " + member + "\n  end;\nprocedure"),
           "a property already implements this interface")
    for body in ("private procedure P;", "constructor Create;", "Field: Integer;"):
        reject(compiler, work, "{$mode objfpc} type I = interface " + body + " end; begin end.",
               "an interface only has methods and properties")
    reject(compiler, work, "type I = interface ['text'] end; begin end.", "expected interface GUID")


def test_release_with_similar_names(compiler, work):
    # A shared name prefix must not count as an alias of the result variable.
    count = range(14)
    check(compiler, work, """program Similar;
type TItem = class(TInterfacedObject) N: Integer; destructor Destroy; override; end;
destructor TItem.Destroy; begin Write(-N, ' '); inherited end;
function Make(N: Integer): IUnknown;
var O: TItem;
begin O := TItem.Create; O.N := N; Result := O end;
procedure Run;
var A: IUnknown;
""" + "".join(f"  V{i}: Integer;\n" for i in count) + "begin\n" +
          "".join(f"  V{i} := {i}; A := Make(V{i}); A := nil; Write({i}, ' ');\n" for i in count) +
          "end;\nbegin Run end.\n",
          "".join(f"{-i} {i} " for i in count))


def test_corba_forward_array(compiler, work):
    check(compiler, work, """
program CorbaForward;
{$mode objfpc}{$interfaces corba}
type
  IEntry = interface;
  TEntries = array of IEntry;
  IEntry = interface
    function Number: Integer;
  end;
  TEntry = class(TObject,IEntry)
    function Number: Integer;
  end;
function TEntry.Number: Integer;
begin Result := 31 end;
procedure AssignEntry(out V: IEntry; E: TEntry);
begin V := E end;
var A: TEntries; Entry:TEntry;
begin
  Entry := TEntry.Create;
  SetLength(A,1);
  AssignEntry(A[0],Entry);
  WriteLn(A[0].Number);
  Entry.Free
end.
""", "31\n", flags=("--separate",))
