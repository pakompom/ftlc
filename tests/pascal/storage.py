import re
import subprocess

from pascal.support import check, reject


def test_local_array_initialization(compiler, work):
    check(compiler, work, """
program LocalArrays;
{$mode objfpc}{$H+}
type
  TCell = record A, B: LongInt end;
  TCells = array[0..255] of TCell;
  TFlags = bitpacked array[0..7] of Boolean;
  TEntry = record Flags: TFlags end;
var Global: TCells;
procedure Fill(var Buffer: TCells; N: Integer);
var I: Integer;
begin
  for I := 0 to N-1 do begin Buffer[I].A := I; Buffer[I].B := I+2 end
end;
procedure Probe(N: Integer);
var
  A: TCells;
  Strings: array[0..3] of AnsiString;
  Entries: array[1..3] of TEntry;
  Initial: array[1..2] of Integer = (7,9);
  I: Integer;
begin
  Fill(A,N);
  Strings[0] := Strings[3] + 'ok';
  for I := 0 to 7 do Entries[2].Flags[I] := Odd(I);
  WriteLn(A[N-1].A,' ',A[N-1].B,' ',Strings[0],' ',Global[1].A,' ',
          Initial[1],' ',PByte(@Entries[2])^)
end;
begin
  Probe(32); Probe(66)
end.
""", "31 33 ok 0 7 170\n65 67 ok 0 7 170\n")
    # Check that the scratch array has no initializer without reading unused elements.
    cpp = subprocess.check_output([compiler, "--emit-cpp", "main.pas"], cwd=work, text=True)
    assert re.search(r"PsArray<\w+,256> l\d+;", cpp)


def test_bitpacked_arrays(compiler, work):
    source = """
program PackedArrays;
{$mode objfpc}{$R+}{$COPERATORS ON}
uses SysUtils;
type
  TRow = bitpacked array[2..11] of 0..7;
  TFlags = bitpacked array[-5..6] of Boolean;
  TOffsets = bitpacked array[1..4] of -1024..1023;
  TOption = (A, B, C);
  TOptions = bitpacked array[1..5] of TOption;
  TNumbers = bitpacked array[1..3] of 0..$100000000;
  TEntry = record Tag: Byte; Steps: TOffsets; Tail: Byte end;
const
  Values: TRow = (1, 3, 7, 5, 4, 0, 1, 7, 0, 4);
  Options: TOptions = (A, C, B, C, A);
var
  Grid: array[1..3] of TRow;
  Flags: TFlags; Numbers: TNumbers; Entry: TEntry; Index, I: LongInt;
function Next: Integer;
begin Inc(Index); Result := Index end;
begin
  Grid[2] := Values;
  Index := 2;
  Grid[2, Next] := 4;
  Grid[2, 2] += 2;
  for I in Grid[2] do Write(I);
  WriteLn(' ', Index, ' ', SizeOf(Grid), ' ', BitSizeOf(Grid[2, 4]));
  for I := Low(Flags) to High(Flags) do Flags[I] := Odd(I);
  WriteLn(PByte(@Flags)[0], ' ', PByte(@Flags)[1], ' ', Ord(Options[4]));
  Entry.Tail := 89;
  Entry.Steps[1] := -33; Entry.Steps[2] := -1024;
  Entry.Steps[3] := 1023; Entry.Steps[4] := 99;
  for I := 1 to 4 do Write(Entry.Steps[I], ' ');
  WriteLn(Entry.Tail, ' ', PtrUInt(@Entry.Tail) - PtrUInt(@Entry));
  Numbers[1] := $100000000; Numbers[2] := $100000000; Numbers[3] := 12;
  WriteLn(Numbers[1], ' ', Numbers[2], ' ', Numbers[3]);
  I := -6;
  try Flags[I] := true except on ERangeError do WriteLn('index') end;
  I := 8;
  try Grid[1, 4] := I except on ERangeError do WriteLn('value') end
end.
"""
    for flags in [(), ("--separate",)]:
        check(compiler, work, source, "3475401704 3 12 3\n85 5 2\n-33 -1024 1023 99 89 10\n"
                                      "4294967296 4294967296 12\nindex\nvalue\n", flags=flags)
    bits = "var X: bitpacked array[0..9] of Boolean; "
    reject(compiler, work, bits + "begin Write(PtrUInt(@X[0])) end.", "expected addressable expression")
    reject(compiler, work, bits + "procedure F(var V: Boolean); begin end; begin F(X[0]) end.",
           "expected a writable variable")
    reject(compiler, work, bits + "procedure F(const V: array of Boolean); begin end; begin F(X) end.",
           "expected an open array")


def test_views(compiler, work):
    check(compiler, work, """
program Storage;
type
  TBits = set of 0..15;
  TCell = record Index: Integer end;
  TEntry = record Index: Integer end;
  TBlock = array[3..4] of TCell;
  PBlock = ^TBlock;
function Fetch: TEntry;
begin Result.Index := 34 end;
function Mask: TBits;
begin Result := [3,7] end;
var Bits: TBits; Block: TBlock; P: PBlock;
begin
  Bits := TBits(Word(6));
  Word(Bits) := Word(Bits) or Word(Mask);
  P := @Block;
  P[4] := TCell(Fetch);
  Writeln(Word(Bits), ' ', Block[4].Index)
end.
""", "142 34\n")


def test_bad_storage_cast(compiler, work):
    reject(compiler, work, """
program Bad;
type TLarge = record x, y: Integer end;
var n: Integer; x: TLarge;
begin x := TLarge(n) end.
""", "incompatible types")


def test_address_of_const_parameter(compiler, work):
    check(compiler, work, """
program Borrow;
type TPoint = record X, Y: Integer end;
     PPoint = ^TPoint;
function Sum(P: PPoint): Integer;
begin Result := P^.X + P^.Y end;
function ForwardPoint(const Pt: TPoint): Integer;
var Q: PPoint;
begin Q := @Pt; Result := Sum(Q) + Sum(@Pt) end;
var Pt: TPoint;
begin Pt.X := 5; Pt.Y := 3; Writeln(ForwardPoint(Pt)) end.
""", "16\n")


def test_outer_result_storage(compiler, work):
    check(compiler, work, """
program Cells;
{$mode objfpc}{$H+}
function Join: string;
  function Append(const Value: string): Boolean;
  begin
    Join := Join + Value;
    Exit(Length(Join) > 3)
  end;
begin
  if Append('ab') then Halt(1);
  if not Append('cd') then Halt(2)
end;
begin Writeln(Join) end.
""", "abcd\n")


def test_outer_function_name(compiler, work):
    source = """
{$mode delphi}
var Calls: Integer;
function Collect: string;
  procedure Append(const S: string);
  begin
    Collect := Collect + S
  end;
begin
  Inc(Calls);
  if Calls > 1 then Exit('recalled');
  Append('a');
  Append('b')
end;
begin
  WriteLn(Collect, ' ', Calls)
end.
"""
    check(compiler, work, source, "recalledb 3\n")
    check(compiler, work, source.replace("mode delphi", "mode objfpc}{$H+"), "ab 1\n")
