unit RttiValue;

interface
uses TypInfo, SysUtils;

type
  ERtti = class(Exception);
  TValue = record
  private
    FInfo: PTypeInfo;
    FValue: QWord;
    FOwner: IInterface;
    function GetSize: SizeInt;
    function GetKind: TTypeKind;
    function GetData: PTypeData;
    function GetEmpty: Boolean;
    procedure ConvertTo(Target: PTypeInfo; Buffer: Pointer);
    function Element(Index: SizeInt; out Info: PTypeInfo): Pointer;
  public
    class function Empty: TValue; static;
    class procedure Make(Buffer: Pointer; Info: PTypeInfo; out Value: TValue); static; overload;
    class procedure Make(AValue: NativeInt; Info: PTypeInfo; out Value: TValue); static; overload;
    class procedure Make<T>(const AValue: T; out Value: TValue); static; overload;
    class function FromOrdinal(Info: PTypeInfo; AValue: Int64): TValue; static;
    class function From<T>(constref AValue: T): TValue; static;
    class function FromArray(ArrayInfo: PTypeInfo; const Values: array of TValue): TValue; static;
    function GetArrayLength: SizeInt;
    function GetArrayElement(Index: SizeInt): TValue;
    procedure SetArrayElement(Index: SizeInt; constref Value: TValue);
    function GetReferenceToRawArrayElement(Index: SizeInt): Pointer;
    function IsOrdinal: Boolean;
    function AsOrdinal: Int64;
    function AsExtended: Extended;
    function AsCurrency: Currency;
    function AsInteger: Integer;
    function AsInt64: Int64;
    function AsBoolean: Boolean;
    function AsAnsiString: AnsiString;
    function AsString: string;
    function AsUnicodeString: UnicodeString;
    function AsObject: TObject;
    function AsType<T>(const EmptyAsAnyType: Boolean = True): T;
    function GetReferenceToRawData: Pointer;
    procedure ExtractRawData(Buffer: Pointer);
    property DataSize: SizeInt read GetSize;
    property Kind: TTypeKind read GetKind;
    property TypeInfo: PTypeInfo read FInfo;
    property TypeData: PTypeData read GetData;
    property IsEmpty: Boolean read GetEmpty;
  end;

implementation
function RawSize(Info: PTypeInfo): SizeInt; external name 'ps_raw_size';
procedure RawCopy(Info: PTypeInfo; Dest, Source: Pointer); external name 'ps_raw_copy';

type
  TValueStorage = class(TInterfacedObject)
    Data: Pointer;
    Info: PTypeInfo;
    destructor Destroy; override;
  end;

destructor TValueStorage.Destroy;
begin
  try
    if Info <> nil then RawCopy(Info,nil,Data)
  finally
    FreeMem(Data)
  end;
  inherited Destroy
end;

procedure BadCast;
begin raise EInvalidCast.Create('Invalid type cast') end;

const OrdinalKinds = [tkInteger,tkInt64,tkQWord,tkChar,tkWChar,tkBool,tkEnumeration];

class function TValue.Empty: TValue;
begin Result := Default(TValue) end;

class procedure TValue.Make(Buffer: Pointer; Info: PTypeInfo; out Value: TValue);
var Owner: TValueStorage;
begin
  Value := Empty;
  if Info = nil then Exit;
  Value.FInfo := Info;
  if (RawSize(Info) > SizeOf(QWord)) or
     (Info^.Kind in [tkAString,tkUString,tkWString,tkInterface,tkArray,tkDynArray,tkRecord,tkObject,tkVariant,tkSString]) then begin
    Owner := TValueStorage.Create;
    Value.FOwner := Owner;
    Owner.Data := AllocMem(RawSize(Info));
    RawCopy(Info,Owner.Data,nil);
    Owner.Info := Info;
    Value.FValue := PtrUInt(Owner.Data)
  end;
  if Buffer <> nil then RawCopy(Info,Value.GetReferenceToRawData,Buffer)
end;

class procedure TValue.Make(AValue: NativeInt; Info: PTypeInfo; out Value: TValue);
begin
  if (Info <> nil) and (RawSize(Info) > SizeOf(AValue)) then BadCast;
  Make(@AValue,Info,Value)
end;

class procedure TValue.Make<T>(const AValue: T; out Value: TValue);
begin Make(@AValue,System.TypeInfo(T),Value) end;

class function TValue.FromOrdinal(Info: PTypeInfo; AValue: Int64): TValue;
begin
  if (Info = nil) or not (Info^.Kind in OrdinalKinds) then BadCast;
  Make(@AValue,Info,Result)
end;

class function TValue.From<T>(constref AValue: T): TValue;
begin Make(@AValue,System.TypeInfo(T),Result) end;

function TValue.GetReferenceToRawData: Pointer;
begin
  if FInfo = nil then Exit(nil);
  if FOwner <> nil then Exit(Pointer(FValue));
  Result := @FValue
end;

procedure TValue.ExtractRawData(Buffer: Pointer);
begin
  if (FInfo <> nil) and (Buffer <> nil) then RawCopy(FInfo,Buffer,GetReferenceToRawData)
end;

function TValue.GetArrayLength: SizeInt;
begin
  case Kind of
    tkArray: Result := TypeData^.ArrayData.ElCount;
    tkDynArray: Result := DynArraySize(PPointer(GetReferenceToRawData)^);
    else BadCast
  end
end;

function TValue.Element(Index: SizeInt; out Info: PTypeInfo): Pointer;
var Base: Pointer; Stride: SizeInt;
begin
  if (Index < 0) or (Index >= GetArrayLength) then raise ERangeError.Create('Array index out of bounds');
  Base := GetReferenceToRawData;
  if Kind = tkDynArray then begin
    Info := TypeData^.ElType2;
    Base := PPointer(Base)^;
    Stride := TypeData^.ElSize
  end else begin
    Info := TypeData^.ArrayData.ElType;
    Stride := RawSize(Info);
    if Stride * GetArrayLength <> DataSize then raise ERtti.Create('Array elements are not byte-addressable')
  end;
  Result := Pointer(PtrUInt(Base) + PtrUInt(Index * Stride))
end;

function TValue.GetReferenceToRawArrayElement(Index: SizeInt): Pointer;
var Info: PTypeInfo;
begin Result := Element(Index,Info) end;

function TValue.GetArrayElement(Index: SizeInt): TValue;
var Info: PTypeInfo; P: Pointer;
begin
  P := Element(Index,Info);
  Make(P,Info,Result)
end;

procedure TValue.SetArrayElement(Index: SizeInt; constref Value: TValue);
var Info: PTypeInfo; P: Pointer;
begin
  P := Element(Index,Info);
  Value.ConvertTo(Info,P)
end;

class function TValue.FromArray(ArrayInfo: PTypeInfo; const Values: array of TValue): TValue;
var I, N: SizeInt;
begin
  if (ArrayInfo = nil) or not (ArrayInfo^.Kind in [tkArray,tkDynArray]) then BadCast;
  Make(nil,ArrayInfo,Result);
  N := Length(Values);
  if ArrayInfo^.Kind = tkDynArray then
    DynArraySetLength(PPointer(Result.GetReferenceToRawData)^,ArrayInfo,1,@N)
  else if Result.GetArrayLength <> N then
    raise ERtti.Create('Array length mismatch');
  for I := 0 to N-1 do Result.SetArrayElement(I,Values[I])
end;

function TValue.IsOrdinal: Boolean;
begin Result := Kind in OrdinalKinds end;
function TValue.AsOrdinal: Int64;
var P: Pointer;
begin
  if FInfo = nil then Exit(0);
  if not IsOrdinal then BadCast;
  P := GetReferenceToRawData;
  if Kind in [tkInt64,tkQWord] then Exit(PInt64(P)^);
  case TypeData^.OrdType of
    otSByte: Result := PShortInt(P)^;
    otUByte: Result := PByte(P)^;
    otSWord: Result := PSmallInt(P)^;
    otUWord: Result := PWord(P)^;
    otSLong: Result := PLongInt(P)^;
    otULong: Result := PCardinal(P)^;
    else Result := PInt64(P)^
  end
end;
function TValue.AsCurrency: Currency;
begin
  if (Kind <> tkFloat) or (TypeData^.FloatType <> ftCurr) then BadCast;
  Result := PCurrency(GetReferenceToRawData)^
end;
function TValue.AsExtended: Extended;
var P: Pointer;
begin
  if Kind <> tkFloat then Exit(AsInt64);
  P := GetReferenceToRawData;
  case TypeData^.FloatType of
    ftSingle: Result := PSingle(P)^;
    ftDouble: Result := PDouble(P)^;
    ftCurr: Result := PCurrency(P)^;
    else BadCast
  end
end;
function TValue.AsInteger: Integer;
begin Result := Integer(AsInt64) end;
function TValue.AsInt64: Int64;
begin
  if not (Kind in [tkInteger,tkInt64,tkQWord]) then BadCast;
  Result := AsOrdinal
end;
function TValue.AsBoolean: Boolean;
begin
  if Kind <> tkBool then BadCast;
  Result := AsOrdinal <> 0
end;
function TValue.AsAnsiString: AnsiString;
var P: Pointer;
begin
  P := GetReferenceToRawData;
  case Kind of
    tkAString: Result := PAnsiString(P)^;
    tkUString,tkWString: Result := AnsiString(PUnicodeString(P)^);
    tkSString: Result := PShortString(P)^;
    else BadCast
  end
end;
function TValue.AsString: string;
begin Result := AsAnsiString end;
function TValue.AsUnicodeString: UnicodeString;
begin
  if Kind in [tkUString,tkWString] then Result := PUnicodeString(GetReferenceToRawData)^
  else Result := UnicodeString(AsAnsiString)
end;
function TValue.AsObject: TObject;
begin
  if FInfo = nil then Exit(nil);
  if Kind <> tkClass then BadCast;
  Result := TObject(Pointer(FValue))
end;
procedure TValue.ConvertTo(Target: PTypeInfo; Buffer: Pointer);
var N: Int64; X: Extended;
begin
  if Target = nil then BadCast;
  if Target = FInfo then ExtractRawData(Buffer)
  else case Target^.Kind of
    tkInteger,tkInt64,tkQWord: begin
      N := AsInt64;
      Move(N,Buffer^,RawSize(Target))
    end;
    tkFloat: begin
      if GetTypeData(Target)^.FloatType = ftCurr then begin
        if Kind <> tkFloat then PCurrency(Buffer)^ := AsInt64
        else if TypeData^.FloatType = ftCurr then PCurrency(Buffer)^ := AsCurrency
        else PCurrency(Buffer)^ := AsExtended;
        Exit
      end;
      if Kind = tkQWord then X := QWord(AsOrdinal) else X := AsExtended;
      if GetTypeData(Target)^.FloatType = ftSingle then PSingle(Buffer)^ := X
      else PDouble(Buffer)^ := X
    end;
    tkAString: PAnsiString(Buffer)^ := AsAnsiString;
    tkUString,tkWString: PUnicodeString(Buffer)^ := AsUnicodeString;
    else BadCast
  end
end;
function TValue.AsType<T>(const EmptyAsAnyType: Boolean = True): T;
begin
  if EmptyAsAnyType and IsEmpty then Exit(Default(T));
  ConvertTo(System.TypeInfo(T),@Result)
end;

function TValue.GetSize: SizeInt;
begin if FInfo = nil then Result := 0 else Result := RawSize(FInfo) end;
function TValue.GetKind: TTypeKind;
begin if FInfo = nil then Result := tkUnknown else Result := FInfo^.Kind end;
function TValue.GetData: PTypeData;
begin if FInfo = nil then Result := nil else Result := GetTypeData(FInfo) end;
function TValue.GetEmpty: Boolean;
begin
  if FInfo = nil then Exit(True);
  Result := (Kind in [tkClass,tkClassRef,tkPointer,tkInterface,tkInterfaceRaw,tkDynArray]) and
            (PPointer(GetReferenceToRawData)^ = nil)
end;

end.
