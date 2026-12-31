unit Rtti;
{$mode objfpc}{$H+}{$modeswitch advancedrecords}
interface
uses SysUtils, TypInfo, RttiValue;

const DefaultUsePublishedOnly = True;
var GlobalUsePublishedOnly: Boolean = DefaultUsePublishedOnly;

type
  TValue = RttiValue.TValue;
  TValueArray = array of TValue;
  ERtti = RttiValue.ERtti;
  TCustomAttributeClass = class of TCustomAttribute;
  TCustomAttributeArray = array of TCustomAttribute;
  TMemberVisibility = (mvPrivate, mvProtected, mvPublic, mvPublished);

  TRttiType = class;
  TRttiField = class;
  TRttiProperty = class;
  TRttiFieldArray = array of TRttiField;
  TRttiPropertyArray = array of TRttiProperty;

  TRttiContext = record
  private
    FPublishedOnly: Boolean;
    class operator Initialize(var Context: TRttiContext);
  public
    class function Create: TRttiContext; static; overload;
    class function Create(AUsePublishedOnly: Boolean): TRttiContext; static; overload;
    procedure Free;
    function GetType(Info: PTypeInfo): TRttiType; overload;
    function GetType(AClass: TClass): TRttiType; overload;
    property UsePublishedOnly: Boolean read FPublishedOnly write FPublishedOnly;
  end;

  TRttiObject = class
  private
    FPool: TObject;
    FHandle, FFactories: Pointer;
    FAttributes: TCustomAttributeArray;
  public
    destructor Destroy; override;
    function GetAttributes: TCustomAttributeArray;
    function GetAttribute(AClass: TCustomAttributeClass): TCustomAttribute;
    function HasAttribute(AClass: TCustomAttributeClass): Boolean;
    property Handle: Pointer read FHandle;
  end;

  TRttiNamedObject = class(TRttiObject)
  private
    FName: String;
  public
    property Name: String read FName;
  end;

  TRttiType = class(TRttiNamedObject)
  private
    FInfo: PTypeInfo;
    FFields: TRttiFieldArray;
    FProperties: TRttiPropertyArray;
    function GetKind: TTypeKind;
    function GetBase: TRttiType;
    function GetIsOrdinal: Boolean;
    procedure Load(Info: PTypeInfo; PublishedOnly: Boolean);
  public
    destructor Destroy; override;
    function GetDeclaredFields: TRttiFieldArray;
    function GetDeclaredProperties: TRttiPropertyArray;
    function GetFields: TRttiFieldArray;
    function GetProperties: TRttiPropertyArray;
    function GetPropertiesInDeclOrder: TRttiPropertyArray;
    function GetField(const AName: String): TRttiField;
    function GetProperty(const AName: String): TRttiProperty;
    property BaseType: TRttiType read GetBase;
    property TypeKind: TTypeKind read GetKind;
    property IsOrdinal: Boolean read GetIsOrdinal;
    property Handle: PTypeInfo read FInfo;
  end;

  TRttiDynamicArrayType = class(TRttiType)
  private
    function GetElementType: TRttiType;
    function GetElementSize: SizeUInt;
  public
    property ElementType: TRttiType read GetElementType;
    property ElementSize: SizeUInt read GetElementSize;
  end;

  TRttiMember = class(TRttiNamedObject)
  private
    FParent: TRttiType;
    FVisibility: TMemberVisibility;
    FStrict: Boolean;
  public
    property Visibility: TMemberVisibility read FVisibility;
    property StrictVisibility: Boolean read FStrict;
    property Parent: TRttiType read FParent;
  end;

  TRttiDataMember = class(TRttiMember)
  private
    FEntry: Pointer;
    FReadable, FWritable: Boolean;
    function GetDataType: TRttiType;
    function Address(Instance: Pointer; WriteAccess: Boolean): Pointer;
  public
    function GetValue(Instance: Pointer): TValue;
    procedure SetValue(Instance: Pointer; const AValue: TValue);
    property DataType: TRttiType read GetDataType;
    property IsReadable: Boolean read FReadable;
    property IsWritable: Boolean read FWritable;
  end;

  TRttiField = class(TRttiDataMember)
  private
    FOffset: SizeInt;
  public
    property Offset: SizeInt read FOffset;
    property FieldType: TRttiType read GetDataType;
  end;

  TRttiProperty = class(TRttiDataMember)
  private
    FClassProperty: Boolean;
    function GetDefault: Integer;
    function GetIndex: Integer;
  public
    property Default: Integer read GetDefault;
    property Index: Integer read GetIndex;
    property IsClassProperty: Boolean read FClassProperty;
    property PropertyType: TRttiType read GetDataType;
  end;

function Invoke(CodeAddress: CodePointer; const Args: TValueArray; CallConv: TCallConv;
  ResultType: PTypeInfo; IsStatic, IsConstructor: Boolean): TValue;

implementation

const
  PublishedProp = 1;
  Selected = 2;
  ClassProp = 4;
  StrictMember = 8;
type
  { Private member descriptors emitted alongside TypInfo. }
  TFactory = function: TCustomAttribute;
  PFactory = ^TFactory;
  TAccessor = procedure(Instance, Buffer: Pointer);
  PMember = ^TMember;
  TMember = record
    Name: PAnsiChar;
    TypeRef: PPTypeInfo;
    Place: PtrInt;
    Attributes: PFactory;
    Reader, Writer: TAccessor;
    Visibility, Flags: Byte;
  end;
  PExtendedInfo = ^TExtendedInfo;
  TExtendedInfo = record
    Attributes: PFactory;
    Members: PMember;
    Count: SizeInt;
  end;

  { A descriptor can outlive its context. Each visibility setting owns a pool
    until unit finalization. }
  TPool = class
    Lock: TRTLCriticalSection;
    Types: array of TRttiType;
    PublishedOnly: Boolean;
    constructor Create(OnlyPublished: Boolean);
    destructor Destroy; override;
    function Find(Info: PTypeInfo): TRttiType;
  end;

var
  Pools: array[Boolean] of TPool;
  AttributeLock: TRTLCriticalSection;

function ExtendedInfo(Info: PTypeInfo): Pointer; external name 'ps_extended_info';

constructor TPool.Create(OnlyPublished: Boolean);
begin
  inherited Create;
  InitCriticalSection(Lock);
  PublishedOnly := OnlyPublished
end;

destructor TPool.Destroy;
var Item: TRttiType;
begin
  for Item in Types do Item.Free;
  DoneCriticalSection(Lock);
  inherited Destroy
end;

function TPool.Find(Info: PTypeInfo): TRttiType;
var Item: TRttiType;
begin
  if Info = nil then Exit(nil);
  EnterCriticalSection(Lock);
  try
    for Item in Types do if Item.Handle = Info then Exit(Item);
    if Info^.Kind = tkDynArray then Result := TRttiDynamicArrayType.Create
    else Result := TRttiType.Create;
    try
      Result.FPool := Self;
      Result.Load(Info, PublishedOnly);
      SetLength(Types,Length(Types)+1);
      Types[High(Types)] := Result
    except
      Result.Free;
      raise
    end
  finally
    LeaveCriticalSection(Lock)
  end
end;

class operator TRttiContext.Initialize(var Context: TRttiContext);
begin Context.FPublishedOnly := GlobalUsePublishedOnly end;

class function TRttiContext.Create: TRttiContext;
begin Result := Create(GlobalUsePublishedOnly) end;

class function TRttiContext.Create(AUsePublishedOnly: Boolean): TRttiContext;
begin Result.FPublishedOnly := AUsePublishedOnly end;

procedure TRttiContext.Free;
begin FPublishedOnly := GlobalUsePublishedOnly end;

function TRttiContext.GetType(Info: PTypeInfo): TRttiType;
begin Result := Pools[FPublishedOnly].Find(Info) end;

function TRttiContext.GetType(AClass: TClass): TRttiType;
begin
  if AClass = nil then Exit(nil);
  Result := GetType(PTypeInfo(AClass.ClassInfo))
end;

destructor TRttiObject.Destroy;
var Attr: TCustomAttribute;
begin
  for Attr in FAttributes do Attr.Free;
  inherited Destroy
end;

function TRttiObject.GetAttributes: TCustomAttributeArray;
var Factory: PFactory; Count, I: SizeInt; Attr: TCustomAttribute;
begin
  if FFactories = nil then Exit(nil);
  EnterCriticalSection(AttributeLock);
  try
    if FAttributes = nil then begin
      Factory := FFactories;
      Count := 0;
      while Assigned(Factory[Count]) do Inc(Count);
      SetLength(Result,Count);
      try
        for I := 0 to Count-1 do Result[I] := Factory[I]();
        FAttributes := Result
      except
        for Attr in Result do Attr.Free;
        raise
      end
    end;
    Result := FAttributes
  finally
    LeaveCriticalSection(AttributeLock)
  end
end;

function TRttiObject.GetAttribute(AClass: TCustomAttributeClass): TCustomAttribute;
var Attr: TCustomAttribute;
begin
  for Attr in GetAttributes do if Attr.InheritsFrom(AClass) then Exit(Attr);
  Result := nil
end;

function TRttiObject.HasAttribute(AClass: TCustomAttributeClass): Boolean;
begin Result := GetAttribute(AClass) <> nil end;

procedure TRttiType.Load(Info: PTypeInfo; PublishedOnly: Boolean);
var
  Ext: PExtendedInfo; I, NumProps, NumFields: SizeInt; Entry: PMember;
  Member: TRttiDataMember; Prop: TRttiProperty; Field: TRttiField; P: PPropInfo;
begin
  FInfo := Info;
  FHandle := Info;
  FName := Info^.Name;
  Ext := PExtendedInfo(ExtendedInfo(Info));
  if Ext = nil then Exit;
  FFactories := Ext^.Attributes;
  NumProps := 0;
  NumFields := 0;
  SetLength(FProperties,Ext^.Count);
  SetLength(FFields,Ext^.Count);
  for I := 0 to Ext^.Count-1 do begin
    Entry := @Ext^.Members[I];
    if Entry^.Name = nil then begin
      if PublishedOnly then begin
        if Entry^.Flags and PublishedProp = 0 then Continue
      end else if Entry^.Flags and Selected = 0 then Continue;
      P := PPropInfo(Entry^.Place);
      Prop := TRttiProperty.Create;
      FProperties[NumProps] := Prop;
      Inc(NumProps);
      Prop.FHandle := P;
      Prop.FName := P^.Name;
      Prop.FClassProperty := Entry^.Flags and ClassProp <> 0;
      Prop.FReadable := P^.PropProcs and 3 <> ptConst;
      Prop.FWritable := (P^.PropProcs shr 2) and 3 <> ptConst;
      Member := Prop
    end else begin
      Field := TRttiField.Create;
      FFields[NumFields] := Field;
      Inc(NumFields);
      Field.FHandle := Entry;
      Field.FName := Entry^.Name;
      Field.FOffset := Entry^.Place;
      Field.FReadable := True;
      Field.FWritable := True;
      Member := Field
    end;
    Member.FEntry := Entry;
    Member.FPool := FPool;
    Member.FParent := Self;
    Member.FVisibility := TMemberVisibility(Entry^.Visibility);
    Member.FStrict := Entry^.Flags and StrictMember <> 0;
    Member.FFactories := Entry^.Attributes
  end;
  SetLength(FProperties,NumProps);
  SetLength(FFields,NumFields)
end;

destructor TRttiType.Destroy;
var F: TRttiField; P: TRttiProperty;
begin
  for F in FFields do F.Free;
  for P in FProperties do P.Free;
  inherited Destroy
end;

function TRttiType.GetKind: TTypeKind;
begin Result := FInfo^.Kind end;

function TRttiType.GetIsOrdinal: Boolean;
begin Result := TypeKind in [tkInteger,tkChar,tkWChar,tkEnumeration] end;

function TRttiType.GetBase: TRttiType;
begin
  if TypeKind = tkClass then Result := TPool(FPool).Find(GetTypeData(FInfo)^.ParentInfo)
  else Result := nil
end;

function TRttiDynamicArrayType.GetElementType: TRttiType;
begin Result := TPool(FPool).Find(GetTypeData(Handle)^.ElType2) end;

function TRttiDynamicArrayType.GetElementSize: SizeUInt;
begin Result := GetTypeData(Handle)^.ElSize end;

function TRttiType.GetDeclaredFields: TRttiFieldArray;
begin Result := FFields end;

function TRttiType.GetDeclaredProperties: TRttiPropertyArray;
begin Result := FProperties end;

function TRttiType.GetFields: TRttiFieldArray;
var Base: TRttiType;
begin
  Base := BaseType;
  if Base = nil then Exit(FFields);
  Result := Concat(FFields,Base.GetFields)
end;

function TRttiType.GetProperties: TRttiPropertyArray;
var Base: TRttiType;
begin
  Base := BaseType;
  if Base = nil then Exit(FProperties);
  Result := Concat(FProperties,Base.GetProperties)
end;

function TRttiType.GetPropertiesInDeclOrder: TRttiPropertyArray;
var Base: TRttiType;
begin
  Base := BaseType;
  if Base = nil then Exit(FProperties);
  Result := Concat(Base.GetPropertiesInDeclOrder,FProperties)
end;

function TRttiType.GetField(const AName: String): TRttiField;
var F: TRttiField;
begin
  for F in GetFields do if SameText(F.Name,AName) then Exit(F);
  Result := nil
end;

function TRttiType.GetProperty(const AName: String): TRttiProperty;
var P: TRttiProperty;
begin
  for P in GetProperties do if SameText(P.Name,AName) then Exit(P);
  Result := nil
end;

function TRttiProperty.GetDefault: Integer;
begin Result := PPropInfo(Handle)^.Default end;

function TRttiProperty.GetIndex: Integer;
begin Result := PPropInfo(Handle)^.Index end;

function TRttiDataMember.GetDataType: TRttiType;
var Cell: PPTypeInfo;
begin
  Cell := PMember(FEntry)^.TypeRef;
  if Cell = nil then Exit(nil);
  Result := TPool(FPool).Find(Cell^)
end;

function TRttiDataMember.Address(Instance: Pointer; WriteAccess: Boolean): Pointer;
var Offset: PtrInt;
begin
  if Self is TRttiField then Offset := TRttiField(Self).Offset
  else if WriteAccess then Offset := PtrInt(PPropInfo(FHandle)^.SetProc)
  else Offset := PtrInt(PPropInfo(FHandle)^.GetProc);
  Result := PByte(Instance) + Offset
end;

function TRttiDataMember.GetValue(Instance: Pointer): TValue;
var T: TRttiType; Read: TAccessor;
begin
  if (Instance = nil) and (PMember(FEntry)^.Flags and ClassProp = 0) then
    raise ERtti.Create('Instance required for ' + Name);
  T := DataType;
  if not IsReadable or (T = nil) then raise ERtti.Create('Cannot read ' + Name);
  Read := PMember(FEntry)^.Reader;
  if Assigned(Read) then begin
    TValue.Make(nil,T.Handle,Result);
    Read(Instance,Result.GetReferenceToRawData)
  end else TValue.Make(Address(Instance,False),T.Handle,Result)
end;

procedure TRttiDataMember.SetValue(Instance: Pointer; const AValue: TValue);
var T: TRttiType; Write: TAccessor;
begin
  if (Instance = nil) and (PMember(FEntry)^.Flags and ClassProp = 0) then
    raise ERtti.Create('Instance required for ' + Name);
  T := DataType;
  if not IsWritable or (T = nil) then raise ERtti.Create('Cannot write ' + Name);
  if AValue.TypeInfo <> T.Handle then raise ERtti.Create('Wrong type for ' + Name);
  Write := PMember(FEntry)^.Writer;
  if Assigned(Write) then Write(Instance,AValue.GetReferenceToRawData)
  else AValue.ExtractRawData(Address(Instance,True))
end;

function Invoke(CodeAddress: CodePointer; const Args: TValueArray; CallConv: TCallConv;
  ResultType: PTypeInfo; IsStatic, IsConstructor: Boolean): TValue;
type TProc = procedure;
begin
  if not IsStatic or IsConstructor or (ResultType <> nil) or (Length(Args) <> 0)
     or (CallConv = ccSafeCall) then
    raise ENotImplemented.Create('Invoke supports parameterless static procedures');
  if CodeAddress = nil then raise ERtti.Create('Missing procedure address');
  TProc(CodeAddress)();
  Result := TValue.Empty
end;

initialization
  InitCriticalSection(AttributeLock);
  Pools[False] := TPool.Create(False);
  Pools[True] := TPool.Create(True)
finalization
  Pools[True].Free;
  Pools[False].Free;
  DoneCriticalSection(AttributeLock)
end.
