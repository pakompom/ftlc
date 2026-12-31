"""Pascal arithmetic and source-level evaluation order."""

import subprocess

from pascal.support import check, reject


def test_number_conversions(compiler, work):
    check(compiler, work, """
program rounding;
begin
  Writeln(Round(1.5), ' ', Round(2.5), ' ', Round(-2.5), ' ', Round(-3.5));
  Writeln(Trunc(-1.9), ' ', Trunc(1.9), ' ', Sqr(7), ' ', Trunc(Sqrt(81)))
end.
""", "2 2 -2 -4\n-1 1 49 9\n")


def test_pc24_scoped(compiler, work):
    check(compiler, work, """
program scoped;
var a, b: Double; i: Integer;
begin
  a := 16777216;
  i := 16777217;
  {$push}{$legacypc24 on}
  Writeln(Trunc(a + 1 - a), ' ', Trunc(i - a));
  {$pop}
  Writeln(Trunc(a + 1 - a));
  a := 1.000000059604644775390625;
  b := 5.5511151231257827021181583404541015625e-17;
  {$legacypc24 on}{$pc24compact on}
  if a + b <= a then Halt(1);
  Writeln(Round(500 * Exp(-0.254892289638519287109375)))
end.
""", "0 1\n1\n388\n")


def test_pc24_single_storage(compiler, work):
    check(compiler, work, """
program Narrow;
{$legacypc24 on}
type TReal = type Single;
var X: Single; Y: TReal;
procedure Bits(V: Single);
begin Write(LongWord(V), ' ') end;
begin
  X := 1.0000000596046447755; Bits(X);
  Bits(Single(1.0000001788139343261));
  Y := -1.0000000596046447755; Bits(Y);
  Bits(Single(Double(1.0000000596046447755)));
  Bits(Single(1.000000059604644775390625));
  Bits(7.006492321624085356e-46);
  {$legacypc24 off}
  Writeln(LongWord(Single(1.0000000596046447755)))
end.
""", "1065353217 1065353217 3212836865 1065353216 1065353216 1 1065353216\n")


def test_pc24_inverse_trig(compiler, work):
    check(compiler, work, """
program Angles;
uses Math;
var x, a, b: Double; y: Single;
begin
  x := 0.6; y := x;
  {$legacypc24 on}
  a := ArcCos(x);
  b := ArcSin(x);
  if SizeOf(ArcCos(y)) <> 4 then Halt(1);
  if SizeOf(ArcSin(y)) <> 4 then Halt(2);
  {$legacypc24 off}
  if Abs(a-0.9272952251541695) > 1e-12 then Halt(3);
  if Abs(b-0.643501101640727) > 1e-12 then Halt(4)
end.
""")


def test_pc24_math(compiler, work):
    source = """
program Powers;
uses Math;
var X: Double;
begin
  X := 16777217;
  Write(Trunc(Power(X,1)), ' ');
  {$legacypc24 on}
  WriteLn(Trunc(IntPower(X,1)))
end.
"""
    check(compiler, work, source, "16777217 16777216\n")
    check(compiler, work, source, "16777216 16777216\n", flags=("-dFPC_USE_PC24_MATH",))
    check(compiler, work, source, "16777217 16777217\n", flags=("-UFPC_USE_PC24_MATH",))


def test_roundto_precision(compiler, work):
    source = """
program RoundDigits;
uses Math;
var X: Double; S: Single;
begin
  X := 12345.678875;
  S := X;
  Write(RoundTo(X,-4):0:4, ' ', RoundTo(X,-28) = X, ' ', RoundTo(S,-28) = S, ' ');
  {$legacypc24 on}
  WriteLn(RoundTo(X,-4):0:4)
end.
"""
    check(compiler, work, source, "12345.6789 TRUE TRUE 12345.6787\n")
    check(compiler, work, source, "12345.6787 TRUE TRUE 12345.6787\n", flags=("-dFPC_USE_PC24_MATH",))
    check(compiler, work, source, "12345.6789 TRUE TRUE 12345.6789\n", flags=("-UFPC_USE_PC24_MATH",))


def test_pc24_single_operands(compiler, work):
    check(compiler, work, """
program single_precision;
{$legacypc24 on}
var a, b: Single; d: Double; i: Integer;
begin
  a := 16777216;
  b := 1;
  d := 16777217;
  i := 16777217;
  Writeln(Trunc((a + b) - a), ' ', Trunc(d - a), ' ', Trunc(i - a));
  if 16777217 - a <> 1 then Halt(3);
  if a - 16777217.0 <> -1 then Halt(4);
  if (a + 1) - a <> 0 then Halt(5);
  if 1.000000059604644775390625 - b <> 0.000000059604644775390625 then Halt(6);
  if Sqrt(b + 1) <> 1.41421353816986083984375 then Halt(7);
  if Sqr(Sqrt(b + 1)) <> 1.99999988079071044921875 then Halt(8);
  a := 1.00000011920928955078125;
  b := 0.99999988079071044921875;
  if (a * b) - 1 <> 0 then Halt(1);
  a := 1;
  b := 3;
  if a / b <> 0.3333333432674407958984375 then Halt(2)
end.
""", "0 1 1\n")


def test_pc24_function_operands(compiler, work):
    # A rounded product fits in Single, but functions of it return Double.
    check(compiler, work, """
program Operands;
{$legacypc24 on}
var a, b: Single; d, x, y: Double;
begin
  a := 1.1; b := 2.3;
  x := a * b; y := a / b; d := 0;
  if x <> a * b then Halt(1);
  if Sin(a * b) <> Sin(x) then Halt(2);
  if Cos(a * b + 1) <> Cos(Double(a * b + 1)) then Halt(3);
  if ArcTan(-(a * b)) <> ArcTan(-x) then Halt(4);
  if Ln(a / b) <> Ln(y) then Halt(5);
  {$pc24compact on}
  if Sin(a * b) <> Sin(x) then Halt(6);
  d := Cos(Sqr(a)); x := Sqr(a);
  if d <> Cos(x) then Halt(7);
  if Single(Sin(x)) = Sin(x) then Halt(8)
end.
""")


def test_pc24_constant_sqrt(compiler, work):
    check(compiler, work, """
program ConstantRoots;
{$legacypc24 on}
const Root = Sqrt(2);
var x, y: Double;
begin
  x := Root;
  if x <> Double(1.4142135623730951) then Halt(1);
  if Sqrt(2.0) >= 1.4142135623730951 then Halt(2);
  x := 2;
  if Sqrt(x) <> 1.41421353816986083984375 then Halt(3);
  {$pc24compact on}
  y := Sqrt(1e-400);
  if y <> Double(1e-200) then Halt(4);
  y := Sqrt(1e400);
  if y <> Double(1e200) then Halt(5);
  if Sqrt(0.25) <> 0.5 then Halt(6)
end.
""")


def test_pc24_extreme_literals(compiler, work):
    check(compiler, work, """
program Tiny;
{$legacypc24 on}
var x: Double;
begin
  x := 0;
  if (x >= 1e-330) or (-1e-330 >= x) or (x = 1e-330) then Halt(1);
  x := Double(1e-323);
  if x / Double(1e-323) <> 1 then Halt(2)
end.
""")
    for expr in ("x * 1e-320", "1e400 / x", "x < 1e400"):
        reject(compiler, work, "program bad; {$legacypc24 on} var x: Double; begin writeln(" +
               expr + ") end.", "exponent range")


def test_pc24_compact(compiler, work):
    check(compiler, work, """
program Compact;
{$legacypc24 on}
var middle, delta, x, y, z: Double; small: Single; i: Integer;
begin
  middle := 1.000000059604644775390625;
  delta := 5.5511151231257827021181583404541015625e-17;
  x := middle + delta;
  {$push}{$pc24compact on}
  y := middle + delta;
  if middle - delta <> 1 then Halt(1);
  if middle / 0.99999999999999999994 <> y then Halt(2);
  if middle * 1.0000000000000000001 <> y then Halt(3);
  if 1.0000000596046447755 / (middle - delta) <> y then Halt(4);
  if Sqr(Sqrt(middle)) <> 1 then Halt(5);
  small := 1.401298464324817e-45;
  if (small = 0) or (small / 2 <> 0) or ((small * 3) / 2 <> 2 * small) then Halt(6);
  i := 16777217;
  if (i - 16777216.0 <> 1) or (i <= Single(16777216)) then Halt(7);
  {$pop}
  z := middle + delta;
  if (x <> 1.00000011920928955078125) or (x <> y) or (x <> z) then Halt(8)
end.
""")
    # Only the addition inside the directive's scope should call the shared helper.
    cpp = subprocess.check_output([compiler, "--emit-cpp", "main.pas"], cwd=work, text=True)
    body = cpp.split('"<Pascal declarations>"', 1)[1]
    calls = [line for line in body.splitlines() if " = " in line and
             ("ps_pc_add(" in line or "ps_pc_shared_add(" in line)]
    assert ["ps_pc_shared_add(" in line for line in calls] == [False, True, False], calls


def test_integer_width(compiler, work):
    check(compiler, work, """
program widths;
{$Q-}{$R-}
var a: Integer; n: Cardinal; v: Int64; b: Boolean; p: Pointer;
begin
  a := 65536;
  {$delphiinteger32 on}
  v := a * a;
  Writeln(v, ' ', Int64(a) * a);
  n := $FFFFFFFF;
  v := n + 1;
  Writeln(v, ' ', n shr 33);
  {$delphiinteger32 off}
  v := a * a;
  Writeln(v);
  b := True;
  Writeln(Ord(Boolean64(b)) shl 40, ' ', not Ord(Boolean32(b)));
  p := nil;
  Writeln(FreeMem(p) + 2147483647 + 1)
end.
""", "0 4294967296\n0 2147483647\n4294967296\n1099511627776 4294967294\n2147483648\n")


def test_truncated_arithmetic(compiler, work):
    check(compiler, work, """
program LowBits;
{$mode objfpc}{$Q-}{$R-}
uses SysUtils;
type TValues = array of LongInt;
function Dot(const A, B: TValues): LongInt;
var I, S: LongInt;
begin
  S := 0;
  for I := 0 to High(A) do S := S + A[I]*B[I];
  Result := S
end;
var I, X, S: LongInt; Y: Int64; A, B: TValues;
begin
  X := 65537;
  SetLength(A, 35);
  SetLength(B, 35);
  for I := 0 to 32 do begin A[I] := X; B[I] := X end;
  A[33] := -1; B[33] := 2;
  A[34] := Low(LongInt); B[34] := 1;
  WriteLn(Dot(A, B), ' ', X*X);
  S := (X*X shr 32) + X*X div 65536;
  WriteLn(S, ' ', Byte((X*X-3) xor 5));
  S := Low(LongInt);
  WriteLn(S div 2 * 4, ' ', S mod 3, ' ', S div (-1), ' ', LongWord(S) div 2);
  {$R+}
  try S := X*X except on ERangeError do WriteLn('range') end;
  {$R-}{$Q+}
  Y := High(Int64);
  try S := Y+X except on EIntOverflow do WriteLn('overflow') end
end.
""", "-2143158241 4295098369\n65539 251\n-4294967296 -2 2147483648 1073741824\nrange\noverflow\n")


def test_wide_reduction(compiler, work):
    check(compiler, work, """
program WideReduction;
{$mode objfpc}{$Q-}{$R-}
type TValues = array of LongInt;
function Sum(const A: TValues): Int64; inline;
var I: LongInt; S: Int64;
begin
  S := 7;
  for I := 0 to High(A) do S := S + A[I]*A[I];
  Result := S
end;
var A: TValues; I: LongInt; S: Int64;
begin
  WriteLn(LongInt(Sum(A)));
  SetLength(A, 35);
  for I := 0 to High(A) do A[I] := -65537;
  WriteLn(LongInt(Sum(A)));
  A[0] := 65537;
  S := Sum(A);
  WriteLn(LongInt(S), ' ', S shr 32)
end.
""", "7\n4587562\n4587562 35\n")


def test_integer_constant_width(compiler, work):
    check(compiler, work, """
program constants;
const
  Big = 1 shl 32;
  SignedHigh = 1 shl 63;
  UnsignedHigh = QWord(1) shl 63;
  Stored: Integer = 1;
begin
  Writeln(Big, ' ', SignedHigh, ' ', UnsignedHigh);
  Writeln(1 shl 64, ' ', 1 shl (-1), ' ', (-1) shr 1, ' ', Stored shl 33);
  Writeln(SizeOf(1 + 2), ' ', SizeOf(Integer(1)), ' ', SizeOf(Big), ' ', SizeOf(Stored));
  Writeln($FFFFFFFFFFFFFFFF, ' ', 18446744073709551615, ' ', High(Cardinal) + 1);
  {$delphiinteger32 on}
  Writeln(1 shl 33, ' ', Integer(1) shl 31, ' ', Cardinal(1) - Integer(2))
end.
""", "4294967296 -9223372036854775808 9223372036854775808\n0 0 9223372036854775807 2\n"
     "1 4 8 4\n-1 18446744073709551615 4294967296\n2 2147483648 -1\n", flags=("--separate",))


def test_integer_constant_overflow(compiler, work):
    for expr in ("High(Integer) + 1", "High(Cardinal) + High(Integer)", "Cardinal(1) - 2",
                 "High(QWord) * High(QWord)", "Low(Int64) - 1"):
        reject(compiler, work, "program bad; {$delphiinteger32 on} const N = " + expr + "; begin end.",
               "integer overflow in constant expression")


def test_random_sequence(compiler, work):
    check(compiler, work, """
program sequence;
var n: Integer;
procedure PrintSeed(var value: Cardinal);
begin Writeln(value) end;
begin
  RandSeed := 0;
  n := Random(10);
  Writeln(n, ' ', RandSeed);
  n := Random(1000);
  Writeln(n, ' ', RandSeed);
  RandSeed := 0;
  if Random <> 2.3283064365386962890625e-10 then Halt(1);
  RandSeed := $FFFFFFFF;
  PrintSeed(RandSeed);
  n := Random(10);
  Writeln(n, ' ', RandSeed)
end.
""", "0 1\n31 134775814\n4294967295\n9 4160191484\n")


def test_unary_width(compiler, work):
    check(compiler, work, """
program signs;
{$delphiinteger32 on}{$q-}
var a: Byte; b: Cardinal; c: Integer;
begin
  a := 255;
  b := $FFFFFFFF;
  c := Low(Integer);
  Writeln(Int64(-a), ' ', Int64(-b), ' ', Int64(-c));
  Writeln(not Byte(1), ' ', not a, ' ', SizeOf(+a));
  Writeln(Int64((a div 1) * 100000000))
end.
""", "4294967041 -4294967295 -2147483648\n-2 0 4\n4025163520\n")


def test_delphi_order(compiler, work):
    check(compiler, work, """
program calls;
{$delphiorder on}{$delphiinteger32 on}
var trace, shared: Integer;
function Step(i: Integer): Integer;
begin
  trace := trace * 10 + i;
  Result := trace
end;
function Change: Integer;
begin
  shared := 11;
  Result := 3
end;
procedure Report(a, b: Integer);
begin
  Writeln(a, ' ', b)
end;
begin
  trace := 0;
  Report(Step(1), Step(2));
  shared := 5;
  Writeln(shared - Change)
end.
""", "21 2\n8\n")


def test_saved_inline_arguments(compiler, work):
    # A conditional inline has a saved result when used as an argument.
    # In Four, prepare the selector before ReadNext(5) but leave Stamp
    # in the ordinary register queue. Never evaluate a guarded selector.
    check(compiler, work, """
program Preparation;
{$mode delphi}{$delphiorder on}{$inline on}
uses Math;
var Steps, Count, Value: Integer;
function ReadNext(Id: Integer): Integer;
begin
  Steps := 10 * Steps + Id;
  Inc(Count);
  Result := Count
end;
function Smaller(X,Y: Integer): Integer; inline;
begin
  if X < Y then Result := X else Result := Y
end;
function Stamp(V: Integer): Integer;
begin Steps := 10 * Steps + 9; Result := V end;
procedure Show(X,Y: Integer); cdecl;
begin WriteLn(Steps, ' ', X, ' ', Y) end;
procedure Four(A,B,C,D: Integer);
begin WriteLn(Steps, ' ', A, B, C, D) end;
procedure Reset;
begin Steps := 0; Count := 0 end;
begin
  Reset;
  Value := Min(ReadNext(1), ReadNext(2));
  WriteLn(Steps, ' ', Value);
  Reset;
  Show(ReadNext(1), Smaller(ReadNext(2), ReadNext(3)));
  Reset;
  Show(ReadNext(1), Math.Max(ReadNext(2),ReadNext(3)));
  Reset;
  Show(ReadNext(1), -Byte(Min(ReadNext(2),ReadNext(3))));
  Reset;
  Four(ReadNext(1), Stamp(Min(ReadNext(2),ReadNext(3))), ReadNext(4), ReadNext(5));
  Reset;
  Four(ReadNext(1), Abs(Smaller(ReadNext(2),ReadNext(3)) shl 1), ReadNext(4), ReadNext(5));
  Reset;
  Show(ReadNext(1), Ord((Count = -1) and (Min(ReadNext(2),ReadNext(3)) > 0)))
end.
""", "21 1\n123 1 2\n123 1 3\n123 1 -2\n123549 1254\n12354 1454\n1 1 0\n")


def test_pc24_literals(compiler, work):
    check(compiler, work, """
program coefficients;
{$legacypc24 on}
var x: Double; i: Integer;
begin
  x := 1;
  if x >= 1.0000000000000000001 then Halt(1);
  if x <= 0.99999999999999999 then Halt(2);
  if x = 1.0000000000000000001 then Halt(3);
  i := 1;
  x := 1 / 50;
  if x <> Double(0.02) then Halt(4);
  if i / 50 = x then Halt(5);
  if i / 50 <> Single(0.02) then Halt(6)
end.
""")


def test_checked_arithmetic(compiler, work):
    check(compiler, work, """
program checked;
{$delphiinteger32 on}{$q+}
uses SysUtils;
var x, y, r: Integer;
begin
  x := 65536;
  y := 0;
  try
    r := x * x;
    Halt(1)
  except
    on EIntOverflow do Writeln('overflow')
  end;
  try
    r := x div y;
    Halt(2)
  except
    on EDivByZero do Writeln('zero')
  end;
  x := -17;
  Writeln(x div 3, ' ', x mod 3)
end.
""", "overflow\nzero\n-5 -2\n")


def test_division_guards(compiler, work):
    check(compiler, work, """
program DivPaths;
{$mode delphi}
{$delphiinteger32 on}{$q+}
uses SysUtils;
function Step(x, scale: Integer): Integer;
begin
  Result := (x mod (scale div 5)) + (x div (scale div 5))
end;
var x: Integer;
    u: QWord;
begin
  x := -17;
  u := High(QWord);
  Writeln(Step(x, 15), ' ', x div -3, ' ', x mod -3);
  Writeln(u div 3, ' ', u mod 7);
  try
    x := Step(12, 4);
    Halt(1)
  except
    on EDivByZero do Writeln('zero')
  end;
  x := Low(Integer);
  try
    x := x div -1;
    Halt(2)
  except
    on EIntOverflow do Writeln('overflow')
  end
end.
""", "-7 5 -2\n6148914691236517205 1\nzero\noverflow\n")


def test_boolean_modes(compiler, work):
    check(compiler, work, """
program guards;
var calls: Integer; flag: Boolean;
function Tick: Boolean;
begin
  Inc(calls);
  Result := True
end;
begin
  flag := False;
  {$B-}
  if flag and Tick then Halt(1);
  Writeln(calls);
  {$B+}
  if flag and Tick then Halt(2);
  Writeln(calls)
end.
""", "0\n1\n")


def test_sar_function_argument(compiler, work):
    check(compiler, work, """
program Shift;
{$mode delphi}
type TAmount = function: LongInt;
var GetAmount: TAmount;
function Amount: LongInt; begin Result := 2 end;
begin
  GetAmount := Amount;
  WriteLn(SarLongInt(-16, GetAmount))
end.
""", "-4\n")


def test_coordinate_equality(compiler, work):
    check(compiler, work, """
program Coordinates;
uses Types;
var p: TPoint; r: TRect;
begin
  p := Point(42, 10);
  if p <> Types.Point(42, 10) then Halt(1);
  if p = Point(42, 9) then Halt(2);
  r := Rect(1, 2, 3, 4);
  if r <> Rect(1, 2, 3, 4) then Halt(3);
  if r = Rect(1, 2, 3, 5) then Halt(4)
end.
""")


def test_point_comparison(compiler, work):
    check(compiler, work, """
program PointComparison;
{$mode objfpc}{$H+}
uses Types;
operator = (const A, B: TPointF): Boolean;
begin Result := (A.X = B.X) and (A.Y = B.Y) end;
var A, B: TPointF;
begin
  A := PointF(500, 0);
  B := PointF(500.04, 0.00005);
  WriteLn(A = B, ' ', A <> B);
  B.X := 500.1;
  WriteLn(A = B, ' ', A <> B)
end.
""", "TRUE FALSE\nFALSE TRUE\n")


def test_coordinate_math(compiler, work):
    check(compiler, work, """
program CoordinateMath;
{$mode objfpc}{$H+}
uses Types;
var A, B, C: TPointF; R, S: TRect; P: TPoint; F: TRectF; D: TSize;
begin
  A := PointF(2, 3); B := PointF(4, 5);
  C := 2 * (A * B) * 0.5;
  WriteLn(Round(C.X), ' ', Round(C.Y), ' ', Round(A ** B));
  P := TPoint.Create(4, 6) - Point(2, 3);
  R := TRect.Create(P + Point(10, 10), P, True);
  R.Offset(1, 2);
  R.Inflate(2, 1);
  WriteLn(R.Left, ' ', R.Top, ' ', R.Right, ' ', R.Bottom);
  S := TRect.Intersect(R, TRect.Create(0, 0, 10, 10));
  S.Union(Rect(2, 7, 11, 12));
  WriteLn(S.Left, ' ', S.Top, ' ', S.Right, ' ', S.Bottom);
  if not R.IntersectsWith(S) or R.IntersectsWith(Rect(15, 5, 16, 8)) then Halt(1);
  F := S;
  F.Offset(1.5, 2);
  if (F.Left <> 2.5) or (F.Bottom <> 14) then Halt(2);
  F.Width := 6;
  D := Size(Round(F.Width), Round(F.Height));
  WriteLn(D.cx, ' ', D.cy)
end.
""", "8 15 23\n1 4 15 16\n1 4 11 12\n6 8\n")


def test_range_checks(compiler, work):
    check(compiler, work, """
program checked;
{$R+}
uses SysUtils;
var arr: array[-2..1] of Byte; i: Integer;
begin
  i := 256;
  try
    arr[-2] := i;
    Halt(1)
  except
    on ERangeError do Writeln('value')
  end;
  i := -2;
  arr[i] := 19;
  Writeln(arr[i]);
  i := 2;
  try
    arr[i] := 1;
    Halt(2)
  except
    on ERangeError do Writeln('index')
  end
end.
""", "value\n19\nindex\n")


def test_wide_subranges(compiler, work):
    check(compiler, work, """
program WideBounds;
{$mode objfpc}{$R+}
uses SysUtils;
type TEnd = High(QWord)-2..High(QWord);
     TPositive = 1..High(QWord);
var Last: TEnd; N: TPositive; Input: QWord;
begin
  Input := High(QWord)-1;
  Last := Input;
  N := High(QWord);
  WriteLn(SizeOf(Last), ' ', Low(TEnd), ' ', Last, ' ', N);
  Input := 0;
  try Last := Input except on ERangeError do WriteLn('end') end;
  try N := Input except on ERangeError do WriteLn('positive') end
end.
""", """8 18446744073709551613 18446744073709551614 18446744073709551615
end
positive
""")
    reject(compiler, work, "type TBad = -1..High(QWord); begin end.", "invalid ordinal range")
    reject(compiler, work, "{$R+} type TNeg = -8..-1; var N: TNeg; begin N := 0 end.",
           "constant outside range")


def test_range_switch_after_assignment(compiler, work):
    check(compiler, work, """
program AssignmentModes;
{$mode objfpc}
uses SysUtils;
var N: Integer; B: Byte;
begin
  N := 258;
  {$R-} B := N {$R+};
  WriteLn(B);
  try
    B := N {$R-}
  except
    on ERangeError do WriteLn('checked')
  end
end.
""", "2\nchecked\n")


def test_ordered_accesses(compiler, work):
    check(compiler, work, """
program Addresses;
{$delphiorder on}
type TBuffer = array[0..1] of Integer; PBuffer = ^TBuffer;
var first, second: TBuffer; active: PBuffer;
function SelectIndex: Integer;
begin
  active := @second;
  Result := 0
end;
function Fetch(a,b,c: Integer): PBuffer;
begin
  Result := active
end;
begin
  active := @first;
  active^[SelectIndex] := 7;
  active := @first;
  Fetch(1,2,3)^[0] := SelectIndex + 42;
  Writeln(first[0], ' ', second[0])
end.
""", "42 7\n")


def test_open_array_bound_order(compiler, work):
    check(compiler, work, """
program Bounds;
{$delphiorder on}
uses Math;
var items: array of Integer;
procedure Reset;
begin
  SetLength(items, 2);
  items[0] := 7
end;
function Grow: Integer;
begin
  SetLength(items, 3);
  items[0] := 42;
  Result := 0
end;
procedure Buffer(const x: array of Integer; n: Integer);
begin Writeln(Length(x), ' ', x[0]) end;
procedure Original(const x: array of Integer; n: Integer); pascal;
begin Writeln(Length(x), ' ', x[0]) end;
procedure Pair(x,y: Integer);
begin Writeln(x, ' ', y) end;
begin
  Reset; Buffer(items, Grow);
  Reset; Original(items, Grow);
  Reset; Pair(Length(items), Min(3, Grow));
  Reset; Pair(Integer(Length(items)), Min(3, Grow))
end.
""", "2 42\n2 7\n2 0\n3 0\n")


def test_source_index_stride(compiler, work):
    check(compiler, work, """
program Stride;
{$mode delphi}
{$delphiorder on}
type
  {$packset 4} TBits = set of 17..31;
  {$packset 1} TCompact = set of 17..31;
  {$packset default} TFixed = set of 32..35;
  TCell = record Tag: Word; Flags: TBits end;
  TCells = array[0..1] of TCell;
  PCells = ^TCells;
  TRefs = array[0..1] of packed record Tag: Byte; Link: Pointer end;
  PRefs = ^TRefs;
var
  cells: TCells; refs: TRefs; bits: TBits; compact: TCompact;
function GetCells: PCells;
begin Write('C'); Result := @cells end;
function GetRefs: PRefs;
begin Write('R'); Result := @refs end;
function Choose: Integer;
begin Write('I'); Result := 0 end;
begin
  GetCells()^[Choose].Tag := 3;
  GetRefs()^[Choose].Tag := 4;
  Writeln(cells[0].Tag, refs[0].Tag);
  bits := [17,31]; compact := bits;
  if compact <> [17,31] then Halt(1);
  Writeln(SizeOf(bits), ' ', SizeOf(compact), ' ', SizeOf(TFixed))
end.
""", "CIIR34\n4 2 32\n")


def test_receiver_and_nested_calls(compiler, work):
    check(compiler, work, """
program Receivers;
{$delphiorder on}
uses Math;
type TCell = record
  Value: Integer;
  procedure Add(a,b: Integer);
end;
TCells = array[0..1] of TCell;
var cells: TCells;
procedure TCell.Add(a,b: Integer);
begin Inc(Value,a+b) end;
function Pick(a,b: Integer): Integer;
begin Write('P'); Result := 1 end;
function A: Integer;
begin Write('A'); Result := 3 end;
function B: Integer;
begin Write('B'); Result := 4 end;
procedure Pair(x,y: Integer);
begin Writeln(x+y) end;
procedure Narrow(x: Word; y: Byte);
begin Writeln(x+y) end;
begin
  cells[Pick(0,0)].Add(A,B);
  Writeln(cells[1].Value);
  Pair(A,Pick(0,Min(1,2)));
  Pair(Byte(A),Min(B,1));
  Pair(A,Min(1,B));
  Narrow(A,Min(1,B))
end.
""", "PBA7\nAP4\nBA4\nAB4\nBA4\n")


def test_checked_steps(compiler, work):
    # Check signed and unsigned 64-bit overflow with $Q+.
    check(compiler, work, """
program Steps;
{$mode delphi}
{$Q+}{$R-}
uses SysUtils;
var X: Int64; U: QWord; I: Integer; Calls: Integer;
    Items: array[0..1] of Int64;
procedure Test(Which: Integer);
begin
  X := High(Int64); U := High(QWord);
  try
    case Which of
      0: X := Succ(X);
      1: Inc(X);
      2: Inc(X, 5);
      3: begin X := Low(Int64); X := Pred(X) end;
      4: begin X := Low(Int64); X := Abs(X) end;
      5: begin X := Low(Int64); Dec(X) end;
      6: U := Succ(U);
      7: Inc(U);
      8: begin U := 0; Dec(U) end;
      9: begin U := 0; U := Pred(U) end;
      10: begin Dec(X, 7); Inc(X, 7); Dec(U); Inc(U); X := Abs(Pred(X)) end;
    end;
    Write('ok ')
  except
    on EIntOverflow do Write(Which, ' ')
  end
end;
function Next: Integer; begin Inc(Calls); Result := 1 end;
begin
  for I := 0 to 10 do Test(I);
  Inc(Items[Next]); WriteLn(Calls, ' ', Items[1]);
  {$Q-} X := High(Int64); Inc(X); WriteLn(X = Low(Int64), ' ', Succ(High(Integer) + 0 * I) > 0)
end.
""", "0 1 2 3 4 5 6 7 8 9 ok 1 1\nTRUE TRUE\n")


def test_round_integers(compiler, work):
    check(compiler, work, """
program Exact;
{$mode delphi}
var X: Int64; I: Integer;
begin
  X := 9007199254740993; I := -7;
  WriteLn(Trunc(X), ' ', Round(X), ' ', Round(-X), ' ', Trunc(I), ' ', Round(I / 2), ' ', Trunc(9007199254740993))
end.
""", "9007199254740993 9007199254740993 -9007199254740993 -7 -4 9007199254740993\n")


def test_mixed_masks(compiler, work):
    check(compiler, work, """
program MaskWidth;
{$mode objfpc}
var S: ShortInt; B: Byte; W: Word; L: SmallInt; I: Int64; U: QWord;
begin
  S := -1; B := 255; W := 65535; L := -2; I := -3; U := High(QWord);
  WriteLn(S and B, ' ', W and S, ' ', L and W, ' ', I and U);
  WriteLn(SizeOf(B and S), ' ', SizeOf(S and W), ' ', SizeOf(L and W), ' ', U and I);
  WriteLn(S and 255, ' ', S and 65535, ' ', S and 127)
end.
""", """255 65535 65534 18446744073709551613
2 4 4 18446744073709551613
255 65535 127
""")


def test_mixed_comparison(compiler, work):
    check(compiler, work, """
program MixedCompare;
{$mode objfpc}{$R-}
uses SysUtils;
procedure Compare(Q: QWord; N: Int64; I: LongInt);
begin
  WriteLn(Q = N, ' ', N < Q, ' ', Q = I, ' ', I < Q, ' ', Q = -1, ' ', N = High(QWord));
  {$R+}
  try Write(Q < N, ' ') except on ERangeError do Write('range ') end;
  try WriteLn(I > Q) except on ERangeError do WriteLn('range') end
end;
begin
  Compare(High(QWord), -1, -1);
  Compare(High(QWord), 0, 0);
  Compare(0, -1, -1)
end.
""", """TRUE FALSE TRUE FALSE TRUE TRUE
range range
FALSE FALSE FALSE TRUE TRUE FALSE
range FALSE
FALSE TRUE FALSE FALSE FALSE TRUE
FALSE range
""")


def test_mixed_division(compiler, work):
    # With a QWord operand, a signed Integer forces signed div and mod
    # unless it's a nonnegative constant.
    check(compiler, work, """
program Quotient;
{$mode delphi}
{$Q-}{$R-}
var N: QWord; I: Integer;
begin
  N := High(QWord); I := -2;
  WriteLn(N div I, ' ', N mod I, ' ', I div N, ' ', N div (-2));
  I := 2;
  WriteLn(N div I, ' ', N mod I, ' ', N div 2, ' ', N mod 2, ' ', N div Integer(2));
  WriteLn(N div QWord(I), ' ', N mod QWord(I), ' ', N > I, ' ', N * 1, ' ', N - I)
end.
""", """0 -1 2 0
0 -1 9223372036854775807 1 9223372036854775807
9223372036854775807 1 TRUE 18446744073709551615 18446744073709551613
""")


def test_rounding_and_tolerance(compiler, work):
    check(compiler, work, """
program Tolerance;
{$mode objfpc}
uses SysUtils, Math;
var X: Double; I, Outside: Integer; Zero: Int64;
begin
  X := 1.235; Write(RoundTo(X, -2):0:4, ' ', RoundTo(1234567, 3):0:0, ' ', RoundTo(-125, 1):0:0, ' ');
  WriteLn(SimpleRoundTo(2.345):0:3, ' ', SimpleRoundTo(-0.125, -2):0:3, ' ', SimpleRoundTo(1234.5, 2):0:1);
  WriteLn(DegNormalize(-200.25):0:2, ' ', DegNormalize(801):0:2, ' ', DegNormalize(360):0:2, ' ', DegNormalize(12):0:2);
  X := 1000;
  WriteLn(SameValue(X, X + 9E-10), ' ', SameValue(X, X + 2E-9), ' ', SameValue(X - X, 9E-13), ' ', SameValue(X - X, 2E-12), ' ',
          SameValue(Single(1), Single(1.00009)), ' ', SameValue(1, 1.5, 0.5), ' ', SameValue(Infinity, Infinity), ' ',
          IsZero(1E-13), ' ', IsZero(1E-11), ' ', IsZero(0.1, 0.1));
  WriteLn(3**4, ' ', (-2)**5, ' ', 2**(-1), ' ', 1**(-9), ' ', 7**0, ' ', 0**0, ' ', 3**39);
  Zero := 0;
  try WriteLn(Zero**(-1)) except on EInvalidArgument do WriteLn('invalid') end;
  for I := 1 to 1000 do if not (RandomRange(6, 3) in [3..5]) or not (RandomRange(3, 6) in [3..5]) then Inc(Outside);
  WriteLn(Outside, ' ', RandomRange(4, 4))
end.
""", """1.2400 1235000 -120 2.350 -0.130 1200.0
159.75 81.00 0.00 12.00
TRUE FALSE TRUE FALSE TRUE TRUE TRUE TRUE FALSE TRUE
81 -32 0 1 1 1 4052555153018976267
invalid
0 4
""")


def test_date_types(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
program d1;
uses SysUtils, Variants;
type TMy = type Double; TS = type Single;
var d,e: TDateTime; x: Double; i: Integer; s: Single; t: TTime; a: TDate; m: TMy; c: Currency; ts1: TS;
procedure P(v: TDateTime); overload; begin write('datetime ') end;
procedure P(v: Double); overload; begin write('double ') end;
procedure P(v: TTime); overload; begin write('time ') end;
procedure P(v: TDate); overload; begin write('date ') end;
procedure P(v: TMy); overload; begin write('my ') end;
procedure P(v: Single); overload; begin write('single ') end;
procedure P(v: Currency); overload; begin write('cur ') end;
begin
  d := 1; e := 2; x := 3; i := 4; s := 5; t := 0.5; a := 6; m := 7; c := 8;
  write('d: '); P(d); P(-d); P(Now); P(t); P(a); P(m); P(TDateTime(x)); writeln;
  write('d op d: '); P(d+e); P(d-e); P(d*e); P(d/e); writeln;
  write('d op x: '); P(d+x); P(d-x); P(d*x); P(d/x); P(x+d); P(x-d); P(x*d); P(x/d); writeln;
  write('d op i: '); P(d+i); P(d-i); P(d*i); P(d/i); P(i+d); P(i-d); P(i*d); P(i/d); writeln;
  write('d op s: '); P(d+s); P(s+d); P(d*s); P(d+0.5); P(0.5+d); P(d+1); P(1+d); P(d*0.1); writeln;
  write('d op t: '); P(d+t); P(t+d); P(a+t); P(t+a); P(a+d); P(d+a); P(a-a); P(t+t); P(t+1); P(t+x); writeln;
  write('m: '); P(m+m); P(m+x); P(x+m); P(m+1); P(m+0.5); P(m+d); P(d+m); P(-m); writeln;
  write('c: '); P(d+c); P(c+d); P(d*c); writeln;
  write('f: '); P(Int(d)); P(Frac(d)); P(Abs(d)); P(Sqr(d)); P(Trunc(d)*1.0); P(Sqrt(d)); writeln;
  P(0.1+d); P(1.0+d); P(Pi*d); P((x+1)+d); P(d+x*2); P(Now-d+x); P(1/24+d); P(Int(d)+d); writeln;
end.
""", """d: datetime datetime datetime time date my datetime\x20
d op d: datetime datetime datetime datetime\x20
d op x: datetime datetime datetime datetime double double double double\x20
d op i: datetime datetime datetime datetime datetime datetime datetime datetime\x20
d op s: datetime datetime datetime datetime datetime datetime datetime datetime\x20
d op t: datetime time date time date datetime date time time time\x20
m: my my double my my my datetime my\x20
c: datetime datetime datetime\x20
f: double double double double single double\x20
double datetime double double datetime datetime double double\x20
""")
