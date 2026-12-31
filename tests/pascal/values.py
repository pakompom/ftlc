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


def test_parameter_size(compiler, work):
    check(compiler, work, """
program ParameterSize;
{$mode objfpc}
type TCell = packed record I: LongInt; B: Byte end;
var Cells: array of TCell; Words: array[-2..2] of Word;
procedure Count(const A: array of TCell; var Buffer; const Other);
begin
  WriteLn(SizeOf(A), ' ', BitSizeOf(A), ' ', SizeOf(Buffer), ' ', SizeOf(Other))
end;
procedure Fill(var A: array of Word);
begin
  if SizeOf(A) <> 10 then Halt(1);
  FillChar(A[0], SizeOf(A), $AA)
end;
begin
  Count(Cells, Words, Words);
  SetLength(Cells, 3);
  Count(Cells, Words, Cells);
  Fill(Words);
  WriteLn(Words[-2], ' ', Words[2], ' ', SizeOf(Cells))
end.
""", """0 0 0 0
15 120 0 0
43690 43690 8
""")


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
          "ax<ax>\nq<qx>qx\nq<qx>qxq<qx>qxe FALSE TRUE\n14 FALSE\n")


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


def test_boolean_bytes(compiler, work):
    check(compiler, work, """
program BooleanBytes;
{$mode objfpc}
type
  TFlag = type Boolean;
  TBits = record Active: Boolean; Tag: Byte; Data: Word end;
const Initial: Boolean = Boolean(42);
function Kind(X: Boolean): Char; overload; begin Result := 'b' end;
function Kind(X: Byte): Char; overload; begin Result := 'i' end;
procedure Store(var B: Boolean; I: Int64);
begin B := Boolean(I) end;
var Bits: TBits; Flag: TFlag; I: Int64;
begin
  WriteLn(SizeOf(Bits),' ',Ord(Low(Boolean)),' ',Ord(High(Boolean)),' ',Ord(Initial));
  Bits.Tag := 17; Bits.Data := 1234;
  Store(Bits.Active, -256);
  WriteLn(Bits.Active,' ',Kind(Bits.Active),Kind(Bits.Tag),' ',not Bits.Active,' ',Bits.Active xor True);
  I := -2;
  Store(Bits.Active, I);
  Flag := Bits.Active;
  WriteLn(Ord(Bits.Active),' ',Ord(Flag),' ',Ord(Boolean(I)),' ',Bits.Tag,' ',Bits.Data);
  FillChar(Bits.Active,1,$80);
  WriteLn(Ord(Bits.Active),' ',not Bits.Active,' ',Ord(WordBool(Bits.Active)));
  Store(Bits.Active, 1);
  WriteLn(Bits.Active xor True,' ',Bits.Active xor False)
end.
""", """4 0 1 42
FALSE bi TRUE TRUE
254 254 254 17 1234
128 FALSE -1
FALSE TRUE
""")


def test_boolean_storage_casts(compiler, work):
    check(compiler, work, """
program BooleanCasts;
{$mode objfpc}{$H+}
type TFlag = type Boolean;
const Stored: Boolean = True;
function Flag: Boolean;
begin Result := ParamCount = 0 end;
procedure Dump(A: TFlag; B: Boolean16; C: Boolean32; D: Boolean64);
var Assigned: ByteBool; Bits: Byte; Mask: WordBool;
begin
  Assigned := A;
  Bits := Ord(ByteBool(A));
  WriteLn(Bits,' ',Ord(WordBool(B)),' ',Ord(LongBool(C)),' ',Ord(QWordBool(D)));
  WriteLn(Ord(Assigned),' ',Ord(WordBool(A)),' ',Ord(ByteBool(B)),' ',Ord(LongBool(D)));
  WriteLn(Ord(Boolean(Assigned)),' ',Ord(ByteBool(Stored)),' ',Ord(ByteBool(True)),' ',Ord(ByteBool(Flag)));
  Mask := WordBool(2);
  WriteLn(Ord(Boolean16(Mask)),' ',Ord(Boolean32(Mask)))
end;
begin
  Dump(Flag,Flag,Flag,Flag);
  Dump(not Flag,not Flag,not Flag,not Flag)
end.
""", """1 1 1 1
-1 -1 -1 -1
255 1 -1 1
2 1
0 0 0 0
0 0 0 0
0 1 -1 1
2 1
""", levels=("-O0", "-O3"))


def test_wide_booleans(compiler, work):
    # Wide Booleans accept any nonzero value as true. Converting True sets
    # all bits, while integer casts preserve the bit pattern.
    check(compiler, work, """
program Flags;
{$mode delphi}
type TFlags = record Long: LongBool; Short: ByteBool end;
const Fixed: TFlags = (Long: True; Short: True);
var A, B: LongBool; Short: ByteBool; Word: WordBool; Plain: Boolean; I: Integer;
function Raw(const X: LongBool): Integer; begin Move(X, Result, 4) end;
begin
  I := 5;
  A := True; Write(Raw(A), ' '); A := I = 5; Write(Raw(A), ' '); A := I = 4; Write(Raw(A), ' ');
  A := LongBool(2); Write(Raw(A), ' '); A := LongBool(I); WriteLn(Raw(A), ' ', Raw(Fixed.Long), ' ', Ord(Fixed.Short));
  Short := A; Word := WordBool(LongBool(256)); Plain := A; WriteLn(Ord(Short), ' ', Ord(Word), ' ', Ord(Plain));
  A := LongBool(2); B := LongBool(4);
  WriteLn(A = True, ' ', A = B, ' ', A <> B, ' ', A and B, ' ', A xor B, ' ', A > False);
  WriteLn(Raw(not A), ' ', Raw(not LongBool(False)), ' ', Raw(A and B), ' ', Integer(ByteBool(True)));
  case A of True: WriteLn('yes') else WriteLn('no') end
end.
""", "-1 -1 0 2 5 -1 -1\n-1 -1 1\nTRUE TRUE FALSE TRUE FALSE TRUE\n0 -1 -1 -1\nyes\n")


def test_set_spans(compiler, work):
    # Set operations must account for both operand ranges.
    check(compiler, work, """
program Spans;
{$mode delphi}
type
  TLow = set of 0..7; THigh = set of 8..15; TAll = set of 0..15; TFar = set of 40..47;
  {$packset 1} TPackLow = set of 0..7; TPackHigh = set of 8..15; {$packset default}
var X: TPackLow; Y: TPackHigh; Z: TAll; L: TLow; F: TFar; N: Integer;
begin
  X := [2]; Y := [11]; L := [1]; F := [41]; N := 45;
  Z := X + Y; Write(2 in Z, ' ', 11 in Z, ' ');
  Z := Y + X; Write(2 in Z, ' ', 11 in Z, ' ');
  Z := X + [11]; Write(2 in Z, ' ', 11 in Z, ' ');
  Z := Y >< X; WriteLn(2 in Z, ' ', 11 in Z);
  WriteLn(41 in L + F, ' ', 1 in F + L, ' ', 45 in L + [N], ' ', L + F = F + L, ' ', L * F = [], ' ', F - L = F);
  X := [];
  WriteLn(X = Y, ' ', Y = X, ' ', X >= Y, ' ', Y <= X, ' ', X <= Y, ' ', X = [11], ' ', L <> [1, 41]);
end.
""", "TRUE TRUE TRUE TRUE TRUE TRUE TRUE TRUE\nTRUE TRUE TRUE TRUE TRUE TRUE\nFALSE FALSE FALSE FALSE TRUE FALSE TRUE\n")


def test_method_value_conversion(compiler, work):
    check(compiler, work, """
program Convert;
{$mode delphi}
type
  TSource = function(X: Integer): Integer of object;
  TDest = function(X: Integer): Integer of object;
  TWorker = class
    Base: Integer;
    function Add(X: Integer): Integer;
    function Sub(X: Integer): Integer;
  end;
var A, B: TWorker; Count: Integer; P: TDest;
function TWorker.Add(X: Integer): Integer; begin Result := Base + X end;
function TWorker.Sub(X: Integer): Integer; begin Result := Base - X end;
function Pick: TSource;
begin
  Inc(Count);
  if Count = 1 then Result := A.Add else Result := B.Sub
end;
begin
  A := TWorker.Create; A.Base := 10;
  B := TWorker.Create; B.Base := 20;
  P := Pick(); WriteLn(Count, ' ', P(3));
  P := Pick(); WriteLn(Count, ' ', P(3))
end.
""", "1 13\n2 17\n")


def test_const_text_alias(compiler, work):
    # A const argument must retain its original value across writes through a var alias.
    check(compiler, work, """
program Alias;
{$mode delphi}
type TBytes = array of Byte;
var S, T: AnsiString; D, E: TBytes;
function Zero: Integer; begin Result := 0 end;
procedure Check(const A: AnsiString; var B: AnsiString; N: Integer);
begin B := 'new'; WriteLn(A, ' ', B, ' ', N) end;
procedure Pass(var A, B: AnsiString); begin Check(A, B, 1) end;
procedure Grow(const A: TBytes; var B: TBytes);
begin B := nil; WriteLn(Length(A), ' ', Length(B)) end;
begin
  S := StringOfChar('x', 3); T := S;
  Check(S, S, 0); S := T; Check(S, S, Zero()); S := T; Pass(S, S); WriteLn(T);
  Check(T, S, 2);
  SetLength(D, 4); E := D; Grow(D, D); Grow(E, D)
end.
""", "xxx new 0\nxxx new 0\nxxx new 1\nxxx\nxxx new 2\n4 0\n4 0\n")


def test_wide_boolean_uses(compiler, work):
    check(compiler, work, """program WideBooleans;
{$mode objfpc}{$H+}
var
  Names: array[Boolean] of string = ('no','yes');
  W: WordBool; B: ByteBool; C: Char; I: Integer;
procedure Show(const List: array of const);
begin WriteLn(List[0].VType,' ',List[0].VBoolean,' ',List[1].VBoolean) end;
begin
  W := True;
  WriteLn(Names[W],Names[not W]);
  Boolean(C) := 1 = 1; Boolean(B) := Boolean(C);
  WriteLn(Ord(C),' ',B);
  Show([W,B]);
  I := 5; W := I > 9; WriteLn(Names[W])
end.
""", """yesno
1 TRUE
1 TRUE TRUE
no
""")


def test_open_array_storage(compiler, work):
    source = """
program OpenArrayStorage;
{$mode objfpc}{$H+}
uses Classes;
function Same(const A; P: Pointer): Boolean;
begin Result := @A = P end;
procedure SetFirst(var A);
begin PByte(@A)^ := 99 end;
procedure ReadData(const Data: array of Byte);
var M: TMemoryStream; B: array[0..3] of Byte;
begin
  WriteLn(@Data = @Data[0], ' ', Same(Data,@Data[0]));
  M := TMemoryStream.Create;
  M.WriteBuffer(Data,Length(Data));
  M.Position := 0;
  M.ReadBuffer(B,4);
  WriteLn(B[0], ' ', B[3]);
  M.Free
end;
procedure Change(var A: array of Byte);
var B: array[0..3] of Byte; First: Byte absolute A;
begin
  Move(A,B,4);
  FillChar(A,2,7);
  WriteLn(B[0], ' ', First, ' ', A[1]);
  SetFirst(A)
end;
var Data: array[1..4] of Byte = (1,2,3,4);
begin
  ReadData(Data);
  Change(Data);
  WriteLn(Data[1])
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "TRUE TRUE\n1 4\n1 7 7\n99\n", flags=flags)
