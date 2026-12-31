unit RttiValue;

interface
uses TypInfo, SysUtils;

type
  TValue = record
  private
    FInfo: PTypeInfo;
    FValue: QWord;
    FOwner: IInterface;
    function GetSize: SizeInt;
    function GetKind: TTypeKind;
    function GetData: PTypeData;
    function GetEmpty: Boolean;
  public
    class function Empty: TValue; static;
    class procedure Make(Buffer: Pointer; Info: PTypeInfo; out Value: TValue); static;
    class function From<T>(constref AValue: T): TValue; static;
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

function TValue.GetSize: SizeInt;
begin if FInfo = nil then Result := 0 else Result := RawSize(FInfo) end;
function TValue.GetKind: TTypeKind;
begin if FInfo = nil then Result := tkUnknown else Result := FInfo^.Kind end;
function TValue.GetData: PTypeData;
begin if FInfo = nil then Result := nil else Result := GetTypeData(FInfo) end;
function TValue.GetEmpty: Boolean;
begin Result := FInfo = nil end;

end.
