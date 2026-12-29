from pascal.support import check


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
