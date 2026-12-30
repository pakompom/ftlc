unit Math;
interface
uses SysUtils;
type
  EInvalidArgument = class(EMathError) end;
  TFPUException = (exInvalidOp, exDenormalized, exZeroDivide, exOverflow,
                   exUnderflow, exPrecision);
  TFPUExceptionMask = set of TFPUException;
  TArithmeticException = TFPUException;
  TArithmeticExceptions = TFPUExceptionMask;
  TArithmeticExceptionMask = TFPUExceptionMask;
  TFPURoundingMode = (rmNearest,rmDown,rmUp,rmTruncate);
  TFPUPrecisionMode = (pmSingle,pmReserved,pmDouble,pmExtended);
  TPaymentTime = (ptEndOfPeriod,ptStartOfPeriod);
  TValueRelationship = -1..1;
  TValueSign = -1..1;
const
  LessThanValue = Low(TValueRelationship);
  EqualsValue = 0;
  GreaterThanValue = High(TValueRelationship);
  NegativeValue = Low(TValueSign);
  ZeroValue = 0;
  PositiveValue = High(TValueSign);
  exAllArithmeticExceptions = [exInvalidOp,exDenormalized,exZeroDivide,exOverflow,exUnderflow,exPrecision];
  MaxSingle = 3.4028234663852886E+38;
  MaxDouble = 1.7976931348623157E+308;
  MinSingle = 1.1754943508222875E-38;
  MinDouble = 2.2250738585072014E-308;
  MaxExtended = MaxDouble;
  MinExtended = MinDouble;
  NaN = 0.0/0.0;
  Infinity = 1.0/0.0;
  NegInfinity = -1.0/0.0;
function Min(A,B: Integer): Integer; overload;
function Min(A,B: Cardinal): Cardinal; overload;
function Min(A,B: Int64): Int64; overload;
function Min(A,B: QWord): QWord; overload;
function Min(A,B: Single): Single; overload;
function Min(A,B: Double): Double; overload;
function Max(A,B: Integer): Integer; overload;
function Max(A,B: Cardinal): Cardinal; overload;
function Max(A,B: Int64): Int64; overload;
function Max(A,B: QWord): QWord; overload;
function Max(A,B: Single): Single; overload;
function Max(A,B: Double): Double; overload;
function EnsureRange(V,A,B: Integer): Integer; overload;
function EnsureRange(V,A,B: Int64): Int64; overload;
function EnsureRange(V,A,B: Double): Double; overload;
function InRange(V,A,B: Integer): Boolean; overload;
function InRange(V,A,B: Int64): Boolean; overload;
function InRange(V,A,B: Double): Boolean; overload;
function MinIntValue(const Data: array of Integer): Integer;
function MaxIntValue(const Data: array of Integer): Integer;
function Floor(V: Double): Integer; external name 'ps_floor';
function Floor64(V: Double): Int64; external name 'ps_floor64';
function Ceil(V: Double): Integer; external name 'ps_ceil';
function Ceil64(V: Double): Int64; external name 'ps_ceil64';
function IsNan(V: Double): Boolean; overload; external name 'ps_isnan';
function IsInfinite(V: Double): Boolean; overload; external name 'ps_isinfinite';
function Hypot(X,Y: Double): Double; external name 'ps_hypot';
function ArcCos(X: Double): Double; overload; external name 'ps_acos';
function ArcCos(X: Single): Single; overload; external name 'ps_acos_single';
function ArcSin(X: Double): Double; overload; external name 'ps_asin';
function ArcSin(X: Single): Single; overload; external name 'ps_asin_single';
function ArcTan2(Y,X: Double): Double; external name 'ps_atan2';
function Tan(X: Double): Double; external name 'ps_tan';
function Cotan(X: Double): Double;
function Cot(X: Double): Double; inline;
function Secant(X: Double): Double;
function Sec(X: Double): Double; inline;
function Cosecant(X: Double): Double;
function Csc(X: Double): Double; inline;
function SinH(X: Single): Single; overload; external name 'ps_sinh_single';
function SinH(X: Double): Double; overload; external name 'ps_sinh';
function CosH(X: Single): Single; overload; external name 'ps_cosh_single';
function CosH(X: Double): Double; overload; external name 'ps_cosh';
function TanH(X: Single): Single; overload; external name 'ps_tanh_single';
function TanH(X: Double): Double; overload; external name 'ps_tanh';
function ArSinH(X: Double): Double; external name 'ps_asinh';
function ArCosH(X: Double): Double; external name 'ps_acosh';
function ArTanH(X: Double): Double; external name 'ps_atanh';
function ArcSinH(X: Double): Double; external name 'ps_asinh';
function ArcCosH(X: Double): Double; external name 'ps_acosh';
function ArcTanH(X: Double): Double; external name 'ps_atanh';
function Log2(X: Double): Double; external name 'ps_log2';
function Log10(X: Double): Double; external name 'ps_log10';
function LogN(Base,X: Double): Double;
function LnXP1(X: Double): Double; external name 'ps_log1p';
function ExpM1(X: Double): Double; external name 'ps_expm1';
function RoundTo(X: Double; Digits: Integer): Double; overload;
function RoundTo(X: Single; Digits: Integer): Single; overload;
function Sign(X: Double): TValueSign; overload;
function IfThen(Condition: Boolean; Yes: Integer; No: Integer = 0): Integer; overload;
function IfThen(Condition: Boolean; Yes: Int64; No: Int64 = 0): Int64; overload;
function IfThen(Condition: Boolean; Yes: Double; No: Double = 0): Double; overload;
function Power(Base,Exponent: Double): Double; external name 'ps_power';
function IntPower(Base: Double; Exponent: Integer): Double; external name 'ps_intpower';
operator ** (Base,Exponent: Double) Power: Double;
operator ** (Base,Exponent: Int64) Power: Int64;
procedure SinCos(V: Double; out S,C: Double); overload; external name 'ps_sincos';
procedure SinCos(V: Single; out S,C: Single); overload; external name 'ps_sincos';
function DegToRad(V: Double): Double;
function RadToDeg(V: Double): Double;
procedure ClearExceptions(RaisePending: Boolean = True); external name 'ps_clear_exceptions';
function GetExceptions: TArithmeticExceptions;
function GetExceptionMask: TFPUExceptionMask;
function SetExceptionMask(const Mask: TFPUExceptionMask): TFPUExceptionMask; external name 'ps_set_exception_mask';
function GetRoundMode: TFPURoundingMode; external name 'ps_get_round_mode';
function SetRoundMode(Mode: TFPURoundingMode): TFPURoundingMode; external name 'ps_set_round_mode';
function GetPrecisionMode: TFPUPrecisionMode;
function SetPrecisionMode(Mode: TFPUPrecisionMode): TFPUPrecisionMode;
function CompareValue(A,B: Integer): TValueRelationship; overload;
function CompareValue(A,B: Int64): TValueRelationship; overload;
function CompareValue(A,B: QWord): TValueRelationship; overload;
function CompareValue(A,B: Single; Epsilon: Single = 0): TValueRelationship; overload;
function CompareValue(A,B: Double; Epsilon: Double = 0): TValueRelationship; overload;
function SameValue(A,B: Single): Boolean; overload;
function SameValue(A,B,Epsilon: Single): Boolean; overload;
function IsZero(A: Single; Epsilon: Single = 0): Boolean; overload;
function SameValue(A,B: Double): Boolean; overload;
function SameValue(A,B,Epsilon: Double): Boolean; overload;
function IsZero(A: Double; Epsilon: Double = 0): Boolean; overload;
function Sign(X: Integer): TValueSign; overload;
function Sign(X: Int64): TValueSign; overload;
function Sign(X: Single): TValueSign; overload;
function SimpleRoundTo(X: Single; Digits: Integer = -2): Single; overload;
function FMod(A,B: Single): Single; overload;
procedure Frexp(X: Single; out Mantissa: Single; out Exponent: Integer); overload;
function Ldexp(X: Single; Exponent: Integer): Single; overload;
function SimpleRoundTo(X: Double; Digits: Integer = -2): Double; overload;
function FMod(A,B: Double): Double; overload;
procedure Frexp(X: Double; out Mantissa: Double; out Exponent: Integer); overload;
function Ldexp(X: Double; Exponent: Integer): Double; overload;
procedure DivMod(Dividend: Integer; Divisor: Word; out Quotient,Remainder: Word); overload;
procedure DivMod(Dividend: Integer; Divisor: Word; out Quotient,Remainder: SmallInt); overload;
procedure DivMod(Dividend,Divisor: Integer; out Quotient,Remainder: Integer); overload;
procedure DivMod(Dividend,Divisor: Cardinal; out Quotient,Remainder: Cardinal); overload;
function RandomRange(From,Limit: Integer): Integer; overload;
function RandomRange(From,Limit: Int64): Int64; overload;
function RandomFrom(const Data: array of Integer): Integer; overload;
function RandomFrom(const Data: array of Int64): Int64; overload;
function RandomFrom(const Data: array of Double): Double; overload;
function RandG(Mean,StdDev: Double): Double;
function RadToGrad(V: Double): Double;
function GradToRad(V: Double): Double;
function RadToCycle(V: Double): Double; overload;
function CycleToRad(V: Double): Double; overload;
function DegToGrad(V: Double): Double;
function GradToDeg(V: Double): Double;
function CycleToDeg(V: Double): Double; overload;
function DegToCycle(V: Double): Double; overload;
function CycleToGrad(V: Double): Double; overload;
function GradToCycle(V: Double): Double; overload;
function DegNormalize(V: Double): Double; overload;
function EnsureRange(V,A,B: QWord): QWord; overload;
function MinValue(const Data: array of Single): Single; overload;
function MaxValue(const Data: array of Single): Single; overload;
function Sum(const Data: array of Single): Double; overload;
function SumOfSquares(const Data: array of Single): Double; overload;
procedure SumsAndSquares(const Data: array of Single; out Total,Squares: Double); overload;
function Mean(const Data: array of Single): Double; overload;
function TotalVariance(const Data: array of Single): Double; overload;
function Variance(const Data: array of Single): Double; overload;
function PopnVariance(const Data: array of Single): Double; overload;
function StdDev(const Data: array of Single): Double; overload;
function PopnStdDev(const Data: array of Single): Double; overload;
function Norm(const Data: array of Single): Double; overload;
procedure MeanAndStdDev(const Data: array of Single; out Average,Deviation: Double); overload;
function MinValue(const Data: array of Double): Double; overload;
function MaxValue(const Data: array of Double): Double; overload;
function Sum(const Data: array of Double): Double; overload;
function SumOfSquares(const Data: array of Double): Double; overload;
procedure SumsAndSquares(const Data: array of Double; out Total,Squares: Double); overload;
function Mean(const Data: array of Double): Double; overload;
function TotalVariance(const Data: array of Double): Double; overload;
function Variance(const Data: array of Double): Double; overload;
function PopnVariance(const Data: array of Double): Double; overload;
function StdDev(const Data: array of Double): Double; overload;
function PopnStdDev(const Data: array of Double): Double; overload;
function Norm(const Data: array of Double): Double; overload;
procedure MeanAndStdDev(const Data: array of Double; out Average,Deviation: Double); overload;
function MinValue(const Data: array of Integer): Integer; overload;
function MaxValue(const Data: array of Integer): Integer; overload;
function SumInt(const Data: array of Integer): Int64; overload;
function SumInt(const Data: array of Int64): Int64; overload;
function Mean(const Data: array of Integer): Double; overload;
function RadToCycle(V: Single): Single; overload;
function CycleToRad(V: Single): Single; overload;
function CycleToDeg(V: Single): Single; overload;
function DegToCycle(V: Single): Single; overload;
function CycleToGrad(V: Single): Single; overload;
function GradToCycle(V: Single): Single; overload;
function DegNormalize(V: Single): Single; overload;
function IsNan(V: Single): Boolean; overload; external name 'ps_isnan';
function IsInfinite(V: Single): Boolean; overload; external name 'ps_isinfinite';
implementation
function Min(A,B: Integer): Integer;
begin if A<B then Result := A else Result := B end;
function Min(A,B: Cardinal): Cardinal;
begin if A<B then Result := A else Result := B end;
function Min(A,B: Int64): Int64;
begin if A<B then Result := A else Result := B end;
function Min(A,B: QWord): QWord;
begin if A<B then Result := A else Result := B end;
function Min(A,B: Single): Single;
begin if A<B then Result := A else Result := B end;
function Min(A,B: Double): Double;
begin if A<B then Result := A else Result := B end;
function Max(A,B: Integer): Integer;
begin if A>B then Result := A else Result := B end;
function Max(A,B: Cardinal): Cardinal;
begin if A>B then Result := A else Result := B end;
function Max(A,B: Int64): Int64;
begin if A>B then Result := A else Result := B end;
function Max(A,B: QWord): QWord;
begin if A>B then Result := A else Result := B end;
function Max(A,B: Single): Single;
begin if A>B then Result := A else Result := B end;
function Max(A,B: Double): Double;
begin if A>B then Result := A else Result := B end;
function EnsureRange(V,A,B: Integer): Integer;
begin if V<A then Result := A else if V>B then Result := B else Result := V end;
function EnsureRange(V,A,B: Int64): Int64;
begin if V<A then Result := A else if V>B then Result := B else Result := V end;
function EnsureRange(V,A,B: Double): Double;
begin if V<A then Result := A else if V>B then Result := B else Result := V end;
function InRange(V,A,B: Integer): Boolean;
begin Result := (V>=A) and (V<=B) end;
function InRange(V,A,B: Int64): Boolean;
begin Result := (V>=A) and (V<=B) end;
function InRange(V,A,B: Double): Boolean;
begin Result := (V>=A) and (V<=B) end;
function Cotan(X: Double): Double;
begin Result := Cos(X)/Sin(X) end;
function Cot(X: Double): Double;
begin Result := Cotan(X) end;
function Secant(X: Double): Double;
begin Result := 1/Cos(X) end;
function Sec(X: Double): Double;
begin Result := Secant(X) end;
function Cosecant(X: Double): Double;
begin Result := 1/Sin(X) end;
function Csc(X: Double): Double;
begin Result := Cosecant(X) end;
function LogN(Base,X: Double): Double;
begin Result := Ln(X)/Ln(Base) end;
procedure ReadExceptionMask(out Mask: TFPUExceptionMask); external name 'ps_get_exception_mask';
procedure ReadExceptions(out Flags: TArithmeticExceptions); external name 'ps_get_exceptions';
function GetExceptions: TArithmeticExceptions;
begin ReadExceptions(Result) end;
function GetExceptionMask: TFPUExceptionMask;
begin ReadExceptionMask(Result) end;
// ARM64 and SSE scalar arithmetic have no mutable x87 precision field.
// {$LEGACYPC24} selects the arithmetic at the Pascal expression itself.
function GetPrecisionMode: TFPUPrecisionMode;
begin Result := pmDouble end;
function SetPrecisionMode(Mode: TFPUPrecisionMode): TFPUPrecisionMode;
begin Result := GetPrecisionMode end;
function MinIntValue(const Data: array of Integer): Integer;
var I: Integer;
begin
  Result := Data[0];
  for I := 1 to High(Data) do if Result > Data[I] then Result := Data[I]
end;
function MaxIntValue(const Data: array of Integer): Integer;
var I: Integer;
begin
  Result := Data[0];
  for I := 1 to High(Data) do if Result < Data[I] then Result := Data[I]
end;
function DegToRad(V: Double): Double;
begin Result := V * 0.017453292519943295 end;
function Sign(X: Double): TValueSign;
begin if X<0 then Result := -1 else if X>0 then Result := 1 else Result := 0 end;
function IfThen(Condition: Boolean; Yes,No: Integer): Integer;
begin if Condition then Result := Yes else Result := No end;
function IfThen(Condition: Boolean; Yes,No: Int64): Int64;
begin if Condition then Result := Yes else Result := No end;
function IfThen(Condition: Boolean; Yes,No: Double): Double;
begin if Condition then Result := Yes else Result := No end;
function RadToDeg(V: Double): Double;
begin Result := V * 57.29577951308232 end;
function CompareValue(A,B: Integer): TValueRelationship;
begin Result := Ord(A > B) - Ord(A < B) end;
function CompareValue(A,B: Int64): TValueRelationship;
begin Result := Ord(A > B) - Ord(A < B) end;
function CompareValue(A,B: QWord): TValueRelationship;
begin Result := Ord(A > B) - Ord(A < B) end;
function CompareValue(A,B: Single; Epsilon: Single): TValueRelationship;
begin
  if SameValue(A,B,Epsilon) then Result := EqualsValue
  else if A > B then Result := GreaterThanValue
  else Result := LessThanValue
end;
function CompareValue(A,B: Double; Epsilon: Double): TValueRelationship;
begin
  if SameValue(A,B,Epsilon) then Result := EqualsValue
  else if A > B then Result := GreaterThanValue
  else Result := LessThanValue
end;
// Without an explicit tolerance, values agree to about four digits as Single
// and twelve as Double. Below one the tolerance no longer shrinks with them.
const SingleTolerance = 1E-4; DoubleTolerance = 1E-12;
function DefaultTolerance(A,B,Relative: Double): Double;
var Smaller: Double;
begin
  Smaller := Min(Abs(A),Abs(B));
  if Smaller > 1 then Result := Smaller*Relative else Result := Relative
end;
function SameValue(A,B: Single): Boolean;
begin Result := SameValue(A,B,DefaultTolerance(A,B,SingleTolerance)) end;
function SameValue(A,B,Epsilon: Single): Boolean;
begin
  if Epsilon = 0 then Epsilon := DefaultTolerance(A,B,SingleTolerance);
  Result := (A = B) or (Abs(A - B) <= Epsilon) // equal infinities have no difference
end;
function IsZero(A: Single; Epsilon: Single): Boolean;
begin
  if Epsilon = 0 then Result := Abs(A) <= SingleTolerance else Result := Abs(A) <= Epsilon
end;
function SameValue(A,B: Double): Boolean;
begin Result := SameValue(A,B,DefaultTolerance(A,B,DoubleTolerance)) end;
function SameValue(A,B,Epsilon: Double): Boolean;
begin
  if Epsilon = 0 then Epsilon := DefaultTolerance(A,B,DoubleTolerance);
  Result := (A = B) or (Abs(A - B) <= Epsilon) // equal infinities have no difference
end;
function IsZero(A: Double; Epsilon: Double): Boolean;
begin
  if Epsilon = 0 then Result := Abs(A) <= DoubleTolerance else Result := Abs(A) <= Epsilon
end;
function Sign(X: Integer): TValueSign;
begin Result := Ord(X > 0) - Ord(X < 0) end;
function Sign(X: Int64): TValueSign;
begin Result := Ord(X > 0) - Ord(X < 0) end;
function Sign(X: Single): TValueSign;
begin Result := Ord(X > 0) - Ord(X < 0) end;
function SimpleRoundTo(X: Single; Digits: Integer): Single;
// Halves move away from zero.
var Units: Single;
begin
  Units := IntPower(10,-Digits);
  Result := Int(Abs(X)*Units + 0.5)/Units;
  if X < 0 then Result := -Result
end;
function FMod(A,B: Single): Single;
begin Result := A - B*Int(A/B) end;
procedure Frexp(X: Single; out Mantissa: Single; out Exponent: Integer);
begin
  Exponent := 0;
  Mantissa := X;
  if X = 0 then Exit;
  while Abs(Mantissa) >= 1 do begin Mantissa := Mantissa/2; Inc(Exponent) end;
  while Abs(Mantissa) < 0.5 do begin Mantissa := Mantissa*2; Dec(Exponent) end
end;
function Ldexp(X: Single; Exponent: Integer): Single;
begin Result := X*IntPower(2,Exponent) end;
function SimpleRoundTo(X: Double; Digits: Integer): Double;
// Halves move away from zero.
var Units: Double;
begin
  Units := IntPower(10,-Digits);
  Result := Int(Abs(X)*Units + 0.5)/Units;
  if X < 0 then Result := -Result
end;
function FMod(A,B: Double): Double;
begin Result := A - B*Int(A/B) end;
procedure Frexp(X: Double; out Mantissa: Double; out Exponent: Integer);
begin
  Exponent := 0;
  Mantissa := X;
  if X = 0 then Exit;
  while Abs(Mantissa) >= 1 do begin Mantissa := Mantissa/2; Inc(Exponent) end;
  while Abs(Mantissa) < 0.5 do begin Mantissa := Mantissa*2; Dec(Exponent) end
end;
function Ldexp(X: Double; Exponent: Integer): Double;
begin Result := X*IntPower(2,Exponent) end;
procedure DivMod(Dividend: Integer; Divisor: Word; out Quotient,Remainder: Word);
begin Quotient := Dividend div Divisor; Remainder := Dividend mod Divisor end;
procedure DivMod(Dividend: Integer; Divisor: Word; out Quotient,Remainder: SmallInt);
begin Quotient := Dividend div Divisor; Remainder := Dividend mod Divisor end;
procedure DivMod(Dividend,Divisor: Integer; out Quotient,Remainder: Integer);
begin Quotient := Dividend div Divisor; Remainder := Dividend mod Divisor end;
procedure DivMod(Dividend,Divisor: Cardinal; out Quotient,Remainder: Cardinal);
begin Quotient := Dividend div Divisor; Remainder := Dividend mod Divisor end;
function RandomRange(From,Limit: Integer): Integer;
// Includes the lower of the two bounds and excludes the other.
begin
  if From > Limit then Result := Limit + Random(From - Limit)
  else Result := From + Random(Limit - From)
end;
function RandomRange(From,Limit: Int64): Int64;
// Includes the lower of the two bounds and excludes the other.
begin
  if From > Limit then Result := Limit + Random(From - Limit)
  else Result := From + Random(Limit - From)
end;
function RandomFrom(const Data: array of Integer): Integer;
begin Result := Data[Random(Length(Data))] end;
function RandomFrom(const Data: array of Int64): Int64;
begin Result := Data[Random(Length(Data))] end;
function RandomFrom(const Data: array of Double): Double;
begin Result := Data[Random(Length(Data))] end;
function RandG(Mean,StdDev: Double): Double;
var X, Y, Radius: Double;
begin
  repeat
    X := 2*Random - 1;
    Y := 2*Random - 1;
    Radius := Sqr(X) + Sqr(Y)
  until Radius < 1;
  Result := Sqrt(-2*Ln(Radius)/Radius)*X*StdDev + Mean
end;
function RadToGrad(V: Double): Double;
begin Result := V*(200/Pi) end;
function GradToRad(V: Double): Double;
begin Result := V*(Pi/200) end;
function RadToCycle(V: Double): Double;
begin Result := V*(1/(2*Pi)) end;
function CycleToRad(V: Double): Double;
begin Result := V*(2*Pi) end;
function DegToGrad(V: Double): Double;
begin Result := V*(10/9) end;
function GradToDeg(V: Double): Double;
begin Result := V*(0.9) end;
function CycleToDeg(V: Double): Double;
begin Result := V*(360) end;
function DegToCycle(V: Double): Double;
begin Result := V*(1/360) end;
function CycleToGrad(V: Double): Double;
begin Result := V*(400) end;
function GradToCycle(V: Double): Double;
begin Result := V*(1/400) end;
function DegNormalize(V: Double): Double;
begin
  Result := V;
  if (V < 0) or (V >= 360) then Result := V - 360*Int(V/360);
  if Result < 0 then Result := 360 + Result
end;
function EnsureRange(V,A,B: QWord): QWord;
begin Result := Min(Max(V,A),B) end;
function MinValue(const Data: array of Single): Single;
var I: Integer;
begin
  Result := Data[0];
  for I := 1 to High(Data) do if Data[I] < Result then Result := Data[I]
end;
function MaxValue(const Data: array of Single): Single;
var I: Integer;
begin
  Result := Data[0];
  for I := 1 to High(Data) do if Data[I] > Result then Result := Data[I]
end;
function Sum(const Data: array of Single): Double;
var I: Integer;
begin
  Result := 0;
  for I := 0 to High(Data) do Result := Result + Data[I]
end;
function SumOfSquares(const Data: array of Single): Double;
var I: Integer;
begin
  Result := 0;
  for I := 0 to High(Data) do Result := Result + Sqr(Double(Data[I]))
end;
procedure SumsAndSquares(const Data: array of Single; out Total,Squares: Double);
begin
  Total := Sum(Data);
  Squares := SumOfSquares(Data)
end;
function Mean(const Data: array of Single): Double;
begin if Length(Data) = 0 then Result := 0 else Result := Sum(Data)/Length(Data) end;
function TotalVariance(const Data: array of Single): Double;
var I: Integer; Middle: Double;
begin
  Result := 0;
  if Length(Data) < 2 then Exit;
  Middle := Mean(Data);
  for I := 0 to High(Data) do Result := Result + Sqr(Data[I]-Middle)
end;
function Variance(const Data: array of Single): Double;
begin if Length(Data) < 2 then Result := 0 else Result := TotalVariance(Data)/High(Data) end;
function PopnVariance(const Data: array of Single): Double;
begin if Length(Data) = 0 then Result := 0 else Result := TotalVariance(Data)/Length(Data) end;
function StdDev(const Data: array of Single): Double;
begin Result := Sqrt(Variance(Data)) end;
function PopnStdDev(const Data: array of Single): Double;
begin Result := Sqrt(PopnVariance(Data)) end;
function Norm(const Data: array of Single): Double;
begin Result := Sqrt(SumOfSquares(Data)) end;
procedure MeanAndStdDev(const Data: array of Single; out Average,Deviation: Double);
begin
  Average := Mean(Data);
  Deviation := StdDev(Data)
end;
function MinValue(const Data: array of Double): Double;
var I: Integer;
begin
  Result := Data[0];
  for I := 1 to High(Data) do if Data[I] < Result then Result := Data[I]
end;
function MaxValue(const Data: array of Double): Double;
var I: Integer;
begin
  Result := Data[0];
  for I := 1 to High(Data) do if Data[I] > Result then Result := Data[I]
end;
function Sum(const Data: array of Double): Double;
var I: Integer;
begin
  Result := 0;
  for I := 0 to High(Data) do Result := Result + Data[I]
end;
function SumOfSquares(const Data: array of Double): Double;
var I: Integer;
begin
  Result := 0;
  for I := 0 to High(Data) do Result := Result + Sqr(Double(Data[I]))
end;
procedure SumsAndSquares(const Data: array of Double; out Total,Squares: Double);
begin
  Total := Sum(Data);
  Squares := SumOfSquares(Data)
end;
function Mean(const Data: array of Double): Double;
begin if Length(Data) = 0 then Result := 0 else Result := Sum(Data)/Length(Data) end;
function TotalVariance(const Data: array of Double): Double;
var I: Integer; Middle: Double;
begin
  Result := 0;
  if Length(Data) < 2 then Exit;
  Middle := Mean(Data);
  for I := 0 to High(Data) do Result := Result + Sqr(Data[I]-Middle)
end;
function Variance(const Data: array of Double): Double;
begin if Length(Data) < 2 then Result := 0 else Result := TotalVariance(Data)/High(Data) end;
function PopnVariance(const Data: array of Double): Double;
begin if Length(Data) = 0 then Result := 0 else Result := TotalVariance(Data)/Length(Data) end;
function StdDev(const Data: array of Double): Double;
begin Result := Sqrt(Variance(Data)) end;
function PopnStdDev(const Data: array of Double): Double;
begin Result := Sqrt(PopnVariance(Data)) end;
function Norm(const Data: array of Double): Double;
begin Result := Sqrt(SumOfSquares(Data)) end;
procedure MeanAndStdDev(const Data: array of Double; out Average,Deviation: Double);
begin
  Average := Mean(Data);
  Deviation := StdDev(Data)
end;
function MinValue(const Data: array of Integer): Integer;
begin Result := MinIntValue(Data) end;
function MaxValue(const Data: array of Integer): Integer;
begin Result := MaxIntValue(Data) end;
function SumInt(const Data: array of Integer): Int64;
var I: Integer;
begin
  Result := 0;
  for I := 0 to High(Data) do Result := Result + Data[I]
end;
function SumInt(const Data: array of Int64): Int64;
var I: Integer;
begin
  Result := 0;
  for I := 0 to High(Data) do Result := Result + Data[I]
end;
function Mean(const Data: array of Integer): Double;
begin if Length(Data) = 0 then Result := 0 else Result := SumInt(Data)/Length(Data) end;
function RoundTo(X: Double; Digits: Integer): Double;
// Halves go to the even multiple, as with Round. A decimal fraction has no
// exact factor, but its reciprocal does.
var Units: Double;
begin
  Units := IntPower(10,Abs(Digits));
  if Digits < 0 then Result := Round(X*Units)/Units else Result := Round(X/Units)*Units
end;
function RoundTo(X: Single; Digits: Integer): Single;
// The nearest multiple of a power of ten. Each step has Single precision, so
// a half that Single cannot represent can go either way.
var Multiple: Single;
begin
  Multiple := IntPower(10,Digits);
  Result := Multiple*Round(X/Multiple)
end;
function RadToCycle(V: Single): Single;
begin Result := V*(1/(2*Pi)) end;
function CycleToRad(V: Single): Single;
begin Result := V*(2*Pi) end;
function CycleToDeg(V: Single): Single;
begin Result := V*(360) end;
function DegToCycle(V: Single): Single;
begin Result := V*(1/360) end;
function CycleToGrad(V: Single): Single;
begin Result := V*(400) end;
function GradToCycle(V: Single): Single;
begin Result := V*(1/400) end;
function DegNormalize(V: Single): Single;
begin
  Result := V;
  if (V < 0) or (V >= 360) then Result := V - 360*Int(V/360);
  if Result < 0 then Result := 360 + Result
end;
operator ** (Base,Exponent: Double) Power: Double;
begin Power := Math.Power(Base,Exponent) end;
operator ** (Base,Exponent: Int64) Power: Int64;
// The integer part of the power, so a reciprocal other than that of 1 is 0.
var Bit: Integer;
begin
  if Exponent < 0 then begin
    if Base < 1 then raise EInvalidArgument.Create('A negative exponent needs a positive base');
    Exit(Ord(Base = 1))
  end;
  Power := 1;
  if Exponent = 0 then Exit;
  for Bit := BsrQWord(QWord(Exponent)) downto 0 do begin
    Power := Power*Power;
    if (Exponent shr Bit) and 1 <> 0 then Power := Power*Base
  end
end;
end.
