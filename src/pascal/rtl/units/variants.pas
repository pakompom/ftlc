{ The compiler implicitly loads Variants for programs using Variant and
  lowers Variant operations to SysVar routines. }
unit Variants;
{$mode objfpc}{$H+}
interface
uses SysUtils;
type
  EVariantParamNotFoundError = class(EVariantError);
  EVariantInvalidOpError = class(EVariantError);
  EVariantTypeCastError = class(EVariantError);
  EVariantOverflowError = class(EVariantError);
  EVariantInvalidArgError = class(EVariantError);
  EVariantBadVarTypeError = class(EVariantError);
  EVariantBadIndexError = class(EVariantError);
  EVariantArrayLockedError = class(EVariantError);
  EVariantNotAnArrayError = class(EVariantError);
  EVariantArrayCreateError = class(EVariantError);
  EVariantNotImplError = class(EVariantError);
  EVariantOutOfMemoryError = class(EVariantError);
  EVariantUnexpectedError = class(EVariantError);
  EVariantDispatchError = class(EVariantError);
  EVariantRangeCheckError = class(EVariantOverflowError);
  EVariantInvalidNullOpError = class(EVariantInvalidOpError);
  TVariantRelationship = (vrEqual, vrLessThan, vrGreaterThan, vrNotEqual);
  { Null comparison modes raise an error, treat Null as unequal, or sort Null first. }
  TNullCompareRule = (ncrError, ncrStrict, ncrLoose);
const
  OrdinalVarTypes = [varSmallInt, varInteger, varBoolean, varShortInt, varByte, varWord, varLongWord, varInt64, varQWord];
  FloatVarTypes = [varSingle, varDouble, varCurrency, varDecimal];
var
  NullEqualityRule: TNullCompareRule = ncrLoose;
  NullMagnitudeRule: TNullCompareRule = ncrLoose;
  { Raise a cast error for unsupported conversions from Null. }
  NullStrictConvert: Boolean = True;
  NullAsStringValue: AnsiString = '';
  EmptyParam: OleVariant;

function Unassigned: Variant;
function Null: Variant;
function VarType(const V: Variant): TVarType;
function VarTypeDeRef(const V: Variant): TVarType; overload;
function VarTypeDeRef(const V: TVarData): TVarType; overload;
function VarTypeAsText(Kind: TVarType): string;
function VarAsType(const V: Variant; Kind: TVarType): Variant;
procedure VarCast(var Dest: Variant; const Source: Variant; Kind: LongInt);
procedure VarClear(var V: Variant);
procedure VarCheckEmpty(const V: Variant);
function FindVarData(const V: Variant): PVarData;

function VarIsType(const V: Variant; Kind: TVarType): Boolean; overload;
function VarIsType(const V: Variant; const Kinds: array of TVarType): Boolean; overload;
function VarIsByRef(const V: Variant): Boolean;
function VarIsEmpty(const V: Variant): Boolean;
function VarIsNull(const V: Variant): Boolean;
function VarIsClear(const V: Variant): Boolean;
function VarIsCustom(const V: Variant): Boolean;
function VarIsOrdinal(const V: Variant): Boolean;
function VarIsFloat(const V: Variant): Boolean;
function VarIsNumeric(const V: Variant): Boolean;
function VarIsStr(const V: Variant): Boolean;
function VarIsBool(const V: Variant): Boolean;
function VarIsEmptyParam(const V: Variant): Boolean;
function VarIsError(const V: Variant): Boolean; overload;
function VarIsError(const V: Variant; out AResult: HRESULT): Boolean; overload;
function VarAsError(AResult: HRESULT): Variant;
function VarSupports(const V: Variant; const IID: TGUID; out Intf): Boolean; overload;
function VarSupports(const V: Variant; const IID: TGUID): Boolean; overload;

{ String conversions accept Null. }
function VarToStr(const V: Variant): AnsiString;
function VarToStrDef(const V: Variant; const ADefault: AnsiString): AnsiString;
function VarToWideStr(const V: Variant): WideString;
function VarToWideStrDef(const V: Variant; const ADefault: WideString): WideString;
function VarToUnicodeStr(const V: Variant): UnicodeString;
function VarToUnicodeStrDef(const V: Variant; const ADefault: UnicodeString): UnicodeString;
function VarToDateTime(const V: Variant): TDateTime;
function VarFromDateTime(const DateTime: TDateTime): Variant;

function VarSameValue(const A, B: Variant): Boolean;
function VarCompareValue(const A, B: Variant): TVariantRelationship;
function VarInRange(const AValue, AMin, AMax: Variant): Boolean;
function VarEnsureRange(const AValue, AMin, AMax: Variant): Variant;

function VarArrayCreate(const Bounds: array of SizeInt; Kind: TVarType): Variant; overload;
function VarArrayCreate(const Bounds: PVarArrayBoundArray; Dims: SizeInt; Kind: TVarType): Variant; overload;
function VarArrayOf(const Values: array of Variant): Variant;
procedure VarArrayRedim(var A: Variant; HighBound: SizeInt);
function VarArrayAsPSafeArray(const A: Variant): PVarArray;
function VarArrayDimCount(const A: Variant): LongInt;
function VarArrayLowBound(const A: Variant; Dim: LongInt): LongInt;
function VarArrayHighBound(const A: Variant; Dim: LongInt): LongInt;
function VarArrayLock(const A: Variant): Pointer;
procedure VarArrayUnlock(const A: Variant);
function VarArrayRef(const A: Variant): Variant;
function VarArrayGet(const A: Variant; const Indices: array of LongInt): Variant;
procedure VarArrayPut(var A: Variant; const Value: Variant; const Indices: array of LongInt);
function VarIsArray(const A: Variant): Boolean; overload;
function VarIsArray(const A: Variant; AResolveByRef: Boolean): Boolean; overload;
function VarTypeIsValidArrayType(const Kind: TVarType): Boolean;
function VarTypeIsValidElementType(const Kind: TVarType): Boolean;

type
  TSysVarOp = (voAdd, voSubtract, voMultiply, voDivide, voDiv, voMod, voAnd, voOr, voXor, voShl, voShr, voPower);
  TSysVarRelation = (vlEqual, vlNotEqual, vlLess, vlGreater, vlLessEqual, vlGreaterEqual);

function SysVarBinary(const A, B: Variant; Op: TSysVarOp): Variant;
function SysVarNegate(const A: Variant): Variant;
function SysVarNot(const A: Variant): Variant;
function SysVarRelates(const A, B: Variant; Relation: TSysVarRelation): Boolean;
{ Three-way comparison with Unassigned < Null < all other values. }
function SysVarOrder(const A, B: Variant): Integer;

function SysVarToInteger(const V: Variant): Int64;
function SysVarToUnsigned(const V: Variant): QWord;
function SysVarToReal(const V: Variant): Double;
function SysVarToCurrency(const V: Variant): Currency;
function SysVarToBoolean(const V: Variant): Boolean;
function SysVarToDate(const V: Variant): TDateTime;
function SysVarToText(const V: Variant): AnsiString;
function SysVarToWideText(const V: Variant): UnicodeString;
function SysVarToInterface(const V: Variant): IInterface;
function SysVarFirstChar(const V: Variant): AnsiChar;
function SysVarFirstWideChar(const V: Variant): WideChar;

function SysVarElement(const A: Variant; const Indices: array of Int64): Variant;
procedure SysVarSetElement(var A: Variant; const Value: Variant; const Indices: array of Int64);
{ Bounds-checked element address. }
function SysVarElementPlace(const A: Variant; const Indices: array of Int64): Pointer;
function SysVarLoad(Place: Pointer; Kind: TVarType): Variant;
procedure SysVarStore(Place: Pointer; Kind: TVarType; const Value: Variant);
{ Return zero for unsupported element types. }
function SysVarElementSize(Kind: TVarType): Integer;
procedure VarCopyNoInd(var Dest: Variant; const Source: Variant);
procedure VarCastError; overload;
procedure VarCastError(const V: Variant; const Target: string); overload;
procedure SysVarMismatch;

function SysVarOfInteger(Kind: Integer; Value: Int64): Variant; external name 'ps_variant_integer';
function SysVarOfReal(Kind: Integer; Value: Double): Variant; external name 'ps_variant_real';
function SysVarOfCurrency(Value: Currency): Variant; external name 'ps_variant_currency';
function SysVarOfBoolean(Value: Boolean): Variant; external name 'ps_variant_boolean';
function SysVarOfText(const Value: AnsiString): Variant; external name 'ps_variant_text';
function SysVarOfWide(const Value: UnicodeString): Variant; external name 'ps_variant_wide';
function SysVarOfInterface(const Value: IInterface): Variant; external name 'ps_variant_interface';
{ Pascal dynamic arrays store Boolean elements in one byte. }
function SysVarOfItems(Items: Pointer; Count: Int64; Kind, Size: Integer): Variant;
function SysVarItemCount(const V: Variant): Int64;
procedure SysVarCopyItems(const V: Variant; Items: Pointer; Kind, Size: Integer);

function SysVarNewArray(Kind: Integer; Shape, Source: PVarArray): Variant; external name 'ps_variant_array';

implementation

function TextOf(const V: Variant): AnsiString; external name 'ps_text_of';
function WideOf(const V: Variant): UnicodeString; external name 'ps_wide_of';
function InterfaceOf(const V: Variant): IInterface; external name 'ps_interface_of';
function RealOf(const V: Variant): Double; external name 'ps_real_of';
function CurrencyOf(const V: Variant): Currency; external name 'ps_currency_of';

type
  { Operand categories for operator dispatch. }
  TClassOf = (cEmpty, cNull, cSmall, cLarge, cReal, cCurrency, cDate, cBoolean, cText, cOther);

function KindOf(const V: Variant): TVarType; inline;
begin Result := TVarData(V).VType end;

{ Dereference a varByRef value. }
function Direct(const V: Variant): Variant;
begin
  if KindOf(V) = varVariant or varByRef then Result := PVariant(TVarData(V).VPointer)^
  else Result := SysVarLoad(TVarData(V).VPointer,KindOf(V) and not varByRef)
end;

function WholeOf(const V: Variant): Int64;
begin
  case KindOf(V) of
    varShortInt: Result := TVarData(V).VShortInt;
    varByte: Result := TVarData(V).VByte;
    varSmallInt: Result := TVarData(V).VSmallInt;
    varWord: Result := TVarData(V).VWord;
    varInteger, varError: Result := TVarData(V).VInteger;
    varLongWord: Result := TVarData(V).VLongWord;
    varBoolean: Result := SmallInt(TVarData(V).VBoolean);
    else Result := TVarData(V).VInt64
  end
end;

function ClassOf(const V: Variant): TClassOf;
begin
  case KindOf(V) of
    varEmpty: Result := cEmpty;
    varNull: Result := cNull;
    varShortInt, varByte, varSmallInt, varWord, varInteger: Result := cSmall;
    varLongWord, varInt64, varQWord: Result := cLarge;
    varSingle, varDouble: Result := cReal;
    varCurrency: Result := cCurrency;
    varDate: Result := cDate;
    varBoolean: Result := cBoolean;
    varString, varOleStr, varUString: Result := cText;
    else Result := cOther
  end
end;

function VarTypeAsText(Kind: TVarType): string;
const Names: array[0..21] of string = ('Empty', 'Null', 'Smallint', 'Integer', 'Single', 'Double', 'Currency', 'Date',
  'OleStr', 'Dispatch', 'Error', 'Boolean', 'Variant', 'Unknown', 'Decimal', '$F', 'ShortInt', 'Byte', 'Word', 'LongWord',
  'Int64', 'QWord');
begin
  if Kind and varArray <> 0 then Exit('Array of ' + VarTypeAsText(Kind and varTypeMask));
  if Kind and varByRef <> 0 then Exit('Ref to ' + VarTypeAsText(Kind and varTypeMask));
  case Kind of
    0..21: Result := Names[Kind];
    varString: Result := 'AnsiString';
    varUString: Result := 'UnicodeString';
    varAny: Result := 'Any';
    else Result := '$' + IntToHex(Kind,4)
  end
end;
procedure VarCopyNoInd(var Dest: Variant; const Source: Variant);
begin
  if KindOf(Source) and varByRef <> 0 then Dest := Direct(Source)
  else Dest := Source
end;
procedure VarCastError;
begin raise EVariantTypeCastError.Create('Invalid variant type cast') end;
procedure VarCastError(const V: Variant; const Target: string);
begin
  if VarIsNull(V) and not NullStrictConvert then Exit;
  raise EVariantTypeCastError.CreateFmt('Could not convert variant of type (%s) into type (%s)',[VarTypeAsText(KindOf(V)), Target])
end;
procedure SysVarMismatch;
begin raise EVariantError.Create('Invalid variant type cast') end;

function ValueText(const V: Variant): AnsiString;
begin if KindOf(V) = varString then Result := TextOf(V) else Result := AnsiString(WideOf(V)) end;

function TextToReal(const S: string): Double;
var Settings: TFormatSettings;
begin
  Settings := DefaultFormatSettings;
  if (S = '') or (S[1] <= ' ') or (S[Length(S)] <= ' ') or
     not TryStrToFloat(StringReplace(S,Settings.ThousandSeparator,'',[rfReplaceAll]),Result,Settings) then SysVarMismatch
end;
function TextToDate(const S: string): TDateTime;
begin if not TryStrToDateTime(S,Result) then SysVarMismatch end;
function TextToBoolean(const S: string): Boolean;
begin if not TryStrToBool(Trim(S),Result) then SysVarMismatch end;

function SysVarToInteger(const V: Variant): Int64;
begin
  Result := 0;
  case ClassOf(V) of
    cEmpty: Result := 0;
    cSmall, cLarge, cBoolean: Result := WholeOf(V);
    cReal, cDate: Result := Round(RealOf(V));
    cCurrency: Result := Round(CurrencyOf(V));
    cText: if (Trim(ValueText(V)) <> ValueText(V)) or not TryStrToInt64(ValueText(V),Result) then SysVarMismatch;
    else
      if KindOf(V) and varByRef <> 0 then Exit(SysVarToInteger(Direct(V)));
      VarCastError(V,'Int64')
  end
end;
function SysVarToUnsigned(const V: Variant): QWord;
begin
  Result := 0;
  case ClassOf(V) of
    cText: if (Trim(ValueText(V)) <> ValueText(V)) or not TryStrToQWord(ValueText(V),Result) then SysVarMismatch;
    cNull, cOther:
      if KindOf(V) and varByRef <> 0 then Result := SysVarToUnsigned(Direct(V)) else VarCastError(V,'QWord');
    else Result := QWord(SysVarToInteger(V))
  end
end;
function SysVarToReal(const V: Variant): Double;
begin
  Result := 0;
  case ClassOf(V) of
    cEmpty: Result := 0;
    cSmall, cLarge, cBoolean: if KindOf(V) = varQWord then Result := TVarData(V).VQWord else Result := WholeOf(V);
    cReal, cDate: Result := RealOf(V);
    cCurrency: Result := CurrencyOf(V);
    cText: Result := TextToReal(ValueText(V));
    else
      if KindOf(V) and varByRef <> 0 then Exit(SysVarToReal(Direct(V)));
      VarCastError(V,'Double')
  end
end;
function SysVarToCurrency(const V: Variant): Currency;
begin
  Result := 0;
  case ClassOf(V) of
    cEmpty: Result := 0;
    cSmall, cLarge, cBoolean: Result := WholeOf(V);
    cCurrency: Result := CurrencyOf(V);
    cReal, cDate: Result := RealOf(V);
    cText: Result := TextToReal(ValueText(V));
    else
      if KindOf(V) and varByRef <> 0 then Exit(SysVarToCurrency(Direct(V)));
      VarCastError(V,'Currency')
  end
end;
function SysVarToBoolean(const V: Variant): Boolean;
begin
  Result := False;
  case ClassOf(V) of
    cEmpty: Result := False;
    cSmall, cLarge, cBoolean: Result := WholeOf(V) <> 0;
    cReal, cDate: Result := RealOf(V) <> 0;
    cCurrency: Result := CurrencyOf(V) <> 0;
    cText: Result := TextToBoolean(ValueText(V));
    else
      if KindOf(V) and varByRef <> 0 then Exit(SysVarToBoolean(Direct(V)));
      VarCastError(V,'Boolean')
  end
end;
function SysVarToDate(const V: Variant): TDateTime;
begin
  Result := 0;
  case ClassOf(V) of
    cText: Result := TextToDate(ValueText(V));
    cNull, cOther:
      if KindOf(V) and varByRef <> 0 then Result := SysVarToDate(Direct(V)) else VarCastError(V,'Date');
    else Result := SysVarToReal(V)
  end
end;
function PlainText(const V: Variant; const Target: string): AnsiString;
begin
  Result := NullAsStringValue;
  case ClassOf(V) of
    cEmpty: Result := '';
    cSmall, cLarge: if KindOf(V) = varQWord then Result := UIntToStr(TVarData(V).VQWord) else Result := IntToStr(WholeOf(V));
    cBoolean: Result := BoolToStr(WholeOf(V) <> 0,True);
    cReal: Result := FloatToStr(RealOf(V));
    cCurrency: Result := CurrToStr(CurrencyOf(V));
    cDate: Result := DateTimeToStr(RealOf(V));
    cText: Result := ValueText(V);
    else
      if KindOf(V) and varByRef <> 0 then Exit(PlainText(Direct(V),Target));
      if not VarIsNull(V) then SysVarMismatch;
      VarCastError(V,Target)
  end
end;
function SysVarToText(const V: Variant): AnsiString;
begin Result := PlainText(V,'AnsiString') end;
function SysVarToWideText(const V: Variant): UnicodeString;
begin
  if (KindOf(V) = varOleStr) or (KindOf(V) = varUString) then Result := WideOf(V)
  else Result := UnicodeString(PlainText(V,'OleStr'))
end;
function SysVarToInterface(const V: Variant): IInterface;
begin
  case KindOf(V) of
    varEmpty: Result := nil;
    varUnknown, varDispatch: Result := InterfaceOf(V);
    else
      if KindOf(V) and varByRef <> 0 then Exit(SysVarToInterface(Direct(V)));
      VarCastError(V,'Unknown')
  end
end;
function SysVarFirstChar(const V: Variant): AnsiChar;
var S: AnsiString;
begin
  S := SysVarToText(V);
  if S = '' then Result := #0 else Result := S[1]
end;
function SysVarFirstWideChar(const V: Variant): WideChar;
var S: UnicodeString;
begin
  S := SysVarToWideText(V);
  if S = '' then Result := #0 else Result := S[1]
end;

{ Use varInteger for results in the signed 32-bit range. }
function Fitting(Value: Int64): Variant;
begin
  if (Value >= Low(LongInt)) and (Value <= High(LongInt)) then Result := SysVarOfInteger(varInteger,Value)
  else Result := SysVarOfInteger(varInt64,Value)
end;
function InvalidOperation(const A: Variant; const Name: string): Variant;
begin
  raise EVariantInvalidOpError.CreateFmt('Invalid variant operation %s %s',[Name, VarTypeAsText(KindOf(A))])
end;
procedure InvalidPair(const A, B: Variant; const Name: string);
begin
  raise EVariantInvalidOpError.CreateFmt('Invalid variant operation %s %s %s',
    [VarTypeAsText(KindOf(A)), Name, VarTypeAsText(KindOf(B))])
end;

{ Promote to Double on integer overflow. }
function WholeArithmetic(X, Y: Int64; Op: TSysVarOp; Large: Boolean): Variant;
var Value: Int64; Overflow: Boolean; Real: Double;
begin
  {$push}{$Q-}{$R-}
  case Op of
    voAdd: begin
      Value := X+Y;
      Overflow := (X xor Value) and (Y xor Value) < 0;
      Real := Double(X)+Double(Y)
    end;
    voSubtract: begin
      Value := X-Y;
      Overflow := (X xor Y) and (X xor Value) < 0;
      Real := Double(X)-Double(Y)
    end;
    else begin
      Value := X*Y;
      Real := Double(X)*Double(Y);
      Overflow := Abs(Real-Double(Value)) > 1e9
    end
  end;
  {$pop}
  if Overflow then Result := SysVarOfReal(varDouble,Real)
  else if Large then Result := SysVarOfInteger(varInt64,Value)
  else Result := Fitting(Value)
end;
function MoneyArithmetic(X, Y: Currency; Op: TSysVarOp): Variant;
begin
  case Op of
    voAdd: Result := SysVarOfCurrency(X+Y);
    voSubtract: Result := SysVarOfCurrency(X-Y);
    voMultiply: Result := SysVarOfCurrency(X*Y);
    else Result := SysVarOfCurrency(X/Y)
  end
end;
function RealArithmetic(X, Y: Double; Op: TSysVarOp; Kind: TVarType): Variant;
begin
  case Op of
    voAdd: X := X+Y;
    voSubtract: X := X-Y;
    voMultiply: X := X*Y;
    else begin
      if Y = 0 then raise EZeroDivide.Create('Division by zero');
      X := X/Y
    end
  end;
  Result := SysVarOfReal(Kind,X)
end;

function Arithmetic(const A, B: Variant; X, Y: TClassOf; Op: TSysVarOp): Variant;
begin
  if (Op = voAdd) and (X = cText) and (Y = cText) then begin
    if (KindOf(A) = varString) and (KindOf(B) = varString) then Result := SysVarOfText(TextOf(A)+TextOf(B))
    else Result := SysVarOfWide(SysVarToWideText(A)+SysVarToWideText(B));
    Exit
  end;
  if Op = voDivide then begin
    if (X = cCurrency) and (Y <> cDate) and (SysVarToReal(B) <> 0) then Result := MoneyArithmetic(CurrencyOf(A),SysVarToCurrency(B),Op)
    else Result := RealArithmetic(SysVarToReal(A),SysVarToReal(B),Op,varDouble)
  end
  { Date arithmetic uses day offsets and parses string operands as dates. }
  else if ((X = cDate) or (Y = cDate)) and (Op in [voAdd, voSubtract]) then begin
    if (X = cDate) and (Y = cDate) and (Op = voSubtract) then Result := RealArithmetic(RealOf(A),RealOf(B),Op,varDouble)
    else Result := RealArithmetic(SysVarToDate(A),SysVarToDate(B),Op,varDate)
  end
  else if (X = cCurrency) or (Y = cCurrency) then begin
    if (X = cDate) or (Y = cDate) then Result := RealArithmetic(SysVarToReal(A),SysVarToReal(B),Op,varDouble)
    else Result := MoneyArithmetic(SysVarToCurrency(A),SysVarToCurrency(B),Op)
  end
  else if (X in [cSmall, cLarge, cBoolean]) and (Y in [cSmall, cLarge, cBoolean]) and not ((X in [cSmall, cBoolean]) and (Y = cBoolean)) then
    Result := WholeArithmetic(WholeOf(A),WholeOf(B),Op,(X = cLarge) or (Y = cLarge))
  else Result := RealArithmetic(SysVarToReal(A),SysVarToReal(B),Op,varDouble)
end;

{ Convert the exponent and all non-Currency bases to integers. }
function Power(const A, B: Variant; X, Y: TClassOf): Variant;
var Base, Count, Value: Int64; Money: Currency;
begin
  Count := SysVarToInteger(B);
  if X = cCurrency then begin
    Money := 1;
    for Count := Count downto 1 do Money := Money*CurrencyOf(A);
    Exit(SysVarOfCurrency(Money))
  end;
  Base := SysVarToInteger(A);
  Value := Ord(Count >= 0);
  {$push}{$Q-}
  while Count > 0 do begin
    if Odd(Count) then Value := Value*Base;
    Base := Base*Base;
    Count := Count shr 1
  end;
  {$pop}
  if (X = cLarge) or (Y = cLarge) then Result := SysVarOfInteger(varInt64,Value) else Result := Fitting(Value)
end;

{ Integer arithmetic and bitwise operations round non-ordinal operands. }
function Whole(const A, B: Variant; X, Y: TClassOf; Op: TSysVarOp): Variant;
var Ordinals, Large, P, Q: Boolean; M, N, Value: Int64;
begin
  if (Op in [voAnd, voOr, voXor]) and (((Y = cBoolean) and (X in [cSmall, cBoolean, cText])) or ((X = cBoolean) and (Y = cText))) then begin
    { Convert both operands even when the first determines the result. }
    P := SysVarToBoolean(A);
    Q := SysVarToBoolean(B);
    case Op of
      voAnd: Result := SysVarOfBoolean(P and Q);
      voOr: Result := SysVarOfBoolean(P or Q);
      else Result := SysVarOfBoolean(P xor Q)
    end;
    Exit
  end;
  Ordinals := (X in [cEmpty, cSmall, cLarge, cBoolean]) and (Y in [cEmpty, cSmall, cLarge, cBoolean]);
  Large := Ordinals and ((X = cLarge) or (Y = cLarge));
  M := SysVarToInteger(A);
  N := SysVarToInteger(B);
  if (Op in [voDiv, voMod]) and (N = 0) then raise EDivByZero.Create('Division by zero');
  case Op of
    voDiv: Value := M div N;
    voMod: Value := M mod N;
    voAnd: Value := M and N;
    voOr: Value := M or N;
    voXor: Value := M xor N;
    { Use 32-bit shifts for pairs of small ordinal operands. }
    voShl:
      if (Ordinals and not Large) or ((X = cBoolean) and (Y = cText)) then Value := LongInt(LongInt(M) shl (N and 31))
      else Value := M shl (N and 63);
    else
      if (Ordinals and not Large) or ((X = cBoolean) and (Y = cText)) then Value := LongInt(LongWord(M) shr (N and 31))
      else Value := Int64(QWord(M) shr (N and 63))
  end;
  if Large then Result := SysVarOfInteger(varInt64,Value) else Result := Fitting(Value)
end;

const
  OperationNames: array[TSysVarOp] of string = ('+', '-', '*', '/', 'div', 'mod', 'and', 'or', 'xor', 'shl', 'shr', '**');
  RelationNames: array[TSysVarRelation] of string = ('=', '<>', '<', '>', '<=', '>=');

function SysVarBinary(const A, B: Variant; Op: TSysVarOp): Variant;
var X, Y: TClassOf;
begin
  if KindOf(A) and varByRef <> 0 then Exit(SysVarBinary(Direct(A),B,Op));
  if KindOf(B) and varByRef <> 0 then Exit(SysVarBinary(A,Direct(B),Op));
  X := ClassOf(A);
  Y := ClassOf(B);
  if (X = cOther) or (Y = cOther) then InvalidPair(A,B,OperationNames[Op]);
  { Division and modulo treat Unassigned as zero. Other operators
    propagate Unassigned before checking for Null. }
  if Op in [voDivide, voDiv, voMod] then begin
    if (X = cNull) or (Y = cNull) then Exit(SysVarOfInteger(varNull,0));
  end else begin
    if (X = cEmpty) or (Y = cEmpty) then Exit(SysVarOfInteger(varEmpty,0));
    if (X = cNull) or (Y = cNull) then begin
      if Op in [voAnd, voOr] then begin
        { Validate numeric strings even when the other operand is Null. }
        if X = cText then SysVarToInteger(A);
        if Y = cText then SysVarToInteger(B)
      end;
      if Op <> voOr then Exit(SysVarOfInteger(varNull,0));
      if X = cNull then Exit(B);
      Exit(A)
    end
  end;
  if Op = voPower then Result := Power(A,B,X,Y)
  else if Op in [voAdd, voSubtract, voMultiply, voDivide] then Result := Arithmetic(A,B,X,Y,Op)
  else Result := Whole(A,B,X,Y,Op)
end;

function SysVarNegate(const A: Variant): Variant;
begin
  if KindOf(A) and varByRef <> 0 then Exit(SysVarNegate(Direct(A)));
  case ClassOf(A) of
    cNull: Result := A;
    cEmpty: Result := SysVarOfInteger(varSmallInt,0);
    cBoolean: Result := SysVarOfInteger(varSmallInt,-Ord(WholeOf(A) <> 0));
    cSmall:
      if KindOf(A) = varInteger then Result := Fitting(-WholeOf(A))
      else if Abs(WholeOf(A)) <= High(SmallInt) then Result := SysVarOfInteger(varSmallInt,-WholeOf(A))
      else Result := SysVarOfInteger(varInteger,-WholeOf(A));
    cLarge: Result := SysVarOfInteger(varInt64,-WholeOf(A));
    cCurrency: Result := SysVarOfCurrency(-CurrencyOf(A));
    cDate: Result := SysVarOfReal(varDate,-RealOf(A));
    cReal, cText: Result := SysVarOfReal(varDouble,-SysVarToReal(A));
    else Result := InvalidOperation(A,'-')
  end
end;

function SysVarNot(const A: Variant): Variant;
var Number: Int64;
begin
  if KindOf(A) and varByRef <> 0 then Exit(SysVarNot(Direct(A)));
  case ClassOf(A) of
    cNull: Result := A;
    cEmpty: Result := SysVarOfInteger(varShortInt,-1);
    cBoolean: Result := SysVarOfBoolean(WholeOf(A) = 0);
    cSmall, cLarge:
      case KindOf(A) of
        varByte: Result := SysVarOfInteger(varByte,Byte(not WholeOf(A)));
        varWord: Result := SysVarOfInteger(varWord,Word(not WholeOf(A)));
        varLongWord: Result := SysVarOfInteger(varLongWord,LongWord(not WholeOf(A)));
        else Result := SysVarOfInteger(KindOf(A),not WholeOf(A))
      end;
    cText:
      { Try bitwise NOT on integer text before parsing a Boolean. }
      if TryStrToInt64(ValueText(A),Number) then Result := Fitting(not Number)
      else try
        Result := SysVarOfBoolean(not SysVarToBoolean(A))
      except
        on EVariantError do Result := InvalidOperation(A,'not')
      end;
    cOther: Result := InvalidOperation(A,'not');
    else Result := Fitting(not SysVarToInteger(A))
  end
end;

function Sign(Less, Equal: Boolean): Integer;
begin if Equal then Result := 0 else if Less then Result := -1 else Result := 1 end;

function SysVarOrder(const A, B: Variant): Integer;
var X, Y: TClassOf; P, Q: Double; M, N: Currency; S, T: UnicodeString; U, V: AnsiString;
begin
  if KindOf(A) and varByRef <> 0 then Exit(SysVarOrder(Direct(A),B));
  if KindOf(B) and varByRef <> 0 then Exit(SysVarOrder(A,Direct(B)));
  X := ClassOf(A);
  Y := ClassOf(B);
  if (X in [cEmpty, cNull]) or (Y in [cEmpty, cNull]) then begin
    if X = Y then Exit(0);
    if (X = cEmpty) or ((X = cNull) and (Y <> cEmpty)) then Exit(-1);
    Exit(1)
  end;
  if (X = cOther) or (Y = cOther) then begin
    if (KindOf(A) = varUnknown) and (KindOf(B) = varUnknown) then
      Exit(Sign(PtrUInt(TVarData(A).VPointer) < PtrUInt(TVarData(B).VPointer),TVarData(A).VPointer = TVarData(B).VPointer));
    InvalidPair(A,B,'=')
  end;
  { Compare strings lexically, converting a Boolean operand to text. }
  if ((X = cText) and (Y in [cText, cBoolean])) or ((Y = cText) and (X = cBoolean)) then begin
    if (KindOf(A) in [varOleStr]) or (KindOf(B) in [varOleStr]) or (KindOf(A) = varUString) or (KindOf(B) = varUString) then begin
      S := SysVarToWideText(A);
      T := SysVarToWideText(B);
      Exit(Sign(S < T,S = T))
    end;
    U := SysVarToText(A);
    V := SysVarToText(B);
    Exit(Sign(U < V,U = V))
  end;
  { Small integer vs Boolean uses Boolean comparison. In reverse order, True is -1. }
  if (Y = cBoolean) and (X in [cSmall, cBoolean]) then
    Exit(Ord(SysVarToBoolean(A))-Ord(SysVarToBoolean(B)));
  if (X = cDate) or (Y = cDate) then begin
    if X = cText then P := SysVarToDate(A) else P := SysVarToReal(A);
    if Y = cText then Q := SysVarToDate(B) else Q := SysVarToReal(B);
    Exit(Sign(P < Q,P = Q))
  end;
  if (X in [cSmall, cLarge, cBoolean]) and (Y in [cSmall, cLarge, cBoolean]) then
    Exit(Sign(WholeOf(A) < WholeOf(B),WholeOf(A) = WholeOf(B)));
  if (X = cCurrency) or (Y = cCurrency) then begin
    M := SysVarToCurrency(A);
    N := SysVarToCurrency(B);
    Exit(Sign(M < N,M = N))
  end;
  P := SysVarToReal(A);
  Q := SysVarToReal(B);
  Result := Sign(P < Q,P = Q)
end;
function SysVarRelates(const A, B: Variant; Relation: TSysVarRelation): Boolean;
var Order: Integer; Rule: TNullCompareRule;
begin
  Order := SysVarOrder(A,B);
  if VarIsNull(A) or VarIsNull(B) then begin
    if Relation in [vlEqual, vlNotEqual] then Rule := NullEqualityRule else Rule := NullMagnitudeRule;
    if not (VarIsEmpty(A) or VarIsEmpty(B)) then
      case Rule of
        ncrError: raise EVariantInvalidOpError.Create('Invalid NULL variant operation');
        ncrStrict: Exit(Relation = vlNotEqual);
      end
  end;
  case Relation of
    vlEqual: Result := Order = 0;
    vlNotEqual: Result := Order <> 0;
    vlLess: Result := Order < 0;
    vlGreater: Result := Order > 0;
    vlLessEqual: Result := Order <= 0;
    else Result := Order >= 0
  end
end;

function VarAsType(const V: Variant; Kind: TVarType): Variant;
var Value: Int64;
begin
  if KindOf(V) = Kind then Exit(V);
  case Kind of
    varEmpty: Result := SysVarOfInteger(varEmpty,0);
    varNull: Result := SysVarOfInteger(varNull,0);
    varShortInt, varByte, varSmallInt, varWord, varInteger, varLongWord, varInt64: begin
      Value := SysVarToInteger(V);
      case Kind of
        varShortInt: Value := ShortInt(Value);
        varByte: Value := Byte(Value);
        varSmallInt: Value := SmallInt(Value);
        varWord: Value := Word(Value);
        varInteger: Value := LongInt(Value);
        varLongWord: Value := LongWord(Value);
      end;
      Result := SysVarOfInteger(Kind,Value)
    end;
    varQWord: Result := SysVarOfInteger(Kind,Int64(SysVarToUnsigned(V)));
    varSingle: Result := SysVarOfReal(varSingle,Single(SysVarToReal(V)));
    varDouble: Result := SysVarOfReal(varDouble,SysVarToReal(V));
    varCurrency: Result := SysVarOfCurrency(SysVarToCurrency(V));
    varDate: Result := SysVarOfReal(varDate,SysVarToDate(V));
    varBoolean: Result := SysVarOfBoolean(SysVarToBoolean(V));
    varString: Result := SysVarOfText(SysVarToText(V));
    varOleStr, varUString: Result := SysVarOfWide(SysVarToWideText(V));
    varUnknown, varDispatch: Result := SysVarOfInterface(SysVarToInterface(V));
    varVariant: Result := V;
    else VarCastError(V,VarTypeAsText(Kind))
  end
end;

function SysVarLoad(Place: Pointer; Kind: TVarType): Variant;
begin
  case Kind of
    varShortInt: Result := SysVarOfInteger(Kind,PShortInt(Place)^);
    varByte: Result := SysVarOfInteger(Kind,PByte(Place)^);
    varSmallInt: Result := SysVarOfInteger(Kind,PSmallInt(Place)^);
    varWord: Result := SysVarOfInteger(Kind,PWord(Place)^);
    varInteger, varError: Result := SysVarOfInteger(Kind,PLongInt(Place)^);
    varLongWord: Result := SysVarOfInteger(Kind,PLongWord(Place)^);
    varInt64, varQWord: Result := SysVarOfInteger(Kind,PInt64(Place)^);
    varSingle: Result := SysVarOfReal(varSingle,PSingle(Place)^);
    varDouble, varDate: Result := SysVarOfReal(Kind,PDouble(Place)^);
    varCurrency: Result := SysVarOfCurrency(PCurrency(Place)^);
    varBoolean: Result := SysVarOfBoolean(PWordBool(Place)^);
    varString: Result := SysVarOfText(PAnsiString(Place)^);
    varOleStr, varUString: Result := SysVarOfWide(PUnicodeString(Place)^);
    varUnknown, varDispatch: Result := SysVarOfInterface(PInterface(Place)^);
    varVariant: Result := PVariant(Place)^;
    else raise EVariantInvalidArgError.Create('Invalid argument')
  end
end;
procedure SysVarStore(Place: Pointer; Kind: TVarType; const Value: Variant);
begin
  case Kind of
    varShortInt, varByte: PByte(Place)^ := Byte(SysVarToInteger(Value));
    varSmallInt, varWord: PWord(Place)^ := Word(SysVarToInteger(Value));
    varInteger, varLongWord, varError: PLongWord(Place)^ := LongWord(SysVarToInteger(Value));
    varInt64: PInt64(Place)^ := SysVarToInteger(Value);
    varQWord: PQWord(Place)^ := SysVarToUnsigned(Value);
    varSingle: PSingle(Place)^ := SysVarToReal(Value);
    varDouble: PDouble(Place)^ := SysVarToReal(Value);
    varDate: PDouble(Place)^ := SysVarToDate(Value);
    varCurrency: PCurrency(Place)^ := SysVarToCurrency(Value);
    varBoolean: PWordBool(Place)^ := SysVarToBoolean(Value);
    varString: PAnsiString(Place)^ := SysVarToText(Value);
    varOleStr, varUString: PUnicodeString(Place)^ := SysVarToWideText(Value);
    varUnknown, varDispatch: PInterface(Place)^ := SysVarToInterface(Value);
    varVariant: PVariant(Place)^ := Value;
    else raise EVariantInvalidArgError.Create('Invalid argument')
  end
end;

function ArrayOf(const A: Variant): PVarArray;
begin
  if KindOf(A) and varArray = 0 then
    raise EVariantInvalidArgError.Create('Invalid argument: ' + VarTypeAsText(KindOf(A)));
  if KindOf(A) and varByRef <> 0 then Result := PPVarArray(TVarData(A).VPointer)^
  else Result := TVarData(A).VArray
end;
function SysVarElementPlace(const A: Variant; const Indices: array of Int64): Pointer;
var Data: PVarArray; I: Integer; Offset, Step, Index: Int64;
begin
  Data := ArrayOf(A);
  if Length(Indices) <> Data^.DimCount then raise EVariantInvalidArgError.Create('Invalid argument');
  Offset := 0;
  Step := 1;
  for I := 0 to High(Indices) do begin
    Index := Indices[I]-Data^.Bounds[I].LowBound;
    if (Index < 0) or (Index >= Data^.Bounds[I].ElementCount) then
      raise EVariantBadIndexError.Create('Variant array bounds error');
    Offset := Offset+Index*Step;
    Step := Step*Data^.Bounds[I].ElementCount
  end;
  Result := PByte(Data^.Data)+Offset*Data^.ElementSize
end;
function SysVarElement(const A: Variant; const Indices: array of Int64): Variant;
begin
  if KindOf(A) = varVariant or varByRef then Exit(SysVarElement(Direct(A),Indices));
  Result := SysVarLoad(SysVarElementPlace(A,Indices),KindOf(A) and varTypeMask)
end;
procedure SysVarSetElement(var A: Variant; const Value: Variant; const Indices: array of Int64);
begin
  if KindOf(A) = varVariant or varByRef then SysVarSetElement(PVariant(TVarData(A).VPointer)^,Value,Indices)
  else SysVarStore(SysVarElementPlace(A,Indices),KindOf(A) and varTypeMask,Value)
end;

function SysVarElementSize(Kind: TVarType): Integer;
begin
  case Kind of
    varShortInt, varByte: Result := 1;
    varSmallInt, varWord, varBoolean: Result := 2;
    varInteger, varLongWord, varSingle, varError: Result := 4;
    varInt64, varQWord, varDouble, varDate, varCurrency, varString, varOleStr, varUString, varUnknown, varDispatch: Result := 8;
    varVariant: Result := SizeOf(TVarData);
    else Result := 0
  end
end;
function SysVarOfItems(Items: Pointer; Count: Int64; Kind, Size: Integer): Variant;
var Shape: TVarArray; I: Int64; Target: PByte;
begin
  Shape.DimCount := 1;
  Shape.Flags := 0;
  Shape.ElementSize := SysVarElementSize(Kind);
  Shape.Bounds[0].LowBound := 0;
  Shape.Bounds[0].ElementCount := Count;
  Result := SysVarNewArray(Kind,@Shape,nil);
  Target := TVarData(Result).VArray^.Data;
  for I := 0 to Count-1 do begin
    if (Kind = varBoolean) and (Size = 1) then PWordBool(Target)^ := PBoolean(Items)^
    else SysVarStore(Target,Kind,SysVarLoad(Items,Kind));
    Inc(PByte(Items),Size);
    Inc(Target,Shape.ElementSize)
  end
end;
function SysVarItemCount(const V: Variant): Int64;
begin
  if ArrayOf(V)^.DimCount <> 1 then raise EVariantInvalidArgError.Create('Invalid argument');
  Result := ArrayOf(V)^.Bounds[0].ElementCount
end;
procedure SysVarCopyItems(const V: Variant; Items: Pointer; Kind, Size: Integer);
var I: Int64; Data: PVarArray;
begin
  Data := ArrayOf(V);
  for I := 0 to Data^.Bounds[0].ElementCount-1 do begin
    if (Kind = varBoolean) and (Size = 1) then
      PBoolean(Items)^ := SysVarToBoolean(SysVarLoad(PByte(Data^.Data)+I*Data^.ElementSize,KindOf(V) and varTypeMask))
    else SysVarStore(Items,Kind,SysVarLoad(PByte(Data^.Data)+I*Data^.ElementSize,KindOf(V) and varTypeMask));
    Inc(PByte(Items),Size)
  end
end;

function VarType(const V: Variant): TVarType;
begin Result := TVarData(V).VType end;
function VarTypeDeRef(const V: Variant): TVarType;
begin
  Result := KindOf(V) and not varByRef;
  if (Result = varVariant) and (KindOf(V) <> Result) then Result := VarTypeDeRef(PVariant(TVarData(V).VPointer)^)
end;
function VarTypeDeRef(const V: TVarData): TVarType;
begin Result := VarTypeDeRef(PVariant(@V)^) end;
function Unassigned: Variant;
begin Result := SysVarOfInteger(varEmpty,0) end;
function Null: Variant;
begin Result := SysVarOfInteger(varNull,0) end;
procedure VarCast(var Dest: Variant; const Source: Variant; Kind: LongInt);
begin Dest := VarAsType(Source,Kind) end;
procedure VarClear(var V: Variant);
begin V := Unassigned end;
procedure VarCheckEmpty(const V: Variant);
begin if VarIsEmpty(V) then raise EVariantError.Create('Variant is empty') end;
function FindVarData(const V: Variant): PVarData;
begin
  Result := @V;
  while Result^.VType = varByRef or varVariant do Result := Result^.VPointer
end;

function VarIsType(const V: Variant; Kind: TVarType): Boolean;
begin Result := KindOf(V) = Kind end;
function VarIsType(const V: Variant; const Kinds: array of TVarType): Boolean;
var Kind: TVarType;
begin
  for Kind in Kinds do if KindOf(V) = Kind then Exit(True);
  Result := False
end;
function VarIsByRef(const V: Variant): Boolean;
begin Result := KindOf(V) and varByRef <> 0 end;
function VarIsEmpty(const V: Variant): Boolean;
begin Result := KindOf(V) = varEmpty end;
function VarIsNull(const V: Variant): Boolean;
begin Result := KindOf(V) = varNull end;
function VarIsClear(const V: Variant): Boolean;
begin
  Result := VarTypeDeRef(V) = varEmpty;
  if VarTypeDeRef(V) in [varUnknown, varDispatch] then Result := TVarData(V).VPointer = nil
end;
function VarIsCustom(const V: Variant): Boolean;
begin Result := False end;
function VarIsOrdinal(const V: Variant): Boolean;
begin Result := ClassOf(V) in [cSmall, cLarge, cBoolean] end;
function VarIsFloat(const V: Variant): Boolean;
begin Result := ClassOf(V) in [cReal, cCurrency] end;
function VarIsNumeric(const V: Variant): Boolean;
begin Result := VarIsOrdinal(V) or VarIsFloat(V) end;
function VarIsStr(const V: Variant): Boolean;
begin Result := ClassOf(V) = cText end;
function VarIsBool(const V: Variant): Boolean;
begin Result := KindOf(V) = varBoolean end;
function VarIsEmptyParam(const V: Variant): Boolean;
begin Result := VarIsError(V) and (TVarData(V).VError = TVarData(EmptyParam).VError) end;
function VarIsError(const V: Variant): Boolean;
begin Result := KindOf(V) = varError end;
function VarIsError(const V: Variant; out AResult: HRESULT): Boolean;
begin
  Result := VarIsError(V);
  if Result then AResult := TVarData(V).VError else AResult := 0
end;
function VarAsError(AResult: HRESULT): Variant;
begin Result := SysVarOfInteger(varError,AResult) end;
function VarSupports(const V: Variant; const IID: TGUID; out Intf): Boolean;
begin Result := (KindOf(V) in [varUnknown, varDispatch]) and Supports(InterfaceOf(V),IID,Intf) end;
function VarSupports(const V: Variant; const IID: TGUID): Boolean;
var Found: IInterface;
begin Result := VarSupports(V,IID,Found) end;

function VarToStr(const V: Variant): AnsiString;
begin Result := VarToStrDef(V,NullAsStringValue) end;
function VarToStrDef(const V: Variant; const ADefault: AnsiString): AnsiString;
begin if VarIsNull(V) then Result := ADefault else Result := SysVarToText(V) end;
function VarToWideStr(const V: Variant): WideString;
begin Result := VarToWideStrDef(V,WideString(NullAsStringValue)) end;
function VarToWideStrDef(const V: Variant; const ADefault: WideString): WideString;
begin if VarIsNull(V) then Result := ADefault else Result := SysVarToWideText(V) end;
function VarToUnicodeStr(const V: Variant): UnicodeString;
begin Result := VarToWideStr(V) end;
function VarToUnicodeStrDef(const V: Variant; const ADefault: UnicodeString): UnicodeString;
begin Result := VarToWideStrDef(V,ADefault) end;
function VarToDateTime(const V: Variant): TDateTime;
begin Result := SysVarToDate(V) end;
function VarFromDateTime(const DateTime: TDateTime): Variant;
begin Result := DateTime end;

function VarSameValue(const A, B: Variant): Boolean;
begin Result := VarCompareValue(A,B) = vrEqual end;
function VarCompareValue(const A, B: Variant): TVariantRelationship;
var Order: Integer;
begin
  if (ClassOf(A) in [cEmpty, cNull]) or (ClassOf(B) in [cEmpty, cNull]) then begin
    if KindOf(A) = KindOf(B) then Exit(vrEqual);
    Exit(vrNotEqual)
  end;
  Order := SysVarOrder(A,B);
  if Order = 0 then Result := vrEqual
  else if Order < 0 then Result := vrLessThan
  else Result := vrGreaterThan
end;
function VarInRange(const AValue, AMin, AMax: Variant): Boolean;
begin Result := (AValue >= AMin) and (AValue <= AMax) end;
function VarEnsureRange(const AValue, AMin, AMax: Variant): Variant;
begin
  if AValue < AMin then Result := AMin
  else if AValue > AMax then Result := AMax
  else Result := AValue
end;

function CreateArray(var Shape: TVarArray; Kind: TVarType): Variant;
begin
  if not VarTypeIsValidArrayType(Kind) then raise EVariantArrayCreateError.Create('Variant array cannot be created');
  Shape.Flags := 0;
  Shape.ElementSize := SysVarElementSize(Kind);
  Result := SysVarNewArray(Kind,@Shape,nil)
end;
function VarArrayCreate(const Bounds: array of SizeInt; Kind: TVarType): Variant;
var Shape: TVarArray; I: Integer;
begin
  if Odd(Length(Bounds)) or (Length(Bounds) = 0) then raise EVariantArrayCreateError.Create('Variant array cannot be created');
  Shape.DimCount := Length(Bounds) div 2;
  for I := 0 to Shape.DimCount-1 do begin
    Shape.Bounds[I].LowBound := Bounds[2*I];
    Shape.Bounds[I].ElementCount := Bounds[2*I+1]-Bounds[2*I]+1
  end;
  Result := CreateArray(Shape,Kind)
end;
function VarArrayCreate(const Bounds: PVarArrayBoundArray; Dims: SizeInt; Kind: TVarType): Variant;
var Shape: TVarArray; I: Integer;
begin
  Shape.DimCount := Dims;
  for I := 0 to Dims-1 do Shape.Bounds[I] := Bounds^[I];
  Result := CreateArray(Shape,Kind)
end;
function VarArrayOf(const Values: array of Variant): Variant;
var I: Integer;
begin
  Result := VarArrayCreate([0, High(Values)],varVariant);
  for I := 0 to High(Values) do PVariant(TVarData(Result).VArray^.Data)[I] := Values[I]
end;
{ Resize only the last dimension. }
procedure VarArrayRedim(var A: Variant; HighBound: SizeInt);
var Shape: TVarArray; Data: PVarArray; I: Integer;
begin
  Data := ArrayOf(A);
  Shape.DimCount := Data^.DimCount;
  Shape.Flags := Data^.Flags;
  Shape.ElementSize := Data^.ElementSize;
  for I := 0 to Shape.DimCount-1 do Shape.Bounds[I] := Data^.Bounds[I];
  with Shape.Bounds[Shape.DimCount-1] do ElementCount := HighBound-LowBound+1;
  A := SysVarNewArray(KindOf(A) and varTypeMask,@Shape,Data)
end;
function VarArrayAsPSafeArray(const A: Variant): PVarArray;
begin Result := ArrayOf(A) end;
function VarArrayDimCount(const A: Variant): LongInt;
begin if VarIsArray(A) then Result := ArrayOf(A)^.DimCount else Result := 0 end;
function BoundOf(const A: Variant; Dim: LongInt): TVarArrayBound;
begin
  if not VarIsArray(A) then raise EVariantInvalidArgError.Create('Invalid argument');
  if (Dim < 1) or (Dim > ArrayOf(A)^.DimCount) then raise EVariantBadIndexError.Create('Variant array bounds error');
  Result := ArrayOf(A)^.Bounds[Dim-1]
end;
function VarArrayLowBound(const A: Variant; Dim: LongInt): LongInt;
begin Result := BoundOf(A,Dim).LowBound end;
function VarArrayHighBound(const A: Variant; Dim: LongInt): LongInt;
begin with BoundOf(A,Dim) do Result := LowBound+ElementCount-1 end;
function VarArrayLock(const A: Variant): Pointer;
begin
  Inc(ArrayOf(A)^.LockCount);
  Result := ArrayOf(A)^.Data
end;
procedure VarArrayUnlock(const A: Variant);
begin Dec(ArrayOf(A)^.LockCount) end;
function VarArrayRef(const A: Variant): Variant;
begin
  if not VarIsArray(A) then raise EVariantInvalidArgError.Create('Invalid argument');
  Result := Unassigned;
  if VarIsByRef(A) then TVarData(Result) := TVarData(A)
  else begin
    TVarData(Result).VType := KindOf(A) or varByRef;
    TVarData(Result).VPointer := @TVarData(A).VArray
  end
end;
function VarArrayGet(const A: Variant; const Indices: array of LongInt): Variant;
var Wide: array[0..63] of Int64; I: Integer;
begin
  for I := 0 to High(Indices) do Wide[I] := Indices[I];
  Result := SysVarElement(A,Slice(Wide,Length(Indices)))
end;
procedure VarArrayPut(var A: Variant; const Value: Variant; const Indices: array of LongInt);
var Wide: array[0..63] of Int64; I: Integer;
begin
  for I := 0 to High(Indices) do Wide[I] := Indices[I];
  SysVarSetElement(A,Value,Slice(Wide,Length(Indices)))
end;
function VarIsArray(const A: Variant): Boolean;
begin Result := VarIsArray(A,True) end;
function VarIsArray(const A: Variant; AResolveByRef: Boolean): Boolean;
begin
  if AResolveByRef and (KindOf(A) = varByRef or varVariant) then Result := VarIsArray(PVariant(TVarData(A).VPointer)^,True)
  else Result := KindOf(A) and varArray <> 0
end;
function VarTypeIsValidArrayType(const Kind: TVarType): Boolean;
begin Result := (Kind <> varString) and (Kind <> varUString) and (SysVarElementSize(Kind) > 0) end;
function VarTypeIsValidElementType(const Kind: TVarType): Boolean;
begin Result := VarTypeIsValidArrayType(Kind) end;

initialization
  EmptyParam := VarAsError(HRESULT($80020004))
end.
