"""Object lists, generic collections and namespaced library units."""
from pascal.support import check

BOTH = ((), ("--separate",))


def test_generic_collections(compiler, work):
    source = """
program Containers;
{$mode delphi}
uses System.SysUtils, System.Generics.Collections, Generics.Defaults;
type
  TThing = class Name: string; constructor Create(const N: string); destructor Destroy; override; end;
  TPoint3 = record X, Y, Z: Integer; end;
  TWatch = class procedure Changed(Sender: TObject; const Item: Integer; Action: TCollectionNotification); end;
constructor TThing.Create(const N: string); begin Name := N end;
destructor TThing.Destroy; begin Write('~', Name, ' '); inherited end;
procedure TWatch.Changed(Sender: TObject; const Item: Integer; Action: TCollectionNotification);
begin Write(Item, ':', Ord(Action), ' ') end;
procedure Lists;
var L: TList<Integer>; S: TList<string>; O: TObjectList<TThing>; I, At: Integer; W: TWatch; A: TArray<Integer>;
begin
  L := TList<Integer>.Create; L.AddRange([5, 3, 9, 1]); L.Insert(1, 7); L.Sort;
  for I in L do Write(I, ' '); WriteLn(L.Count, L.Contains(9), L.IndexOf(7), L.BinarySearch(5, At), At);
  L.Sort(TComparer<Integer>.Construct(function(const A, B: Integer): Integer begin Result := B - A end));
  L.Reverse; L.Move(0, 4); L.DeleteRange(1, 2); A := L.ToArray; WriteLn(Length(A), A[0], A[1], A[2], L.First, L.Last);
  W := TWatch.Create; L.OnNotify := W.Changed; L.Add(4); L[0] := 8; L.Remove(8); L.Clear; WriteLn(L.Count);
  L.OnNotify := nil;
  for I := 1 to 1000 do L.Add((I * 7919) mod 1009); L.Sort;
  At := 0; for I := 1 to 999 do if L[I - 1] > L[I] then Inc(At); WriteLn(At); L.Free; W.Free;
  S := TList<string>.Create; S.AddRange(['pear', 'apple', 'fig']); S.Sort; WriteLn(S[0], S[1], S[2], S.IndexOf('pea' + 'r'));
  try WriteLn(S[3]) except on E: EArgumentOutOfRangeException do WriteLn(E.Message) end; S.Free;
  O := TObjectList<TThing>.Create; O.Add(TThing.Create('a')); O.Add(TThing.Create('b')); O.Add(TThing.Create('c'));
  O.Delete(0); O.Extract(O[0]).Free; O.Free; WriteLn
end;
procedure Maps;
type TCounts = TDictionary<string, Integer>;
var D: TCounts; P: TCounts.TDictionaryPair; K: string; V, Sum, I: Integer; R: TDictionary<TPoint3, string>;
  T: TPoint3; OD: TObjectDictionary<Integer, TThing>; H: THashSet<Integer>; N: TDictionary<Integer, Integer>;
begin
  D := TDictionary<string, Integer>.Create; D.Add('one', 1); D.Add('two', 2); D.AddOrSetValue('one', 11); D['two'] := 22;
  for P in D do Write(P.Key, '=', P.Value, ' '); for K in D.Keys do Write(K, ' '); for V in D.Values do Write(V, ' ');
  WriteLn(D.TryGetValue('six', V), V, D.ContainsKey('two'), D.ContainsValue(11));
  try D.Add('one', 3) except on E: EListError do WriteLn(E.Message) end;
  try D['x'] := 3 except on E: EListError do WriteLn(E.Message) end;
  D.Remove('one'); WriteLn(D.Count, D.ExtractPair('two').Value, D.Count); D.Free;
  R := TDictionary<TPoint3, string>.Create; T.X := 1; T.Y := 2; T.Z := 3; R.Add(T, 'p'); T.Z := 4; WriteLn(R.ContainsKey(T)); T.Z := 3; WriteLn(R[T]); R.Free;
  D := TDictionary<string, Integer>.Create(TEqualityComparer<string>.Construct(
    function(const A, B: string): Boolean begin Result := SameText(A, B) end,
    function(const A: string): Integer begin Result := Length(A) end));
  D.Add('Key', 5); WriteLn(D['kEY'], D.ContainsKey('kez')); D.Free;
  OD := TObjectDictionary<Integer, TThing>.Create([doOwnsValues]); OD.Add(1, TThing.Create('x')); OD.Add(2, TThing.Create('y'));
  OD.AddOrSetValue(1, TThing.Create('z')); OD.Remove(2); OD.Free; WriteLn;
  H := THashSet<Integer>.Create; WriteLn(H.Add(4), H.Add(4), H.Contains(4), H.Count); H.Free;
  N := TDictionary<Integer, Integer>.Create; Sum := 0;
  for I := 0 to 9999 do N.Add(I * 16, I); for I := 0 to 9999 do if I mod 3 <> 0 then N.Remove(I * 16);
  for I := 0 to 9999 do if N.TryGetValue(I * 16, V) then begin if (V <> I) or (I mod 3 <> 0) then Halt(1); Inc(Sum) end;
  WriteLn(Sum, ' ', N.Count); N.Free
end;
procedure Queues;
var Q: TQueue<string>; S: TStack<Integer>; I: Integer; T: string; A: TArray<string>;
begin
  Q := TQueue<string>.Create; for I := 1 to 5 do Q.Enqueue(IntToStr(I)); Write(Q.Dequeue, Q.Dequeue);
  for I := 6 to 12 do Q.Enqueue(IntToStr(I)); for T in Q do Write(' ', T); WriteLn(' ', Q.Peek, Q.Count); Q.Free;
  S := TStack<Integer>.Create; S.Push(1); S.Push(2); Write(S.Pop, S.Peek, S.Pop);
  try S.Pop except on E: EArgumentOutOfRangeException do WriteLn(E.Message) end; S.Free;
  A := TArray<string>.Create('c', 'b', 'a'); TArray.Sort<string>(A); WriteLn(A[0], A[1], A[2], TArray.BinarySearch<string>(A, 'b', I), I)
end;
begin Lists; Maps; Queues end.
"""
    expected = """\
1 3 5 7 9 5TRUE3TRUE2
339131
4:0 3:1 8:0 8:1 9:1 1:1 4:1 0
0
applefigpear2
Argument out of range
~a ~b ~c\x20
one=11 two=22 one two 11 22 FALSE0TRUETRUE
Duplicates not allowed
Item not found
1220
FALSE
p
5FALSE
~x ~y ~z\x20
TRUEFALSETRUE1
3334 3334
12 3 4 5 6 7 8 9 10 11 12 310
211Argument out of range
abcTRUE1
"""
    for flags in BOTH:
        check(compiler, work, source, expected, flags=flags)


def test_namespaced_units(compiler, work):
    source = """
program Namespaces;
{$mode delphi}
uses System.SysUtils, System.Types;
begin WriteLn(System.SysUtils.IntToStr(4), System.SysUtils.UpperCase('a'), System.Length('abc')) end.
"""
    expected = """\
4A3
"""
    for flags in BOTH:
        check(compiler, work, source, expected, flags=flags)


def test_dynamic_array_keys(compiler, work):
    check(compiler, work, """
program ByteKeys;
{$mode delphi}
uses Generics.Collections;
type TKey = array of Byte;
var A, B: TKey; D: TDictionary<TKey, Integer>; N: Integer;
begin
  A := [1, 2, 3];
  B := [1, 2, 3];
  D := TDictionary<TKey, Integer>.Create;
  D.Add(A, 77);
  if D.TryGetValue(B, N) then WriteLn(N) else WriteLn('miss');
  D.AddOrSetValue(B, 99);
  WriteLn(D.Count, ' ', D[A]);
  B := [1, 2]; if D.ContainsKey(B) then WriteLn('prefix');
  B := nil; if D.ContainsKey(B) then WriteLn('empty');
  D.Free
end.
""", "77\n1 99\n")


def test_text_and_character_order(compiler, work):
    # Default comparison must match the operators. Equal strings must hash
    # identically across code pages.
    check(compiler, work, """
program Keys;
{$mode delphi}
uses cwstring, Generics.Defaults, Generics.Collections;
var A, B, X: RawByteString; D: TDictionary<RawByteString, Integer>; L: TList<AnsiChar>; N: TList<ShortInt>;
    C: AnsiChar; I: ShortInt;
begin
  SetLength(A, 1); A[1] := AnsiChar(192); SetCodePage(A, 1251, False);
  B := UTF8Encode(WideChar(1040)); X := UTF8Encode(WideChar(1041));
  D := TDictionary<RawByteString, Integer>.Create;
  D.Add(A, 1);
  Write(A = B, ' ', D.ContainsKey(B), ' ', D.ContainsKey(X), ' ');
  D.AddOrSetValue(B, 2);
  WriteLn(D.Count, ' ', D[A]);
  D.Free;
  L := TList<AnsiChar>.Create; N := TList<ShortInt>.Create;
  for C in [#200, 'A', #0, #128] do begin L.Add(C); N.Add(ShortInt(Ord(C))) end;
  L.Sort; N.Sort;
  for C in L do Write(Ord(C), ' ');
  for I in N do Write(I, ' ');
  WriteLn; L.Free; N.Free
end.
""", "TRUE TRUE FALSE 1 2\n0 65 128 200 -128 -56 0 65 \n")


def test_list_moves(compiler, work):
    # Bytewise moves must preserve reference counts. The program retains
    # the final reference until exit.
    check(compiler, work, """program Moves;
{$mode delphi}
uses Classes, Generics.Collections;
type
  TItem = class(TInterfacedObject) N: Integer; constructor Create(Value: Integer); destructor Destroy; override; end;
constructor TItem.Create(Value: Integer); begin N := Value end;
destructor TItem.Destroy; begin Write('-', N, ' ') end;
var L: TList<IInterface>; S: TList<string>; T: TStringList; I: Integer; V: string;
procedure Show;
begin for V in S do Write(V, ' '); WriteLn end;
begin
  L := TList<IInterface>.Create;
  for I := 1 to 5 do L.Insert(0, TItem.Create(I));
  L.Delete(1); L.Move(0, 3); L.DeleteRange(0, 2); WriteLn(L.Count);
  L.Insert(1, L[0]); L.Delete(0); WriteLn(L.Count);
  L.Free; WriteLn;
  S := TList<string>.Create;
  S.AddRange(['a', 'b', 'c', 'd']); S.InsertRange(1, ['x', 'y', 'z']); Show;
  S.Move(6, 0); S.Move(1, 5); Show;
  S.DeleteRange(1, 3); S.Insert(4, S[0]); Show;
  S.InsertRange(0, S.ToArray); S.InsertRange(3, S.ToArray); Show;
  T := TStringList.Create;
  for I := 1 to 6 do T.InsertObject(0, Chr(64 + I), TObject(PtrInt(I)));
  T.Delete(0); T.Delete(4); T.Insert(2, 'new');
  for I := 0 to T.Count - 1 do Write(T[I], PtrInt(T.Objects[I]), ' ');
  WriteLn
end.
""", "-4 -3 -2 2\n2\n-5 \na x y z b c d \nd x y z b a c \nd b a c d \n"
     "d b a d b a c d d b a c d c d d b a c d \nE5 D4 new0 C3 B2 \n-1 ")


def test_owned_lists(compiler, work):
    source = """
program OwnedLists;
{$mode objfpc}{$H+}
uses Classes, Contnrs;
type
  TEntry = class
    ID: Integer;
    constructor Create(N: Integer);
    destructor Destroy; override;
  end;
var A: TObjectList;
    B: TFPObjectList;
    X,Y: TEntry;
constructor TEntry.Create(N: Integer);
begin ID := N end;
destructor TEntry.Destroy;
var I: Integer;
begin
  Write('-',ID);
  if A <> nil then A.Extract(Self);
  if B <> nil then begin
    I := B.IndexOf(Self);
    if I >= 0 then B.List[I] := nil
  end;
  inherited Destroy
end;
begin
  A := TObjectList.Create;
  X := TEntry.Create(1);
  A.Add(X); A.Add(nil); A.Insert(1,TEntry.Create(2));
  A[1] := TEntry.Create(3);
  A.Exchange(1,0); A.Pack; A.Move(0,1);
  WriteLn(' ',A.Count,' ',A.First=X,' ',A.Extract(X)=X);
  A.Add(TEntry.Create(4));
  TList(A).Count := 1;
  A.Free; A := nil; X.Free; WriteLn;
  B := TFPObjectList.Create(True);
  Y := TEntry.Create(5);
  B.Add(Y); B.Add(TEntry.Create(6));
  B[1] := TEntry.Create(7);
  B.Add(TEntry.Create(8));
  B.Move(2,0); B[0] := nil; B.Pack;
  WriteLn(' ',B.Count,' ',B.First=Y,' ',B.IndexOf(B.Last));
  B.OwnsObjects := False;
  B.Delete(0); B.OwnsObjects := True; Y.Free;
  X := TEntry.Create(9); B.Add(X);
  B.List[1] := nil;
  B.Free; B := nil; X.Free; WriteLn
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "-2 2 TRUE TRUE\n-4-3-1\n-6-8 2 TRUE 1\n-5-7-9\n", flags=flags)


def test_array_helper_sort(compiler, work):
    source = """
program SortArrays;
{$mode objfpc}{$H+}
{$modeswitch classicprocvars+}
{$modeswitch pointertoprocvar+}
{$typedaddress on}
uses Generics.Collections, Generics.Defaults;
type TItems = array of ShortString;
var V: TItems; I: Integer; A: array[-2..1] of Integer;
begin
  SetLength(V,16);
  for I := 0 to High(V) do V[I] := Chr(Ord('p') - I);
  V[6] := 'Jelly';
  specialize TArrayHelper<ShortString>.Sort(V,
    specialize TComparer<ShortString>.Construct(@ShortCompareText));
  for I := 0 to High(V) do Write(V[I]);
  WriteLn;
  A[-2] := 4; A[-1] := 3; A[0] := 2; A[1] := 1;
  specialize TArrayHelper<Integer>.Sort(A,specialize TComparer<Integer>.Default,1,2);
  WriteLn(A[-2],A[-1],A[0],A[1]);
  specialize TArrayHelper<Integer>.Sort(A);
  WriteLn(A[-2],A[-1],A[0],A[1])
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "abcdefghiJellyklmnop\n4231\n1234\n", flags=flags)


def test_ordered_lists(compiler, work):
    source = """
program Order;
{$mode objfpc}{$H+}
uses Classes, Contnrs;
function Desc(A,B: Pointer): Integer;
begin Result := PtrInt(B)-PtrInt(A) end;
var S: TObjectStack; Q: TObjectQueue; A,B: TObject; L: TList; I: Integer;
begin
  S := TObjectStack.Create;
  Q := TObjectQueue.Create;
  A := TObject.Create; B := TObject.Create;
  WriteLn(S.Pop=nil,' ',Q.Peek=nil,' ',S.AtLeast(0));
  WriteLn(S.Push(A)=A,' ',Q.Push(A)=A);
  S.Push(B); Q.Push(B);
  WriteLn(S.Peek=B,' ',Q.Peek=A,' ',S.AtLeast(2),' ',Q.Count);
  WriteLn(S.Pop=B,' ',Q.Pop=A,' ',S.Pop=A,' ',Q.Pop=B);
  S.Free; Q.Free; A.Free; B.Free;
  L := TList.Create;
  L.Sort(@Desc);
  for I := 1 to 17 do L.Add(Pointer(PtrInt((I*5) mod 8)));
  L.Sort(@Desc);
  for I := 0 to L.Count-1 do Write(PtrInt(L[I]));
  WriteLn;
  L.Free
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "TRUE TRUE TRUE\nTRUE TRUE\nTRUE TRUE TRUE 2\n"
              "TRUE TRUE TRUE TRUE\n77665554433221100\n", flags=flags)


def test_hash_object_list(compiler, work):
    source = """
program HashList;
{$mode objfpc}{$H+}
uses Contnrs, SysUtils;
type TItem = class
    destructor Destroy; override;
  end;
var H: TFPHashObjectList; A,B: TObject; I,Freed: Integer; S: AnsiString;
destructor TItem.Destroy;
begin Inc(Freed); inherited Destroy end;
begin
  H := TFPHashObjectList.Create;
  A := TItem.Create; B := TItem.Create;
  H.Add('same',A);
  for I := 1 to 25 do H.Add(IntToStr(I), TItem.Create);
  H.Add('same',B);
  H.Add('SAME',nil);
  S := StringOfChar('x', 300);
  H.Add(S,TItem.Create);
  WriteLn(H.Find('same')=B,' ',H.FindIndexOf('SAME'),' ',H.FindIndexOf('21'),' ',Length(H.NameOfIndex(H.Count-1)));
  H.Delete(2);
  WriteLn(H.NameOfIndex(2),' ',H.FindIndexOf('same'),' ',H.Extract(B)=B);
  WriteLn(H.Find('same')=A,' ',H.IndexOf(A),' ',H.FindIndexOf(S),' ',Freed);
  H[0] := TItem.Create;
  if H[0]=A then Halt(1);
  WriteLn(H.Remove(H[3]),' ',Freed);
  H.Free; B.Free;
  WriteLn(Freed)
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "TRUE -1 21 300\n3 25 TRUE\nTRUE 0 26 1\n3 3\n29\n", flags=flags)


def test_hash_set_algebra(compiler, work):
    source = """
program HashSets;
{$mode delphi}
uses Generics.Collections;
type TNames = THashSet<string>;
var A, B, C: TNames;
begin
  A := TNames.Create;
  B := TNames.Create;
  A.Capacity := 20;
  WriteLn(A.AddRange(['w','x','w','y']), A.Count, B.AddRange(['y','z']));
  C := TNames.Create(A);
  C.UnionWith(B);
  WriteLn(C.Count, C.Contains('x'), C.Contains('z'));
  C.ExceptWith(A);
  WriteLn(C.Count, C.Extract('z'), C.Remove('z'), C.Extract('missing'));
  C.AddRange(A);
  C.SymmetricExceptWith(B);
  WriteLn(C.Count, C.Contains('w'), C.Contains('y'), C.Contains('z'));
  C.IntersectWith(B);
  C.TrimExcess;
  C.IntersectWith(C);
  C.UnionWith(C);
  WriteLn(C.Count, C.Contains('z'), C.Remove('z'));
  B.ExceptWith(B);
  A.SymmetricExceptWith(A);
  WriteLn(A.Count, B.Count, C.Count);
  C.Free; B.Free; A.Free
end.
"""
    for flags in BOTH:
        check(compiler, work, source, """FALSE3TRUE
4TRUETRUE
1zFALSE
3TRUEFALSETRUE
1TRUETRUE
000
""", flags=flags)


def test_object_queues_and_stacks(compiler, work):
    source = """
program Ownership;
{$mode delphi}
uses SysUtils, Generics.Collections;
type
  TItem = class
    Id: Integer;
    constructor Create(N: Integer);
    destructor Destroy; override;
  end;
constructor TItem.Create(N: Integer); begin Id := N end;
destructor TItem.Destroy; begin Write('~', Id); inherited end;
var Q: TObjectQueue<TItem>; S: TObjectStack<TItem>; V: TItem;
begin
  Q := TObjectQueue<TItem>.Create;
  Q.Enqueue(TItem.Create(1));
  Q.Enqueue(TItem.Create(2));
  Q.Enqueue(TItem.Create(3));
  Q.Dequeue;
  Q.Enqueue(TItem.Create(4));
  Q.Enqueue(TItem.Create(5));
  S := TObjectStack<TItem>.Create(Q, False);
  WriteLn(':', S.Peek.Id, Q.Peek.Id);
  S.Pop;
  S.Free;
  V := Q.Extract;
  Q.Free;
  WriteLn(':', V.Id);
  S := TObjectStack<TItem>.Create;
  S.Push(V);
  S.Push(TItem.Create(6));
  S.Push(TItem.Create(7));
  S.Pop;
  S.Clear;
  S.Free;
  WriteLn
end.
"""
    for flags in BOTH:
        check(compiler, work, source, "~1:52\n~3~4~5:2\n~7~6~2\n", flags=flags)
