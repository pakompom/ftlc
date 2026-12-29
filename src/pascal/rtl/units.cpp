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
function Log2(X: Double): Double; external name 'ps_log2';
function Log10(X: Double): Double; external name 'ps_log10';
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
  TByteArray = array[0..32767] of Byte;
  PByteArray = ^TByteArray;
  TStringArray = array of string;
  TEventType = (etCustom,etInfo,etWarning,etError,etDebug);
  TEventTypes = set of TEventType;
  TReplaceFlag = (rfReplaceAll, rfIgnoreCase);
  TReplaceFlags = set of TReplaceFlag;
  THandle = Integer;
  TBackTraceStrFunc = function(Address: Pointer): ShortString;
  TSystemTime = record
    Year,Month,DayOfWeek,Day,Hour,Minute,Second,MilliSecond: Word;
  end;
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
function EncodeTime(Hour,Minute,Second,MS: Word): TDateTime;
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
function EncodeTime(Hour,Minute,Second,MS: Word): TDateTime;
begin
  if (Hour>23) or (Minute>59) or (Second>59) or (MS>999) then raise EConvertError.Create('Invalid time');
  Result := (((Hour*60+Minute)*60+Second)*1000+MS)/86400000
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
end.
)pas";

    if (name == "dateutils") return R"pas(
unit DateUtils;
interface
const UnixEpoch = 25569;
function CompareDateTime(A,B: TDateTime): Integer; external name 'ps_compare_date';
function DateTimeToUnix(Value: TDateTime; InputIsUTC: Boolean = True): Int64; external name 'ps_date_to_unix';
function UnixToDateTime(Seconds: Int64; ReturnUTC: Boolean = True): TDateTime; external name 'ps_unix_to_date';
implementation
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
  soFromBeginning = 0;
  soFromCurrent = 1;
  soFromEnd = 2;
type
  TPoint = Types.TPoint;
  TRect = Types.TRect;
  TSize = Types.TSize;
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
  TDuplicates = (dupIgnore,dupAccept,dupError);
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
  EComponentError = class(Exception) end;
  TComponent = class(TObject)
  private
    FOwner: TComponent;
    FChildren: TList;
    function GetComponent(Index: Integer): TComponent;
    function GetComponentCount: Integer;
  public
    constructor Create(AOwner: TComponent); virtual;
    destructor Destroy; override;
    procedure InsertComponent(Child: TComponent);
    procedure RemoveComponent(Child: TComponent);
    property Owner: TComponent read FOwner;
    property ComponentCount: Integer read GetComponentCount;
    property Components[Index: Integer]: TComponent read GetComponent;
  end;
  EStreamError = class(Exception) end;
  EReadError = class(EStreamError) end;
  EWriteError = class(EStreamError) end;
  EFOpenError = class(EStreamError) end;
  EFCreateError = class(EStreamError) end;
  TStream = class(TObject)
  private
    function GetPosition: Int64;
    procedure SetPosition(V: Int64);
    function GetSize: Int64; virtual;
  public
    function Read(var Buffer; Count: Integer): Integer; virtual; abstract;
    function Write(const Buffer; Count: Integer): Integer; virtual; abstract;
    function Seek(Offset: Int64; Origin: Integer): Int64; virtual; abstract;
    procedure ReadBuffer(var Buffer; Count: Integer);
    procedure WriteBuffer(const Buffer; Count: Integer);
    function ReadByte: Byte;
    procedure WriteByte(B: Byte);
    function CopyFrom(Source: TStream; Count: Int64): Int64;
    property Position: Int64 read GetPosition write SetPosition;
    property Size: Int64 read GetSize;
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
  public
    constructor Create(AHandle: THandle);
    function Read(var Buffer; Count: Integer): Integer; override;
    function Write(const Buffer; Count: Integer): Integer; override;
    function Seek(Offset: Int64; Origin: Integer): Int64; override;
    property Handle: THandle read FHandle;
  end;
  TFileStream = class(THandleStream)
  public
    constructor Create(const FileName: string; Mode: Integer);
    destructor Destroy; override;
  end;
  TMemoryStream = class(TStream)
  private
    FData: TBytes;
    FPosition: Int64;
    function GetMemory: Pointer;
  public
    function Read(var Buffer; Count: Integer): Integer; override;
    function Write(const Buffer; Count: Integer): Integer; override;
    function Seek(Offset: Int64; Origin: Integer): Int64; override;
    procedure Clear;
    property Memory: Pointer read GetMemory;
  end;
  TStringsEnumerator = class;
  TStrings = class(TObject)
  private
    FNameValueSeparator: Char;
    function GetName(Index: Integer): string;
    function GetValue(const Name: string): string;
    procedure SetValue(const Name, Value: string);
    function GetText: string;
    procedure SetText(const Value: string);
  protected
    function Get(Index: Integer): string; virtual; abstract;
    procedure Put(Index: Integer; const Value: string); virtual; abstract;
    function GetCount: Integer; virtual; abstract;
  public
    constructor Create;
    function Add(const Value: string): Integer; virtual; abstract;
    procedure Delete(Index: Integer); virtual; abstract;
    function IndexOf(const Value: string): Integer;
    function IndexOfName(const Name: string): Integer;
    function GetEnumerator: TStringsEnumerator;
    procedure Clear; virtual; abstract;
    procedure LoadFromStream(Stream: TStream);
    procedure SaveToStream(Stream: TStream);
    procedure LoadFromFile(const FileName: string);
    procedure SaveToFile(const FileName: string);
    property Count: Integer read GetCount;
    property NameValueSeparator: Char read FNameValueSeparator write FNameValueSeparator;
    property Names[Index: Integer]: string read GetName;
    property Values[const Name: string]: string read GetValue write SetValue;
    property Text: string read GetText write SetText;
    property Strings[Index: Integer]: string read Get write Put; default;
  end;
  TStringList = class(TStrings)
  private
    FItems: array of string;
  protected
    function Get(Index: Integer): string; override;
    procedure Put(Index: Integer; const Value: string); override;
    function GetCount: Integer; override;
  public
    function Add(const Value: string): Integer; override;
    procedure Delete(Index: Integer); override;
    procedure Clear; override;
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
constructor TComponent.Create(AOwner: TComponent);
begin
  inherited Create;
  if AOwner <> nil then AOwner.InsertComponent(Self)
end;
destructor TComponent.Destroy;
var Child: TComponent;
begin
  if FOwner <> nil then FOwner.RemoveComponent(Self);
  while ComponentCount > 0 do begin
    Child := TComponent(FChildren.Last);
    RemoveComponent(Child);
    Child.Free
  end;
  FChildren.Free;
  inherited Destroy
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
  if Child.FOwner = Self then Exit;
  if Child.FOwner <> nil then Child.FOwner.RemoveComponent(Child);
  if FChildren = nil then FChildren := TList.Create;
  FChildren.Add(Child);
  Child.FOwner := Self
end;
procedure TComponent.RemoveComponent(Child: TComponent);
begin
  if (Child <> nil) and (Child.FOwner = Self) then begin
    FChildren.Remove(Child);
    Child.FOwner := nil
  end
end;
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
begin Result := Seek(0,soFromCurrent) end;
procedure TStream.SetPosition(V: Int64);
begin Seek(V,soFromBeginning) end;
function TStream.GetSize: Int64;
var Old: Int64;
begin
  Old := GetPosition;
  Result := Seek(0,soFromEnd);
  SetPosition(Old)
end;
procedure TStream.ReadBuffer(var Buffer; Count: Integer);
begin
  if (Count > 0) and (Read(Buffer,Count) <> Count) then raise EReadError.Create('Stream read error')
end;
procedure TStream.WriteBuffer(const Buffer; Count: Integer);
begin
  if (Count > 0) and (Write(Buffer,Count) <> Count) then raise EWriteError.Create('Stream write error')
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
function THandleStream.Seek(Offset: Int64; Origin: Integer): Int64;
begin Result := FileSeek(FHandle,Offset,Origin) end;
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
function TMemoryStream.GetMemory: Pointer;
begin if Length(FData)=0 then Exit(nil); Result := @FData[0] end;
function TMemoryStream.Read(var Buffer; Count: Integer): Integer;
begin
  if (Count <= 0) or (FPosition >= Length(FData)) then Exit(0);
  if Count > Length(FData)-FPosition then Count := Length(FData)-FPosition;
  Move(FData[FPosition],Buffer,Count);
  Inc(FPosition,Count);
  Result := Count
end;
function TMemoryStream.Write(const Buffer; Count: Integer): Integer;
begin
  if Count <= 0 then Exit(0);
  if FPosition > High(Int64)-Count then raise EWriteError.Create('Stream too large');
  if FPosition+Count > Length(FData) then SetLength(FData,FPosition+Count);
  Move(Buffer,FData[FPosition],Count);
  Inc(FPosition,Count);
  Result := Count
end;
function TMemoryStream.Seek(Offset: Int64; Origin: Integer): Int64;
begin
  case Origin of
    soFromBeginning: Result := Offset;
    soFromCurrent: Result := FPosition + Offset;
    soFromEnd: Result := Length(FData) + Offset
    else Exit(-1)
  end;
  if Result < 0 then Exit(-1);
  FPosition := Result
end;
procedure TMemoryStream.Clear;
begin SetLength(FData,0); FPosition := 0 end;
function TStringList.Get(Index: Integer): string;
begin
  if (Index < 0) or (Index >= Length(FItems)) then raise EListError.Create('String index out of bounds');
  Result := FItems[Index]
end;
procedure TStringList.Put(Index: Integer; const Value: string);
begin
  if (Index < 0) or (Index >= Length(FItems)) then raise EListError.Create('String index out of bounds');
  FItems[Index] := Value
end;
function TStringList.GetCount: Integer;
begin Result := Length(FItems) end;
constructor TStrings.Create;
begin FNameValueSeparator := '=' end;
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
function TStringList.Add(const Value: string): Integer;
begin
  Result := Length(FItems);
  SetLength(FItems,Result+1);
  FItems[Result] := Value
end;
procedure TStringList.Delete(Index: Integer);
var I: Integer;
begin
  if (Index < 0) or (Index >= Length(FItems)) then raise EListError.Create('String index out of bounds');
  for I := Index to High(FItems)-1 do FItems[I] := FItems[I+1];
  SetLength(FItems,Length(FItems)-1)
end;
function TStrings.IndexOf(const Value: string): Integer;
var I: Integer;
begin
  for I := 0 to Count-1 do if SameText(Get(I),Value) then Exit(I);
  Result := -1
end;
function TStrings.IndexOfName(const Name: string): Integer;
var I,P: Integer; S: string;
begin
  for I := 0 to Count-1 do begin
    S := Get(I);
    P := Pos(FNameValueSeparator,S);
    if (P > 0) and SameText(Name,Copy(S,1,P-1)) then Exit(I)
  end;
  Result := -1
end;
function TStrings.GetName(Index: Integer): string;
var S: string;
begin
  S := Get(Index);
  Result := Copy(S,1,Pos(FNameValueSeparator,S)-1)
end;
function TStrings.GetValue(const Name: string): string;
var I: Integer; S: string;
begin
  I := IndexOfName(Name);
  if I < 0 then Exit('');
  S := Get(I);
  Result := Copy(S,Pos(FNameValueSeparator,S)+1,Length(S))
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
procedure TStringList.Clear;
begin SetLength(FItems,0) end;
function TStrings.GetText: string;
var I: Integer;
begin
  Result := '';
  for I := 0 to Count-1 do Result := Result + Get(I) + #10
end;
procedure TStrings.SetText(const Value: string);
var I,Start: Integer;
begin
  Clear;
  I := 1;
  while I <= Length(Value) do begin
    Start := I;
    while (I <= Length(Value)) and (Value[I] <> #10) and (Value[I] <> #13) do Inc(I);
    Add(Copy(Value,Start,I-Start));
    if (I <= Length(Value)) and (Value[I] = #13) then Inc(I);
    if (I <= Length(Value)) and (Value[I] = #10) then Inc(I)
  end
end;
procedure TStrings.LoadFromStream(Stream: TStream);
var S: string; Remaining: Int64;
begin
  Remaining := Stream.Size - Stream.Position;
  if Remaining > High(Integer) then raise EStreamError.Create('String data too large');
  if Remaining > 0 then begin
    SetLength(S,Remaining);
    Stream.ReadBuffer(S[1],Length(S))
  end;
  SetText(S)
end;
procedure TStrings.SaveToStream(Stream: TStream);
var S: string;
begin
  S := GetText;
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
