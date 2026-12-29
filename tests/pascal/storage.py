from pascal.support import check, reject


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
