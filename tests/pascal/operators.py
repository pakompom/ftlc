"""Advanced record operators bind and execute as ordinary Pascal routines."""

from pascal.support import check, reject


def test_record_operators(compiler, work):
    source = """
program RecordOperators;
{$mode objfpc}{$modeswitch advancedrecords}
type TNumber = record
  Value: Integer;
  class operator +(const A, B: TNumber): TNumber;
  class operator +(const A: TNumber; B: Integer): TNumber;
  class operator -(const A: TNumber): TNumber;
  class operator =(const A, B: TNumber): Boolean;
  class operator <>(const A, B: TNumber): Boolean;
  class operator <(const A, B: TNumber): Boolean;
end;
class operator TNumber.+(const A, B: TNumber): TNumber;
begin Result.Value := A.Value + B.Value end;
class operator TNumber.+(const A: TNumber; B: Integer): TNumber;
begin Result.Value := A.Value + B end;
class operator TNumber.-(const A: TNumber): TNumber;
begin Result.Value := -A.Value end;
class operator TNumber.=(const A, B: TNumber): Boolean;
begin Result := A.Value = B.Value end;
class operator TNumber.<>(const A, B: TNumber): Boolean;
begin Result := A.Value <> B.Value end;
class operator TNumber.<(const A, B: TNumber): Boolean;
begin Result := A.Value < B.Value end;
var A, B, C: TNumber;
begin
  A.Value := 12; B.Value := 30;
  C := A + B; WriteLn(C.Value);
  C := A + 5; WriteLn(C.Value);
  C := -B; WriteLn(C.Value);
  WriteLn(A = A, ' ', A <> B, ' ', A < B)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42\n17\n-30\nTRUE TRUE TRUE\n", flags=flags)
    named = source.replace("{$mode objfpc}{$modeswitch advancedrecords}", "{$mode delphi}")
    for symbol, name in [("+", "Add"), ("-", "Negative"), ("<>", "NotEqual"), ("=", "Equal"), ("<", "LessThan")]:
        named = named.replace("operator " + symbol + "(", "operator " + name + "(")
        named = named.replace("TNumber." + symbol + "(", "TNumber." + name + "(")
    check(compiler, work, named, "42\n17\n-30\nTRUE TRUE TRUE\n")


def test_record_operator_errors(compiler, work):
    source = """program InvalidOperator;
type TNumber = record
  Value: Integer;
  class operator %s;
end;
begin end.
"""
    for signature, message in [
        ("Add(A: TNumber): TNumber", "invalid number of operator parameters"),
        ("Add(A, B: Integer): TNumber", "operand of its record type"),
        ("Equal(A, B: TNumber): Integer", "comparison operator must return Boolean"),
        ("Add(var A, B: TNumber): TNumber", "operator parameters cannot be var, out"),
    ]:
        reject(compiler, work, source % signature, message)
    reject(compiler, work, """program AmbiguousOperator;
type TNumber = record
  Value: Integer;
  class operator Add(A: TNumber; B: PInteger): TNumber;
  class operator Add(A: TNumber; B: PByte): TNumber;
end;
class operator TNumber.Add(A: TNumber; B: PInteger): TNumber; begin Result := A end;
class operator TNumber.Add(A: TNumber; B: PByte): TNumber; begin Result := A end;
var A: TNumber;
begin A := A + nil end.
""", "ambiguous call to 'operator +'")


def test_record_operator_conversions(compiler, work):
    source = """
program Conversions;
type TNumber = record
  Value: Integer;
  class operator Implicit(A: Integer): TNumber;
  class operator Implicit(const A: TNumber): Integer;
  class operator Implicit(const A: TNumber): Double;
  class operator Explicit(const A: TNumber): String;
end;
class operator TNumber.Implicit(A: Integer): TNumber;
begin Result.Value := A + 2 end;
class operator TNumber.Implicit(const A: TNumber): Integer;
begin Result := A.Value end;
class operator TNumber.Implicit(const A: TNumber): Double;
begin Result := A.Value + 0.5 end;
class operator TNumber.Explicit(const A: TNumber): String;
begin Result := 'number' end;
var A: TNumber; I: Integer; D: Double;
begin
  A := 40; I := A; D := A;
  WriteLn(I, ' ', Trunc(D * 2), ' ', String(A), ' ', Integer(A))
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42 85 number 42\n", flags=flags)
    symbolic = source.replace("program Conversions;", "program Conversions; {$mode objfpc}{$H+}{$modeswitch advancedrecords}")
    symbolic = symbolic.replace("Implicit(", ":=(")
    # Explicit is a Delphi named operator; ObjFPC assignment operators also
    # provide conversions in explicit casts.
    symbolic = symbolic.replace("Explicit(", ":=(")
    check(compiler, work, symbolic, "42 85 number 42\n")


def test_record_conversion_overloads(compiler, work):
    source = """
program Coercion;
{$mode delphi}
type TBox = record
  Value: Integer;
  class operator Implicit(X: Integer): TBox;
  class operator Implicit(X: TBox): Integer;
  class operator Add(X, Y: TBox): TBox;
end;
var Calls: Integer;
class operator TBox.Implicit(X: Integer): TBox;
begin Inc(Calls); Result.Value := X + 10 end;
class operator TBox.Implicit(X: TBox): Integer;
begin Inc(Calls); Result := X.Value end;
class operator TBox.Add(X, Y: TBox): TBox;
begin Result.Value := X.Value + Y.Value end;
procedure Show(X: TBox); overload; begin WriteLn('box ', X.Value) end;
procedure Show(X: string); overload; begin WriteLn('string') end;
procedure Get(X: Integer); overload; begin WriteLn('int ', X) end;
procedure Get(X: string); overload; begin WriteLn('string') end;
procedure Pick(X: Double); overload; begin WriteLn('double') end;
procedure Pick(X: TBox); overload; begin WriteLn('box') end;
var B: TBox;
begin
  B := 2;
  Show(3);
  Get(B);
  Pick(1);
  B := B + 2;
  WriteLn(B.Value, ' ', Calls)
end.
"""
    check(compiler, work, source, "box 13\nint 12\ndouble\n24 4\n", flags=("--separate",))
    reject(compiler, work, source.replace("Get(X: Integer)", "Get(var X: Integer)"),
           "no matching overload")


def test_record_operator_units(compiler, work):
    files = {"numbers.pas": """
unit Numbers;
interface
type TNumber = record
  Value: Integer;
  class operator Add(A: Integer; const B: TNumber): TNumber;
  class operator Equal(const A, B: TNumber): Boolean;
end;
implementation
class operator TNumber.Add(A: Integer; const B: TNumber): TNumber;
begin Result.Value := A + B.Value end;
class operator TNumber.Equal(const A, B: TNumber): Boolean;
begin Result := A.Value = B.Value end;
end.
"""}
    source = """program ImportedOperators;
uses Numbers;
var A, B: TNumber;
begin A.Value := 30; B := 12 + A; WriteLn(B.Value, ' ', A = B, ' ', A <> B) end.
"""
    check(compiler, work, source, "42 FALSE TRUE\n", files=files, flags=("--separate",))
    private = files["numbers.pas"].replace("  class operator Equal", "private\n  class operator Equal")
    reject(compiler, work, source, "cannot access private member", files={"numbers.pas": private})
    reject(compiler, work, """program PrivateOperator;
type TNumber = record
  Value: Integer;
strict private
  class operator Equal(const A, B: TNumber): Boolean;
end;
class operator TNumber.Equal(const A, B: TNumber): Boolean;
begin Result := A.Value = B.Value end;
var A, B: TNumber;
begin WriteLn(A = B) end.
""", "cannot access strict private member")


def test_operator_scope_distance(compiler, work):
    check(compiler, work, """
program ScopeOps;
{$mode objfpc}{$H+}
uses SecondOps;
type
  TEntry = record Value: Integer end;
  TFirst = record A: Integer end;
operator := (const E: TEntry): TFirst;
begin Result.A := E.Value end;
operator := (const E: TEntry): TSecond;
begin Result.B := E.Value end;
operator = (const X,Y: TFirst): Boolean;
begin Write('first '); Result := X.A = Y.A end;
var X, Y: TEntry;
begin
  X.Value := 1;
  Y.Value := 2;
  WriteLn(X <> Y)
end.
""", "first TRUE\n", files={"secondops.pas": """
unit SecondOps;
{$mode objfpc}{$H+}
interface
type TSecond = record B: Integer end;
operator = (const A, B: TSecond): Boolean;
implementation
operator = (const A, B: TSecond): Boolean;
begin Write('second '); Result := A.B = B.B end;
end.
"""})


def test_record_operator_priority(compiler, work):
    check(compiler, work, """
program OperatorPriority;
{$mode objfpc}{$modeswitch advancedrecords}
type
  TRec = record
    N: Integer;
    class operator * (const A: TRec; K: Single): TRec;
  end;
class operator TRec.* (const A: TRec; K: Single): TRec;
begin Result.N := 1 end;
operator * (const A: TRec; K: Single): TRec;
begin Result.N := 2 end;
operator * (const A: TRec; K: Integer): TRec;
begin Result.N := 3 end;
var A, B: TRec;
begin
  A.N := 5;
  B := A * 2.0;
  WriteLn(B.N);
  B := A * 2;
  WriteLn(B.N)
end.
""", "1\n3\n")


def test_global_record_operators(compiler, work):
    source = """program GlobalOperators;
{$mode objfpc}
uses Numbers;
var A, B: TNumber; I: Integer;
begin
  A.Value := 12; B.Value := 30;
  A := A + B; I := A;
  WriteLn(I, ' ', A = B, ' ', A <> A)
end.
"""
    files = {"numbers.pas": """unit Numbers;
{$mode objfpc}
interface
type TNumber = record Value: Integer end;
operator +(const A, B: TNumber) Sum: TNumber;
operator =(const A, B: TNumber): Boolean;
operator :=(const A: TNumber): Integer;
implementation
operator +(const A, B: TNumber) Sum: TNumber;
begin Sum.Value := A.Value + B.Value end;
operator =(const A, B: TNumber): Boolean;
begin Result := A.Value = B.Value end;
operator :=(const A: TNumber): Integer;
begin Result := A.Value end;
end.
"""}
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "42 FALSE FALSE\n", files=files, flags=flags)


def test_fixed_array_operators(compiler, work):
    files = {"vectors.pas": """
unit Vectors;
{$mode objfpc}
interface
type TVector = packed array[1..3] of Single;
operator +(const A, B: TVector): TVector; inline;
operator -(const A: TVector): TVector;
operator *(const A: TVector; B: Single): TVector;
operator :=(I: Integer): TVector;
implementation
operator +(const A, B: TVector): TVector;
var I: Integer;
begin for I := 1 to 3 do Result[I] := A[I] + B[I] end;
operator -(const A: TVector): TVector;
var I: Integer;
begin for I := 1 to 3 do Result[I] := -A[I] end;
operator *(const A: TVector; B: Single): TVector;
var I: Integer;
begin for I := 1 to 3 do Result[I] := A[I] * B end;
operator :=(I: Integer): TVector;
begin Result[1] := I; Result[2] := I+1; Result[3] := I+2 end;
end.
"""}
    source = """
program VectorsTest;
{$mode objfpc}
uses Vectors;
var A, B, C: TVector;
begin
  A := 20; B := 2; C := A * 2.0 + -B;
  WriteLn(Round(C[1]), ' ', Round(C[2]), ' ', Round(C[3]))
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "38 39 40\n", files=files, flags=flags)
    reject(compiler, work, """
program Bad;
{$mode objfpc}
operator +(A, B: Integer): Integer;
begin Result := 0 end;
begin end.
""", "operator requires a record or fixed array operand")


def test_set_like_operators(compiler, work):
    check(compiler, work, """
program SetLike;
{$mode objfpc}
{$modeswitch advancedrecords}
type
  TBits = record
    Mask: Cardinal;
    class operator in(E: Integer; const S: TBits): Boolean;
    class operator ><(const A, B: TBits): TBits;
    class operator <=(const A, B: TBits): Boolean;
  end;
class operator TBits.in(E: Integer; const S: TBits): Boolean;
begin Result := Odd(S.Mask shr E) end;
class operator TBits.><(const A, B: TBits): TBits;
begin Result.Mask := A.Mask xor B.Mask end;
class operator TBits.<=(const A, B: TBits): Boolean;
begin Result := A.Mask and not B.Mask = 0 end;
var A, B: TBits;
begin
  A.Mask := 6; B.Mask := 3;
  WriteLn(1 in A, ' ', 0 in A, ' ', 0 in A >< B, ' ', 1 in A >< B, ' ', A <= B, ' ', 2 in [1, 2])
end.
""", "TRUE FALSE TRUE FALSE FALSE TRUE\n")
