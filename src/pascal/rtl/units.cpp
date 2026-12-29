// MIT License, see LICENSE
#include "pascal/pascal.h"

namespace Ftl::Pascal {

// The built-in units go through the same Pascal parser and name resolver as
// source units. Only primitives requiring host services have ps_ bindings.
String builtin_unit(StringView name) {
    // The runtime always has native threads and UTF-8 conversion enabled.
    if (name == "cthreads" || name == "cwstring")
        return "unit " + String(name) + "; interface implementation end.";

    if (name == "typinfo") return R"pas(
unit TypInfo;
interface
{$MINENUMSIZE 1}
type
  TTypeKind = (tkUnknown, tkInteger, tkChar, tkEnumeration, tkFloat,
    tkSet, tkMethod, tkSString, tkLString, tkAString, tkWString, tkVariant,
    tkArray, tkRecord, tkInterface, tkClass, tkObject, tkWChar, tkBool,
    tkInt64, tkQWord, tkDynArray, tkInterfaceRaw, tkProcVar, tkUString,
    tkUChar, tkHelper, tkFile, tkClassRef, tkPointer);
  TTypeInfo = packed record
    Kind: TTypeKind;
    Name: ShortString
  end;
  PTypeInfo = ^TTypeInfo;
  PPTypeInfo = ^PTypeInfo;
function GetTypeName(Info: PTypeInfo): string;
function GetEnumName(Info: PTypeInfo; Value: Integer): string; external name 'ps_enum_name';
function GetEnumValue(Info: PTypeInfo; const Name: string): Integer; external name 'ps_enum_value';
implementation
function GetTypeName(Info: PTypeInfo): string;
begin Result := Info^.Name end;
end.
)pas";

    if (name == "types") return R"pas(
unit Types;
interface
type
  TPoint = record X, Y: Integer end;
  PPoint = ^TPoint;
  TPointF = record X, Y: Single end;
  PPointF = ^TPointF;
  TSize = record cx, cy: Integer end;
  PSize = ^TSize;
  TRect = record
    function IsEmpty: Boolean;
    function CenterPoint: TPoint;
    procedure Intersect(const R: TRect);
    function GetWidth: Integer;
    function GetHeight: Integer;
    procedure SetWidth(V: Integer);
    procedure SetHeight(V: Integer);
    property Width: Integer read GetWidth write SetWidth;
    property Height: Integer read GetHeight write SetHeight;
    case Integer of
      0: (Left, Top, Right, Bottom: Integer);
      1: (TopLeft, BottomRight: TPoint);
  end;
  PRect = ^TRect;
  TRectF = record
    case Integer of
      0: (Left, Top, Right, Bottom: Single);
      1: (TopLeft, BottomRight: TPointF);
  end;
  PRectF = ^TRectF;
  TIntegerDynArray = array of Integer;
  TByteDynArray = array of Byte;
  TStringDynArray = array of string;
  TRTLStringDynArray = TStringDynArray;
  TObjectDynArray = array of TObject;
function Point(X,Y: Integer): TPoint;
function PointF(X,Y: Single): TPointF;
function Rect(L,T,R,B: Integer): TRect;
function RectF(L,T,R,B: Single): TRectF;
function Bounds(X,Y,W,H: Integer): TRect;
function EqualRect(const A,B: TRect): Boolean;
function PtInRect(const R: TRect; const P: TPoint): Boolean;
function IsRectEmpty(const R: TRect): Boolean;
function IntersectRect(var R: TRect; const A,B: TRect): Boolean; overload;
function IntersectRect(var R: TRectF; const A,B: TRectF): Boolean; overload;
function IntersectRect(var R: TRectF; const A: TRect; const B: TRectF): Boolean; overload;
function IntersectRect(var R: TRectF; const A: TRectF; const B: TRect): Boolean; overload;
function IntersectRect(const A,B: TRect): Boolean; overload;
function UnionRect(var R: TRect; const A,B: TRect): Boolean;
function InflateRect(var R: TRect; DX,DY: Integer): Boolean;
function OffsetRect(var R: TRect; DX,DY: Integer): Boolean;
implementation
function TRect.IsEmpty: Boolean;
begin Result := (Right<=Left) or (Bottom<=Top) end;
procedure TRect.Intersect(const R: TRect);
begin IntersectRect(Self,Self,R) end;
function TRect.CenterPoint: TPoint;
begin
  Result.X := Left + (Right-Left) div 2;
  Result.Y := Top + (Bottom-Top) div 2
end;
function Bounds(X,Y,W,H: Integer): TRect;
begin Result := Rect(X,Y,X+W,Y+H) end;
function TRect.GetWidth: Integer;
begin Result := Right - Left end;
function TRect.GetHeight: Integer;
begin Result := Bottom - Top end;
procedure TRect.SetWidth(V: Integer);
begin Right := Left + V end;
procedure TRect.SetHeight(V: Integer);
begin Bottom := Top + V end;
function Point(X,Y: Integer): TPoint;
begin Result.X := X; Result.Y := Y end;
function PointF(X,Y: Single): TPointF;
begin Result.X := X; Result.Y := Y end;
function Rect(L,T,R,B: Integer): TRect;
begin
  Result.Left := L; Result.Top := T;
  Result.Right := R; Result.Bottom := B
end;
function RectF(L,T,R,B: Single): TRectF;
begin
  Result.Left := L; Result.Top := T;
  Result.Right := R; Result.Bottom := B
end;
function EqualRect(const A,B: TRect): Boolean;
begin
  Result := (A.Left = B.Left) and (A.Right = B.Right) and
            (A.Top = B.Top) and (A.Bottom = B.Bottom)
end;
function PtInRect(const R: TRect; const P: TPoint): Boolean;
begin
  Result := (P.X >= R.Left) and (P.X < R.Right) and
            (P.Y >= R.Top) and (P.Y < R.Bottom)
end;
function IsRectEmpty(const R: TRect): Boolean;
begin Result := (R.Left >= R.Right) or (R.Top >= R.Bottom) end;
function IntersectRect(var R: TRect; const A,B: TRect): Boolean;
var C: TRect;
begin
  C := A;
  if C.Left < B.Left then C.Left := B.Left;
  if C.Top < B.Top then C.Top := B.Top;
  if C.Right > B.Right then C.Right := B.Right;
  if C.Bottom > B.Bottom then C.Bottom := B.Bottom;
  Result := not IsRectEmpty(C);
  if Result then R := C else R := Rect(0,0,0,0)
end;
function IntersectRect(const A,B: TRect): Boolean;
begin
  Result := (A.Left < B.Right) and (A.Right > B.Left) and
            (A.Top < B.Bottom) and (A.Bottom > B.Top)
end;
function IntersectRect(var R: TRectF; const A,B: TRectF): Boolean;
var C: TRectF;
begin
  C := A;
  if C.Left < B.Left then C.Left := B.Left;
  if C.Top < B.Top then C.Top := B.Top;
  if C.Right > B.Right then C.Right := B.Right;
  if C.Bottom > B.Bottom then C.Bottom := B.Bottom;
  Result := (C.Left<C.Right) and (C.Top<C.Bottom);
  if Result then R := C else R := RectF(0,0,0,0)
end;
function IntersectRect(var R: TRectF; const A: TRect; const B: TRectF): Boolean;
begin Result := IntersectRect(R,RectF(A.Left,A.Top,A.Right,A.Bottom),B) end;
function IntersectRect(var R: TRectF; const A: TRectF; const B: TRect): Boolean;
begin Result := IntersectRect(R,A,RectF(B.Left,B.Top,B.Right,B.Bottom)) end;
function UnionRect(var R: TRect; const A,B: TRect): Boolean;
var C: TRect;
begin
  C := A;
  if IsRectEmpty(A) then C := B
  else if not IsRectEmpty(B) then begin
    if C.Left > B.Left then C.Left := B.Left;
    if C.Top > B.Top then C.Top := B.Top;
    if C.Right < B.Right then C.Right := B.Right;
    if C.Bottom < B.Bottom then C.Bottom := B.Bottom;
  end;
  Result := not IsRectEmpty(C);
  if Result then R := C else R := Rect(0,0,0,0)
end;
function InflateRect(var R: TRect; DX,DY: Integer): Boolean;
begin
  Dec(R.Left, DX); Dec(R.Top, DY); Inc(R.Right, DX); Inc(R.Bottom, DY);
  Result := True
end;
function OffsetRect(var R: TRect; DX,DY: Integer): Boolean;
begin
  Inc(R.Left, DX); Inc(R.Top, DY); Inc(R.Right, DX); Inc(R.Bottom, DY);
  Result := True
end;
end.
)pas";

    if (name == "basemath") return R"pas(
unit BaseMath;
interface
uses Math;
type
  TFPUException = Math.TFPUException;
  TFPUExceptionMask = Math.TFPUExceptionMask;
  TArithmeticException = TFPUException;
  TArithmeticExceptions = TFPUExceptionMask;
  TArithmeticExceptionMask = TFPUExceptionMask;
  TFPURoundingMode = Math.TFPURoundingMode;
  TFPUPrecisionMode = Math.TFPUPrecisionMode;
const
  exInvalidOp = Math.exInvalidOp;
  exDenormalized = Math.exDenormalized;
  exZeroDivide = Math.exZeroDivide;
  exOverflow = Math.exOverflow;
  exUnderflow = Math.exUnderflow;
  exPrecision = Math.exPrecision;
  exAllArithmeticExceptions = Math.exAllArithmeticExceptions;
  rmNearest = Math.rmNearest;
  rmDown = Math.rmDown;
  rmUp = Math.rmUp;
  rmTruncate = Math.rmTruncate;
  pmSingle = Math.pmSingle;
  pmReserved = Math.pmReserved;
  pmDouble = Math.pmDouble;
  pmExtended = Math.pmExtended;
procedure ClearExceptions(RaisePending: Boolean = True);
function GetExceptions: TArithmeticExceptions;
function GetExceptionMask: TFPUExceptionMask;
function SetExceptionMask(const Mask: TFPUExceptionMask): TFPUExceptionMask;
function GetRoundMode: TFPURoundingMode;
function SetRoundMode(Mode: TFPURoundingMode): TFPURoundingMode;
function GetPrecisionMode: TFPUPrecisionMode;
function SetPrecisionMode(Mode: TFPUPrecisionMode): TFPUPrecisionMode;
implementation
procedure ClearExceptions(RaisePending: Boolean);
begin Math.ClearExceptions(RaisePending) end;
function GetExceptions: TArithmeticExceptions;
begin Result := Math.GetExceptions end;
function GetExceptionMask: TFPUExceptionMask;
begin Result := Math.GetExceptionMask end;
function SetExceptionMask(const Mask: TFPUExceptionMask): TFPUExceptionMask;
begin Result := Math.SetExceptionMask(Mask) end;
function GetRoundMode: TFPURoundingMode;
begin Result := Math.GetRoundMode end;
function SetRoundMode(Mode: TFPURoundingMode): TFPURoundingMode;
begin Result := Math.SetRoundMode(Mode) end;
function GetPrecisionMode: TFPUPrecisionMode;
begin Result := Math.GetPrecisionMode end;
function SetPrecisionMode(Mode: TFPUPrecisionMode): TFPUPrecisionMode;
begin Result := Math.SetPrecisionMode(Mode) end;
end.
)pas";

    if (name == "math") return R"pas(
unit Math;
interface
type
  TFPUException = (exInvalidOp, exDenormalized, exZeroDivide, exOverflow,
                   exUnderflow, exPrecision);
  TFPUExceptionMask = set of TFPUException;
  TArithmeticException = TFPUException;
  TArithmeticExceptions = TFPUExceptionMask;
  TArithmeticExceptionMask = TFPUExceptionMask;
  TFPURoundingMode = (rmNearest,rmDown,rmUp,rmTruncate);
  TFPUPrecisionMode = (pmSingle,pmReserved,pmDouble,pmExtended);
const
  exAllArithmeticExceptions = [exInvalidOp,exDenormalized,exZeroDivide,exOverflow,exUnderflow,exPrecision];
  MaxSingle = 3.4028234663852886E+38;
  MaxDouble = 1.7976931348623157E+308;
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
function IsNan(V: Double): Boolean; external name 'ps_isnan';
function IsInfinite(V: Double): Boolean; external name 'ps_isinfinite';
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
function RoundTo(X: Double; Digits: Integer): Double; external name 'ps_round_to';
function Sign(X: Double): Integer;
function IfThen(Condition: Boolean; Yes: Integer; No: Integer = 0): Integer; overload;
function IfThen(Condition: Boolean; Yes: Int64; No: Int64 = 0): Int64; overload;
function IfThen(Condition: Boolean; Yes: Double; No: Double = 0): Double; overload;
function Power(Base,Exponent: Double): Double; external name 'ps_power';
function IntPower(Base: Double; Exponent: Integer): Double; external name 'ps_intpower';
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
function Sign(X: Double): Integer;
begin if X<0 then Result := -1 else if X>0 then Result := 1 else Result := 0 end;
function IfThen(Condition: Boolean; Yes,No: Integer): Integer;
begin if Condition then Result := Yes else Result := No end;
function IfThen(Condition: Boolean; Yes,No: Int64): Int64;
begin if Condition then Result := Yes else Result := No end;
function IfThen(Condition: Boolean; Yes,No: Double): Double;
begin if Condition then Result := Yes else Result := No end;
function RadToDeg(V: Double): Double;
begin Result := V * 57.29577951308232 end;
end.
)pas";

    if (name == "sysutils") return R"pas(
unit SysUtils;
interface
type
  Exception = class(TObject)
    Message: string;
    constructor Create(const Msg: string);
    constructor CreateFmt(const Fmt: string; const Args: array of const);
  end;
  ExceptClass = class of Exception;
  EAbort = class(Exception) end;
  EConvertError = class(Exception) end;
  EInvalidCast = class(Exception) end;
  EAbstractError = class(Exception) end;
  ENotImplemented = class(Exception) end;
  EAssertionFailed = class(Exception) end;
  EExternal = class(Exception) end;
  EIntError = class(EExternal) end;
  EDivByZero = class(EIntError) end;
  EIntOverflow = class(EIntError) end;
  ERangeError = class(EIntError) end;
  EMathError = class(EExternal) end;
  EInvalidOp = class(EMathError) end;
  EZeroDivide = class(EMathError) end;
  EOverflow = class(EMathError) end;
  EUnderflow = class(EMathError) end;
  EExternalException = class(EExternal) end;
  EAccessViolation = class(EExternal) end;
  EBusError = class(EAccessViolation) end;
  EPrivilege = class(EExternal) end;
  EStackOverflow = class(EExternal) end;
  EControlC = class(EExternal) end;
  EOutOfMemory = class(Exception) end;
  EInOutError = class(Exception)
    ErrorCode: Integer;
  end;
  EOSError = class(Exception)
    ErrorCode: Integer;
  end;
  EArgumentException = class(Exception) end;
  EArgumentOutOfRangeException = class(EArgumentException) end;
  TBytes = array of Byte;
  EEncodingError = class(Exception) end;
  TEncoding = class
  private
    FCodePage: Integer;
    FStandard: Boolean;
    function Decode(const B: TBytes; Index, Count: Integer): AnsiString;
  public
    class function Default: TEncoding; static;
    class function UTF8: TEncoding; static;
    class function Unicode: TEncoding; static;
    class function BigEndianUnicode: TEncoding; static;
    class function GetEncoding(CodePage: Integer): TEncoding; static;
    class function IsStandardEncoding(E: TEncoding): Boolean; static;
    function GetBytes(const S: UnicodeString): TBytes;
    function GetAnsiBytes(const S: AnsiString): TBytes;
    function GetString(const B: TBytes): UnicodeString; overload;
    function GetString(const B: TBytes; Index, Count: Integer): UnicodeString; overload;
    function GetAnsiString(const B: TBytes): AnsiString; overload;
    function GetAnsiString(const B: TBytes; Index, Count: Integer): AnsiString; overload;
    function GetPreamble: TBytes;
    property CodePage: Integer read FCodePage;
  end;

  TByteArray = array[0..32767] of Byte;
  PByteArray = ^TByteArray;
  TStringArray = array of string;
  TSysCharSet = set of AnsiChar;
  TStringHelper = record helper for string
    class function Join(const Separator: string; const Values: array of string): string; static; overload;
    class function Join(const Separator: string; const Values: array of string; StartIndex, Count: SizeInt): string; static; overload;
  end;
  TEventType = (etCustom,etInfo,etWarning,etError,etDebug);
  TEventTypes = set of TEventType;
  TReplaceFlag = (rfReplaceAll, rfIgnoreCase);
  TReplaceFlags = set of TReplaceFlag;
  THandle = Integer;
  TBackTraceStrFunc = function(Address: Pointer): ShortString;
  TSystemTime = record
    Year,Month,DayOfWeek,Day,Hour,Minute,Second,MilliSecond: Word;
  end;
  TDayTable = array[1..12] of Word;
  TFloatFormat = (ffGeneral,ffExponent,ffFixed,ffNumber,ffCurrency);
  TFormatSettings = record
    DecimalSeparator, ThousandSeparator: Char;
  end;
  TSearchRec = record
    Name: string;
    Time, Size: Int64;
    TimeStamp: TDateTime;
    Attr: Integer;
    FindHandle: Pointer;
  end;
  TUnicodeSearchRec = record
    Name: UnicodeString;
    Time, Size: Int64;
    TimeStamp: TDateTime;
    Attr: Integer;
    FindHandle: Pointer;
  end;
const
  fmOpenRead = 0;
  fmOpenWrite = 1;
  fmOpenReadWrite = 2;
  fmShareExclusive = $10;
  fmShareDenyWrite = $20;
  fmShareDenyNone = $40;
  fsFromBeginning = 0;
  fsFromCurrent = 1;
  fsFromEnd = 2;
  faReadOnly = $01;
  faHidden = $02;
  faSysFile = $04;
  faVolumeID = $08;
  faDirectory = $10;
  faArchive = $20;
  faAnyFile = $3F;
  HoursPerDay = 24;
  MinsPerHour = 60;
  SecsPerMin = 60;
  MSecsPerSec = 1000;
  MinsPerDay = MinsPerHour * HoursPerDay;
  SecsPerHour = SecsPerMin * MinsPerHour;
  SecsPerDay = SecsPerHour * HoursPerDay;
  MSecsPerDay = MSecsPerSec * SecsPerDay;
  DateDelta = 693594;
  UnixDateDelta = 25569;
  UnixEpoch = 25569.0;
  JulianEpoch = -2415018.5;
  MonthDays: array[Boolean] of TDayTable =
    ((31,28,31,30,31,30,31,31,30,31,30,31),
     (31,29,31,30,31,30,31,31,30,31,30,31));
var
  DefaultFormatSettings: TFormatSettings;
  DecimalSeparator: Char absolute DefaultFormatSettings.DecimalSeparator;
  BackTraceStrFunc: TBackTraceStrFunc;
procedure Abort;
procedure OutOfMemoryError;
procedure FreeAndNil(var Obj);
function IntToStr(Value: Int64): string; external name 'ps_int_to_str';
function UIntToStr(Value: QWord): string; external name 'ps_uint_to_str';
function IntToHex(Value: Int64; Digits: Integer): string; external name 'ps_int_to_hex';
function BoolToStr(Value: Boolean; UseBoolStrs: Boolean = False): string;
function FloatToStr(Value: Double): string;
function FloatToStrF(Value: Double; Style: TFloatFormat; Precision,Digits: Integer): string;
function TryStrToInt(const S: string; out Value: Integer): Boolean; external name 'ps_try_int';
function TryStrToInt64(const S: string; out Value: Int64): Boolean; external name 'ps_try_int';
function TryStrToQWord(const S: string; out Value: QWord): Boolean; external name 'ps_try_int';
function TryStrToFloat(const S: string; out Value: Double): Boolean;
function StrToInt(const S: string): Integer;
function StrToInt64(const S: string): Int64;
function StrToIntDef(const S: string; Default: Integer): Integer;
function StrToInt64Def(const S: string; Default: Int64): Int64;
function StrToQWordDef(const S: string; Default: QWord): QWord;
function StrToFloat(const S: string): Double;
function StrToFloatDef(const S: string; Default: Double): Double; overload;
function StrToFloatDef(const S: string; Default: Double; const Settings: TFormatSettings): Double; overload;
function Format(const Fmt: string; const Args: array of const): string;
function UnicodeFormat(const Fmt: UnicodeString; const Args: array of const): UnicodeString;
function Trim(const S: string): string; external name 'ps_trim';
function TrimLeft(const S: string): string; external name 'ps_trim_left';
function TrimRight(const S: string): string; external name 'ps_trim_right';
function UpperCase(const S: string): string; external name 'ps_upper_case';
function LowerCase(const S: string): string; external name 'ps_lower_case';
function WideLowerCase(const S: WideString): WideString; external name 'ps_wide_lower';
function WideUpperCase(const S: WideString): WideString; external name 'ps_wide_upper';
function UnicodeUpperCase(const S: UnicodeString): UnicodeString; external name 'ps_wide_upper';
function UnicodeLowerCase(const S: UnicodeString): UnicodeString; external name 'ps_wide_lower';
function WideCompareStr(const A,B: WideString): Integer; external name 'ps_wide_compare';
function AnsiLowerCase(const S: string): string;
function AnsiUpperCase(const S: string): string;
function CompareText(const A,B: string): Integer; external name 'ps_compare_text';
function CompareStr(const A,B: string): Integer; external name 'ps_compare_str';
function StrPLCopy(Dest: PAnsiChar; const S: string; MaxLen: SizeInt): PAnsiChar; external name 'ps_strplcopy';
function StrPas(P: PAnsiChar): AnsiString; overload;
function StrPas(P: PWideChar): UnicodeString; overload;
function SameText(const A,B: string): Boolean;
function SameStr(const A,B: string): Boolean;
function StringReplace(const S,OldPattern,NewPattern: string; Flags: TReplaceFlags): string;
function UnicodeStringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags): UnicodeString;
function WideStringReplace(const S,OldPattern,NewPattern: WideString; Flags: TReplaceFlags): WideString;
function LastDelimiter(const Delimiters,S: string): Integer;
function GetEnvironmentVariable(const Name: string): string; external name 'ps_getenv';
function GetTickCount64: QWord; external name 'ps_ticks';
procedure Sleep(Milliseconds: Cardinal); external name 'ps_sleep';
function GetLastOSError: Integer; external name 'ps_os_error';
function SysErrorMessage(Code: Integer): string; external name 'ps_os_message';
procedure RaiseLastOSError;
function FileCreate(const Name: string; Rights: Integer = &666): THandle; overload;
function FileCreate(const Name: string; Share, Rights: Integer): THandle; overload; external name 'ps_file_create';
function FileOpen(const Name: string; Mode: Integer): THandle; external name 'ps_file_open';
function FileTruncate(Handle: THandle; Size: Int64): Boolean; external name 'ps_file_truncate';
function FileFlush(Handle: THandle): Boolean; external name 'ps_file_flush';
function FileGetAttr(const Name: string): Integer; external name 'ps_file_attributes';
procedure FileClose(Handle: THandle); external name 'ps_file_close';
function FileRead(Handle: THandle; var Buffer; Count: Integer): Integer; external name 'ps_file_read';
function FileWrite(Handle: THandle; const Buffer; Count: Integer): Integer; external name 'ps_file_write';
function FileSeek(Handle: THandle; Offset: Int64; Origin: Integer): Int64; external name 'ps_file_seek';
function FileAge(const Name: string): Int64; external name 'ps_file_age';
function FileExists(const Name: string): Boolean; external name 'ps_file_exists';
function RenameFile(const OldName,NewName: string): Boolean; external name 'ps_rename_file';
function DeleteFile(const Name: string): Boolean; external name 'ps_delete_file';
function GetCurrentDir: string; external name 'ps_current_dir';
function SetCurrentDir(const Path: string): Boolean; external name 'ps_set_current_dir';
function CreateDir(const Path: string): Boolean; external name 'ps_create_dir';
function RemoveDir(const Path: string): Boolean; external name 'ps_remove_dir';
function DirectoryExists(const Path: string): Boolean; external name 'ps_directory_exists';
function ExpandFileName(const Path: string): string; external name 'ps_expand_file_name';
function IncludeTrailingPathDelimiter(const Path: string): string;
function ExcludeTrailingPathDelimiter(const Path: string): string;
function ExtractFilePath(const Path: string): string;
function ExtractFileDir(const Path: string): string;
function ExtractFileDrive(const Path: string): string;
function ExtractFileName(const Path: string): string;
function ExtractFileExt(const Path: string): string;
function ChangeFileExt(const Path,Extension: string): string;
function ForceDirectories(const Path: string): Boolean;
function GetTempDir(Global: Boolean = False): string;
function GetUserDir: string;
function FindFirst(const Pattern: string; Attr: Integer; out Entry: TSearchRec): Integer; overload;
function FindNext(var Entry: TSearchRec): Integer; overload;
procedure FindClose(var Entry: TSearchRec); overload;
function FindFirst(const Pattern: UnicodeString; Attr: Integer; out Entry: TUnicodeSearchRec): Integer; overload;
function FindNext(var Entry: TUnicodeSearchRec): Integer; overload;
procedure FindClose(var Entry: TUnicodeSearchRec); overload;
function Now: TDateTime; external name 'ps_now';
function Date: TDateTime;
function Time: TDateTime;
function IsLeapYear(Year: Word): Boolean;
function TryEncodeDate(Year,Month,Day: Word; out Value: TDateTime): Boolean; external name 'ps_try_date';
function EncodeDate(Year,Month,Day: Word): TDateTime;
function TryEncodeTime(Hour,Minute,Second,MS: Word; out Value: TDateTime): Boolean;
function EncodeTime(Hour,Minute,Second,MS: Word): TDateTime;
function ComposeDateTime(DatePart,TimePart: TDateTime): TDateTime;
procedure ReplaceDate(var Value: TDateTime; const NewDate: TDateTime);
procedure ReplaceTime(var Value: TDateTime; NewTime: TDateTime);
procedure IncAMonth(var Year,Month,Day: Word; Count: Integer = 1);
function IncMonth(const Value: TDateTime; Count: Integer = 1): TDateTime;
procedure DecodeDate(Value: TDateTime; out Year,Month,Day: Word); external name 'ps_decode_date';
procedure DecodeTime(Value: TDateTime; out Hour,Minute,Second,MS: Word); external name 'ps_decode_time';
function DayOfWeek(Value: TDateTime): Word; external name 'ps_day_of_week';
function FormatDateTime(const Fmt: string; Value: TDateTime): string; external name 'ps_date_format';
procedure DateTimeToString(out S: string; const Fmt: string; Value: TDateTime);
function DateTimeToStr(Value: TDateTime): string;
function DateToStr(Value: TDateTime): string;
function TimeToStr(Value: TDateTime): string;
procedure GetLocalTime(out T: TSystemTime);
implementation
function FormatFloatValue(Value: Double; Style,Precision,Digits: Integer; Sep: Char): string;
  external name 'ps_format_float';
function TryFloat(const S: string; out Value: Double; Sep: Char): Boolean; external name 'ps_try_float';
function LocalTimestamp(Seconds: Int64; UTC: Boolean): TDateTime; external name 'ps_unix_to_date';
function OpenSearch(const Pattern: string; Attr: Integer): Pointer; external name 'ps_find_open';
function NextSearch(Handle: Pointer; out Name: string; out Attr: Integer;
                    out Size,Modified: Int64): Integer; external name 'ps_find_next';
procedure CloseSearch(Handle: Pointer); external name 'ps_find_close';
function TryFormat(const Fmt: string; const Args: array of const; out S: string): Boolean;
  external name 'ps_try_format';
var
  StandardDefault, StandardUTF8, StandardUnicode, StandardBE, Standard1251, Standard1252: Pointer;
class function TEncoding.GetEncoding(CodePage: Integer): TEncoding;
begin
  if CodePage = 0 then CodePage := DefaultSystemCodePage;
  case CodePage of
    65001, 1200, 1201, 1251, 1252: ;
    else raise EEncodingError.Create('Unsupported code page')
  end;
  Result := TEncoding.Create;
  Result.FCodePage := CodePage
end;
class function TEncoding.IsStandardEncoding(E: TEncoding): Boolean;
begin Result := (E <> nil) and E.FStandard end;

{ Publish immutable shared encodings only when requested. }
function StandardEncoding(var Slot: Pointer; Code: Integer): TEncoding;
var Existing: Pointer;
begin
  Result := TEncoding(InterlockedCompareExchange(Slot,nil,nil));
  if Result <> nil then Exit;
  Result := TEncoding.GetEncoding(Code);
  Result.FStandard := True;
  Existing := InterlockedCompareExchange(Slot,Pointer(Result),nil);
  if Existing <> nil then begin
    Result.Free;
    Result := TEncoding(Existing)
  end
end;
class function TEncoding.Default: TEncoding;
begin
  case DefaultSystemCodePage of
    1251: Result := StandardEncoding(Standard1251,1251);
    1252: Result := StandardEncoding(Standard1252,1252);
    0, 65001: Result := StandardEncoding(StandardDefault,65001);
    else raise EEncodingError.Create('Unsupported default code page')
  end
end;
class function TEncoding.UTF8: TEncoding;
begin Result := StandardEncoding(StandardUTF8,65001) end;
class function TEncoding.Unicode: TEncoding;
begin Result := StandardEncoding(StandardUnicode,1200) end;
class function TEncoding.BigEndianUnicode: TEncoding;
begin Result := StandardEncoding(StandardBE,1201) end;

function TEncoding.GetPreamble: TBytes;
begin
  case FCodePage of
    65001: begin SetLength(Result,3); Result[0] := $EF; Result[1] := $BB; Result[2] := $BF end;
    1200: begin SetLength(Result,2); Result[0] := $FF; Result[1] := $FE end;
    1201: begin SetLength(Result,2); Result[0] := $FE; Result[1] := $FF end
  end
end;
function TEncoding.GetBytes(const S: UnicodeString): TBytes;
var I: Integer;
begin
  if (FCodePage <> 1200) and (FCodePage <> 1201) then Exit(GetAnsiBytes(UTF8Encode(S)));
  SetLength(Result,2*Length(S));
  if FCodePage = 1200 then begin
    if Length(S) > 0 then Move(S[1],Result[0],Length(Result))
  end else
    for I := 1 to Length(S) do begin
      Result[2*I-2] := Ord(S[I]) shr 8;
      Result[2*I-1] := Byte(Ord(S[I]))
    end
end;
function TEncoding.GetAnsiBytes(const S: AnsiString): TBytes;
var A: AnsiString;
begin
  if (FCodePage = 1200) or (FCodePage = 1201) then Exit(GetBytes(UnicodeString(S)));
  A := S;
  SetCodePage(A,FCodePage,True);
  SetLength(Result,Length(A));
  if Length(A) > 0 then Move(A[1],Result[0],Length(A))
end;

procedure CheckByteRange(const B: TBytes; Index, Count: Integer);
begin
  if (Index < 0) or (Count < 0) or (Index > Length(B)) or (Count > Length(B)-Index) then
    raise EEncodingError.Create('Byte range outside array')
end;
function TEncoding.Decode(const B: TBytes; Index, Count: Integer): AnsiString;
begin
  CheckByteRange(B,Index,Count);
  if Count = 0 then Exit('');
  SetString(Result,PAnsiChar(@B[Index]),Count);
  SetCodePage(Result,FCodePage,False)
end;
function TEncoding.GetString(const B: TBytes): UnicodeString;
begin Result := GetString(B,0,Length(B)) end;
function TEncoding.GetString(const B: TBytes; Index, Count: Integer): UnicodeString;
var I: Integer;
begin
  if (FCodePage <> 1200) and (FCodePage <> 1201) then Exit(UnicodeString(Decode(B,Index,Count)));
  CheckByteRange(B,Index,Count);
  SetLength(Result,Count div 2);
  if FCodePage = 1200 then begin
    if Count >= 2 then Move(B[Index],Result[1],2*Length(Result))
  end else
    for I := 1 to Length(Result) do
      Result[I] := WideChar(Word(B[Index+2*I-2]) shl 8 or B[Index+2*I-1])
end;
function TEncoding.GetAnsiString(const B: TBytes): AnsiString;
begin Result := GetAnsiString(B,0,Length(B)) end;
function TEncoding.GetAnsiString(const B: TBytes; Index, Count: Integer): AnsiString;
begin
  if (FCodePage = 1200) or (FCodePage = 1201) then Result := UTF8Encode(GetString(B,Index,Count))
  else Result := Decode(B,Index,Count);
  SetCodePage(Result,DefaultSystemCodePage,True)
end;

constructor Exception.Create(const Msg: string);
begin
  inherited Create;
  Message := Msg
end;
constructor Exception.CreateFmt(const Fmt: string; const Args: array of const);
begin
  inherited Create;
  Message := Format(Fmt,Args)
end;
procedure Abort;
begin raise EAbort.Create('Operation aborted') end;
procedure OutOfMemoryError;
begin raise EOutOfMemory.Create('Out of memory') end;
procedure FreeAndNil(var Obj);
var Old: TObject;
begin
  Old := TObject(Obj);
  Pointer(Obj) := nil;
  Old.Free
end;
function Format(const Fmt: string; const Args: array of const): string;
begin
  if not TryFormat(Fmt,Args,Result) then
    raise EConvertError.Create('Invalid format string or argument')
end;
function UnicodeFormat(const Fmt: UnicodeString; const Args: array of const): UnicodeString;
begin Result := UnicodeString(Format(string(Fmt),Args)) end;
function FloatToStr(Value: Double): string;
begin Result := FormatFloatValue(Value,0,15,0,DecimalSeparator) end;
function FloatToStrF(Value: Double; Style: TFloatFormat; Precision,Digits: Integer): string;
begin Result := FormatFloatValue(Value,Ord(Style),Precision,Digits,DecimalSeparator) end;
function TryStrToFloat(const S: string; out Value: Double): Boolean;
begin Result := TryFloat(S,Value,DecimalSeparator) end;
function BoolToStr(Value: Boolean; UseBoolStrs: Boolean): string;
begin
  if UseBoolStrs then begin
    if Value then Result := 'True' else Result := 'False'
  end else if Value then Result := '-1' else Result := '0'
end;
function StrToInt(const S: string): Integer;
begin
  if not TryStrToInt(S,Result) then raise EConvertError.Create('Invalid integer: ' + S)
end;
function StrToInt64(const S: string): Int64;
begin
  if not TryStrToInt64(S,Result) then raise EConvertError.Create('Invalid integer: ' + S)
end;
function StrToFloat(const S: string): Double;
begin
  if not TryStrToFloat(S,Result) then raise EConvertError.Create('Invalid float: ' + S)
end;
function StrToIntDef(const S: string; Default: Integer): Integer;
begin if not TryStrToInt(S,Result) then Result := Default end;
function StrToInt64Def(const S: string; Default: Int64): Int64;
begin if not TryStrToInt64(S,Result) then Result := Default end;
function StrToQWordDef(const S: string; Default: QWord): QWord;
begin if not TryStrToQWord(S,Result) then Result := Default end;
function StrToFloatDef(const S: string; Default: Double): Double;
begin if not TryStrToFloat(S,Result) then Result := Default end;
function StrToFloatDef(const S: string; Default: Double; const Settings: TFormatSettings): Double;
begin if not TryFloat(S,Result,Settings.DecimalSeparator) then Result := Default end;
class function TStringHelper.Join(const Separator: string; const Values: array of string): string;
begin Result := Join(Separator,Values,0,Length(Values)) end;
class function TStringHelper.Join(const Separator: string; const Values: array of string; StartIndex, Count: SizeInt): string;
var I, N, P, SepLen: SizeInt;
begin
  if Count = 0 then Exit('');
  if (StartIndex < 0) or (StartIndex > Length(Values)) or (Count < 0) then
    raise ERangeError.Create('Range check error');
  if Count > Length(Values)-StartIndex then Count := Length(Values)-StartIndex;
  if Count = 0 then Exit('');
  if Count = 1 then Exit(Values[StartIndex]);
  SepLen := Length(Separator);
  if SepLen > High(SizeInt) div (Count-1) then raise EOutOfMemory.Create('String too long');
  N := (Count-1)*SepLen;
  for I := StartIndex to StartIndex+Count-1 do begin
    if Length(Values[I]) > High(SizeInt)-N then raise EOutOfMemory.Create('String too long');
    Inc(N,Length(Values[I]))
  end;
  SetLength(Result,N);
  P := 1;
  for I := StartIndex to StartIndex+Count-1 do begin
    if (I > StartIndex) and (SepLen > 0) then begin
      Move(Separator[1],Result[P],SepLen);
      Inc(P,SepLen)
    end;
    N := Length(Values[I]);
    if N > 0 then begin
      Move(Values[I][1],Result[P],N);
      Inc(P,N)
    end
  end
end;
function StrPas(P: PAnsiChar): AnsiString;
begin Result := P end;
function StrPas(P: PWideChar): UnicodeString;
begin Result := P end;
function SameText(const A,B: string): Boolean;
begin Result := CompareText(A,B) = 0 end;
function AnsiLowerCase(const S: string): string;
begin Result := UTF8Encode(WideLowerCase(UTF8Decode(S))) end;
function AnsiUpperCase(const S: string): string;
begin Result := UTF8Encode(WideUpperCase(UTF8Decode(S))) end;
function SameStr(const A,B: string): Boolean;
begin Result := A = B end;
function StringReplace(const S,OldPattern,NewPattern: string; Flags: TReplaceFlags): string;
var Haystack, Needle: string; I,Start: Integer;
begin
  if Length(OldPattern) = 0 then Exit(S);
  Haystack := S;
  Needle := OldPattern;
  if rfIgnoreCase in Flags then begin
    Haystack := UpperCase(S);
    Needle := UpperCase(OldPattern)
  end;
  Result := '';
  Start := 1;
  repeat
    I := Pos(Needle,Haystack,Start);
    if I = 0 then Break;
    Result := Result + Copy(S,Start,I-Start) + NewPattern;
    Start := I + Length(OldPattern)
  until not (rfReplaceAll in Flags);
  Result := Result + Copy(S,Start,Length(S))
end;
function UnicodeStringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags): UnicodeString;
var Haystack, Needle: UnicodeString; I,Start: SizeInt;
begin
  if Length(OldPattern) = 0 then Exit(S);
  Haystack := S;
  Needle := OldPattern;
  if rfIgnoreCase in Flags then begin
    Haystack := UnicodeUpperCase(S);
    Needle := UnicodeUpperCase(OldPattern)
  end;
  Result := '';
  Start := 1;
  repeat
    I := Pos(Needle,Haystack,Start);
    if I = 0 then Break;
    Result := Result + Copy(S,Start,I-Start) + NewPattern;
    Start := I + Length(OldPattern)
  until not (rfReplaceAll in Flags);
  Result := Result + Copy(S,Start,Length(S))
end;
function WideStringReplace(const S,OldPattern,NewPattern: WideString; Flags: TReplaceFlags): WideString;
begin Result := UnicodeStringReplace(S,OldPattern,NewPattern,Flags) end;
function LastDelimiter(const Delimiters,S: string): Integer;
var I,J: Integer;
begin
  for I := Length(S) downto 1 do
    for J := 1 to Length(Delimiters) do
      if S[I] = Delimiters[J] then Exit(I);
  Result := 0
end;
procedure RaiseLastOSError;
begin raise EOSError.Create(SysErrorMessage(GetLastOSError)) end;
function FileCreate(const Name: string; Rights: Integer): THandle;
begin Result := FileCreate(Name,fmShareDenyNone,Rights) end;
function IncludeTrailingPathDelimiter(const Path: string): string;
begin
  Result := Path;
  if (Length(Path) > 0) and (Path[Length(Path)] <> '/') then Result := Path + '/'
end;
function ExcludeTrailingPathDelimiter(const Path: string): string;
begin
  Result := Path;
  if (Length(Path) > 0) and (Path[Length(Path)] = '/') then Result := Copy(Path,1,Length(Path)-1)
end;
function ExtractFilePath(const Path: string): string;
begin Result := Copy(Path,1,LastDelimiter('/',Path)) end;
function ExtractFileDir(const Path: string): string;
begin
  Result := ExtractFilePath(Path);
  if Length(Result) > 1 then Result := ExcludeTrailingPathDelimiter(Result)
end;
function ExtractFileDrive(const Path: string): string;
var I: Integer;
begin
  Result := '';
  if Length(Path)<2 then Exit;
  if Path[2]=':' then Exit(Copy(Path,1,2));
  if (Path[1]<>'/') or (Path[2]<>'/') then Exit;
  I := 3;
  while (I<=Length(Path)) and (Path[I]<>'/') do Inc(I);
  Inc(I);
  while (I<=Length(Path)) and (Path[I]<>'/') do Inc(I);
  Result := Copy(Path,1,I-1)
end;
function ExtractFileName(const Path: string): string;
begin Result := Copy(Path,LastDelimiter('/',Path)+1,Length(Path)) end;
function ExtractFileExt(const Path: string): string;
var I: Integer;
begin
  I := LastDelimiter('./',Path);
  if (I > 0) and (Path[I] = '.') then Result := Copy(Path,I,Length(Path))
  else Result := ''
end;
function ChangeFileExt(const Path,Extension: string): string;
begin Result := Copy(Path,1,Length(Path)-Length(ExtractFileExt(Path))) + Extension end;
function ForceDirectories(const Path: string): Boolean;
var Parent: string;
begin
  if DirectoryExists(Path) then Exit(True);
  if Path = '' then Exit(False);
  Parent := ExtractFileDir(ExcludeTrailingPathDelimiter(Path));
  if (Parent <> '') and (Parent <> Path) and not ForceDirectories(Parent) then Exit(False);
  Result := CreateDir(Path) or DirectoryExists(Path)
end;
function GetTempDir(Global: Boolean): string;
begin
  Result := '';
  if not Global then Result := GetEnvironmentVariable('TMPDIR');
  if Result = '' then Result := '/tmp';
  Result := IncludeTrailingPathDelimiter(Result)
end;
function GetUserDir: string;
begin Result := IncludeTrailingPathDelimiter(GetEnvironmentVariable('HOME')) end;
function FindFirst(const Pattern: string; Attr: Integer; out Entry: TSearchRec): Integer;
begin
  Entry.FindHandle := OpenSearch(Pattern,Attr);
  Result := FindNext(Entry);
  if Result <> 0 then FindClose(Entry)
end;
function FindNext(var Entry: TSearchRec): Integer;
begin
  Result := NextSearch(Entry.FindHandle,Entry.Name,Entry.Attr,Entry.Size,Entry.Time);
  if Result=0 then Entry.TimeStamp := LocalTimestamp(Entry.Time,False)
end;
procedure FindClose(var Entry: TSearchRec);
begin CloseSearch(Entry.FindHandle); Entry.FindHandle := nil end;
function FindFirst(const Pattern: UnicodeString; Attr: Integer; out Entry: TUnicodeSearchRec): Integer;
begin
  Entry.FindHandle := OpenSearch(UTF8Encode(Pattern),Attr);
  Result := FindNext(Entry);
  if Result <> 0 then FindClose(Entry)
end;
function FindNext(var Entry: TUnicodeSearchRec): Integer;
var Name: UTF8String;
begin
  Result := NextSearch(Entry.FindHandle,Name,Entry.Attr,Entry.Size,Entry.Time);
  if Result=0 then begin
    Entry.Name := UTF8Decode(Name);
    Entry.TimeStamp := LocalTimestamp(Entry.Time,False)
  end
end;
procedure FindClose(var Entry: TUnicodeSearchRec);
begin CloseSearch(Entry.FindHandle); Entry.FindHandle := nil end;
function Date: TDateTime;
begin Result := Trunc(Now) end;
function Time: TDateTime;
begin Result := Frac(Now) end;
function IsLeapYear(Year: Word): Boolean;
begin Result := (Year mod 4=0) and ((Year mod 100<>0) or (Year mod 400=0)) end;
function EncodeDate(Year,Month,Day: Word): TDateTime;
begin
  if not TryEncodeDate(Year,Month,Day,Result) then raise EConvertError.Create('Invalid date')
end;
function TryEncodeTime(Hour,Minute,Second,MS: Word; out Value: TDateTime): Boolean;
begin
  Result := (Hour<24) and (Minute<60) and (MS<1000) and
    ((Second<60) or ((Hour=23) and (Minute=59) and (Second=60)));
  if Result then Value := (((Hour*60+Minute)*60+Second)*1000+MS)/MSecsPerDay
end;
function EncodeTime(Hour,Minute,Second,MS: Word): TDateTime;
begin
  if not TryEncodeTime(Hour,Minute,Second,MS,Result) then raise EConvertError.Create('Invalid time')
end;
function ComposeDateTime(DatePart,TimePart: TDateTime): TDateTime;
begin
  Result := Trunc(DatePart);
  if DatePart<0 then Result := Result-Abs(Frac(TimePart))
  else Result := Result+Abs(Frac(TimePart))
end;
procedure ReplaceDate(var Value: TDateTime; const NewDate: TDateTime);
begin Value := ComposeDateTime(NewDate,Value) end;
procedure ReplaceTime(var Value: TDateTime; NewTime: TDateTime);
begin Value := ComposeDateTime(Value,NewTime) end;
procedure IncAMonth(var Year,Month,Day: Word; Count: Integer);
var Index: Int64; Last: Word;
begin
  Index := (Int64(Year)-1)*12+Month-1+Count;
  if (Index<0) or (Index>=9999*12) then raise EConvertError.Create('Invalid date');
  Year := Index div 12+1;
  Month := Index mod 12+1;
  Last := MonthDays[IsLeapYear(Year)][Month];
  if Day>Last then Day := Last
end;
function IncMonth(const Value: TDateTime; Count: Integer): TDateTime;
var Y,M,D: Word;
begin
  DecodeDate(Value,Y,M,D);
  IncAMonth(Y,M,D,Count);
  Result := ComposeDateTime(EncodeDate(Y,M,D),Value)
end;
function DateTimeToStr(Value: TDateTime): string;
begin Result := FormatDateTime('yyyy-mm-dd hh:nn:ss',Value) end;
procedure DateTimeToString(out S: string; const Fmt: string; Value: TDateTime);
begin S := FormatDateTime(Fmt,Value) end;
function DateToStr(Value: TDateTime): string;
begin Result := FormatDateTime('yyyy-mm-dd',Value) end;
function TimeToStr(Value: TDateTime): string;
begin Result := FormatDateTime('hh:nn:ss',Value) end;
procedure GetLocalTime(out T: TSystemTime);
var Value: TDateTime;
begin
  Value := Now;
  DecodeDate(Value,T.Year,T.Month,T.Day);
  DecodeTime(Value,T.Hour,T.Minute,T.Second,T.MilliSecond);
  T.DayOfWeek := DayOfWeek(Value)-1
end;
function SysBackTraceStr(Address: Pointer): ShortString;
begin Result := '$'+IntToHex(PtrUInt(Address),2*SizeOf(Pointer)) end;
initialization
  BackTraceStrFunc := @SysBackTraceStr;
  DefaultFormatSettings.DecimalSeparator := '.';
  DefaultFormatSettings.ThousandSeparator := ',';
finalization
  TEncoding(StandardDefault).Free;
  TEncoding(StandardUTF8).Free;
  TEncoding(StandardUnicode).Free;
  TEncoding(StandardBE).Free;
  TEncoding(Standard1251).Free;
  TEncoding(Standard1252).Free;
end.
)pas";

    if (name == "dateutils") return R"pas(
unit DateUtils;
interface
uses SysUtils;
const
  UnixEpoch = SysUtils.UnixEpoch;
  DaysPerWeek = 7; WeeksPerFortnight = 2; MonthsPerYear = 12;
  YearsPerDecade = 10; YearsPerCentury = 100; YearsPerMillennium = 1000;
  DayMonday = 1; DayTuesday = 2; DayWednesday = 3; DayThursday = 4;
  DayFriday = 5; DaySaturday = 6; DaySunday = 7;
  MonthJanuary = 1; MonthFebruary = 2; MonthMarch = 3; MonthApril = 4;
  MonthMay = 5; MonthJune = 6; MonthJuly = 7; MonthAugust = 8;
  MonthSeptember = 9; MonthOctober = 10; MonthNovember = 11; MonthDecember = 12;
  OneHour = 1/HoursPerDay;
  OneMinute = 1/MinsPerDay;
  OneSecond = 1/SecsPerDay;
  OneMilliSecond = 1/MSecsPerDay;
  DaysPerYear: array[Boolean] of Word = (365,366);
  DateTimeEpsilon = 1E-10;
  ApproxDaysPerYear = 365.25;
  ApproxDaysPerMonth = 30.4375;
  RecodeLeaveFieldAsIs = High(Word);
function CompareDateTime(A,B: TDateTime): Integer; external name 'ps_compare_date';
function DateTimeToUnix(Value: TDateTime; InputIsUTC: Boolean = True): Int64; external name 'ps_date_to_unix';
function UnixToDateTime(Seconds: Int64; ReturnUTC: Boolean = True): TDateTime; external name 'ps_unix_to_date';
function DateOf(const Value: TDateTime): TDateTime;
function TimeOf(const Value: TDateTime): TDateTime;
function Today: TDateTime;
function Yesterday: TDateTime;
function Tomorrow: TDateTime;
function IsToday(const Value: TDateTime): Boolean;
function IsSameDay(const A,B: TDateTime): Boolean;
function IsSameMonth(const A,B: TDateTime): Boolean;
function IsAM(const Value: TDateTime): Boolean;
function IsPM(const Value: TDateTime): Boolean;

function TryEncodeDateTime(Y,M,D,H,N,S,MS: Word; out Value: TDateTime): Boolean;
function EncodeDateTime(Y,M,D,H,N,S,MS: Word): TDateTime;
procedure DecodeDateTime(const Value: TDateTime; out Y,M,D,H,N,S,MS: Word);
function DaysInAMonth(Y,M: Word): Word;
function DaysInMonth(const Value: TDateTime): Word;
function DaysInAYear(Y: Word): Word;
function DaysInYear(const Value: TDateTime): Word;
function IsInLeapYear(const Value: TDateTime): Boolean;
function IsValidDate(Y,M,D: Word): Boolean;
function IsValidTime(H,N,S,MS: Word): Boolean;
function IsValidDateTime(Y,M,D,H,N,S,MS: Word): Boolean;
function IsValidDateDay(Y,Ordinal: Word): Boolean;
function TryEncodeDateDay(Y,Ordinal: Word; out Value: TDateTime): Boolean;
function EncodeDateDay(Y,Ordinal: Word): TDateTime;
procedure DecodeDateDay(const Value: TDateTime; out Y,Ordinal: Word);
function DayOfTheYear(const Value: TDateTime): Word;
function DayOfTheWeek(const Value: TDateTime): Word;

function WeeksInAYear(Y: Word): Word;
function WeeksInYear(const Value: TDateTime): Word;
function IsValidDateWeek(Y,Week,Weekday: Word): Boolean;
function TryEncodeDateWeek(Y,Week: Word; out Value: TDateTime; Weekday: Word = 1): Boolean;
function EncodeDateWeek(Y,Week: Word; Weekday: Word = 1): TDateTime;
procedure DecodeDateWeek(const Value: TDateTime; out Y,Week,Weekday: Word);
function WeekOfTheYear(const Value: TDateTime; out Y: Word): Word; overload;
function WeekOfTheYear(const Value: TDateTime): Word; overload;
function WeekOf(const Value: TDateTime): Word;

function IsValidDateMonthWeek(Y,M,Week,Weekday: Word): Boolean;
function TryEncodeDateMonthWeek(Y,M,Week,Weekday: Word; out Value: TDateTime): Boolean;
function EncodeDateMonthWeek(Y,M,Week,Weekday: Word): TDateTime;
procedure DecodeDateMonthWeek(const Value: TDateTime; out Y,M,Week,Weekday: Word);
function WeekOfTheMonth(const Value: TDateTime; out Y,M: Word): Word; overload;
function WeekOfTheMonth(const Value: TDateTime): Word; overload;
function NthDayOfWeek(const Value: TDateTime): Word;
procedure DecodeDayOfWeekInMonth(const Value: TDateTime; out Y,M,Nth,Weekday: Word);
function TryEncodeDayOfWeekInMonth(Y,M,Nth,Weekday: Word; out Value: TDateTime): Boolean;
function EncodeDayOfWeekInMonth(Y,M,Nth,Weekday: Word): TDateTime;
function PreviousDayOfWeek(Weekday: Word): Word;

function YearOf(const Value: TDateTime): Word;
function MonthOf(const Value: TDateTime): Word;
function DayOf(const Value: TDateTime): Word;
function HourOf(const Value: TDateTime): Word;
function MinuteOf(const Value: TDateTime): Word;
function SecondOf(const Value: TDateTime): Word;
function MilliSecondOf(const Value: TDateTime): Word;

function StartOfAYear(Y: Word): TDateTime;
function EndOfAYear(Y: Word): TDateTime;
function StartOfAMonth(Y,M: Word): TDateTime;
function EndOfAMonth(Y,M: Word): TDateTime;
function StartOfAWeek(Y,Week: Word; Weekday: Word = 1): TDateTime;
function EndOfAWeek(Y,Week: Word; Weekday: Word = 7): TDateTime;
function StartOfADay(Y,M,D: Word): TDateTime; overload;
function StartOfADay(Y,Ordinal: Word): TDateTime; overload;
function EndOfADay(Y,M,D: Word): TDateTime; overload;
function EndOfADay(Y,Ordinal: Word): TDateTime; overload;
function StartOfTheYear(const Value: TDateTime): TDateTime;
function EndOfTheYear(const Value: TDateTime): TDateTime;
function StartOfTheMonth(const Value: TDateTime): TDateTime;
function EndOfTheMonth(const Value: TDateTime): TDateTime;
function StartOfTheWeek(const Value: TDateTime): TDateTime;
function EndOfTheWeek(const Value: TDateTime): TDateTime;
function StartOfTheDay(const Value: TDateTime): TDateTime;
function EndOfTheDay(const Value: TDateTime): TDateTime;

function MonthOfTheYear(const Value: TDateTime): Word;
function DayOfTheMonth(const Value: TDateTime): Word;
function HourOfTheDay(const Value: TDateTime): Word;
function MinuteOfTheHour(const Value: TDateTime): Word;
function SecondOfTheMinute(const Value: TDateTime): Word;
function MilliSecondOfTheSecond(const Value: TDateTime): Word;
function MilliSecondOfTheDay(const Value: TDateTime): LongWord;
function MinuteOfTheDay(const Value: TDateTime): Word;
function SecondOfTheDay(const Value: TDateTime): LongWord;
function SecondOfTheHour(const Value: TDateTime): Word;
function MilliSecondOfTheHour(const Value: TDateTime): LongWord;
function MilliSecondOfTheMinute(const Value: TDateTime): LongWord;
function HourOfTheWeek(const Value: TDateTime): Word;
function MinuteOfTheWeek(const Value: TDateTime): Word;
function SecondOfTheWeek(const Value: TDateTime): LongWord;
function MilliSecondOfTheWeek(const Value: TDateTime): LongWord;
function HourOfTheMonth(const Value: TDateTime): Word;
function MinuteOfTheMonth(const Value: TDateTime): Word;
function SecondOfTheMonth(const Value: TDateTime): LongWord;
function MilliSecondOfTheMonth(const Value: TDateTime): LongWord;
function HourOfTheYear(const Value: TDateTime): Word;
function MinuteOfTheYear(const Value: TDateTime): LongWord;
function SecondOfTheYear(const Value: TDateTime): LongWord;
function MilliSecondOfTheYear(const Value: TDateTime): Int64;

function IncYear(const Value: TDateTime; Count: Integer = 1): TDateTime;
function IncWeek(const Value: TDateTime; Count: Integer = 1): TDateTime;
function IncDay(const Value: TDateTime; Count: Integer = 1): TDateTime; overload;
function IncDay(const Value: TDateTime; Count: Double): TDateTime; overload;
function IncHour(const Value: TDateTime; Count: Int64 = 1): TDateTime; overload;
function IncHour(const Value: TDateTime; Count: Double): TDateTime; overload;
function IncMinute(const Value: TDateTime; Count: Int64 = 1): TDateTime; overload;
function IncMinute(const Value: TDateTime; Count: Double): TDateTime; overload;
function IncSecond(const Value: TDateTime; Count: Int64 = 1): TDateTime; overload;
function IncSecond(const Value: TDateTime; Count: Double): TDateTime; overload;
function IncMilliSecond(const Value: TDateTime; Count: Int64 = 1): TDateTime; overload;
function IncMilliSecond(const Value: TDateTime; Count: Double): TDateTime; overload;

procedure PeriodBetween(const A,B: TDateTime; out Years,Months,Days: Word);
function YearsBetween(const A,B: TDateTime; Exact: Boolean = False): Integer;
function MonthsBetween(const A,B: TDateTime; Exact: Boolean = False): Integer;
function YearSpan(const A,B: TDateTime): Double;
function WithinPastYears(const A,B: TDateTime; Count: Integer): Boolean;
function MonthSpan(const A,B: TDateTime): Double;
function WithinPastMonths(const A,B: TDateTime; Count: Integer): Boolean;
function WeekSpan(const A,B: TDateTime): Double;
function WeeksBetween(const A,B: TDateTime): Integer;
function WithinPastWeeks(const A,B: TDateTime; Count: Integer): Boolean;
function DaySpan(const A,B: TDateTime): Double;
function DaysBetween(const A,B: TDateTime): Integer;
function WithinPastDays(const A,B: TDateTime; Count: Integer): Boolean;
function HourSpan(const A,B: TDateTime): Double;
function HoursBetween(const A,B: TDateTime): Int64;
function WithinPastHours(const A,B: TDateTime; Count: Int64): Boolean;
function MinuteSpan(const A,B: TDateTime): Double;
function MinutesBetween(const A,B: TDateTime): Int64;
function WithinPastMinutes(const A,B: TDateTime; Count: Int64): Boolean;
function SecondSpan(const A,B: TDateTime): Double;
function SecondsBetween(const A,B: TDateTime): Int64;
function WithinPastSeconds(const A,B: TDateTime; Count: Int64): Boolean;
function MilliSecondSpan(const A,B: TDateTime): Double;
function MilliSecondsBetween(const A,B: TDateTime): Int64;
function WithinPastMilliSeconds(const A,B: TDateTime; Count: Int64): Boolean;

function SameDateTime(const A,B: TDateTime): Boolean;
function SameDate(const A,B: TDateTime): Boolean;
function SameTime(const A,B: TDateTime): Boolean;
function CompareDate(const A,B: TDateTime): Integer;
function CompareTime(const A,B: TDateTime): Integer;
function DateTimeInRange(Value,First,Last: TDateTime; Inclusive: Boolean = True): Boolean;
function DateInRange(Value,First,Last: TDate; Inclusive: Boolean = True): Boolean;
function TimeInRange(Value,First,Last: TTime; Inclusive: Boolean = True): Boolean;

function TryRecodeDateTime(const Value: TDateTime; Y,M,D,H,N,S,MS: Word; out Changed: TDateTime): Boolean;
function RecodeDateTime(const Value: TDateTime; Y,M,D,H,N,S,MS: Word): TDateTime;
function RecodeDate(const Value: TDateTime; Y,M,D: Word): TDateTime;
function RecodeTime(const Value: TDateTime; H,N,S,MS: Word): TDateTime;
function RecodeYear(const Value: TDateTime; Field: Word): TDateTime;
function RecodeMonth(const Value: TDateTime; Field: Word): TDateTime;
function RecodeDay(const Value: TDateTime; Field: Word): TDateTime;
function RecodeHour(const Value: TDateTime; Field: Word): TDateTime;
function RecodeMinute(const Value: TDateTime; Field: Word): TDateTime;
function RecodeSecond(const Value: TDateTime; Field: Word): TDateTime;
function RecodeMilliSecond(const Value: TDateTime; Field: Word): TDateTime;

function UniversalTimeToLocal(Value: TDateTime; Offset: Integer): TDateTime; overload;
function UniversalTimeToLocal(Value: TDateTime): TDateTime; overload;
function LocalTimeToUniversal(Value: TDateTime; Offset: Integer): TDateTime; overload;
function LocalTimeToUniversal(Value: TDateTime): TDateTime; overload;

function DateToISO8601(const Value: TDateTime; InputIsUTC: Boolean = True): string;
function TryISOStrToDate(const Text: string; out Value: TDateTime): Boolean;
function TryISOStrToTime(const Text: string; out Value: TDateTime): Boolean;
function TryISOStrToDateTime(const Text: string; out Value: TDateTime): Boolean;
function TryISOTZStrToTZOffset(const Text: string; out Offset: Integer): Boolean;
function TryISO8601ToDate(const Text: string; out Value: TDateTime; out OffsetHours: Double; ReturnUTC: Boolean = True): Boolean; overload;
function TryISO8601ToDate(const Text: string; out Value: TDateTime; ReturnUTC: Boolean = True): Boolean; overload;
function ISO8601ToDate(const Text: string; ReturnUTC: Boolean = True): TDateTime;
function ISO8601ToDateDef(const Text: string; Default: TDateTime; ReturnUTC: Boolean = True): TDateTime;

implementation
function DateOf(const Value: TDateTime): TDateTime;
begin Result := Trunc(Value) end;
function TimeOf(const Value: TDateTime): TDateTime;
begin Result := Frac(Value) end;
function Today: TDateTime;
begin Result := Date end;
function Yesterday: TDateTime;
begin Result := Date-1 end;
function Tomorrow: TDateTime;
begin Result := Date+1 end;
function IsToday(const Value: TDateTime): Boolean;
begin Result := DateOf(Value)=Date end;
function IsSameDay(const A,B: TDateTime): Boolean;
begin Result := DateOf(A)=DateOf(B) end;
function IsSameMonth(const A,B: TDateTime): Boolean;
begin Result := StartOfTheMonth(A)=StartOfTheMonth(B) end;
function IsAM(const Value: TDateTime): Boolean;
begin Result := HourOf(Value)<12 end;
function IsPM(const Value: TDateTime): Boolean;
begin Result := HourOf(Value)>=12 end;

function TryEncodeDateTime(Y,M,D,H,N,S,MS: Word; out Value: TDateTime): Boolean;
var T: TDateTime;
begin
  Result := TryEncodeDate(Y,M,D,Value) and TryEncodeTime(H,N,S,MS,T);
  if Result then Value := ComposeDateTime(Value,T)
end;
function EncodeDateTime(Y,M,D,H,N,S,MS: Word): TDateTime;
begin
  if not TryEncodeDateTime(Y,M,D,H,N,S,MS,Result) then raise EConvertError.Create('Invalid date or time')
end;
procedure DecodeDateTime(const Value: TDateTime; out Y,M,D,H,N,S,MS: Word);
begin
  DecodeDate(Value,Y,M,D);
  DecodeTime(Value,H,N,S,MS)
end;
function DaysInAMonth(Y,M: Word): Word;
begin
  if (M<1) or (M>12) then raise EConvertError.Create('Invalid month');
  Result := MonthDays[IsLeapYear(Y)][M]
end;
function DaysInMonth(const Value: TDateTime): Word;
var Y,M,D: Word;
begin DecodeDate(Value,Y,M,D); Result := DaysInAMonth(Y,M) end;
function DaysInAYear(Y: Word): Word;
begin Result := DaysPerYear[IsLeapYear(Y)] end;
function DaysInYear(const Value: TDateTime): Word;
begin Result := DaysInAYear(YearOf(Value)) end;
function IsInLeapYear(const Value: TDateTime): Boolean;
begin Result := IsLeapYear(YearOf(Value)) end;
function IsValidDate(Y,M,D: Word): Boolean;
begin Result := (Y>=1) and (Y<=9999) and (M>=1) and (M<=12) and (D>=1) and (D<=DaysInAMonth(Y,M)) end;
function IsValidTime(H,N,S,MS: Word): Boolean;
begin
  // FPC accepts 24:00 as a boundary here, but TryEncodeTime requires a clock time.
  Result := ((H<24) and (N<60) and (S<60) and (MS<1000)) or
            ((H=24) and (N=0) and (S=0) and (MS=0))
end;
function IsValidDateTime(Y,M,D,H,N,S,MS: Word): Boolean;
begin Result := IsValidDate(Y,M,D) and IsValidTime(H,N,S,MS) end;
function IsValidDateDay(Y,Ordinal: Word): Boolean;
begin Result := (Y>=1) and (Y<=9999) and (Ordinal>=1) and (Ordinal<=DaysInAYear(Y)) end;
function TryEncodeDateDay(Y,Ordinal: Word; out Value: TDateTime): Boolean;
begin
  Result := IsValidDateDay(Y,Ordinal);
  if Result then Value := StartOfAYear(Y)+Ordinal-1
end;
function EncodeDateDay(Y,Ordinal: Word): TDateTime;
begin
  if not TryEncodeDateDay(Y,Ordinal,Result) then raise EConvertError.Create('Invalid day of year')
end;
procedure DecodeDateDay(const Value: TDateTime; out Y,Ordinal: Word);
begin Y := YearOf(Value); Ordinal := Trunc(Value)-Trunc(StartOfAYear(Y))+1 end;
function DayOfTheYear(const Value: TDateTime): Word;
var Y: Word;
begin DecodeDateDay(Value,Y,Result) end;
function DayOfTheWeek(const Value: TDateTime): Word;
begin Result := (DayOfWeek(Value)+5) mod 7+1 end;

function WeeksInAYear(Y: Word): Word;
var First: Word;
begin
  First := DayOfTheWeek(StartOfAYear(Y));
  Result := 52;
  if (First=DayThursday) or ((First=DayWednesday) and IsLeapYear(Y)) then Inc(Result)
end;
function WeeksInYear(const Value: TDateTime): Word;
begin Result := WeeksInAYear(YearOf(Value)) end;
function IsValidDateWeek(Y,Week,Weekday: Word): Boolean;
begin
  Result := (Y>=1) and (Y<=9999) and (Weekday>=1) and (Weekday<=7) and
            (Week>=1) and (Week<=WeeksInAYear(Y))
end;

// ISO weeks belong to the year of their Thursday. Week 1 contains January 4.
function FirstMonday(Y,M: Word): TDateTime;
begin Result := StartOfTheWeek(EncodeDate(Y,M,4)) end;
function TryEncodeDateWeek(Y,Week: Word; out Value: TDateTime; Weekday: Word): Boolean;
begin
  Result := IsValidDateWeek(Y,Week,Weekday);
  if Result then Value := FirstMonday(Y,1)+(Week-1)*7+Weekday-1
end;
function EncodeDateWeek(Y,Week: Word; Weekday: Word): TDateTime;
begin
  if not TryEncodeDateWeek(Y,Week,Result,Weekday) then raise EConvertError.Create('Invalid ISO week date')
end;
procedure DecodeDateWeek(const Value: TDateTime; out Y,Week,Weekday: Word);
var Monday: TDateTime;
begin
  Weekday := DayOfTheWeek(Value);
  Monday := DateOf(Value)-Weekday+1;
  Y := YearOf(Monday+3);
  Week := Trunc(Monday-FirstMonday(Y,1)) div 7+1
end;
function WeekOfTheYear(const Value: TDateTime; out Y: Word): Word;
var Weekday: Word;
begin DecodeDateWeek(Value,Y,Result,Weekday) end;
function WeekOfTheYear(const Value: TDateTime): Word;
var Y: Word;
begin Result := WeekOfTheYear(Value,Y) end;
function WeekOf(const Value: TDateTime): Word;
begin Result := WeekOfTheYear(Value) end;

function IsValidDateMonthWeek(Y,M,Week,Weekday: Word): Boolean;
begin
  Result := (Y>=1) and (Y<=9999) and (M>=1) and (M<=12) and (Week>=1) and (Week<=5)
            and (Weekday>=1) and (Weekday<=7)
end;
function TryEncodeDateMonthWeek(Y,M,Week,Weekday: Word; out Value: TDateTime): Boolean;
begin
  Result := IsValidDateMonthWeek(Y,M,Week,Weekday);
  if Result then Value := FirstMonday(Y,M)+(Week-1)*7+Weekday-1
end;
function EncodeDateMonthWeek(Y,M,Week,Weekday: Word): TDateTime;
begin
  if not TryEncodeDateMonthWeek(Y,M,Week,Weekday,Result) then raise EConvertError.Create('Invalid week of month')
end;
procedure DecodeDateMonthWeek(const Value: TDateTime; out Y,M,Week,Weekday: Word);
var D: Word;
begin
  Weekday := DayOfTheWeek(Value);
  DecodeDate(DateOf(Value)+4-Weekday,Y,M,D);
  Week := (D-1) div 7+1
end;
function WeekOfTheMonth(const Value: TDateTime; out Y,M: Word): Word;
var Weekday: Word;
begin DecodeDateMonthWeek(Value,Y,M,Result,Weekday) end;
function WeekOfTheMonth(const Value: TDateTime): Word;
var Y,M: Word;
begin Result := WeekOfTheMonth(Value,Y,M) end;
function NthDayOfWeek(const Value: TDateTime): Word;
begin Result := (DayOf(Value)-1) div 7+1 end;
procedure DecodeDayOfWeekInMonth(const Value: TDateTime; out Y,M,Nth,Weekday: Word);
var D: Word;
begin
  DecodeDate(Value,Y,M,D);
  Nth := (D-1) div 7+1;
  Weekday := DayOfTheWeek(Value)
end;
function TryEncodeDayOfWeekInMonth(Y,M,Nth,Weekday: Word; out Value: TDateTime): Boolean;
var D: Word;
begin
  if not IsValidDateMonthWeek(Y,M,Nth,Weekday) then Exit(False);
  D := (Weekday+7-DayOfTheWeek(StartOfAMonth(Y,M))) mod 7+1+(Nth-1)*7;
  Result := TryEncodeDate(Y,M,D,Value)
end;
function EncodeDayOfWeekInMonth(Y,M,Nth,Weekday: Word): TDateTime;
begin
  if not TryEncodeDayOfWeekInMonth(Y,M,Nth,Weekday,Result) then raise EConvertError.Create('Invalid weekday in month')
end;
function PreviousDayOfWeek(Weekday: Word): Word;
begin
  if (Weekday<1) or (Weekday>7) then raise EConvertError.Create('Invalid weekday');
  Result := (Weekday+5) mod 7+1
end;

function YearOf(const Value: TDateTime): Word;
var M,D: Word;
begin DecodeDate(Value,Result,M,D) end;
function MonthOf(const Value: TDateTime): Word;
var Y,D: Word;
begin DecodeDate(Value,Y,Result,D) end;
function DayOf(const Value: TDateTime): Word;
var Y,M: Word;
begin DecodeDate(Value,Y,M,Result) end;
function HourOf(const Value: TDateTime): Word;
var N,S,MS: Word;
begin DecodeTime(Value,Result,N,S,MS) end;
function MinuteOf(const Value: TDateTime): Word;
var H,S,MS: Word;
begin DecodeTime(Value,H,Result,S,MS) end;
function SecondOf(const Value: TDateTime): Word;
var H,N,MS: Word;
begin DecodeTime(Value,H,N,Result,MS) end;
function MilliSecondOf(const Value: TDateTime): Word;
var H,N,S: Word;
begin DecodeTime(Value,H,N,S,Result) end;

function StartOfAYear(Y: Word): TDateTime;
begin Result := EncodeDate(Y,1,1) end;
function EndOfAYear(Y: Word): TDateTime;
begin Result := EndOfADay(Y,12,31) end;
function StartOfAMonth(Y,M: Word): TDateTime;
begin Result := EncodeDate(Y,M,1) end;
function EndOfAMonth(Y,M: Word): TDateTime;
begin Result := EndOfADay(Y,M,DaysInAMonth(Y,M)) end;
function StartOfAWeek(Y,Week: Word; Weekday: Word): TDateTime;
begin Result := EncodeDateWeek(Y,Week,Weekday) end;
function EndOfAWeek(Y,Week: Word; Weekday: Word): TDateTime;
begin Result := EndOfTheDay(EncodeDateWeek(Y,Week,Weekday)) end;
function StartOfADay(Y,M,D: Word): TDateTime;
begin Result := EncodeDate(Y,M,D) end;
function StartOfADay(Y,Ordinal: Word): TDateTime;
begin Result := EncodeDateDay(Y,Ordinal) end;
function EndOfADay(Y,M,D: Word): TDateTime;
begin Result := EncodeDateTime(Y,M,D,23,59,59,999) end;
function EndOfADay(Y,Ordinal: Word): TDateTime;
begin Result := EndOfTheDay(EncodeDateDay(Y,Ordinal)) end;
function StartOfTheYear(const Value: TDateTime): TDateTime;
begin Result := StartOfAYear(YearOf(Value)) end;
function EndOfTheYear(const Value: TDateTime): TDateTime;
begin Result := EndOfAYear(YearOf(Value)) end;
function StartOfTheMonth(const Value: TDateTime): TDateTime;
begin Result := DateOf(Value)-DayOf(Value)+1 end;
function EndOfTheMonth(const Value: TDateTime): TDateTime;
begin Result := EndOfTheDay(StartOfTheMonth(Value)+DaysInMonth(Value)-1) end;
function StartOfTheWeek(const Value: TDateTime): TDateTime;
begin Result := DateOf(Value)-DayOfTheWeek(Value)+1 end;
function EndOfTheWeek(const Value: TDateTime): TDateTime;
begin Result := EndOfTheDay(StartOfTheWeek(Value)+6) end;
function StartOfTheDay(const Value: TDateTime): TDateTime;
begin Result := DateOf(Value) end;
function EndOfTheDay(const Value: TDateTime): TDateTime;
begin Result := ComposeDateTime(Value,1-OneMilliSecond) end;

function MonthOfTheYear(const Value: TDateTime): Word;
begin Result := MonthOf(Value) end;
function DayOfTheMonth(const Value: TDateTime): Word;
begin Result := DayOf(Value) end;
function HourOfTheDay(const Value: TDateTime): Word;
begin Result := HourOf(Value) end;
function MinuteOfTheHour(const Value: TDateTime): Word;
begin Result := MinuteOf(Value) end;
function SecondOfTheMinute(const Value: TDateTime): Word;
begin Result := SecondOf(Value) end;
function MilliSecondOfTheSecond(const Value: TDateTime): Word;
begin Result := MilliSecondOf(Value) end;
function MilliSecondOfTheDay(const Value: TDateTime): LongWord;
var H,N,S,MS: Word;
begin
  DecodeTime(Value,H,N,S,MS);
  Result := ((H*60+N)*60+S)*1000+MS
end;
function MinuteOfTheDay(const Value: TDateTime): Word;
begin Result := MilliSecondOfTheDay(Value) div 60000 end;
function SecondOfTheDay(const Value: TDateTime): LongWord;
begin Result := MilliSecondOfTheDay(Value) div 1000 end;
function SecondOfTheHour(const Value: TDateTime): Word;
begin Result := SecondOfTheDay(Value) mod 3600 end;
function MilliSecondOfTheHour(const Value: TDateTime): LongWord;
begin Result := MilliSecondOfTheDay(Value) mod 3600000 end;
function MilliSecondOfTheMinute(const Value: TDateTime): LongWord;
begin Result := MilliSecondOfTheDay(Value) mod 60000 end;
function HourOfTheWeek(const Value: TDateTime): Word;
begin Result := (DayOfTheWeek(Value)-1)*24+HourOfTheDay(Value) end;
function MinuteOfTheWeek(const Value: TDateTime): Word;
begin Result := (DayOfTheWeek(Value)-1)*MinsPerDay+MinuteOfTheDay(Value) end;
function SecondOfTheWeek(const Value: TDateTime): LongWord;
begin Result := (DayOfTheWeek(Value)-1)*SecsPerDay+SecondOfTheDay(Value) end;
function MilliSecondOfTheWeek(const Value: TDateTime): LongWord;
begin Result := Int64(DayOfTheWeek(Value)-1)*MSecsPerDay+MilliSecondOfTheDay(Value) end;
function HourOfTheMonth(const Value: TDateTime): Word;
begin Result := (DayOfTheMonth(Value)-1)*24+HourOfTheDay(Value) end;
function MinuteOfTheMonth(const Value: TDateTime): Word;
begin Result := (DayOfTheMonth(Value)-1)*MinsPerDay+MinuteOfTheDay(Value) end;
function SecondOfTheMonth(const Value: TDateTime): LongWord;
begin Result := (DayOfTheMonth(Value)-1)*SecsPerDay+SecondOfTheDay(Value) end;
function MilliSecondOfTheMonth(const Value: TDateTime): LongWord;
begin Result := Int64(DayOfTheMonth(Value)-1)*MSecsPerDay+MilliSecondOfTheDay(Value) end;
function HourOfTheYear(const Value: TDateTime): Word;
begin Result := (DayOfTheYear(Value)-1)*24+HourOfTheDay(Value) end;
function MinuteOfTheYear(const Value: TDateTime): LongWord;
begin Result := (DayOfTheYear(Value)-1)*MinsPerDay+MinuteOfTheDay(Value) end;
function SecondOfTheYear(const Value: TDateTime): LongWord;
begin Result := (DayOfTheYear(Value)-1)*SecsPerDay+SecondOfTheDay(Value) end;
function MilliSecondOfTheYear(const Value: TDateTime): Int64;
begin Result := Int64(DayOfTheYear(Value)-1)*MSecsPerDay+MilliSecondOfTheDay(Value) end;

// The fractional part of a negative TDateTime runs backwards. Convert to
// continuous days before adding or subtracting across midnight.
function LinearDate(Value: TDateTime): Double;
begin Result := Trunc(Value)+Abs(Frac(Value)) end;
function CivilDate(Days: Double): TDateTime;
var Midnight: Int64;
begin
  if Days>=0 then Exit(Days);
  // A tiny rounding error at midnight would otherwise cost an entire day.
  Midnight := Round(Days);
  if Abs(Days-Midnight)<DateTimeEpsilon then Exit(Midnight);
  Midnight := Trunc(Days);
  Dec(Midnight);
  Result := Midnight-(Days-Midnight)
end;

function IncYear(const Value: TDateTime; Count: Integer): TDateTime;
begin
  if (Count < -9998) or (Count > 9998) then raise EConvertError.Create('Invalid year');
  Result := IncMonth(Value,Count*12)
end;
function IncWeek(const Value: TDateTime; Count: Integer): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count*7.0) end;
function IncDay(const Value: TDateTime; Count: Integer): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count) end;
function IncDay(const Value: TDateTime; Count: Double): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count) end;
function IncHour(const Value: TDateTime; Count: Int64): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/HoursPerDay) end;
function IncHour(const Value: TDateTime; Count: Double): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/HoursPerDay) end;
function IncMinute(const Value: TDateTime; Count: Int64): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/MinsPerDay) end;
function IncMinute(const Value: TDateTime; Count: Double): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/MinsPerDay) end;
function IncSecond(const Value: TDateTime; Count: Int64): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/SecsPerDay) end;
function IncSecond(const Value: TDateTime; Count: Double): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/SecsPerDay) end;
function IncMilliSecond(const Value: TDateTime; Count: Int64): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/MSecsPerDay) end;
function IncMilliSecond(const Value: TDateTime; Count: Double): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/MSecsPerDay) end;

procedure PeriodBetween(const A,B: TDateTime; out Years,Months,Days: Word);
var Y1,M1,D1,Y2,M2,D2: Word; Count: Integer;
begin
  if DateOf(A)>DateOf(B) then begin
    DecodeDate(B,Y1,M1,D1);
    DecodeDate(A,Y2,M2,D2)
  end else begin
    DecodeDate(A,Y1,M1,D1);
    DecodeDate(B,Y2,M2,D2)
  end;
  Count := (Y2-Y1)*12+M2-M1;
  if D2<D1 then begin
    Dec(Count);
    Inc(D2,DaysInAMonth(Y1,M1))
  end;
  Years := Count div 12;
  Months := Count mod 12;
  Days := D2-D1
end;
function YearsBetween(const A,B: TDateTime; Exact: Boolean): Integer;
var Y,M,D: Word;
begin
  if not Exact then Exit(Trunc((DaySpan(A,B)+OneMilliSecond/2)/ApproxDaysPerYear));
  PeriodBetween(A,B,Y,M,D);
  Result := Y
end;
function MonthsBetween(const A,B: TDateTime; Exact: Boolean): Integer;
var Y,M,D: Word;
begin
  if not Exact then Exit(Trunc((DaySpan(A,B)+OneMilliSecond/2)/ApproxDaysPerMonth));
  PeriodBetween(A,B,Y,M,D);
  Result := Y*12+M
end;
function YearSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)/ApproxDaysPerYear end;
function WithinPastYears(const A,B: TDateTime; Count: Integer): Boolean;
begin Result := YearsBetween(A,B)<=Count end;
function MonthSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)/ApproxDaysPerMonth end;
function WithinPastMonths(const A,B: TDateTime; Count: Integer): Boolean;
begin Result := MonthsBetween(A,B)<=Count end;
function WeekSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)/7 end;
function WeeksBetween(const A,B: TDateTime): Integer;
begin Result := DaysBetween(A,B) div 7 end;
function WithinPastWeeks(const A,B: TDateTime; Count: Integer): Boolean;
begin Result := WeeksBetween(A,B)<=Count end;
function DaySpan(const A,B: TDateTime): Double;
begin Result := Abs(LinearDate(A)-LinearDate(B)) end;
function DaysBetween(const A,B: TDateTime): Integer;
begin Result := MilliSecondsBetween(A,B) div MSecsPerDay end;
function WithinPastDays(const A,B: TDateTime; Count: Integer): Boolean;
begin Result := DaysBetween(A,B)<=Count end;
function HourSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)*HoursPerDay end;
function HoursBetween(const A,B: TDateTime): Int64;
begin Result := MilliSecondsBetween(A,B) div 3600000 end;
function WithinPastHours(const A,B: TDateTime; Count: Int64): Boolean;
begin Result := HoursBetween(A,B)<=Count end;
function MinuteSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)*MinsPerDay end;
function MinutesBetween(const A,B: TDateTime): Int64;
begin Result := MilliSecondsBetween(A,B) div 60000 end;
function WithinPastMinutes(const A,B: TDateTime; Count: Int64): Boolean;
begin Result := MinutesBetween(A,B)<=Count end;
function SecondSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)*SecsPerDay end;
function SecondsBetween(const A,B: TDateTime): Int64;
begin Result := MilliSecondsBetween(A,B) div 1000 end;
function WithinPastSeconds(const A,B: TDateTime; Count: Int64): Boolean;
begin Result := SecondsBetween(A,B)<=Count end;
function MilliSecondSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)*MSecsPerDay end;
function MilliSecondsBetween(const A,B: TDateTime): Int64;
begin Result := Round(MilliSecondSpan(A,B)) end;
function WithinPastMilliSeconds(const A,B: TDateTime; Count: Int64): Boolean;
begin Result := MilliSecondsBetween(A,B)<=Count end;

function SameDateTime(const A,B: TDateTime): Boolean;
begin Result := CompareDateTime(A,B)=0 end;
function SameDate(const A,B: TDateTime): Boolean;
begin Result := IsSameDay(A,B) end;
function SameTime(const A,B: TDateTime): Boolean;
begin Result := Frac(Abs(A-B))<OneMilliSecond end;
function CompareDate(const A,B: TDateTime): Integer;
begin Result := CompareDateTime(DateOf(A),DateOf(B)) end;
function CompareTime(const A,B: TDateTime): Integer;
begin
  if SameTime(A,B) then Result := 0
  else if TimeOf(A)<TimeOf(B) then Result := -1
  else Result := 1
end;
function DateTimeInRange(Value,First,Last: TDateTime; Inclusive: Boolean): Boolean;
begin
  if Inclusive then Result := (First<=Value) and (Value<=Last)
  else Result := (First<Value) and (Value<Last)
end;
function DateInRange(Value,First,Last: TDate; Inclusive: Boolean): Boolean;
begin Result := DateTimeInRange(DateOf(Value),DateOf(First),DateOf(Last),Inclusive) end;
function TimeInRange(Value,First,Last: TTime; Inclusive: Boolean): Boolean;
begin
  First := TimeOf(First);
  Last := TimeOf(Last);
  Value := TimeOf(Value);
  if First<=Last then Result := DateTimeInRange(Value,First,Last,Inclusive)
  else Result := not DateTimeInRange(Value,Last,First,not Inclusive)
end;

function TryRecodeDateTime(const Value: TDateTime; Y,M,D,H,N,S,MS: Word; out Changed: TDateTime): Boolean;
var Year,Month,Day,Hour,Minute,Second,MilliSecond: Word;
begin
  DecodeDateTime(Value,Year,Month,Day,Hour,Minute,Second,MilliSecond);
  if Y=RecodeLeaveFieldAsIs then Y := Year;
  if M=RecodeLeaveFieldAsIs then M := Month;
  if D=RecodeLeaveFieldAsIs then D := Day;
  if H=RecodeLeaveFieldAsIs then H := Hour;
  if N=RecodeLeaveFieldAsIs then N := Minute;
  if S=RecodeLeaveFieldAsIs then S := Second;
  if MS=RecodeLeaveFieldAsIs then MS := MilliSecond;
  Result := TryEncodeDateTime(Y,M,D,H,N,S,MS,Changed)
end;
function RecodeDateTime(const Value: TDateTime; Y,M,D,H,N,S,MS: Word): TDateTime;
begin
  if not TryRecodeDateTime(Value,Y,M,D,H,N,S,MS,Result) then raise EConvertError.Create('Invalid date or time')
end;
const Keep = RecodeLeaveFieldAsIs;
function RecodeDate(const Value: TDateTime; Y,M,D: Word): TDateTime;
begin Result := RecodeDateTime(Value,Y,M,D,Keep,Keep,Keep,Keep) end;
function RecodeTime(const Value: TDateTime; H,N,S,MS: Word): TDateTime;
begin Result := RecodeDateTime(Value,Keep,Keep,Keep,H,N,S,MS) end;
function RecodeYear(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeDate(Value,Field,Keep,Keep) end;
function RecodeMonth(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeDate(Value,Keep,Field,Keep) end;
function RecodeDay(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeDate(Value,Keep,Keep,Field) end;
function RecodeHour(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeTime(Value,Field,Keep,Keep,Keep) end;
function RecodeMinute(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeTime(Value,Keep,Field,Keep,Keep) end;
function RecodeSecond(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeTime(Value,Keep,Keep,Field,Keep) end;
function RecodeMilliSecond(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeTime(Value,Keep,Keep,Keep,Field) end;

function UniversalTimeToLocal(Value: TDateTime; Offset: Integer): TDateTime;
begin Result := IncMinute(Value,Offset) end;
function UniversalTimeToLocal(Value: TDateTime): TDateTime;
begin Result := IncMilliSecond(UnixToDateTime(DateTimeToUnix(Value),False),MilliSecondOf(Value)) end;
function LocalTimeToUniversal(Value: TDateTime; Offset: Integer): TDateTime;
begin Result := IncMinute(Value,-Int64(Offset)) end;
function LocalTimeToUniversal(Value: TDateTime): TDateTime;
begin Result := IncMilliSecond(UnixToDateTime(DateTimeToUnix(Value,False)),MilliSecondOf(Value)) end;

function DateToISO8601(const Value: TDateTime; InputIsUTC: Boolean): string;
var Offset: Integer;
begin
  Result := FormatDateTime('yyyy-mm-dd"T"hh:nn:ss.zzz',Value);
  Offset := 0;
  if not InputIsUTC then Offset := (DateTimeToUnix(Value)-DateTimeToUnix(Value,False)) div 60;
  if Offset=0 then Result := Result+'Z'
  else begin
    if Offset<0 then Result := Result+'-' else Result := Result+'+';
    Result := Result+FormatDateTime('hh:nn',Abs(Offset)/MinsPerDay)
  end
end;

// Read fixed-width ASCII fields without accepting signs or locale separators.
function ReadDigits(const Text: string; var I: Integer; Count: Integer; out Field: Word): Boolean;
begin
  Field := 0;
  while Count>0 do begin
    if (I>Length(Text)) or (Text[I]<'0') or (Text[I]>'9') then Exit(False);
    Field := Field*10+Ord(Text[I])-Ord('0');
    Inc(I);
    Dec(Count)
  end;
  Result := True
end;
function TryISOStrToDate(const Text: string; out Value: TDateTime): Boolean;
var Y,M,D: Word; I: Integer; ExtendedForm: Boolean;
begin
  I := 1;
  if not ReadDigits(Text,I,4,Y) then Exit(False);
  M := 1; D := 1;
  if I<=Length(Text) then begin
    ExtendedForm := Text[I]='-';
    if ExtendedForm then Inc(I);
    if not ReadDigits(Text,I,2,M) then Exit(False);
    if I<=Length(Text) then begin
      if ExtendedForm then begin
        if Text[I]<>'-' then Exit(False);
        Inc(I)
      end;
      if not ReadDigits(Text,I,2,D) then Exit(False)
    end
  end;
  Result := (I>Length(Text)) and TryEncodeDate(Y,M,D,Value)
end;
function TryISOStrToTime(const Text: string; out Value: TDateTime): Boolean;
var H,N,S: Word; I: Integer; ExtendedForm: Boolean; UnitSize: Double;
begin
  I := 1;
  if not ReadDigits(Text,I,2,H) then Exit(False);
  if I>Length(Text) then Exit(TryEncodeTime(H,0,0,0,Value));
  ExtendedForm := Text[I]=':';
  if ExtendedForm then Inc(I);
  if not ReadDigits(Text,I,2,N) then Exit(False);
  if I>Length(Text) then Exit(TryEncodeTime(H,N,0,0,Value));
  if ExtendedForm then begin
    if Text[I]<>':' then Exit(False);
    Inc(I)
  end;
  if not ReadDigits(Text,I,2,S) or not TryEncodeTime(H,N,S,0,Value) then Exit(False);
  if I<=Length(Text) then begin
    if (I=Length(Text)) or not (Text[I] in ['.',',']) then Exit(False);
    Inc(I);
    UnitSize := OneSecond;
    while I<=Length(Text) do begin
      if not ReadDigits(Text,I,1,S) then Exit(False);
      UnitSize := UnitSize/10;
      Value := Value+S*UnitSize
    end
  end;
  Result := True
end;
function TryISOStrToDateTime(const Text: string; out Value: TDateTime): Boolean;
var I: Integer; D,T: TDateTime;
begin
  I := Pos('T',Text);
  if I=0 then I := Pos(' ',Text);
  if I=0 then Exit(TryISOStrToDate(Text,Value));
  D := 0;
  if I<>1 then
    if ((I<>9) and (I<>11)) or not TryISOStrToDate(Copy(Text,1,I-1),D) then Exit(False);
  Result := TryISOStrToTime(Copy(Text,I+1,Length(Text)),T);
  if Result then Value := ComposeDateTime(D,T)
end;
function TryISOTZStrToTZOffset(const Text: string; out Offset: Integer): Boolean;
var H,N: Word; I: Integer;
begin
  Offset := 0;
  if (Text='') or (Text='Z') then Exit(True);
  if not (Text[1] in ['+','-']) then Exit(False);
  I := 2;
  if not ReadDigits(Text,I,2,H) then Exit(False);
  N := 0;
  if I<=Length(Text) then begin
    if Text[I]=':' then Inc(I);
    if not ReadDigits(Text,I,2,N) then Exit(False)
  end;
  if (I<=Length(Text)) or (H>=24) or (N>=60) then Exit(False);
  Offset := H*60+N;
  if Text[1]='+' then Offset := -Offset;
  Result := True
end;
function TryISO8601ToDate(const Text: string; out Value: TDateTime; out OffsetHours: Double; ReturnUTC: Boolean): Boolean;
var I,Offset: Integer; HasTime: Boolean;
begin
  HasTime := False;
  I := 1;
  while I<=Length(Text) do begin
    if (Text[I]='Z') or (HasTime and (Text[I] in ['+','-'])) then Break;
    if Text[I] in ['T',' '] then HasTime := True;
    Inc(I)
  end;
  Result := TryISOStrToDateTime(Copy(Text,1,I-1),Value) and
            TryISOTZStrToTZOffset(Copy(Text,I,Length(Text)),Offset);
  if Result then begin
    OffsetHours := -Offset/60;
    Value := IncMinute(Value,Offset);
    if not ReturnUTC then Value := UniversalTimeToLocal(Value)
  end
end;
function TryISO8601ToDate(const Text: string; out Value: TDateTime; ReturnUTC: Boolean): Boolean;
var Offset: Double;
begin Result := TryISO8601ToDate(Text,Value,Offset,ReturnUTC) end;
function ISO8601ToDate(const Text: string; ReturnUTC: Boolean): TDateTime;
begin
  if not TryISO8601ToDate(Text,Result,ReturnUTC) then raise EConvertError.Create('Invalid ISO 8601 date')
end;
function ISO8601ToDateDef(const Text: string; Default: TDateTime; ReturnUTC: Boolean): TDateTime;
begin
  if not TryISO8601ToDate(Text,Result,ReturnUTC) then Result := Default
end;
end.
)pas";

    if (name == "dynlibs") return R"pas(
unit DynLibs;
interface
type TLibHandle = PtrUInt;
const NilHandle = 0;
function LoadLibrary(const Name: string): TLibHandle; external name 'ps_load_library';
function GetProcedureAddress(Handle: TLibHandle; const Name: string): Pointer; external name 'ps_get_proc';
function UnloadLibrary(Handle: TLibHandle): Boolean; external name 'ps_unload_library';
implementation
end.
)pas";

    if (name == "syncobjs") return R"pas(
unit SyncObjs;
interface
const INFINITE = $FFFFFFFF;
type
  TCriticalSection = class(TObject)
  private
    FLock: TRTLCriticalSection;
  public
    constructor Create;
    destructor Destroy; override;
    procedure Enter;
    procedure Leave;
    procedure Acquire;
    procedure Release;
    function TryEnter: Boolean;
  end;
implementation
constructor TCriticalSection.Create;
begin inherited Create; InitCriticalSection(FLock) end;
destructor TCriticalSection.Destroy;
begin DoneCriticalSection(FLock); inherited Destroy end;
procedure TCriticalSection.Enter;
begin EnterCriticalSection(FLock) end;
procedure TCriticalSection.Leave;
begin LeaveCriticalSection(FLock) end;
procedure TCriticalSection.Acquire;
begin EnterCriticalSection(FLock) end;
procedure TCriticalSection.Release;
begin LeaveCriticalSection(FLock) end;
function TCriticalSection.TryEnter: Boolean;
begin Result := TryEnterCriticalSection(FLock) <> 0 end;
end.
)pas";

    if (name == "classes") return R"pas(
unit Classes;
interface
uses Types, SysUtils;
const
  fmCreate = $FF00;
  fmOpenRead = SysUtils.fmOpenRead;
  fmOpenWrite = SysUtils.fmOpenWrite;
  fmOpenReadWrite = SysUtils.fmOpenReadWrite;
  soFromBeginning = 0;
  soFromCurrent = 1;
  soFromEnd = 2;
type
  TPoint = Types.TPoint;
  TRect = Types.TRect;
  TSize = Types.TSize;
  {$push}{$packenum 4}
  TAlignment = (taLeftJustify, taRightJustify, taCenter);
  TLeftRight = taLeftJustify..taRightJustify;
  TVerticalAlignment = (taAlignTop, taAlignBottom, taVerticalCenter);
  TTopBottom = taAlignTop..taAlignBottom;
  TBiDiMode = (bdLeftToRight, bdRightToLeft, bdRightToLeftNoAlign, bdRightToLeftReadingOnly);
  TShiftStateEnum = (ssShift, ssAlt, ssCtrl, ssLeft, ssRight, ssMiddle, ssDouble,
    ssMeta, ssSuper, ssHyper, ssAltGr, ssCaps, ssNum, ssScroll, ssTriple, ssQuad,
    ssExtra1, ssExtra2, ssTouch, ssPen, ssHorizontal);
  {$packset 1}
  TShiftState = set of TShiftStateEnum;
  {$packset default}
  THelpContext = -2147483647..2147483647;
  THelpType = (htKeyword,htContext);
  TShortCut = 0..65535;
  TDuplicates = (dupIgnore,dupAccept,dupError);
  TOperation = (opInsert, opRemove);
  TComponentState = set of (csLoading, csReading, csWriting, csDestroying,
    csDesigning, csAncestor, csUpdating, csFixups, csFreeNotification, csInline, csDesignInstance);
  TComponentStyle = set of (csInheritable, csCheckPropAvail, csSubComponent, csTransient);
  {$pop}
const
  ssCommand = ssMeta;
type
  THintEvent = procedure(var HintStr: string; var CanShow: Boolean) of object;
  THelpEvent = function(Command: Word; Data: Longint; var CallHelp: Boolean): Boolean of object;
  TGetStrProc = procedure(const S: string) of object;
  TExceptionClass = class of Exception;
  EInvalidOperation = class(Exception) end;
  EOutOfResources = class(EOutOfMemory) end;
  EBitsError = class(Exception) end;
  EParserError = class(Exception) end;
  TNotifyEvent = procedure(Sender: TObject) of object;
  TThreadMethod = procedure of object;
  EListError = class(Exception) end;
  TPointerList = array[0..268435454] of Pointer;
  PPointerList = ^TPointerList;
  TListEnumerator = class;
  TList = class(TObject)
  private
    FItems: array of Pointer;
    FCount: Integer;
    function Get(Index: Integer): Pointer; inline;
    procedure Put(Index: Integer; Item: Pointer); inline;
    function GetCapacity: Integer;
    procedure SetCapacity(V: Integer);
    procedure SetCount(V: Integer);
    function GetList: PPointerList; inline;
  public
    function Add(Item: Pointer): Integer;
    procedure Insert(Index: Integer; Item: Pointer);
    procedure Delete(Index: Integer);
    function IndexOf(Item: Pointer): Integer;
    function Remove(Item: Pointer): Integer;
    procedure Clear;
    procedure Exchange(A,B: Integer);
    function First: Pointer;
    function Last: Pointer;
    function GetEnumerator: TListEnumerator;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property Count: Integer read FCount write SetCount;
    property List: PPointerList read GetList;
    property Items[Index: Integer]: Pointer read Get write Put; default;
  end;
  TFPList = TList;
  TThreadList = class
  private
    FList: TList;
    FLock: TRTLCriticalSection;
  public
    Duplicates: TDuplicates;
    constructor Create;
    destructor Destroy; override;
    function LockList: TList;
    procedure UnlockList;
    procedure Add(Item: Pointer);
    procedure Remove(Item: Pointer);
    procedure Clear;
  end;
  TListEnumerator = class
    Items: TList;
    Index: Integer;
    function MoveNext: Boolean;
    function Current: Pointer;
  end;
  TPersistent = class(TObject)
  private
    procedure AssignError(Source: TPersistent);
  protected
    procedure AssignTo(Dest: TPersistent); virtual;
    function GetOwner: TPersistent; virtual;
  public
    procedure Assign(Source: TPersistent); virtual;
    function GetNamePath: string; virtual;
  end;
  TPersistentClass = class of TPersistent;
  TRecall = class(TObject)
  private
    FStorage, FReference: TPersistent;
  public
    constructor Create(AStorage,AReference: TPersistent);
    destructor Destroy; override;
    procedure Store;
    procedure Forget;
    property Reference: TPersistent read FReference;
  end;
  EComponentError = class(Exception) end;
  TComponentName = type string;
  TComponentEnumerator = class;
  TComponent = class(TPersistent)
  private
    FOwner: TComponent;
    FChildren, FFreeNotifies: TList;
    FName: TComponentName;
    FTag: PtrInt;
    FComponentState: TComponentState;
    function GetComponent(Index: Integer): TComponent;
    function GetComponentCount: Integer;
    function GetComponentIndex: Integer;
    procedure SetComponentIndex(Value: Integer);
    procedure Detach(Child: TComponent);
  protected
    FComponentStyle: TComponentStyle;
    function GetOwner: TPersistent; override;
    procedure ChangeName(const NewName: TComponentName);
    procedure SetName(const NewName: TComponentName); virtual;
    procedure ValidateRename(Child: TComponent; const CurName,NewName: string); virtual;
    procedure Notification(Child: TComponent; Operation: TOperation); virtual;
    procedure RemoveFreeNotifications;
    procedure Loading; virtual;
    procedure Loaded; virtual;
    procedure Updating; virtual;
    procedure Updated; virtual;
  public
    constructor Create(AOwner: TComponent); virtual;
    destructor Destroy; override;
    procedure BeforeDestruction; override;
    procedure Destroying;
    procedure DestroyComponents;
    procedure FreeNotification(Observer: TComponent);
    procedure RemoveFreeNotification(Observer: TComponent);
    procedure SetSubComponent(Value: Boolean);
    function GetNamePath: string; override;
    function FindComponent(const AName: string): TComponent;
    function GetEnumerator: TComponentEnumerator;
    procedure InsertComponent(Child: TComponent);
    procedure RemoveComponent(Child: TComponent);
    property Owner: TComponent read FOwner;
    property ComponentCount: Integer read GetComponentCount;
    property ComponentIndex: Integer read GetComponentIndex write SetComponentIndex;
    property ComponentState: TComponentState read FComponentState;
    property ComponentStyle: TComponentStyle read FComponentStyle;
    property Components[Index: Integer]: TComponent read GetComponent;
  published
    property Name: TComponentName read FName write SetName;
    property Tag: PtrInt read FTag write FTag;
  end;
  TComponentClass = class of TComponent;
  TComponentEnumerator = class
  private
    FComponent: TComponent;
    FIndex: Integer;
  public
    constructor Create(AComponent: TComponent);
    function MoveNext: Boolean;
    function GetCurrent: TComponent;
    property Current: TComponent read GetCurrent;
  end;
  EResNotFound = class(Exception) end;
  EStreamError = class(Exception) end;
  EReadError = class(EStreamError) end;
  EWriteError = class(EStreamError) end;
  EFOpenError = class(EStreamError) end;
  EFCreateError = class(EStreamError) end;
  TSeekOrigin = (soBeginning, soCurrent, soEnd);
  TStream = class(TObject)
  private
    FRedirectingSeek: Boolean;
  protected
    function GetPosition: Int64; virtual;
    procedure SetPosition(V: Int64);
    function GetSize: Int64; virtual;
    procedure SetSize(const NewSize: Int64); virtual;
  public
    function Read(var Buffer; Count: Integer): Integer; virtual; overload;
    function Read(var Buffer: TBytes; Count: Integer): Integer; overload;
    function Read(Buffer: TBytes; Offset, Count: Integer): Integer; overload;
    function Write(const Buffer; Count: Integer): Integer; virtual; overload;
    function Write(const Buffer: TBytes; Count: Integer): Integer; overload;
    function Write(const Buffer: TBytes; Offset, Count: Integer): Integer; overload;
    function Seek(Offset: LongInt; Origin: Word): LongInt; virtual; overload;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; virtual; overload;
    procedure ReadBuffer(var Buffer; Count: NativeInt); overload;
    procedure ReadBuffer(var Buffer: TBytes; Count: NativeInt); overload;
    procedure ReadBuffer(var Buffer: TBytes; Offset, Count: NativeInt); overload;
    procedure WriteBuffer(const Buffer; Count: NativeInt); overload;
    procedure WriteBuffer(const Buffer: TBytes; Count: NativeInt); overload;
    procedure WriteBuffer(const Buffer: TBytes; Offset, Count: NativeInt); overload;
    function ReadByte: Byte;
    procedure WriteByte(B: Byte);
    function ReadAnsiString: AnsiString; overload;
    procedure WriteAnsiString(const S: AnsiString); virtual;
    function CopyFrom(Source: TStream; Count: Int64): Int64;
    property Position: Int64 read GetPosition write SetPosition;
    property Size: Int64 read GetSize write SetSize;
  end;
  TOwnerStream = class(TStream)
  protected
    FSource: TStream;
    FOwner: Boolean;
  public
    constructor Create(ASource: TStream);
    destructor Destroy; override;
    property Source: TStream read FSource;
    property SourceOwner: Boolean read FOwner write FOwner;
  end;
  THandleStream = class(TStream)
  protected
    FHandle: THandle;
    procedure SetSize(const NewSize: Int64); override;
  public
    constructor Create(AHandle: THandle);
    function Read(var Buffer; Count: Integer): Integer; override; overload;
    function Write(const Buffer; Count: Integer): Integer; override; overload;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override; overload;
    property Handle: THandle read FHandle;
  end;
  TFileStream = class(THandleStream)
  public
    constructor Create(const FileName: string; Mode: Integer);
    destructor Destroy; override;
  end;
  TCustomMemoryStream = class(TStream)
  private
    FMemory: Pointer;
    FSize, FPosition: Int64;
    FSizeBoundsSeek: Boolean;
  protected
    function GetPosition: Int64; override;
    function GetSize: Int64; override;
    procedure SetPointer(P: Pointer; ASize: PtrInt);
  public
    function Read(var Buffer; Count: Integer): Integer; override; overload;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override; overload;
    procedure SaveToStream(Stream: TStream);
    procedure SaveToFile(const FileName: string);
    property Memory: Pointer read FMemory;
    property SizeBoundsSeek: Boolean read FSizeBoundsSeek write FSizeBoundsSeek;
  end;
  TResourceStream = class(TCustomMemoryStream)
  private
    procedure Initialize(Instance: TFPResourceHMODULE; const AName, AType: string; Numeric: Boolean);
  public
    constructor Create(Instance: TFPResourceHMODULE; const ResName: string; ResType: PAnsiChar); overload;
    constructor Create(Instance: TFPResourceHMODULE; const ResName: string; ResType: PWideChar); overload;
    constructor CreateFromID(Instance: TFPResourceHMODULE; ResID: Integer; ResType: PAnsiChar); overload;
    constructor CreateFromID(Instance: TFPResourceHMODULE; ResID: Integer; ResType: PWideChar); overload;
    function Write(const Buffer; Count: Integer): Integer; override; overload;
    procedure SetSize(const NewSize: Int64); override;
  end;
  TMemoryStream = class(TCustomMemoryStream)
  private
    FData: TBytes;
    procedure Resize(NewSize: Int64);
  public
    function Write(const Buffer; Count: Integer): Integer; override; overload;
    procedure SetSize(const NewSize: Int64); override;
    procedure Clear;
    procedure LoadFromStream(Stream: TStream);
    procedure LoadFromFile(const FileName: string);
  end;
  TBytesStream = class(TMemoryStream)
  public
    constructor Create(const ABytes: TBytes); virtual; overload;
    property Bytes: TBytes read FData;
  end;
  TStringStream = class(TBytesStream)
  private
    FEncoding: TEncoding;
    FOwnsEncoding: Boolean;
    function GetDataString: AnsiString;
    function GetUnicodeDataString: UnicodeString;
    function Available(Count: Integer): Integer;
  public
    constructor Create; overload;
    constructor Create(const ABytes: TBytes); override; overload;
    constructor Create(const S: AnsiString); overload;
    constructor Create(const S: UnicodeString); overload;
    constructor Create(const S: AnsiString; AEncoding: TEncoding; AOwnsEncoding: Boolean = True); overload;
    constructor Create(const S: UnicodeString; AEncoding: TEncoding; AOwnsEncoding: Boolean = True); overload;
    constructor Create(const S: AnsiString; ACodePage: Integer); overload;
    constructor Create(const S: UnicodeString; ACodePage: Integer); overload;
    constructor CreateRaw(const S: RawByteString);
    destructor Destroy; override;
    function ReadString(Count: Integer): string;
    function ReadAnsiString(Count: Integer): AnsiString; overload;
    function ReadUnicodeString(Count: Integer): UnicodeString;
    procedure WriteString(const S: string);
    procedure WriteAnsiString(const S: AnsiString); override;
    procedure WriteUnicodeString(const S: UnicodeString);
    property DataString: string read GetDataString;
    property AnsiDataString: AnsiString read GetDataString;
    property UnicodeDataString: UnicodeString read GetUnicodeDataString;
    property Encoding: TEncoding read FEncoding;
    property OwnsEncoding: Boolean read FOwnsEncoding;
  end;
  EStringListError = class(Exception) end;
  TMissingNameValueSeparatorAction = (mnvaValue, mnvaName, mnvaEmpty, mnvaError);
  TStringsSortStyle = (sslNone, sslUser, sslAuto);
  TStringsEnumerator = class;
  TStrings = class(TPersistent)
  private
    FNameValueSeparator, FDelimiter, FQuoteChar: Char;
    FStrictDelimiter, FAlwaysQuote, FTrailingLineBreak: Boolean;
    FLineBreak: string;
    FMissingSeparator: TMissingNameValueSeparatorAction;
    function GetName(Index: Integer): string;
    function GetValue(const Name: string): string;
    procedure SetValue(const Name, Value: string);
    function GetValueFromIndex(Index: Integer): string;
    procedure SetValueFromIndex(Index: Integer; const Value: string);
    function GetSkipLastLineBreak: Boolean;
    procedure SetSkipLastLineBreak(Value: Boolean);
    function GetTextStr: string;
    procedure SetTextStr(const Value: string);
    procedure ReadLines(const Value: string; Replace: Boolean);
    function Join(const Sep: string; Quote: Char; Strict,Trailing: Boolean): string;
    procedure ReadDelimited(const Value: string; Sep, Quote: Char; Strict, Replace: Boolean);
    function GetDelimitedText: string;
    procedure SetDelimitedText(const Value: string);
    function GetCommaText: string;
    procedure SetCommaText(const Value: string);
  protected
    FUpdateCount: Integer;
    function Get(Index: Integer): string; virtual; abstract;
    procedure Put(Index: Integer; const Value: string); virtual; abstract;
    function GetObject(Index: Integer): TObject; virtual; abstract;
    procedure PutObject(Index: Integer; Obj: TObject); virtual; abstract;
    function GetCount: Integer; virtual; abstract;
    function GetCapacity: Integer; virtual; abstract;
    procedure SetCapacity(Value: Integer); virtual; abstract;
    procedure SetUpdateState(Updating: Boolean); virtual; abstract;
    function DoCompareText(const A,B: string): PtrInt; virtual;
    function DoAddObject(const Value: string; Obj: TObject): Integer; virtual; abstract;
  public
    constructor Create;
    procedure BeginUpdate;
    procedure EndUpdate;
    function Add(const Value: string): Integer; overload; virtual;
    function Add(const Fmt: string; const Args: array of const): Integer; overload;
    function AddObject(const Value: string; Obj: TObject): Integer; overload; virtual;
    function AddObject(const Fmt: string; const Args: array of const; Obj: TObject): Integer; overload;
    function AddPair(const Name, Value: string; Obj: TObject = nil): TStrings;
    procedure AddStrings(Source: TStrings; ClearFirst: Boolean = False); overload;
    procedure AddStrings(const Source: array of string; ClearFirst: Boolean = False); overload;
    procedure SetStrings(Source: TStrings); overload;
    procedure SetStrings(const Source: array of string); overload;
    procedure Append(const Value: string);
    procedure Assign(Source: TPersistent); override;
    function Equals(Other: TStrings): Boolean;
    procedure Insert(Index: Integer; const Value: string); virtual; abstract;
    procedure InsertObject(Index: Integer; const Value: string; Obj: TObject); virtual;
    procedure Delete(Index: Integer); virtual; abstract;
    procedure Exchange(A,B: Integer); virtual; abstract;
    procedure Move(CurIndex,NewIndex: Integer); virtual;
    function Pop: string;
    function Shift: string;
    function IndexOf(const Value: string): Integer; overload; virtual;
    function IndexOf(const Value: string; Start: Integer): Integer; overload; virtual;
    function LastIndexOf(const Value: string; Start: Integer = -1): Integer;
    function IndexOfName(const Name: string): Integer; virtual;
    function IndexOfObject(Obj: TObject): Integer; virtual;
    function Contains(const Value: string): Boolean;
    function ContainsName(const Name: string): Boolean;
    function ContainsObject(Obj: TObject): Boolean;
    function ExtractName(const Value: string): string;
    procedure GetNameValue(Index: Integer; out Name,Value: string);
    function ToStringArray: TStringDynArray; overload;
    function ToStringArray(First,Last: Integer): TStringDynArray; overload;
    function ToObjectArray: TObjectDynArray; overload;
    function ToObjectArray(First,Last: Integer): TObjectDynArray; overload;
    function GetEnumerator: TStringsEnumerator;
    procedure Clear; virtual; abstract;
    procedure AddText(const Value: string);
    procedure AddCommaText(const Value: string);
    procedure AddDelimitedText(const Value: string); overload;
    procedure AddDelimitedText(const Value: string; Sep: Char; Strict: Boolean); overload;
    procedure LoadFromStream(Stream: TStream);
    procedure SaveToStream(Stream: TStream);
    procedure LoadFromFile(const FileName: string);
    procedure SaveToFile(const FileName: string);
    property Capacity: Integer read GetCapacity write SetCapacity;
    property Count: Integer read GetCount;
    property Objects[Index: Integer]: TObject read GetObject write PutObject;
    property NameValueSeparator: Char read FNameValueSeparator write FNameValueSeparator;
    property MissingNameValueSeparatorAction: TMissingNameValueSeparatorAction read FMissingSeparator write FMissingSeparator;
    property Names[Index: Integer]: string read GetName;
    property Values[const Name: string]: string read GetValue write SetValue;
    property ValueFromIndex[Index: Integer]: string read GetValueFromIndex write SetValueFromIndex;
    property LineBreak: string read FLineBreak write FLineBreak;
    property TrailingLineBreak: Boolean read FTrailingLineBreak write FTrailingLineBreak;
    property SkipLastLineBreak: Boolean read GetSkipLastLineBreak write SetSkipLastLineBreak;
    property Delimiter: Char read FDelimiter write FDelimiter;
    property QuoteChar: Char read FQuoteChar write FQuoteChar;
    property StrictDelimiter: Boolean read FStrictDelimiter write FStrictDelimiter;
    property AlwaysQuote: Boolean read FAlwaysQuote write FAlwaysQuote;
    property CommaText: string read GetCommaText write SetCommaText;
    property DelimitedText: string read GetDelimitedText write SetDelimitedText;
    property Text: string read GetTextStr write SetTextStr;
    property Strings[Index: Integer]: string read Get write Put; default;
  end;
  TStringsClass = class of TStrings;
  TStringList = class;
  TStringListSortCompare = function(List: TStringList; Index1,Index2: Integer): Integer;
  TStringItem = record
    FString: string;
    FObject: TObject;
  end;
  TStringList = class(TStrings)
  private
    FItems: array of TStringItem;
    FCount: Integer;
    FOwnsObjects, FCaseSensitive: Boolean;
    FDuplicates: TDuplicates;
    FSortStyle: TStringsSortStyle;
    FOnChange, FOnChanging: TNotifyEvent;
    procedure CheckIndex(Index: Integer);
    procedure ReleaseItem(Index: Integer);
    procedure Truncate(NewCount: Integer);
    procedure InsertItem(Index: Integer; const Value: string; Obj: TObject);
    procedure SetCaseSensitive(Value: Boolean);
    function GetSorted: Boolean;
    procedure SetSorted(Value: Boolean);
    procedure SetSortStyle(Value: TStringsSortStyle);
    procedure QuickSort(Left,Right: Integer; CompareFn: TStringListSortCompare);
    procedure SortItems(CompareFn: TStringListSortCompare);
  protected
    function Get(Index: Integer): string; override;
    procedure Put(Index: Integer; const Value: string); override;
    function GetObject(Index: Integer): TObject; override;
    procedure PutObject(Index: Integer; Obj: TObject); override;
    function GetCount: Integer; override;
    function GetCapacity: Integer; override;
    procedure SetCapacity(Value: Integer); override;
    procedure SetUpdateState(Updating: Boolean); override;
    procedure Changing; virtual;
    procedure Changed; virtual;
    procedure ExchangeItems(A,B: Integer); virtual;
    function DoCompareText(const A,B: string): PtrInt; override;
    function DoAddObject(const Value: string; Obj: TObject): Integer; override;
  public
    constructor Create; overload;
    constructor Create(AOwnsObjects: Boolean); overload;
    destructor Destroy; override;
    procedure Insert(Index: Integer; const Value: string); override;
    procedure Delete(Index: Integer); override;
    procedure Exchange(A,B: Integer); override;
    procedure Clear; override;
    function Find(const Value: string; out Index: Integer): Boolean; virtual;
    function IndexOf(const Value: string): Integer; overload; override;
    function IndexOf(const Value: string; Start: Integer): Integer; overload; override;
    procedure Sort; virtual;
    procedure CustomSort(CompareFn: TStringListSortCompare); virtual;
    property Sorted: Boolean read GetSorted write SetSorted;
    property SortStyle: TStringsSortStyle read FSortStyle write SetSortStyle;
    property Duplicates: TDuplicates read FDuplicates write FDuplicates;
    property CaseSensitive: Boolean read FCaseSensitive write SetCaseSensitive;
    property OwnsObjects: Boolean read FOwnsObjects write FOwnsObjects;
    property OnChange: TNotifyEvent read FOnChange write FOnChange;
    property OnChanging: TNotifyEvent read FOnChanging write FOnChanging;
  end;
  TStringsEnumerator = class
    Items: TStrings;
    Index: Integer;
    function MoveNext: Boolean;
    function Current: string;
  end;
  TThreadPriority = (tpIdle, tpLowest, tpLower, tpNormal, tpHigher, tpHighest, tpTimeCritical);
  EThread = class(Exception) end;
  TThread = class(TObject)
  private
    FNative: Pointer;
    FStartOnCreate: Boolean;
    FPriority: TThreadPriority;
    procedure Run;
    function GetTerminated: Boolean;
    function GetFinished: Boolean;
    function GetThreadID: PtrUInt;
    function GetFatalException: TObject;
    procedure SetPriority(Value: TThreadPriority);
  protected
    procedure Execute; virtual; abstract;
    ReturnValue: Integer;
    property Terminated: Boolean read GetTerminated;
  public
    constructor Create(CreateSuspended: Boolean);
    destructor Destroy; override;
    procedure AfterConstruction; override;
    procedure Start;
    procedure Terminate;
    function WaitFor: Integer;
    class function CurrentThread: TThread;
    class procedure Sleep(Milliseconds: Cardinal);
    class function GetTickCount64: QWord;
    property Priority: TThreadPriority read FPriority write SetPriority;
    property ThreadID: PtrUInt read GetThreadID;
    property Finished: Boolean read GetFinished;
    property FatalException: TObject read GetFatalException;
  end;
var
  MainThreadID: PtrUInt;
function Bounds(X,Y,W,H: Integer): TRect;
function Point(X,Y: Integer): TPoint;
function Rect(L,T,R,B: Integer): TRect;
implementation
threadvar
  ActiveThread: TThread;
function NewThread: Pointer; external name 'ps_thread_new';
procedure DisposeThread(State: Pointer); external name 'ps_thread_dispose';
function StartThread(State: Pointer; RunMethod: TThreadMethod): Boolean; external name 'ps_thread_start';
procedure StopThread(State: Pointer); external name 'ps_thread_stop';
function ThreadStopped(State: Pointer): Boolean; external name 'ps_thread_stopped';
function ThreadFinished(State: Pointer): Boolean; external name 'ps_thread_finished';
function ThreadFailure(State: Pointer): TObject; external name 'ps_thread_failure';
function NativeThreadID(State: Pointer): PtrUInt; external name 'ps_thread_id';
function WaitThread(State: Pointer): Boolean; external name 'ps_thread_wait';
procedure SetNativePriority(State: Pointer; Value: Integer); external name 'ps_thread_priority';
constructor TThread.Create(CreateSuspended: Boolean);
begin
  inherited Create;
  FNative := NewThread;
  FPriority := tpNormal;
  FStartOnCreate := not CreateSuspended
end;
procedure TThread.AfterConstruction;
begin
  inherited AfterConstruction;
  if FStartOnCreate then Start
end;
destructor TThread.Destroy;
begin
  DisposeThread(FNative);
  inherited Destroy
end;
procedure TThread.Run;
begin
  ActiveThread := Self;
  try Execute finally ActiveThread := nil end
end;
procedure TThread.Start;
begin
  if not StartThread(FNative,Run) then raise EThread.Create('Cannot start thread');
  if FPriority <> tpNormal then SetNativePriority(FNative,Ord(FPriority))
end;
procedure TThread.Terminate;
begin StopThread(FNative) end;
function TThread.WaitFor: Integer;
begin
  if not WaitThread(FNative) then raise EThread.Create('Cannot join thread');
  Result := ReturnValue
end;
function TThread.GetTerminated: Boolean;
begin Result := ThreadStopped(FNative) end;
function TThread.GetFinished: Boolean;
begin Result := ThreadFinished(FNative) end;
function TThread.GetFatalException: TObject;
begin Result := ThreadFailure(FNative) end;
function TThread.GetThreadID: PtrUInt;
begin
  if ActiveThread = Self then Result := GetCurrentThreadID
  else Result := NativeThreadID(FNative)
end;
procedure TThread.SetPriority(Value: TThreadPriority);
begin FPriority := Value; SetNativePriority(FNative,Ord(Value)) end;
class function TThread.CurrentThread: TThread;
begin
  if ActiveThread = nil then ActiveThread := TThread.Create(True);
  Result := ActiveThread
end;
class procedure TThread.Sleep(Milliseconds: Cardinal);
begin SysUtils.Sleep(Milliseconds) end;
class function TThread.GetTickCount64: QWord;
begin Result := SysUtils.GetTickCount64 end;
function Bounds(X,Y,W,H: Integer): TRect;
begin Result := Types.Bounds(X,Y,W,H) end;
function Point(X,Y: Integer): TPoint;
begin Result := Types.Point(X,Y) end;
function Rect(L,T,R,B: Integer): TRect;
begin Result := Types.Rect(L,T,R,B) end;
procedure ListIndexError;
begin
  raise EListError.Create('List index out of bounds')
end;
function TList.Get(Index: Integer): Pointer;
begin
  // FCount is nonnegative, so negative indices fail this comparison too.
  if Cardinal(Index) >= Cardinal(FCount) then ListIndexError;
  Result := FItems[Index]
end;
procedure TList.Put(Index: Integer; Item: Pointer);
begin
  if Cardinal(Index) >= Cardinal(FCount) then ListIndexError;
  FItems[Index] := Item
end;
function TList.GetCapacity: Integer;
begin Result := Length(FItems) end;
procedure TList.SetCapacity(V: Integer);
begin
  if V < FCount then raise EListError.Create('List capacity too small');
  SetLength(FItems,V)
end;
procedure TList.SetCount(V: Integer);
begin
  if V < 0 then raise EListError.Create('Invalid list count');
  if V > Length(FItems) then SetCapacity(V);
  while FCount < V do begin FItems[FCount] := nil; Inc(FCount) end;
  FCount := V
end;
function TList.GetList: PPointerList;
begin
  if Length(FItems)=0 then Exit(nil);
  Result := PPointerList(@FItems[0])
end;
function TList.Add(Item: Pointer): Integer;
begin
  if FCount = Length(FItems) then SetCapacity(FCount + FCount div 2 + 4);
  Result := FCount;
  FItems[FCount] := Item;
  Inc(FCount)
end;
procedure TList.Insert(Index: Integer; Item: Pointer);
var I: Integer;
begin
  if (Index < 0) or (Index > FCount) then ListIndexError;
  Add(nil);
  for I := FCount-1 downto Index+1 do FItems[I] := FItems[I-1];
  FItems[Index] := Item
end;
procedure TList.Delete(Index: Integer);
var I: Integer;
begin
  if (Index < 0) or (Index >= FCount) then ListIndexError;
  Dec(FCount);
  for I := Index to FCount-1 do FItems[I] := FItems[I+1];
  FItems[FCount] := nil
end;
function TList.IndexOf(Item: Pointer): Integer;
var I: Integer;
begin
  for I := 0 to FCount-1 do if FItems[I] = Item then Exit(I);
  Result := -1
end;
function TList.Remove(Item: Pointer): Integer;
begin
  Result := IndexOf(Item);
  if Result >= 0 then Delete(Result)
end;
procedure TList.Clear;
begin FCount := 0; SetLength(FItems,0) end;
procedure TList.Exchange(A,B: Integer);
var Temp: Pointer;
begin Temp := Get(A); Put(A,Get(B)); Put(B,Temp) end;
function TList.First: Pointer;
begin if FCount=0 then Result := nil else Result := FItems[0] end;
function TList.Last: Pointer;
begin if FCount=0 then Result := nil else Result := FItems[FCount-1] end;
function TList.GetEnumerator: TListEnumerator;
begin
  Result := TListEnumerator.Create;
  Result.Items := Self;
  Result.Index := -1
end;
function TListEnumerator.MoveNext: Boolean;
begin Inc(Index); Result := Index < Items.Count end;
function TListEnumerator.Current: Pointer;
begin Result := Items[Index] end;
procedure TPersistent.AssignError(Source: TPersistent);
var SourceName: string;
begin
  if Source = nil then SourceName := 'Nil' else SourceName := Source.ClassName;
  raise EConvertError.Create('Cannot assign a ' + SourceName + ' to a ' + ClassName)
end;
procedure TPersistent.AssignTo(Dest: TPersistent);
begin Dest.AssignError(Self) end;
procedure TPersistent.Assign(Source: TPersistent);
begin
  { Let the source handle a conversion the destination does not know. }
  if Source = nil then AssignError(nil)
  else Source.AssignTo(Self)
end;
function TPersistent.GetOwner: TPersistent;
begin Result := nil end;
function TPersistent.GetNamePath: string;
var Parent: TPersistent; Prefix: string;
begin
  Result := ClassName;
  Parent := GetOwner;
  if Parent <> nil then begin
    Prefix := Parent.GetNamePath;
    if Prefix <> '' then Result := Prefix + '.' + Result
  end
end;
constructor TRecall.Create(AStorage,AReference: TPersistent);
begin
  inherited Create;
  FStorage := AStorage;
  FReference := AReference;
  Store
end;
destructor TRecall.Destroy;
begin
  if FReference <> nil then FReference.Assign(FStorage);
  Forget;
  inherited Destroy
end;
procedure TRecall.Store;
begin
  if (FStorage <> nil) and (FReference <> nil) then FStorage.Assign(FReference)
end;
procedure TRecall.Forget;
begin
  FReference := nil;
  FreeAndNil(FStorage)
end;
constructor TComponent.Create(AOwner: TComponent);
begin
  inherited Create;
  FComponentStyle := [csInheritable];
  if AOwner <> nil then AOwner.InsertComponent(Self)
end;
procedure TComponent.BeforeDestruction;
begin Destroying end;
procedure TComponent.Destroying;
var I: Integer;
begin
  if csDestroying in FComponentState then Exit;
  Include(FComponentState,csDestroying);
  for I := 0 to ComponentCount-1 do Components[I].Destroying
end;
destructor TComponent.Destroy;
begin
  Destroying;
  RemoveFreeNotifications;
  DestroyComponents;
  if FOwner <> nil then FOwner.RemoveComponent(Self);
  FChildren.Free;
  FFreeNotifies.Free;
  inherited Destroy
end;
procedure TComponent.DestroyComponents;
var Child: TComponent;
begin
  while ComponentCount > 0 do begin
    Child := TComponent(FChildren.Last);
    Detach(Child);
    Child.Free
  end
end;
function TComponent.GetOwner: TPersistent;
begin Result := FOwner end;
function TComponent.GetNamePath: string;
begin Result := FName end;
function TComponent.FindComponent(const AName: string): TComponent;
var I: Integer; Child: TComponent;
begin
  Result := nil;
  if AName = '' then Exit;
  for I := 0 to ComponentCount-1 do begin
    Child := GetComponent(I);
    if SameText(Child.Name,AName) then Exit(Child)
  end
end;
procedure TComponent.ChangeName(const NewName: TComponentName);
begin FName := NewName end;
procedure TComponent.ValidateRename(Child: TComponent; const CurName,NewName: string);
begin
  if (Child <> nil) and (Child.Owner = Self) and not SameText(CurName,NewName)
    and (FindComponent(NewName) <> nil) then
    raise EComponentError.Create('Duplicate name: A component named "'+NewName+'" already exists')
end;
procedure TComponent.SetName(const NewName: TComponentName);
var I: SizeInt;
begin
  if FName = NewName then Exit;
  for I := 1 to Length(NewName) do
    if not (NewName[I] in ['A'..'Z','a'..'z','_']) and
       ((I = 1) or not (NewName[I] in ['0'..'9'])) then
      raise EComponentError.Create('"'+NewName+'" is not a valid component name');
  if FOwner <> nil then FOwner.ValidateRename(Self,FName,NewName)
  else ValidateRename(nil,FName,NewName);
  ChangeName(NewName)
end;
function TComponent.GetComponentIndex: Integer;
begin
  if FOwner = nil then Result := -1 else Result := FOwner.FChildren.IndexOf(Self)
end;
procedure TComponent.SetComponentIndex(Value: Integer);
var I: Integer;
begin
  I := GetComponentIndex;
  if I < 0 then Exit;
  if Value < 0 then Value := 0;
  if Value >= FOwner.ComponentCount then Value := FOwner.ComponentCount-1;
  if Value = I then Exit;
  FOwner.FChildren.Delete(I);
  FOwner.FChildren.Insert(Value,Self)
end;
procedure TComponent.Loading;
begin Include(FComponentState,csLoading) end;
procedure TComponent.Loaded;
begin Exclude(FComponentState,csLoading) end;
procedure TComponent.Updating;
begin Include(FComponentState,csUpdating) end;
procedure TComponent.Updated;
begin Exclude(FComponentState,csUpdating) end;
procedure TComponent.SetSubComponent(Value: Boolean);
begin
  if Value then Include(FComponentStyle,csSubComponent)
  else Exclude(FComponentStyle,csSubComponent)
end;
procedure TComponent.FreeNotification(Observer: TComponent);
begin
  if (Observer = nil) or (Observer = FOwner) then Exit;
  if FFreeNotifies = nil then FFreeNotifies := TList.Create;
  if FFreeNotifies.IndexOf(Observer) >= 0 then Exit;
  FFreeNotifies.Add(Observer);
  Observer.FreeNotification(Self)
end;
procedure TComponent.RemoveFreeNotification(Observer: TComponent);
begin
  if FFreeNotifies <> nil then FFreeNotifies.Remove(Observer);
  if (Observer <> nil) and (Observer.FFreeNotifies <> nil) then Observer.FFreeNotifies.Remove(Self)
end;
procedure TComponent.RemoveFreeNotifications;
var Observer: TComponent;
begin
  if FFreeNotifies = nil then Exit;
  while FFreeNotifies.Count > 0 do begin
    Observer := TComponent(FFreeNotifies.Last);
    { Break the weak link before user code can free another observer. }
    RemoveFreeNotification(Observer);
    Observer.Notification(Self,opRemove)
  end
end;
procedure TComponent.Notification(Child: TComponent; Operation: TOperation);
var I: Integer;
begin
  if Operation = opRemove then RemoveFreeNotification(Child);
  I := ComponentCount;
  while I > 0 do begin
    Dec(I);
    Components[I].Notification(Child,Operation);
    if I > ComponentCount then I := ComponentCount
  end
end;
procedure TComponent.InsertComponent(Child: TComponent);
var P: TComponent;
begin
  if Child = nil then raise EComponentError.Create('Missing component');
  P := Self;
  while P <> nil do begin
    if P = Child then raise EComponentError.Create('Circular component ownership');
    P := P.Owner
  end;
  ValidateRename(Child,'',Child.Name);
  if Child.FOwner <> nil then Child.FOwner.Detach(Child);
  if FChildren = nil then FChildren := TList.Create;
  FChildren.Add(Child);
  Child.FOwner := Self;
  Notification(Child,opInsert)
end;
procedure TComponent.Detach(Child: TComponent);
begin
  FChildren.Remove(Child);
  Child.FOwner := nil
end;
procedure TComponent.RemoveComponent(Child: TComponent);
begin
  if (Child = nil) or (Child.FOwner <> Self) then Exit;
  Notification(Child,opRemove);
  Detach(Child);
  ValidateRename(Child,Child.Name,'')
end;
constructor TComponentEnumerator.Create(AComponent: TComponent);
begin
  inherited Create;
  FComponent := AComponent;
  FIndex := -1
end;
function TComponent.GetEnumerator: TComponentEnumerator;
begin Result := TComponentEnumerator.Create(Self) end;
function TComponentEnumerator.MoveNext: Boolean;
begin Inc(FIndex); Result := FIndex < FComponent.ComponentCount end;
function TComponentEnumerator.GetCurrent: TComponent;
begin Result := FComponent.Components[FIndex] end;
function TComponent.GetComponent(Index: Integer): TComponent;
begin
  if FChildren = nil then raise EListError.Create('Component index out of bounds');
  Result := TComponent(FChildren[Index])
end;
function TComponent.GetComponentCount: Integer;
begin
  if FChildren = nil then Result := 0 else Result := FChildren.Count
end;
constructor TThreadList.Create;
begin
  inherited Create;
  InitCriticalSection(FLock);
  FList := TList.Create
end;
destructor TThreadList.Destroy;
begin
  FList.Free;
  DoneCriticalSection(FLock);
  inherited Destroy
end;
function TThreadList.LockList: TList;
begin EnterCriticalSection(FLock); Result := FList end;
procedure TThreadList.UnlockList;
begin LeaveCriticalSection(FLock) end;
procedure TThreadList.Add(Item: Pointer);
begin
  LockList;
  try
    if (Duplicates=dupAccept) or (FList.IndexOf(Item)<0) then FList.Add(Item)
    else if Duplicates=dupError then raise EListError.Create('Duplicate item')
  finally UnlockList end
end;
procedure TThreadList.Remove(Item: Pointer);
begin LockList; try FList.Remove(Item) finally UnlockList end end;
procedure TThreadList.Clear;
begin LockList; try FList.Clear finally UnlockList end end;
function TStream.GetPosition: Int64;
begin Result := Seek(0,soCurrent) end;
procedure TStream.SetPosition(V: Int64);
begin Seek(V,soBeginning) end;
function TStream.GetSize: Int64;
var Old: Int64;
begin
  Old := GetPosition;
  Result := Seek(0,soEnd);
  SetPosition(Old)
end;
procedure TStream.SetSize(const NewSize: Int64);
begin raise EStreamError.Create('Cannot resize stream') end;

{ Descendants may implement either Seek signature. Break the fallback
  cycle when neither is implemented. }
function TStream.Seek(Offset: LongInt; Origin: Word): LongInt;
begin
  if FRedirectingSeek then raise EStreamError.Create('Cannot seek stream');
  FRedirectingSeek := True;
  try Result := Seek(Int64(Offset),TSeekOrigin(Origin))
  finally FRedirectingSeek := False end
end;
function TStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
begin
  if (Offset < Low(LongInt)) or (Offset > High(LongInt)) then raise ERangeError.Create('Seek offset out of range');
  Result := Seek(LongInt(Offset),Word(Origin))
end;
function TStream.Read(var Buffer; Count: Integer): Integer;
begin raise EReadError.Create('Cannot read stream') end;
function TStream.Write(const Buffer; Count: Integer): Integer;
begin raise EWriteError.Create('Cannot write stream') end;

procedure CheckBuffer(const Buffer: TBytes; Offset, Count: NativeInt);
begin
  if (Offset < 0) or (Count < 0) or (Offset > Length(Buffer)) or (Count > Length(Buffer)-Offset) then
    raise EStreamError.Create('Invalid stream buffer range')
end;
function TStream.Read(var Buffer: TBytes; Count: Integer): Integer;
begin Result := Read(Buffer,0,Count) end;
function TStream.Read(Buffer: TBytes; Offset, Count: Integer): Integer;
begin
  CheckBuffer(Buffer,Offset,Count);
  if Count = 0 then Exit(0);
  Result := Read(Buffer[Offset],Count)
end;
function TStream.Write(const Buffer: TBytes; Count: Integer): Integer;
begin Result := Write(Buffer,0,Count) end;
function TStream.Write(const Buffer: TBytes; Offset, Count: Integer): Integer;
begin
  CheckBuffer(Buffer,Offset,Count);
  if Count = 0 then Exit(0);
  Result := Write(Buffer[Offset],Count)
end;
procedure TStream.ReadBuffer(var Buffer; Count: NativeInt);
var P: PByte; Chunk, N: Integer;
begin
  P := @Buffer;
  while Count > 0 do begin
    Chunk := High(Integer);
    if Count < Chunk then Chunk := Count;
    N := Read(P^,Chunk);
    if N <= 0 then raise EReadError.Create('Stream read error');
    Inc(P,N);
    Dec(Count,N)
  end
end;
procedure TStream.ReadBuffer(var Buffer: TBytes; Count: NativeInt);
begin ReadBuffer(Buffer,0,Count) end;
procedure TStream.ReadBuffer(var Buffer: TBytes; Offset, Count: NativeInt);
begin
  CheckBuffer(Buffer,Offset,Count);
  if Count > 0 then ReadBuffer(Buffer[Offset],Count)
end;
procedure TStream.WriteBuffer(const Buffer; Count: NativeInt);
var P: PByte; Chunk, N: Integer;
begin
  P := @Buffer;
  while Count > 0 do begin
    Chunk := High(Integer);
    if Count < Chunk then Chunk := Count;
    N := Write(P^,Chunk);
    if N <= 0 then raise EWriteError.Create('Stream write error');
    Inc(P,N);
    Dec(Count,N)
  end
end;
procedure TStream.WriteBuffer(const Buffer: TBytes; Count: NativeInt);
begin WriteBuffer(Buffer,0,Count) end;
procedure TStream.WriteBuffer(const Buffer: TBytes; Offset, Count: NativeInt);
begin
  CheckBuffer(Buffer,Offset,Count);
  if Count > 0 then WriteBuffer(Buffer[Offset],Count)
end;
function TStream.ReadAnsiString: AnsiString;
var N: Integer;
begin
  ReadBuffer(N,SizeOf(N));
  if N < 0 then raise EReadError.Create('Invalid string length');
  SetLength(Result,N);
  if N > 0 then ReadBuffer(Result[1],N)
end;
procedure TStream.WriteAnsiString(const S: AnsiString);
var N: Integer;
begin
  if Length(S) > High(Integer) then raise EWriteError.Create('String too large');
  N := Length(S);
  WriteBuffer(N,SizeOf(N));
  if N > 0 then WriteBuffer(S[1],N)
end;
function TStream.ReadByte: Byte;
begin ReadBuffer(Result,1) end;
procedure TStream.WriteByte(B: Byte);
begin WriteBuffer(B,1) end;
function TStream.CopyFrom(Source: TStream; Count: Int64): Int64;
var Buffer: array[0..8191] of Byte; Chunk: Integer;
begin
  if Count = 0 then begin Source.Position := 0; Count := Source.Size end;
  Result := 0;
  while Count > 0 do begin
    Chunk := SizeOf(Buffer);
    if Count < Chunk then Chunk := Count;
    Source.ReadBuffer(Buffer,Chunk);
    WriteBuffer(Buffer,Chunk);
    Inc(Result,Chunk);
    Dec(Count,Chunk)
  end
end;
constructor TOwnerStream.Create(ASource: TStream);
begin inherited Create; FSource := ASource end;
destructor TOwnerStream.Destroy;
begin if FOwner then FreeAndNil(FSource); inherited Destroy end;
constructor THandleStream.Create(AHandle: THandle);
begin inherited Create; FHandle := AHandle end;
procedure THandleStream.SetSize(const NewSize: Int64);
begin
  if not FileTruncate(FHandle,NewSize) then raise EInOutError.Create('Cannot resize file');
  Position := NewSize
end;
function THandleStream.Read(var Buffer; Count: Integer): Integer;
begin
  Result := FileRead(FHandle,Buffer,Count);
  if Result < 0 then Result := 0
end;
function THandleStream.Write(const Buffer; Count: Integer): Integer;
begin
  Result := FileWrite(FHandle,Buffer,Count);
  if Result < 0 then Result := 0
end;
function THandleStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
begin Result := FileSeek(FHandle,Offset,Ord(Origin)) end;
constructor TFileStream.Create(const FileName: string; Mode: Integer);
begin
  inherited Create(-1);
  if (Mode and fmCreate) = fmCreate then begin
    FHandle := FileCreate(FileName,Mode and $70,&666);
    if FHandle < 0 then raise EFCreateError.Create('Cannot create ' + FileName)
  end else begin
    FHandle := FileOpen(FileName,Mode);
    if FHandle < 0 then raise EFOpenError.Create('Cannot open ' + FileName)
  end
end;
destructor TFileStream.Destroy;
begin
  if FHandle >= 0 then FileClose(FHandle);
  inherited Destroy
end;
function TCustomMemoryStream.GetPosition: Int64;
begin Result := FPosition end;
function TCustomMemoryStream.GetSize: Int64;
begin Result := FSize end;
procedure TCustomMemoryStream.SetPointer(P: Pointer; ASize: PtrInt);
begin FMemory := P; FSize := ASize end;
function TCustomMemoryStream.Read(var Buffer; Count: Integer): Integer;
begin
  if (Count <= 0) or (FPosition < 0) or (FPosition >= FSize) then Exit(0);
  if Count > FSize-FPosition then Count := FSize-FPosition;
  Move(PByte(FMemory)[FPosition],Buffer,Count);
  Inc(FPosition,Count);
  Result := Count
end;
function TCustomMemoryStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
begin
  case Origin of
    soBeginning: FPosition := Offset;
    soCurrent: Inc(FPosition,Offset);
    soEnd: FPosition := FSize + Offset
  end;
  if FSizeBoundsSeek and (FPosition > FSize) then FPosition := FSize;
  Result := FPosition
end;
procedure TCustomMemoryStream.SaveToStream(Stream: TStream);
begin if FSize > 0 then Stream.WriteBuffer(FMemory^,FSize) end;
procedure TCustomMemoryStream.SaveToFile(const FileName: string);
var F: TFileStream;
begin
  F := TFileStream.Create(FileName,fmCreate);
  try SaveToStream(F) finally F.Free end
end;
function ResourceData(const AType, AName: string; out N: Int64): Pointer; external name 'ps_resource_data';
function ResourceType(Kind: PAnsiChar): string; overload;
begin
  if PtrUInt(Kind) < 65536 then Result := '#' + IntToStr(PtrUInt(Kind))
  else Result := Kind
end;
function ResourceType(Kind: PWideChar): string; overload;
begin
  if PtrUInt(Kind) < 65536 then Result := '#' + IntToStr(PtrUInt(Kind))
  else Result := Kind
end;
function ResourceKey(const Name: string): string;
var ID, Code: Integer;
begin
  if (Length(Name) > 0) and (Name[1] = '#') then begin
    Val(Copy(Name,2,Length(Name)), ID, Code);
    if (Code = 0) and (ID >= 0) and (ID < 65536) then Exit('#' + IntToStr(ID));
    Exit('#' + LowerCase(Name))
  end;
  Result := LowerCase(Name)
end;
procedure TResourceStream.Initialize(Instance: TFPResourceHMODULE; const AName, AType: string; Numeric: Boolean);
var Key: string; P: Pointer; N: Int64;
begin
  if Numeric then Key := '#' + AName else Key := ResourceKey(AName);
  P := nil;
  if Instance = HInstance then P := ResourceData(ResourceKey(AType),Key,N);
  if P = nil then raise EResNotFound.CreateFmt('Resource "%s" not found',[AName]);
  SetPointer(P,N)
end;
constructor TResourceStream.Create(Instance: TFPResourceHMODULE; const ResName: string; ResType: PAnsiChar);
begin inherited Create; Initialize(Instance,ResName,ResourceType(ResType),False) end;
constructor TResourceStream.Create(Instance: TFPResourceHMODULE; const ResName: string; ResType: PWideChar);
begin inherited Create; Initialize(Instance,ResName,ResourceType(ResType),False) end;
constructor TResourceStream.CreateFromID(Instance: TFPResourceHMODULE; ResID: Integer; ResType: PAnsiChar);
begin inherited Create; Initialize(Instance,IntToStr(ResID),ResourceType(ResType),True) end;
constructor TResourceStream.CreateFromID(Instance: TFPResourceHMODULE; ResID: Integer; ResType: PWideChar);
begin inherited Create; Initialize(Instance,IntToStr(ResID),ResourceType(ResType),True) end;
function TResourceStream.Write(const Buffer; Count: Integer): Integer;
begin raise EStreamError.Create('Writing to TResourceStream is not supported') end;
procedure TResourceStream.SetSize(const NewSize: Int64);
begin
  { Read-only streams keep their original size. }
  if (NewSize < Low(LongInt)) or (NewSize > High(LongInt)) then raise ERangeError.Create('Range check error')
end;
procedure TMemoryStream.Resize(NewSize: Int64);
var Capacity, Growth: PtrInt;
begin
  if (NewSize < 0) or (NewSize > High(PtrInt)-4095) then raise EStreamError.Create('Invalid stream size');
  Capacity := NewSize;
  Growth := Length(FData) div 4;
  if (NewSize > Length(FData)) and (NewSize-Length(FData) < Growth) and
     (Length(FData) <= High(PtrInt)-4095-Growth) then Capacity := Length(FData)+Growth;
  Capacity := (Capacity+4095) and not PtrInt(4095);
  if Capacity <> Length(FData) then SetLength(FData,Capacity);
  SetPointer(Pointer(FData),NewSize)
end;
procedure TMemoryStream.SetSize(const NewSize: Int64);
begin
  Resize(NewSize);
  if FPosition > FSize then FPosition := FSize
end;
function TMemoryStream.Write(const Buffer; Count: Integer): Integer;
var KeepAlive: TBytes;
begin
  if (Count <= 0) or (FPosition < 0) then Exit(0);
  if FPosition > High(PtrInt)-Count then raise EWriteError.Create('Stream too large');
  if FPosition+Count > Length(FData) then begin
    { Buffer may point into the storage replaced during growth. }
    KeepAlive := FData;
    Resize(FPosition+Count)
  end else if FPosition+Count > FSize then FSize := FPosition+Count;
  Move(Buffer,FData[FPosition],Count);
  Inc(FPosition,Count);
  Result := Count
end;
procedure TMemoryStream.Clear;
begin Resize(0); FPosition := 0 end;
procedure TMemoryStream.LoadFromStream(Stream: TStream);
begin
  Stream.Position := 0;
  SetSize(Stream.Size);
  if FSize > 0 then Stream.ReadBuffer(FData[0],FSize)
end;
procedure TMemoryStream.LoadFromFile(const FileName: string);
var F: TFileStream;
begin
  F := TFileStream.Create(FileName,fmOpenRead or fmShareDenyWrite);
  try LoadFromStream(F) finally F.Free end
end;
constructor TBytesStream.Create(const ABytes: TBytes);
begin
  inherited Create;
  FData := ABytes;
  SetPointer(Pointer(FData),Length(FData))
end;
constructor TStringStream.Create;
begin inherited Create; FEncoding := TEncoding.Default end;
constructor TStringStream.Create(const ABytes: TBytes);
begin inherited Create(ABytes); FEncoding := TEncoding.Default end;
constructor TStringStream.Create(const S: AnsiString);
begin Create(S,TEncoding.Default,False) end;
constructor TStringStream.Create(const S: UnicodeString);
begin Create(S,TEncoding.Unicode,False) end;
constructor TStringStream.Create(const S: AnsiString; AEncoding: TEncoding; AOwnsEncoding: Boolean);
begin
  if AEncoding = nil then raise EEncodingError.Create('Missing encoding');
  FEncoding := AEncoding;
  FOwnsEncoding := AOwnsEncoding and not TEncoding.IsStandardEncoding(AEncoding);
  inherited Create(AEncoding.GetAnsiBytes(S))
end;
constructor TStringStream.Create(const S: UnicodeString; AEncoding: TEncoding; AOwnsEncoding: Boolean);
begin
  if AEncoding = nil then raise EEncodingError.Create('Missing encoding');
  FEncoding := AEncoding;
  FOwnsEncoding := AOwnsEncoding and not TEncoding.IsStandardEncoding(AEncoding);
  inherited Create(AEncoding.GetBytes(S))
end;
constructor TStringStream.Create(const S: AnsiString; ACodePage: Integer);
begin Create(S,TEncoding.GetEncoding(ACodePage),True) end;
constructor TStringStream.Create(const S: UnicodeString; ACodePage: Integer);
begin Create(S,TEncoding.GetEncoding(ACodePage),True) end;
constructor TStringStream.CreateRaw(const S: RawByteString);
var Data: TBytes;
begin
  if (StringCodePage(S)=0) or (StringCodePage(S)=DefaultSystemCodePage) then FEncoding := TEncoding.Default
  else begin FEncoding := TEncoding.GetEncoding(StringCodePage(S)); FOwnsEncoding := True end;
  SetLength(Data,Length(S));
  if Length(S) > 0 then Move(S[1],Data[0],Length(S));
  inherited Create(Data)
end;
destructor TStringStream.Destroy;
begin if FOwnsEncoding then FEncoding.Free; inherited Destroy end;
function TStringStream.GetDataString: AnsiString;
begin Result := FEncoding.GetAnsiString(FData,0,FSize) end;
function TStringStream.GetUnicodeDataString: UnicodeString;
begin Result := FEncoding.GetString(FData,0,FSize) end;
function TStringStream.Available(Count: Integer): Integer;
begin
  if (Count <= 0) or (FPosition < 0) or (FPosition >= FSize) then Exit(0);
  if Count > FSize-FPosition then Count := FSize-FPosition;
  Result := Count
end;
function TStringStream.ReadString(Count: Integer): string;
begin Result := ReadAnsiString(Count) end;
function TStringStream.ReadAnsiString(Count: Integer): AnsiString;
begin
  Count := Available(Count);
  if Count = 0 then Exit('');
  Result := FEncoding.GetAnsiString(FData,FPosition,Count);
  Inc(FPosition,Count)
end;
function TStringStream.ReadUnicodeString(Count: Integer): UnicodeString;
begin
  Count := Available(Count);
  if Count = 0 then Exit('');
  Result := FEncoding.GetString(FData,FPosition,Count);
  Inc(FPosition,Count)
end;
procedure TStringStream.WriteString(const S: string);
begin WriteAnsiString(S) end;
procedure TStringStream.WriteAnsiString(const S: AnsiString);
var B: TBytes;
begin B := FEncoding.GetAnsiBytes(S); WriteBuffer(B,Length(B)) end;
procedure TStringStream.WriteUnicodeString(const S: UnicodeString);
var B: TBytes;
begin B := FEncoding.GetBytes(S); WriteBuffer(B,Length(B)) end;
constructor TStrings.Create;
begin
  inherited Create;
  FNameValueSeparator := '=';
  FDelimiter := ',';
  FQuoteChar := '"';
  FLineBreak := #10;
  FTrailingLineBreak := True
end;
function TStrings.GetEnumerator: TStringsEnumerator;
begin
  Result := TStringsEnumerator.Create;
  Result.Items := Self;
  Result.Index := -1
end;
function TStringsEnumerator.MoveNext: Boolean;
begin Inc(Index); Result := Index < Items.Count end;
function TStringsEnumerator.Current: string;
begin Result := Items[Index] end;
procedure TStrings.BeginUpdate;
begin
  if FUpdateCount = 0 then SetUpdateState(True);
  Inc(FUpdateCount)
end;
procedure TStrings.EndUpdate;
begin
  if FUpdateCount > 0 then Dec(FUpdateCount);
  if FUpdateCount = 0 then SetUpdateState(False)
end;
function TStrings.Add(const Value: string): Integer;
begin Result := DoAddObject(Value,nil) end;
function TStrings.Add(const Fmt: string; const Args: array of const): Integer;
begin Result := Add(Format(Fmt,Args)) end;
function TStrings.AddObject(const Value: string; Obj: TObject): Integer;
begin Result := DoAddObject(Value,Obj) end;
function TStrings.AddObject(const Fmt: string; const Args: array of const; Obj: TObject): Integer;
begin Result := AddObject(Format(Fmt,Args),Obj) end;
function TStrings.AddPair(const Name, Value: string; Obj: TObject): TStrings;
begin
  AddObject(Name+FNameValueSeparator+Value,Obj);
  Result := Self
end;
procedure TStrings.AddStrings(Source: TStrings; ClearFirst: Boolean);
var I,N: Integer;
begin
  BeginUpdate;
  try
    if ClearFirst then Clear;
    N := Source.Count;
    if Count+N > Capacity then Capacity := Count+N;
    for I := 0 to N-1 do AddObject(Source[I],Source.Objects[I])
  finally EndUpdate end
end;
procedure TStrings.AddStrings(const Source: array of string; ClearFirst: Boolean);
var I: Integer;
begin
  BeginUpdate;
  try
    if ClearFirst then Clear;
    if Count+Length(Source) > Capacity then Capacity := Count+Length(Source);
    for I := 0 to High(Source) do Add(Source[I])
  finally EndUpdate end
end;
procedure TStrings.SetStrings(Source: TStrings);
begin AddStrings(Source,True) end;
procedure TStrings.SetStrings(const Source: array of string);
begin AddStrings(Source,True) end;
procedure TStrings.Append(const Value: string);
begin Add(Value) end;
procedure TStrings.Assign(Source: TPersistent);
var Items: TStrings;
begin
  if not (Source is TStrings) then begin
    inherited Assign(Source);
    Exit
  end;
  Items := TStrings(Source);
  BeginUpdate;
  try
    Clear;
    FNameValueSeparator := Items.FNameValueSeparator;
    FDelimiter := Items.FDelimiter;
    FQuoteChar := Items.FQuoteChar;
    FStrictDelimiter := Items.FStrictDelimiter;
    FLineBreak := Items.FLineBreak;
    FTrailingLineBreak := Items.FTrailingLineBreak;
    AddStrings(Items)
  finally EndUpdate end
end;
function TStrings.Equals(Other: TStrings): Boolean;
var I: Integer;
begin
  if (Other = nil) or (Count <> Other.Count) then Exit(False);
  for I := 0 to Count-1 do if Get(I) <> Other[I] then Exit(False);
  Result := True
end;
procedure TStrings.InsertObject(Index: Integer; const Value: string; Obj: TObject);
begin
  BeginUpdate;
  try
    Insert(Index,Value);
    PutObject(Index,Obj)
  finally EndUpdate end
end;
procedure TStrings.Move(CurIndex,NewIndex: Integer);
var S: string; Obj: TObject;
begin
  if CurIndex = NewIndex then Exit;
  BeginUpdate;
  try
    Obj := GetObject(CurIndex);
    S := Get(CurIndex);
    PutObject(CurIndex,nil);
    Delete(CurIndex);
    InsertObject(NewIndex,S,Obj)
  finally EndUpdate end
end;
function TStrings.Pop: string;
begin
  if Count = 0 then Exit('');
  Result := Get(Count-1);
  Delete(Count-1)
end;
function TStrings.Shift: string;
begin
  if Count = 0 then Exit('');
  Result := Get(0);
  Delete(0)
end;
function TStrings.DoCompareText(const A,B: string): PtrInt;
begin Result := CompareText(A,B) end;
function TStrings.IndexOf(const Value: string): Integer;
begin Result := IndexOf(Value,0) end;
function TStrings.IndexOf(const Value: string; Start: Integer): Integer;
var I: Integer;
begin
  if Start < 0 then Inc(Start,Count);
  if Start < 0 then Start := 0;
  for I := Start to Count-1 do if DoCompareText(Get(I),Value) = 0 then Exit(I);
  Result := -1
end;
function TStrings.LastIndexOf(const Value: string; Start: Integer): Integer;
var I: Integer;
begin
  if Start < 0 then Inc(Start,Count);
  if Start < 0 then Start := 0;
  if Start >= Count then Start := Count-1;
  for I := Start downto 0 do if DoCompareText(Get(I),Value) = 0 then Exit(I);
  Result := -1
end;
function TStrings.IndexOfName(const Name: string): Integer;
var I,P: Integer; S: string;
begin
  for I := 0 to Count-1 do begin
    S := Get(I);
    P := Pos(FNameValueSeparator,S);
    if (P > 0) and (DoCompareText(Name,Copy(S,1,P-1)) = 0) then Exit(I)
  end;
  Result := -1
end;
function TStrings.IndexOfObject(Obj: TObject): Integer;
var I: Integer;
begin
  for I := 0 to Count-1 do if GetObject(I) = Obj then Exit(I);
  Result := -1
end;
function TStrings.Contains(const Value: string): Boolean;
begin Result := IndexOf(Value) >= 0 end;
function TStrings.ContainsName(const Name: string): Boolean;
begin Result := IndexOfName(Name) >= 0 end;
function TStrings.ContainsObject(Obj: TObject): Boolean;
begin Result := IndexOfObject(Obj) >= 0 end;
function TStrings.ExtractName(const Value: string): string;
begin Result := Copy(Value,1,Pos(FNameValueSeparator,Value)-1) end;
procedure TStrings.GetNameValue(Index: Integer; out Name,Value: string);
var P: SizeInt;
begin
  Value := Get(Index);
  P := Pos(FNameValueSeparator,Value);
  if P > 0 then begin
    Name := Copy(Value,1,P-1);
    Value := Copy(Value,P+1,Length(Value))
  end else begin
    Name := '';
    case FMissingSeparator of
      mnvaName: begin Name := Value; Value := '' end;
      mnvaEmpty: Value := '';
      mnvaError: raise EStringListError.Create('No name=value pair at position '+IntToStr(Index))
    end
  end
end;
function TStrings.GetName(Index: Integer): string;
var Value: string;
begin GetNameValue(Index,Result,Value) end;
function TStrings.GetValueFromIndex(Index: Integer): string;
var Name: string;
begin GetNameValue(Index,Name,Result) end;
procedure TStrings.SetValueFromIndex(Index: Integer; const Value: string);
begin
  if Value = '' then Delete(Index)
  else begin
    if Index < 0 then Index := Add('');
    Put(Index,GetName(Index)+FNameValueSeparator+Value)
  end
end;
function TStrings.GetValue(const Name: string): string;
var I: Integer;
begin
  I := IndexOfName(Name);
  if I < 0 then Exit('');
  Result := GetValueFromIndex(I)
end;
procedure TStrings.SetValue(const Name, Value: string);
var I: Integer;
begin
  I := IndexOfName(Name);
  if Value = '' then begin
    if I >= 0 then Delete(I)
  end else if I >= 0 then Put(I,Name+FNameValueSeparator+Value)
  else Add(Name+FNameValueSeparator+Value)
end;
function TStrings.ToStringArray: TStringDynArray;
begin Result := ToStringArray(0,Count-1) end;
function TStrings.ToStringArray(First,Last: Integer): TStringDynArray;
var I: Integer;
begin
  if First > Last then Exit(nil);
  SetLength(Result,Last-First+1);
  for I := First to Last do Result[I-First] := Get(I)
end;
function TStrings.ToObjectArray: TObjectDynArray;
begin Result := ToObjectArray(0,Count-1) end;
function TStrings.ToObjectArray(First,Last: Integer): TObjectDynArray;
var I: Integer;
begin
  if First > Last then Exit(nil);
  SetLength(Result,Last-First+1);
  for I := First to Last do Result[I-First] := GetObject(I)
end;
function TStrings.GetSkipLastLineBreak: Boolean;
begin Result := not FTrailingLineBreak end;
procedure TStrings.SetSkipLastLineBreak(Value: Boolean);
begin FTrailingLineBreak := not Value end;
function TStrings.Join(const Sep: string; Quote: Char; Strict,Trailing: Boolean): string;
var I,N: Integer; S: string; J,P,Total: SizeInt; Quoted: array of Boolean; Items: TStringDynArray;
begin
  N := Count;
  if N = 0 then Exit('');
  { Snapshot each virtual getter once. Both passes must use the same bytes. }
  Items := ToStringArray(0,N-1);
  Total := (N-1)*Length(Sep);
  if Trailing then Inc(Total,Length(Sep));
  if Quote <> #0 then SetLength(Quoted,N);
  for I := 0 to N-1 do begin
    S := Items[I];
    Inc(Total,Length(S));
    if Quote <> #0 then begin
      Quoted[I] := FAlwaysQuote or ((N = 1) and (S = ''));
      for J := 1 to Length(S) do
        if S[J] = Quote then begin Quoted[I] := True; Inc(Total) end
        else if (S[J] = Sep[1]) or (not Strict and (Ord(S[J]) <= 32)) then Quoted[I] := True;
      if Quoted[I] then Inc(Total,2)
    end
  end;
  SetLength(Result,Total);
  P := 1;
  for I := 0 to N-1 do begin
    S := Items[I];
    if (Quote <> #0) and Quoted[I] then begin
      Result[P] := Quote; Inc(P);
      for J := 1 to Length(S) do begin
        Result[P] := S[J]; Inc(P);
        if S[J] = Quote then begin Result[P] := Quote; Inc(P) end
      end;
      Result[P] := Quote; Inc(P)
    end else if S <> '' then begin
      System.Move(S[1],Result[P],Length(S));
      Inc(P,Length(S))
    end;
    if ((I < N-1) or Trailing) and (Sep <> '') then begin
      System.Move(Sep[1],Result[P],Length(Sep));
      Inc(P,Length(Sep))
    end
  end
end;
function TStrings.GetTextStr: string;
begin Result := Join(FLineBreak,#0,True,FTrailingLineBreak) end;
procedure TStrings.SetTextStr(const Value: string);
begin ReadLines(Value,True) end;
procedure TStrings.AddText(const Value: string);
begin ReadLines(Value,False) end;
procedure TStrings.ReadLines(const Value: string; Replace: Boolean);
var I,Start,N: SizeInt;
begin
  BeginUpdate;
  try
    if Replace then Clear;
    I := 1;
    N := Length(Value);
    while I <= N do begin
      Start := I;
      if FLineBreak = #10 then begin
        while (I <= N) and (Value[I] <> #10) and (Value[I] <> #13) do Inc(I);
        Add(Copy(Value,Start,I-Start));
        if (I <= N) and (Value[I] = #13) then Inc(I);
        if (I <= N) and (Value[I] = #10) then Inc(I)
      end else begin
        I := Pos(FLineBreak,Value,Start);
        if I = 0 then begin Add(Copy(Value,Start,N)); Break end;
        Add(Copy(Value,Start,I-Start));
        Inc(I,Length(FLineBreak))
      end
    end
  finally EndUpdate end
end;
function TStrings.GetDelimitedText: string;
begin Result := Join(FDelimiter,FQuoteChar,FStrictDelimiter,False) end;
procedure TStrings.SetDelimitedText(const Value: string);
begin ReadDelimited(Value,FDelimiter,FQuoteChar,FStrictDelimiter,True) end;
procedure TStrings.AddDelimitedText(const Value: string);
begin ReadDelimited(Value,FDelimiter,FQuoteChar,FStrictDelimiter,False) end;
procedure TStrings.AddDelimitedText(const Value: string; Sep: Char; Strict: Boolean);
begin ReadDelimited(Value,Sep,FQuoteChar,Strict,False) end;
function TStrings.GetCommaText: string;
begin Result := Join(',','"',False,False) end;
procedure TStrings.SetCommaText(const Value: string);
begin ReadDelimited(Value,',','"',FStrictDelimiter,True) end;
procedure TStrings.AddCommaText(const Value: string);
begin ReadDelimited(Value,',','"',FStrictDelimiter,False) end;
procedure TStrings.ReadDelimited(const Value: string; Sep, Quote: Char; Strict, Replace: Boolean);
var I,N,Start,J,K,Escapes: SizeInt; First: Boolean; S: string;
begin
  BeginUpdate;
  try
    if Replace then Clear;
    I := 1;
    N := Length(Value);
    First := True;
    while I <= N do begin
      if not First and (Value[I] = Sep) then Inc(I);
      if not Strict then while (I <= N) and (Ord(Value[I]) <= 32) do Inc(I);
      if I > N then begin
        if not First then Add('');
        Break
      end;
      if (Quote <> #0) and (Value[I] = Quote) then begin
        Inc(I);
        Start := I;
        Escapes := 0;
        while I <= N do begin
          if Value[I] = Quote then begin
            if (I = N) or (Value[I+1] <> Quote) then Break;
            Inc(Escapes);
            Inc(I)
          end;
          Inc(I)
        end;
        if Escapes = 0 then Add(Copy(Value,Start,I-Start))
        else begin
          SetLength(S,I-Start-Escapes);
          J := Start;
          for K := 1 to Length(S) do begin
            S[K] := Value[J];
            if Value[J] = Quote then Inc(J);
            Inc(J)
          end;
          Add(S)
        end;
        Inc(I)
      end else begin
        Start := I;
        while (I <= N) and (Value[I] <> Sep) and (Strict or (Ord(Value[I]) > 32)) do Inc(I);
        Add(Copy(Value,Start,I-Start))
      end;
      if not Strict then while (I <= N) and (Ord(Value[I]) <= 32) do Inc(I);
      First := False
    end
  finally EndUpdate end
end;
constructor TStringList.Create;
begin inherited Create end;
constructor TStringList.Create(AOwnsObjects: Boolean);
begin inherited Create; FOwnsObjects := AOwnsObjects end;
destructor TStringList.Destroy;
begin Truncate(0); inherited Destroy end;
procedure TStringList.Changing;
begin
  if (FUpdateCount = 0) and Assigned(FOnChanging) then FOnChanging(Self)
end;
procedure TStringList.Changed;
begin
  if (FUpdateCount = 0) and Assigned(FOnChange) then FOnChange(Self)
end;
procedure TStringList.SetUpdateState(Updating: Boolean);
begin if Updating then Changing else Changed end;
procedure TStringList.CheckIndex(Index: Integer);
begin
  if (Index < 0) or (Index >= FCount) then
    raise EStringListError.Create('List index ('+IntToStr(Index)+') out of bounds')
end;
function TStringList.Get(Index: Integer): string;
begin CheckIndex(Index); Result := FItems[Index].FString end;
procedure TStringList.Put(Index: Integer; const Value: string);
begin
  if Sorted then raise EStringListError.Create('Operation not allowed on sorted list');
  CheckIndex(Index);
  Changing;
  FItems[Index].FString := Value;
  Changed
end;
function TStringList.GetObject(Index: Integer): TObject;
begin CheckIndex(Index); Result := FItems[Index].FObject end;
procedure TStringList.PutObject(Index: Integer; Obj: TObject);
begin
  CheckIndex(Index);
  Changing;
  FItems[Index].FObject := Obj;
  Changed
end;
function TStringList.GetCount: Integer;
begin Result := FCount end;
function TStringList.GetCapacity: Integer;
begin Result := Length(FItems) end;
procedure TStringList.ReleaseItem(Index: Integer);
var Obj: TObject;
begin
  Obj := FItems[Index].FObject;
  FItems[Index].FObject := nil;
  FItems[Index].FString := '';
  if FOwnsObjects then Obj.Free
end;
procedure TStringList.Truncate(NewCount: Integer);
var I: Integer;
begin
  for I := NewCount to FCount-1 do ReleaseItem(I);
  FCount := NewCount
end;
procedure TStringList.SetCapacity(Value: Integer);
begin
  if Value < 0 then raise EStringListError.Create('List capacity ('+IntToStr(Value)+') exceeded');
  if Value < FCount then Truncate(Value);
  SetLength(FItems,Value)
end;
procedure TStringList.Clear;
begin
  if FCount = 0 then Exit;
  Changing;
  SetCapacity(0);
  Changed
end;
procedure TStringList.InsertItem(Index: Integer; const Value: string; Obj: TObject);
var I: Integer;
begin
  Changing;
  if FCount = Length(FItems) then begin
    if FCount = 0 then SetCapacity(4)
    else if FCount < 256 then SetCapacity(FCount*4)
    else SetCapacity(FCount+FCount div 4)
  end;
  for I := FCount downto Index+1 do FItems[I] := FItems[I-1];
  FItems[Index].FString := Value;
  FItems[Index].FObject := Obj;
  Inc(FCount);
  Changed
end;
procedure TStringList.Insert(Index: Integer; const Value: string);
begin
  if FSortStyle = sslAuto then raise EStringListError.Create('Operation not allowed on sorted list');
  if Index <> FCount then CheckIndex(Index);
  InsertItem(Index,Value,nil)
end;
function TStringList.DoAddObject(const Value: string; Obj: TObject): Integer;
begin
  Result := FCount;
  if (FSortStyle = sslAuto) and Find(Value,Result) then
    case FDuplicates of
      dupIgnore: Exit;
      dupError: raise EStringListError.Create('String list does not allow duplicates')
    end;
  InsertItem(Result,Value,Obj)
end;
procedure TStringList.Delete(Index: Integer);
var I: Integer;
begin
  CheckIndex(Index);
  Changing;
  ReleaseItem(Index);
  Dec(FCount);
  for I := Index to FCount-1 do FItems[I] := FItems[I+1];
  FItems[FCount].FString := '';
  FItems[FCount].FObject := nil;
  Changed
end;
procedure TStringList.ExchangeItems(A,B: Integer);
var Tmp: TStringItem;
begin Tmp := FItems[A]; FItems[A] := FItems[B]; FItems[B] := Tmp end;
procedure TStringList.Exchange(A,B: Integer);
begin
  CheckIndex(A);
  CheckIndex(B);
  Changing;
  ExchangeItems(A,B);
  Changed
end;
function TStringList.DoCompareText(const A,B: string): PtrInt;
begin
  if FCaseSensitive then Result := CompareStr(A,B)
  else Result := CompareText(A,B)
end;
function TStringList.GetSorted: Boolean;
begin Result := FSortStyle <> sslNone end;
procedure TStringList.SetSorted(Value: Boolean);
begin if Value then SetSortStyle(sslAuto) else SetSortStyle(sslNone) end;
procedure TStringList.SetSortStyle(Value: TStringsSortStyle);
begin
  if Value = FSortStyle then Exit;
  if Value = sslAuto then Sort;
  FSortStyle := Value
end;
procedure TStringList.SetCaseSensitive(Value: Boolean);
begin
  if Value = FCaseSensitive then Exit;
  FCaseSensitive := Value;
  if FSortStyle = sslAuto then SortItems(nil)
end;
function TStringList.Find(const Value: string; out Index: Integer): Boolean;
var L,R,M: Integer; C: PtrInt;
begin
  Index := -1;
  if not Sorted then raise EListError.Create('Cannot use method "Find" on unsorted list');
  Result := False;
  L := 0;
  R := FCount-1;
  while L <= R do begin
    M := L+(R-L) div 2;
    C := DoCompareText(Value,FItems[M].FString);
    if C > 0 then L := M+1
    else begin
      if C = 0 then begin
        Result := True;
        if FDuplicates <> dupAccept then begin Index := M; Exit end
      end;
      R := M-1
    end
  end;
  Index := L
end;
function TStringList.IndexOf(const Value: string): Integer;
begin
  if not Sorted then Result := inherited IndexOf(Value,0)
  else if not Find(Value,Result) then Result := -1
end;
function TStringList.IndexOf(const Value: string; Start: Integer): Integer;
begin
  if not Sorted then Exit(inherited IndexOf(Value,Start));
  if Start < 0 then Inc(Start,FCount);
  if Start < 0 then Start := 0;
  if not Find(Value,Result) then Exit(-1);
  if Result < Start then begin
    if (Start >= FCount) or (DoCompareText(Value,FItems[Start].FString) <> 0) then Exit(-1);
    Result := Start
  end else
    while (Result > Start) and (DoCompareText(Value,FItems[Result-1].FString) = 0) do Dec(Result)
end;
procedure TStringList.QuickSort(Left,Right: Integer; CompareFn: TStringListSortCompare);
var I,J,Pivot: Integer;
begin
  while Left < Right do begin
    I := Left;
    J := Right;
    Pivot := Left+(Right-Left) div 2;
    repeat
      if Assigned(CompareFn) then begin
        while CompareFn(Self,I,Pivot) < 0 do Inc(I);
        while CompareFn(Self,J,Pivot) > 0 do Dec(J)
      end else begin
        while DoCompareText(FItems[I].FString,FItems[Pivot].FString) < 0 do Inc(I);
        while DoCompareText(FItems[J].FString,FItems[Pivot].FString) > 0 do Dec(J)
      end;
      if I <= J then begin
        if I <> J then begin
          ExchangeItems(I,J);
          if Pivot = I then Pivot := J else if Pivot = J then Pivot := I
        end;
        Inc(I);
        Dec(J)
      end
    until I > J;
    { Recurse only into the smaller partition to bound stack depth. }
    if J-Left < Right-I then begin
      if Left < J then QuickSort(Left,J,CompareFn);
      Left := I
    end else begin
      if I < Right then QuickSort(I,Right,CompareFn);
      Right := J
    end
  end
end;
procedure TStringList.SortItems(CompareFn: TStringListSortCompare);
begin
  if FCount < 2 then Exit;
  Changing;
  QuickSort(0,FCount-1,CompareFn);
  Changed
end;
procedure TStringList.CustomSort(CompareFn: TStringListSortCompare);
begin if FSortStyle <> sslAuto then SortItems(CompareFn) end;
procedure TStringList.Sort;
begin CustomSort(nil) end;
procedure TStrings.LoadFromStream(Stream: TStream);
var S: string; Remaining: Int64;
begin
  Remaining := Stream.Size - Stream.Position;
  if Remaining > High(Integer) then raise EStreamError.Create('String data too large');
  if Remaining > 0 then begin
    SetLength(S,Remaining);
    Stream.ReadBuffer(S[1],Length(S))
  end;
  SetTextStr(S)
end;
procedure TStrings.SaveToStream(Stream: TStream);
var S: string;
begin
  S := GetTextStr;
  if Length(S) > 0 then Stream.WriteBuffer(S[1],Length(S))
end;
procedure TStrings.LoadFromFile(const FileName: string);
var Stream: TFileStream;
begin
  Stream := TFileStream.Create(FileName,fmOpenRead or fmShareDenyNone);
  try LoadFromStream(Stream) finally Stream.Free end
end;
procedure TStrings.SaveToFile(const FileName: string);
var Stream: TFileStream;
begin
  Stream := TFileStream.Create(FileName,fmCreate);
  try SaveToStream(Stream) finally Stream.Free end
end;
initialization
  MainThreadID := GetCurrentThreadID;
finalization
  ActiveThread.Free;
end.
)pas";

    return {};
}
} // namespace Ftl::Pascal
