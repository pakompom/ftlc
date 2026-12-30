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
