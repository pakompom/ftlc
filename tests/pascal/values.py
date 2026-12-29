from pascal.support import check, reject


def test_strings(compiler, work):
    check(compiler, work, """
program TextValues;
var A, B: AnsiString;
begin
  A := 'ab'#0'cd';
  B := A;
  B[2] := '!';
  if A[2] <> 'b' then Halt(1);
  if B[2] <> '!' then Halt(2);
  if Pos('cd', A) <> 4 then Halt(3);
  Delete(A, 2, 2);
  Insert(Copy(A, 2, 2), A, 1);
  Writeln(A, ' ', Length(B))
end.
""", "cdacd 5\n")


def test_unicode(compiler, work):
    check(compiler, work, """
program WideValues;
var S, T: UnicodeString;
    B: UTF8String;
begin
  S := 'a'#$0416#0#$20ac;
  B := UTF8Encode(S);
  T := UTF8Decode(B);
  if T <> S then Halt(1);
  UniqueString(T);
  PWideChar(T)[1] := 'b';
  Writeln(Length(S), ' ', Length(B), ' ', Ord(S[2]), ' ', Ord(T[2]))
end.
""", "4 7 1046 98\n")


def test_managed_arrays(compiler, work):
    check(compiler, work, """
program Arrays;
type TItem = record Key: Integer; Name: AnsiString end;
     TItems = array of TItem;
var A, B, C: TItems;
begin
  SetLength(A, 2);
  A[0].Name := 'ab';
  B := A;
  B[0].Key := 1;
  SetLength(B, 2);
  B[0].Key := 2;
  C := Copy(B, 0, 1);
  C[0].Key := 3;
  C[0].Name[2] := 'c';
  Writeln(A[0].Key, B[0].Key, C[0].Key, A[0].Name, C[0].Name);
  A := nil;
  B := nil;
  Writeln(High(A), ' ', Length(C), ' ', C[0].Name)
end.
""", "123abac\n-1 1 ac\n")


def test_open_arrays(compiler, work):
    check(compiler, work, """
program OpenArrays;
type TFixed = array[-2..0] of Integer;
const Values: TFixed = (11, 21, 31);
var D: array of Integer;
function Sum(const A: array of Integer): Integer;
var I: Integer;
begin
  Result := 0;
  for I := Low(A) to High(A) do Inc(Result, A[I])
end;
begin
  SetLength(D, 1);
  D[0] := Values[-1];
  Writeln(Sum(Values), ' ', Sum(D))
end.
""", "63 21\n")


def test_sets(compiler, work):
    check(compiler, work, """
program Sets;
type TKeys = set of Byte;
     TField = record Tag: Byte; Keys: TKeys; Count: Byte end;
var A, B, C: TKeys;
begin
  A := [5..10,255];
  B := [7,11,255];
  C := (A + B) - (A * B);
  Include(C, 200);
  Exclude(C, 10);
  if 255 in C then Halt(1);
  if 10 in C then Halt(2);
  if not (200 in C) then Halt(3);
  if not ([5,6,11] <= C) then Halt(4);
  Writeln(SizeOf(C), ' ', SizeOf(TField))
end.
""", "32 48\n")


def test_constant_set_membership(compiler, work):
    check(compiler, work, """
program SetMatches;
{$mode delphi}
type TCode = (one, two, three, four);
const Accepted = [one, three];
var calls, i, total: Integer;
    ch: Char;
    code: TCode;
    large: QWord;
function Next: Integer;
begin
  Inc(calls);
  Result := calls
end;
begin
  if Next in [] then Halt(1);
  if calls <> 0 then Halt(8);
  calls := 1;
  if not (Next in [2..4]) then Halt(2);
  if not (Next in [1,3..5]) then Halt(3);
  if not (Next in [1,4,8,90,255]) then Halt(4);
  for i := -1 to 256 do
    if i in [0,2..4,7,8,16..18,255] then Inc(total);
  code := three;
  if not (code in Accepted) then Halt(5);
  ch := #255;
  if not (ch in [#128..#255]) then Halt(6);
  large := QWord(1) shl 32;
  if not (large in [0, 4]) then Halt(7);
  Writeln(calls, ' ', total)
end.
""", "4 10\n")


def test_short_strings(compiler, work):
    check(compiler, work, """
program InlineText;
var A: string[3];
    B: AnsiString;
begin
  A := 'abcd';
  B := A;
  A[0] := #2;
  if (Low(A) <> 0) or (High(A) <> 3) then Halt(1);
  Writeln(SizeOf(A), ' ', Length(A), ' ', A, ' ', B)
end.
""", "4 2 ab abc\n")


def test_short_string_comparisons(compiler, work):
    source = """
program ShortComparisons;
type TSmall = string[3]; TLarge = string[5];
var A: TSmall; B: TLarge; Calls: Integer;
procedure Compare(Order: Integer);
begin
  if (A = B) <> (Order = 0) then Halt(1);
  if (A <> B) <> (Order <> 0) then Halt(2);
  if (A < B) <> (Order < 0) then Halt(3);
  if (A <= B) <> (Order <= 0) then Halt(4);
  if (A > B) <> (Order > 0) then Halt(5);
  if (A >= B) <> (Order >= 0) then Halt(6);
  if (B < A) <> (Order > 0) then Halt(7)
end;
function Replace: TLarge;
begin
  Inc(Calls); A := 'new'; Result := 'old'
end;
begin
  A := ''; B := ''; Compare(0);
  B := 'a'; Compare(-1);
  A := 'abc'; B := 'abc'; Compare(0);
  B := 'abcd'; Compare(-1);
  B := 'abb'; Compare(1);
  A := 'a'#0'b'; B := 'a'#0'c'; Compare(-1);
  A := #128; B := #127; Compare(1);
  A := #255; B := #255; Compare(0);
  {$delphiorder on}
  A := 'old';
  if A = Replace then Halt(8);
  if (Calls <> 1) or (A <> 'new') then Halt(9);
  WriteLn('ok')
end.
"""
    check(compiler, work, source, "ok\n")
    check(compiler, work, source, "ok\n", flags=("--separate",))


def test_fixed_managed_elements(compiler, work):
    check(compiler, work, """
program FixedText;
type TNames = array[1..3] of WideString;
const Names: TNames = ('alpha', 'beta', 'gamma');
var A: TNames;
begin
  A := Names;
  A[1][1] := 'x';
  A[3] := A[2];
  Writeln(Names[1], ' ', A[1], ' ', A[3])
end.
""", "alpha xlpha beta\n")


def test_managed_out_order(compiler, work):
    check(compiler, work, """
program Outputs;
uses SysUtils;
type TChange = procedure(Seen: AnsiString; out A, B: AnsiString);
var S: array[0..1] of AnsiString; Change: TChange;
function Index(I: Integer): Integer;
begin
  Write(I, ':', S[0], '/', S[1], ' ');
  Result := I
end;
procedure Replace(Seen: AnsiString; out A, B: AnsiString);
begin
  WriteLn('seen=', Seen, ' new=', A, B);
  A := 'c'; B := 'd'
end;
function Fail: AnsiString;
begin raise Exception.Create('stop') end;
procedure Clear(out Value);
begin end;
function Observe: Integer;
begin Result := Length(S[0]) end;
function Fill(out Value: AnsiString): Integer;
begin Value := 'x'; Result := 1 end;
procedure Pair(A,B: Integer);
begin WriteLn(A, B) end;
begin
  S[0] := 'a'; S[1] := 'b';
  Change := @Replace;
  Change(S[0], S[Index(0)], S[Index(1)]);
  try
    Replace(Fail, S[Index(0)], S[Index(1)])
  except
    on Exception do WriteLn('caught:', S[0], '/', S[1])
  end;
  S[0] := 'e'; Clear(S[0]); WriteLn('untyped:', S[0]);
  {$DELPHIORDER ON}
  S[0] := 'abc'; Pair(Observe, Fill(S[0]));
  S[0] := 'a'; S[1] := 'b';
  Change(S[0], S[Index(0)], S[Index(1)])
end.
""", "0:a/b 1:/b seen= new=\n0:c/d 1:/d caught:/\nuntyped:\n11\n1:a/b 0:a/b seen=a new=\n")


def test_managed_out_storage(compiler, work):
    check(compiler, work, """
program Cells;
type TCell = record
  Number: Integer;
  Tag: ShortString;
  Text: array[1..2] of AnsiString;
  Data: array of Byte;
end;
TCells = array of TCell;
var A, Alias: TCells;
procedure Reset(out C: TCell; I: Integer);
begin
  WriteLn(C.Number, C.Tag, ' ', Length(C.Text[1]), Length(C.Data));
  C.Text[1] := 'after'
end;
function Modify: Integer;
begin
  WriteLn('observed:', A[0].Text[1]);
  A[0].Text[1] := 'again';
  Result := 0
end;
procedure ResetFirst(out V: array of TCell);
begin
  WriteLn(Length(V), ' ', V[0].Number, V[0].Tag, ':', V[0].Text[1]);
  V[0].Text[1] := 'fresh'
end;
begin
  SetLength(A, 2);
  A[0].Number := 8; A[0].Tag := 'tag'; A[0].Text[1] := 'old'; SetLength(A[0].Data, 3);
  A[1] := A[0]; Alias := A;
  Reset(A[0], Modify);
  ResetFirst(Slice(A, 1));
  WriteLn(Alias[0].Text[1], '/', A[1].Text[1], '/', Length(A[1].Data))
end.
""", "observed:\n8tag 00\n1 8tag:\nfresh/old/3\n")
    reject(compiler, work, """
program Bad;
type TItem = record Text: string end;
  TBad = record case Boolean of
    False: (N: Integer);
    True: (Items: array[1..2] of TItem)
  end;
begin end.
""", "a variant arm cannot contain managed fields")


def test_managed_finalization_order(compiler, work):
    unit = """
unit Values;
interface
type IValue = interface function Read: Integer; end;
  TValue = class(TInterfacedObject, IValue)
    N: Integer;
    constructor Create(I: Integer);
    destructor Destroy; override;
    function Read: Integer;
  end;
var First: IValue;
implementation
var Second: IValue;
constructor TValue.Create(I: Integer);
begin inherited Create; N := I end;
destructor TValue.Destroy;
begin Write(N); inherited Destroy end;
function TValue.Read: Integer;
begin Result := N end;
initialization
  First := TValue.Create(8);
  Second := TValue.Create(9)
finalization
  Write('unit')
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program Order;
uses Values, SysUtils;
type TPair = record Left, Right: IValue end;
  TFixed = array[0..1] of IValue;
var Global: IValue; Heap: ^TFixed;
procedure Run(Fail: Boolean);
var Pair: TPair; A: TFixed; D: array of TFixed;
begin
  Pair.Left := TValue.Create(1); Pair.Right := TValue.Create(2);
  A[0] := TValue.Create(3); A[1] := TValue.Create(4);
  SetLength(D, 2); D[0][0] := TValue.Create(5); D[0][1] := TValue.Create(6);
  D[1][0] := TValue.Create(0);
  if Fail then raise Exception.Create('stop');
  Exit
end;
begin
  Global := TValue.Create(7);
  Run(False); Write('/');
  try Run(True) except on Exception do Write('/') end;
  New(Heap); Heap^[0] := TValue.Create(3); Heap^[1] := TValue.Create(4);
  Dispose(Heap); Write('/')
end.
""", "1234560/1234560/34/7unit89", files={"Values.pas": unit}, flags=flags)


def test_shared_literals(compiler, work):
    # Copies of a literal share static storage until one of them is written.
    check(compiler, work, """
program Literals;
{$H+}
const Table: array[0..2] of string = ('one', '', 'three');
var A, B: string; W: WideString; P: PAnsiChar; I: Integer; T: string;
function Change: string;
begin
  T := T + 'x';
  Change := '<' + T + '>'
end;
begin
  for I := 1 to 2 do begin
    A := 'shared';
    B := A;
    B[1] := 'S';
    UniqueString(A);
    P := PAnsiChar(A);
    P[1] := 'H';
    WriteLn(A, ' ', B, ' ', Length(Table[1]));
  end;
  A := 'x';
  A[1] := 'y';
  B := 'x';
  W := 'w' + B;
  W[1] := 'v';
  WriteLn(A, B, W, 'w');
  T := 'a';
  WriteLn(T + Change);
  T := 'q';
  T := T + Change + T;
  WriteLn(T);
  T := T + T + 'e';
  WriteLn(T, ' ', T = '', ' ', '' <> T);
  T := '';
  for I := -2 to 3 do T := T + IntToStr(I) + #0;
  WriteLn(Length(T), ' ', T = '');
end.
""".replace("{$H+}", "{$H+}\nuses SysUtils;"), "sHared Shared 0\nsHared Shared 0\nyxvxw\n"
          "a<ax>\nq<qx>qx\nq<qx>qxq<qx>qxe FALSE TRUE\n14 FALSE\n")


def test_exceptional_construction(compiler, work):
    check(compiler, work, """
program Construction;
uses SysUtils;
type
  TBase = class
    procedure Show; virtual; abstract;
  end;
  TPart = class(TBase)
    Name: string;
    constructor Create(const S: string);
    procedure AfterConstruction; override;
    destructor Destroy; override;
  end;
constructor TPart.Create(const S: string);
begin
  Name := S;
  if S = 'early' then raise Exception.Create('ctor')
end;
procedure TPart.AfterConstruction;
begin
  if Name = 'late' then raise Exception.Create('after')
end;
destructor TPart.Destroy;
begin
  WriteLn('destroy ', Name);
  inherited
end;
var S: string; B: TBase;
begin
  for S in ['early', 'late', 'fine'] do
    try TPart.Create(S).Free except on E: Exception do WriteLn(E.Message) end;
  B := TBase.Create;
  try B.Show except on E: Exception do WriteLn(E.ClassName) end;
end.
""", "destroy early\nctor\ndestroy late\nafter\ndestroy fine\nEAbstractError\n")


def test_inline_array_finalization(compiler, work):
    source = """
program Clear;
{$mode delphi}
type
  TItem = class(TInterfacedObject)
    Id: Integer;
    constructor Create(I: Integer);
    destructor Destroy; override;
  end;
  TPair = array[0..1] of IInterface;
constructor TItem.Create(I: Integer);
begin inherited Create; Id := I end;
destructor TItem.Destroy;
begin Write(Id); inherited Destroy end;
procedure Run;
begin
  var Pair: TPair;
  Pair[0] := TItem.Create(1);
  Pair[1] := TItem.Create(2)
end;
begin Run; WriteLn end.
"""
    ordinary = source.replace("begin\n  var Pair: TPair;", "var Pair: TPair;\nbegin")
    assert ordinary != source
    for text in (source, ordinary):
        check(compiler, work, text, "12\n")
