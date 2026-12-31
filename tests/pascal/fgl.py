"""Typed generic lists retain Pascal element ownership and FGL lookup behavior."""

from pascal.support import check


def test_fgl_list(compiler, work):
    source = """
program GenericLists;
{$mode objfpc}{$H+}{$modeswitch advancedrecords}
uses FGL, SysUtils;
var Released: Integer;
type
  TInts = specialize TFPGList<Integer>;
  TTexts = specialize TFPGList<String>;
  TEntry = class
    Value: Integer;
    destructor Destroy; override;
  end;
  TEntries = specialize TFPGList<TEntry>;
  TNumber = record
    Key: Integer;
    Text: String;
    class operator <>(const A, B: TNumber): Boolean;
  end;
  TNumbers = specialize TFPGList<TNumber>;
destructor TEntry.Destroy;
begin Inc(Released); inherited Destroy end;
class operator TNumber.<>(const A, B: TNumber): Boolean;
begin Result := A.Key <> B.Key end;
var L: TInts; S: TTexts; O: TEntries; R: TNumbers;
    I, Sum, Errors, V: Integer; Text: String; A, B: TEntry; N, M: TNumber;
begin
  L := TInts.Create;
  Writeln(L.First, ' ', L.Last, ' ', L.Count, ' ', L.Capacity);
  Writeln(L.Add(10), ' ', L.Add(30)); L.Insert(1,20); L.Insert(3,40);
  L.First := 11; L.Last := 41; L[1] := 21;
  Sum := 0; for I in L do Inc(Sum,I);
  Writeln(Sum, ' ', L.IndexOf(30), ' ', L.Remove(999), ' ', L.Extract(30), ' ', L.Count);
  Writeln(L.Remove(21), ' ', L.Extract(999), ' ', L.First, ' ', L.Last);
  L.Count := 1; L.Count := 3; Writeln(L[0], ' ', L[1], ' ', L[2]);
  L.Capacity := 12; Writeln(L.Capacity); L.Clear; Writeln(L.Count, ' ', L.Capacity);
  for I := 1 to 21 do L.Add(I); Writeln(L.Capacity >= 21);
  L.Capacity := 512; L.Count := 2; L.Delete(1); Writeln(L.Count);
  Errors := 0;
  try V := L[-1] except on E: FGL.EListError do Inc(Errors) end;
  try L[1] := 1 except on E: FGL.EListError do Inc(Errors) end;
  try L.Delete(1) except on E: FGL.EListError do Inc(Errors) end;
  try L.Insert(2,1) except on E: FGL.EListError do Inc(Errors) end;
  try L.Count := -1 except on E: FGL.EListError do Inc(Errors) end;
  try L.Capacity := 0 except on E: FGL.EListError do Inc(Errors) end;
  L.Clear;
  try L.First := 1 except on E: FGL.EListError do Inc(Errors) end;
  try L.Last := 1 except on E: FGL.EListError do Inc(Errors) end;
  try L.Count := MaxInt except on E: FGL.EListError do Inc(Errors) end;
  try L.Capacity := MaxInt except on E: FGL.EListError do Inc(Errors) end;
  Writeln(Errors);
  L.Capacity := 2; L.Add(1); L.Add(2); Sum := 0;
  for I in L do begin Inc(Sum,I); if I = 1 then L.Add(3) end;
  Writeln(Sum, ' ', L.Count); L.Free;
  S := TTexts.Create; S.Add('one'); S.Add('three'); S.Insert(1,'two');
  S.Add(S[0]); Text := S[1]; Text := S.Extract(Text); S.Delete(0);
  Writeln(Text, ' ', S.First, ' ', S.Last);
  S.Count := 1; S.Count := 3;
  Writeln(Length(S[1]), ' ', Length(S[2]), ' ', S.IndexOf('missing'));
  for Text in S do Write('[',Text,']'); Writeln; S.Free;
  O := TEntries.Create; A := TEntry.Create; B := TEntry.Create; A.Value := 42;
  O.Add(A); O.Insert(0,B); Writeln(O.IndexOf(A), ' ', O.Extract(A).Value);
  O.Clear; O.Free; Writeln(Released); A.Free; B.Free; Writeln(Released);
  R := TNumbers.Create; N.Key := 7; N.Text := 'managed'; R.Add(N);
  M.Key := 7; M.Text := 'other'; Writeln(R.IndexOf(M)); M := R.Extract(M); Writeln(Length(M.Text));
  M := R[0]; M := R.Extract(M); Writeln(M.Text);
  R.Add(N); R.Count := 0; R.Count := 1; M := R[0]; Writeln(M.Key, ' ', Length(M.Text));
  for N in R do Writeln(N.Key); R.Free
end.
"""
    expected = "0 0 0 0\n0 1\n103 2 -1 30 3\n1 0 11 41\n11 0 0\n12\n0 0\nTRUE\n1\n10\n6 3\ntwo three one\n0 0 -1\n[three][][]\n1 42\n0\n2\n0\n0\nmanaged\n0 0\n0\n"
    for flags in ((), ("--separate",)):
        check(compiler, work, source, expected, flags=flags)


def test_fgl_list_across_units(compiler, work):
    source = """
program SharedList;
{$mode objfpc}{$H+}
uses FGL, ListValues;
var Values: specialize TFPGList<String>; Value: String;
begin
  Values := specialize TFPGList<String>.Create;
  Fill(Values);
  Value := Values[0];
  Writeln(Values.Extract(Value), ' ', Values.Count);
  Values.Free
end.
"""
    files = {"listvalues.pas": """
unit ListValues;
{$mode objfpc}{$H+}
interface
uses FGL;
type TValues = specialize TFPGList<String>;
procedure Fill(Values: TValues);
implementation
procedure Fill(Values: TValues);
begin Values.Add('shared') end;
end.
"""}
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "shared 0\n", files=files, flags=flags)


def test_fgl_containers(compiler, work):
    check(compiler, work, """program Containers;
{$mode objfpc}{$H+}
uses FGL, SysUtils, Types;
type
  TNode = class
    Name: string; Key: Integer;
    constructor Create(const AName: string; AKey: Integer);
    destructor Destroy; override;
  end;
  INamed = interface ['{6B5A4E1C-0B7E-4C6D-9D8E-0123456789AB}'] function Name: string; end;
  TNamed = class(TInterfacedObject,INamed)
    FName: string;
    constructor Create(const AName: string);
    destructor Destroy; override;
    function Name: string;
  end;
  TNodes = specialize TFPGObjectList<TNode>;
  TStringsList = specialize TFPGList<string>;
  TInts = specialize TFPGList<Integer>;
  TNamedList = specialize TFPGInterfacedObjectList<INamed>;
  TAges = specialize TFPGMap<string,Integer>;
  TNodeMap = specialize TFPGMapObject<Integer,TNode>;
  TNamedMap = specialize TFPGMapInterfacedObjectData<string,INamed>;
constructor TNode.Create(const AName: string; AKey: Integer);
begin Name := AName; Key := AKey end;
destructor TNode.Destroy;
begin Write('-',Name,' '); inherited end;
constructor TNamed.Create(const AName: string);
begin FName := AName end;
destructor TNamed.Destroy;
begin Write('~',FName,' '); inherited end;
function TNamed.Name: string;
begin Result := FName end;
function ByKey(const A,B: TNode): Integer; begin Result := A.Key-B.Key end;
function ByText(const A,B: string): Integer; begin Result := CompareStr(A,B) end;
function Descending(const A,B: Integer): Integer; begin Result := B-A end;
function ByLength(const A,B: string): Integer; begin Result := Length(A)-Length(B) end;
procedure Shared;
var Named: TNamedList; S: string;
begin
  Named := TNamedList.Create;
  for S in ['a','b','c'] do Named.Add(TNamed.Create(S));
  Named.Move(0,2); Write(Named.Count,' '); Named.Free
end;
procedure Linked;
var Links: TNamedMap;
begin
  Links := TNamedMap.Create; Links['x'] := TNamed.Create('X'); Links['y'] := TNamed.Create('Y');
  Write(Links.Remove('zz'),Links.Count,' '); Links.Free
end;
var Nodes: TNodes; Node: TNode; Texts,Copied: TStringsList; S: string; Ints: TInts; I: Integer;
  Ages: TAges; Map: TNodeMap;
begin
  Nodes := TNodes.Create;
  for I := 1 to 6 do Nodes.Add(TNode.Create('n'+IntToStr(I),I*7 mod 11));
  Nodes.Sort(@ByKey);
  for Node in Nodes do Write(Node.Name,':',Node.Key,' ');
  WriteLn;
  Nodes.Delete(1); Nodes[0] := TNode.Create('new',9); Nodes.Move(0,2); Nodes.Exchange(0,1);
  Node := Nodes.Extract(Nodes[1]); Write('kept ',Node.Name,' '); Node.Free;
  WriteLn(Nodes.Count,' ',Nodes.First.Name,' ',Nodes.Last.Name,' ',Nodes.IndexOf(Nodes[2]),' ',Nodes.Remove(Nodes[0]));
  Nodes.Free; WriteLn;
  Texts := TStringsList.Create; Copied := TStringsList.Create;
  for S in ['pear','fig','apple','banana','yo'] do Texts.Add(S);
  Copied.Assign(Texts); Texts.Sort(@ByText); Copied.Sort(@ByLength); Copied.AddList(Texts);
  Copied.Insert(1,'x'); Copied.Remove('fig');
  for S in Texts do Write(S,' ');
  for I := 0 to Copied.Count-1 do Write(Copied[I],' ');
  WriteLn(Copied.IndexOf('yo'),' ',Copied.IndexOf('zzz'));
  try Texts[99] := '' except on E: FGL.EListError do WriteLn(E.ClassName) end;
  Texts.Free; Copied.Free;
  Ints := TInts.Create;
  for I := 0 to 40 do Ints.Add(I*37 mod 41);
  Ints.Sort(@Descending); Ints.Count := 5; Ints.Count := 7; Ints.Pack;
  for I in Ints do Write(I,' ');
  WriteLn(Ints.List^[1],' ',Ints.Extract(39)); Ints.Free;
  Shared; WriteLn;
  Ages := TAges.Create;
  Ages['tom'] := 5; Ages['ann'] := 7; Ages['tom'] := 6; Ages.Add('bob',1); Ages.Add('bob',2);
  WriteLn(Ages.Count,' ',Ages['tom'],' ',Ages.IndexOf('bob'),' ',Ages.IndexOfData(7),' ',Ages.TryGetData('zed',I),I);
  Ages.Sorted := True; Ages.Duplicates := dupIgnore; Ages.Add('cid',3); Ages.Add('ann',0); Ages.Remove('bob');
  for I := 0 to Ages.Count-1 do Write(Ages.Keys[I],'=',Ages.Data[I],' ');
  WriteLn(Ages.Find('cc',I),I);
  try I := Ages['nobody'] except on E: FGL.EListError do WriteLn(E.ClassName) end;
  Ages.Free;
  Map := TNodeMap.Create;
  Map.Add(3,TNode.Create('three',3)); Map[1] := TNode.Create('one',1); Map[3] := TNode.Create('drei',3);
  Map.Sort; WriteLn(Map.Keys[0],Map.Data[1].Name,Map.Count); Map.Free; WriteLn;
  Linked; WriteLn
end.
""", """n5:2 n2:3 n4:6 n1:7 n6:9 n3:10\x20
-n2 -n5 kept n4 -n4 4 n1 n3 2 -n1 0
-new -n6 -n3\x20
apple banana fig pear yo yo x pear apple banana apple banana fig pear yo 0 -1
EListError
40 39 38 37 36 39 39
3 ~b ~c ~a\x20
4 6 2 1 FALSE0
ann=0 bob=2 cid=3 tom=6 FALSE2
EListError
-three 1drei2
-one -drei\x20
-12 ~X ~Y\x20
""")


def test_fgl_range_release(compiler, work):
    source = """
program RangeRelease;
{$mode objfpc}{$H+}
uses SysUtils, FGL;
type
  TWords = specialize TFPGList<string>;
  TTracked = class(TWords)
    Released: Integer;
    procedure Deref(Item: Pointer); override;
  end;
  TMap = specialize TFPGMap<string, Integer>;
procedure TTracked.Deref(Item: Pointer);
begin Inc(Released); inherited Deref(Item) end;
var W: TTracked; M: TMap; Raw: TFPSList; N: Integer;
begin
  W := TTracked.Create;
  M := TMap.Create;
  Raw := TFPSList.Create(SizeOf(Integer));
  for N := 1 to 5 do begin
    W.Add('word' + IntToStr(N));
    M.Add(IntToStr(N), N * 10);
    Raw.Add(@N)
  end;
  W.DeleteRange(1, 3);
  W.Count := 4;
  WriteLn(W[0], W[1], Length(W[2]), W.Released);
  W.Clear;
  WriteLn(W.Released);
  M.DeleteRange(1, 3);
  WriteLn(M.Count, M.Keys[1], M.Data[1]);
  Raw.DeleteRange(2, 3);
  Raw.Exchange(0, 2);
  Raw.Move(1, 0);
  WriteLn(PInteger(Raw[0])^, PInteger(Raw[1])^, PInteger(Raw[2])^);
  Raw.Free; M.Free; W.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "word1word503\n7\n2550\n251\n", flags=flags)


def test_fgl_sort_range(compiler, work):
    source = """
program SortRanges;
{$mode objfpc}{$H+}
uses SysUtils, FGL, SortBase;
type
  TNumbers = specialize TFPGList<Integer>;
  TMap = specialize TFPGMap<Integer, string>;
var
  Algorithm: TSortingAlgorithm;
  L: TNumbers;
  M: TMap;
  P: array[0..3] of Pointer;
  I: Integer;
function Compare(const A, B: Integer): Integer;
begin Result := A - B end;
function ByPointer(A, B: Pointer): Integer;
begin Result := PtrInt(A) - PtrInt(B) end;
procedure SortItems(Data: Pointer; N, Size: SizeUInt; Cmp: TListSortComparer_Context; Context: Pointer);
begin
  WriteLn(Data = @L.List^[1], ' ', N, ' ', Size);
  QuickSort_ItemList_Context(Data, N, Size, Cmp, Context)
end;
begin
  L := TNumbers.Create;
  M := TMap.Create;
  for I := 5 downto 1 do begin
    L.Add(I);
    M.Add(I, 'n' + IntToStr(I))
  end;
  Algorithm := DefaultSortingAlgorithm^;
  Algorithm.ItemListSorter_ContextComparer := @SortItems;
  L.SortRange(1, 3, @Compare, @Algorithm);
  M.SortRange(1, 3);
  for I := 0 to 4 do Write(L[I], M.Data[I], ' ');
  WriteLn;
  L.Clear;
  try L.SortRange(0, 0, @Compare) except on E: FGL.EListError do WriteLn('empty') end;
  M.Clear;
  for I := 0 to 96 do M.Add(I * 37 mod 97, IntToStr(I * 37 mod 97));
  M.Sort;
  for I := 0 to 96 do
    if (M.Keys[I] <> I) or (M.Data[I] <> IntToStr(I)) then Halt(1);
  L.Free; M.Free;
  P[0] := Pointer(4); P[1] := Pointer(1); P[2] := Pointer(3); P[3] := Pointer(2);
  QuickSort_PtrList_NoContext(@P[0], Length(P), @ByPointer);
  for I := 0 to 3 do Write(PtrUInt(P[I]));
  WriteLn
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "TRUE 3 4\n5n5 2n2 3n3 4n4 1n1 \nempty\n1234\n", flags=flags)


def test_fgl_method_storage(compiler, work):
    source = """
program MethodList;
{$mode objfpc}{$H+}
uses FGL;
type
  TEvent = procedure of object;
  TEvents = class(specialize TFPGList<TEvent>)
    type PEvent = ^TEvent;
    function Find(const Handler: TEvent): Integer;
    procedure Handle;
  end;
function TEvents.Find(const Handler: TEvent): Integer;
begin
  Result := 0;
  while (Result < FCount) and
    ((TMethod(PEvent(FList)[Result]).Code <> TMethod(Handler).Code) or
     (TMethod(PEvent(FList)[Result]).Data <> TMethod(Handler).Data)) do Inc(Result);
  if Result = FCount then Result := -1
end;
procedure TEvents.Handle;
begin end;
var A, B: TEvents;
begin
  A := TEvents.Create;
  B := TEvents.Create;
  WriteLn(A.Find(@A.Handle));
  A.Add(@A.Handle);
  A.Capacity := 100;
  A.Add(@B.Handle);
  WriteLn(A.Find(@A.Handle), A.Find(@B.Handle));
  A.Delete(0);
  WriteLn(A.Find(@A.Handle), A.Find(@B.Handle));
  A.Free; B.Free
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "-1\n01\n-10\n", flags=flags)
