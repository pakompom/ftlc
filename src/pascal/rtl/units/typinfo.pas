unit TypInfo;
{$mode objfpc}{$H+}{$modeswitch advancedrecords}
{ Compiler RTTI layout. Type data starts at the next 8-byte boundary after the name. }
interface
uses SysUtils;
{$MINENUMSIZE 1}{$PACKSET 1}
type
  TTypeKind = System.TTypeKind;
  TTypeKinds = set of TTypeKind;
  TOrdType = (otSByte, otUByte, otSWord, otUWord, otSLong, otULong, otSQWord, otUQWord);
  TFloatType = (ftSingle, ftDouble, ftExtended, ftComp, ftCurr);
  TMethodKind = (mkProcedure, mkFunction, mkConstructor, mkDestructor, mkClassProcedure, mkClassFunction,
    mkClassConstructor, mkClassDestructor, mkOperatorOverload);
  TParamFlag = (pfVar, pfConst, pfArray, pfAddress, pfReference, pfOut, pfConstRef, pfHidden, pfHigh, pfSelf,
    pfVmt, pfResult);
  TParamFlags = set of TParamFlag;
  TIntfFlag = (ifHasGuid, ifDispInterface, ifDispatch, ifHasStrGUID);
  TIntfFlags = set of TIntfFlag;
  TCallConv = (ccReg, ccCdecl, ccPascal, ccStdCall, ccSafeCall);
const
  tkString = tkSString;
  { Accessor tags in PropProcs. }
  ptField = 0;
  ptStatic = 1;
  ptVirtual = 2;
  ptConst = 3;
  BooleanIdents: array[Boolean] of string = ('False', 'True');
  DotSep: string = '.';
type
  PTypeData = ^TTypeData;
  PTypeInfo = ^TTypeInfo;
  PPTypeInfo = ^PTypeInfo;
  TypeInfoPtr = PPTypeInfo;
  TTypeInfo = record
    Kind: TTypeKind;
    Name: ShortString;
  end;
  TProcedureSignature = record
    Flags: Byte;
    CC: TCallConv;
    ResultTypeRef: PPTypeInfo;
    ParamCount: LongInt;
    function GetResultType: PTypeInfo;
    property ResultType: PTypeInfo read GetResultType;
  end;
  TArrayTypeData = record
    Size, ElCount: SizeInt;
    ElTypeRef: PPTypeInfo;
    DimCount: Byte;
    DimsRef: array[0..255] of PPTypeInfo;
    function GetElType: PTypeInfo;
    function GetDims(Index: Integer): PTypeInfo;
    property ElType: PTypeInfo read GetElType;
    property Dims[Index: Integer]: PTypeInfo read GetDims;
  end;
  PManagedField = ^TManagedField;
  TManagedField = record
    TypeRefRef: PPTypeInfo;
    FldOffset: SizeInt;
    function GetTypeRef: PTypeInfo;
    property TypeRef: PTypeInfo read GetTypeRef;
  end;
  PPropInfo = ^TPropInfo;
  TPropInfo = record
    PropTypeRef: PPTypeInfo;
    GetProc, SetProc, StoredProc: CodePointer;
    Index, Default: LongInt;
    NameIndex: SmallInt;
    { Two bits each for Get, Set and Stored, followed by the Index flag. }
    PropProcs: Byte;
    Name: ShortString;
    function GetPropType: PTypeInfo;
    property PropType: PTypeInfo read GetPropType;
  end;
  PPropList = ^TPropList;
  TPropList = array[0..65535] of PPropInfo;
  TTypeData = record
    function GetBaseType: PTypeInfo;
    function GetCompType: PTypeInfo;
    function GetParentInfo: PTypeInfo;
    function GetRefType: PTypeInfo;
    function GetInstanceType: PTypeInfo;
    function GetIntfParent: PTypeInfo;
    function GetElType: PTypeInfo;
    function GetElType2: PTypeInfo;
    property BaseType: PTypeInfo read GetBaseType;
    property CompType: PTypeInfo read GetCompType;
    property ParentInfo: PTypeInfo read GetParentInfo;
    property RefType: PTypeInfo read GetRefType;
    property InstanceType: PTypeInfo read GetInstanceType;
    property IntfParent: PTypeInfo read GetIntfParent;
    property RawIntfParent: PTypeInfo read GetIntfParent;
    property ElType: PTypeInfo read GetElType;
    property ElType2: PTypeInfo read GetElType2;
    case TTypeKind of
      tkInteger, tkChar, tkEnumeration, tkBool, tkWChar, tkSet: (
        OrdType: TOrdType;
        SetBase: Byte; { first ordinal stored in a packed set }
        case TTypeKind of
          tkInteger, tkChar, tkEnumeration, tkBool, tkWChar: (
            MinValue, MaxValue: LongInt;
            BaseTypeRef: PPTypeInfo;
            NameList: ShortString);
          tkSet: (SetSize: SizeInt; CompTypeRef: PPTypeInfo));
      tkInt64: (MinInt64Value, MaxInt64Value: Int64);
      tkQWord: (MinQWordValue, MaxQWordValue: QWord);
      tkFloat: (FloatType: TFloatType);
      tkSString: (MaxLength: Byte);
      tkAString: (CodePage: Word);
      tkClass: (
        ClassType: TClass;
        ParentInfoRef: PPTypeInfo;
        Properties: PPropList;
        Methods, Fields: Pointer;
        OwnPropCount: LongInt;
        Reserved: SmallInt;
        PropCount: SmallInt;
        UnitName: ShortString);
      tkRecord, tkObject: (RecSize, TotalFieldCount: LongInt; RecFields: TManagedField);
      tkMethod: (MethodKind: TMethodKind; ParamCount: Byte; ParamList: array[0..1023] of AnsiChar);
      tkProcVar: (ProcSig: TProcedureSignature);
      tkInterface: (IntfParentRef: PPTypeInfo; IntfFlags: TIntfFlags; GUID: TGUID; IntfUnit: ShortString);
      tkInterfaceRaw: (RawIntfParentRef: PPTypeInfo; RawIntfFlags: TIntfFlags; IID: TGUID; RawIntfUnit: ShortString);
      tkArray: (ArrayData: TArrayTypeData);
      tkDynArray: (ElSize: SizeUInt; ElType2Ref: PPTypeInfo; VarType: LongInt; ElTypeRef: PPTypeInfo;
        DynUnitName: ShortString);
      tkPointer: (RefTypeRef: PPTypeInfo);
      tkClassRef: (InstanceTypeRef: PPTypeInfo);
  end;
  EPropertyError = class(Exception);
  EPropertyConvertError = class(Exception);

const
  tkAny = [Low(TTypeKind)..High(TTypeKind)];
  tkMethods = [tkMethod];
  tkProperties = tkAny-tkMethods-[tkUnknown];

function GetTypeData(Info: PTypeInfo): PTypeData;
function GetTypeName(Info: PTypeInfo): string;
function GetEnumName(Info: PTypeInfo; Value: Integer): string;
function GetEnumValue(Info: PTypeInfo; const Name: string): Integer;
function GetEnumNameCount(Info: PTypeInfo): SizeInt;
function SetToArray(Info: PTypeInfo; Value: Pointer): TBytes; overload;
function SetToArray(Info: PTypeInfo; Value: LongInt): TBytes; overload;
function SetToArray(PropInfo: PPropInfo; Value: Pointer): TBytes; overload;
function SetToArray(PropInfo: PPropInfo; Value: LongInt): TBytes; overload;
procedure ArrayToSet(Info: PTypeInfo; const Value: array of Byte; Dest: Pointer); overload;
function ArrayToSet(Info: PTypeInfo; const Value: array of Byte): LongInt; overload;
procedure ArrayToSet(PropInfo: PPropInfo; const Value: array of Byte; Dest: Pointer); overload;
function ArrayToSet(PropInfo: PPropInfo; const Value: array of Byte): LongInt; overload;
function SetToString(Info: PTypeInfo; Value: LongInt; Brackets: Boolean): string; overload;
function SetToString(Info: PTypeInfo; const Value: Pointer; Brackets: Boolean = False): string; overload;
function SetToString(PropInfo: PPropInfo; Value: LongInt; Brackets: Boolean): string; overload;
function SetToString(PropInfo: PPropInfo; Value: LongInt): string; overload;
function StringToSet(Info: PTypeInfo; const Value: string): LongInt; overload;
function StringToSet(PropInfo: PPropInfo; const Value: string): LongInt; overload;
procedure StringToSet(Info: PTypeInfo; const Value: string; Result: Pointer); overload;

function GetPropInfo(Info: PTypeInfo; const PropName: string): PPropInfo; overload;
function GetPropInfo(Info: PTypeInfo; const PropName: string; Kinds: TTypeKinds): PPropInfo; overload;
function GetPropInfo(Instance: TObject; const PropName: string): PPropInfo; overload;
function GetPropInfo(Instance: TObject; const PropName: string; Kinds: TTypeKinds): PPropInfo; overload;
function GetPropInfo(AClass: TClass; const PropName: string): PPropInfo; overload;
function GetPropInfo(AClass: TClass; const PropName: string; Kinds: TTypeKinds): PPropInfo; overload;
function FindPropInfo(Instance: TObject; const PropName: string): PPropInfo; overload;
function FindPropInfo(Instance: TObject; const PropName: string; Kinds: TTypeKinds): PPropInfo; overload;
function FindPropInfo(AClass: TClass; const PropName: string): PPropInfo; overload;
function FindPropInfo(AClass: TClass; const PropName: string; Kinds: TTypeKinds): PPropInfo; overload;
{ Caller provides space for PropCount entries. }
procedure GetPropInfos(Info: PTypeInfo; PropList: PPropList);
{ Allocate PropList only for nonempty results. }
function GetPropList(Info: PTypeInfo; out PropList: PPropList): SizeInt; overload;
function GetPropList(AClass: TClass; out PropList: PPropList): SizeInt; overload;
function GetPropList(Instance: TObject; out PropList: PPropList): SizeInt; overload;
{ Pass nil for PropList to count matching properties. }
function GetPropList(Info: PTypeInfo; Kinds: TTypeKinds; PropList: PPropList; Sorted: Boolean = True): LongInt; overload;

function PropType(Instance: TObject; const PropName: string): TTypeKind; overload;
function PropType(AClass: TClass; const PropName: string): TTypeKind; overload;
function PropIsType(Instance: TObject; const PropName: string; Kind: TTypeKind): Boolean; overload;
function PropIsType(AClass: TClass; const PropName: string; Kind: TTypeKind): Boolean; overload;
function IsPublishedProp(Instance: TObject; const PropName: string): Boolean; overload;
function IsPublishedProp(AClass: TClass; const PropName: string): Boolean; overload;
function IsStoredProp(Instance: TObject; PropInfo: PPropInfo): Boolean; overload;
function IsStoredProp(Instance: TObject; const PropName: string): Boolean; overload;

function GetOrdProp(Instance: TObject; PropInfo: PPropInfo): Int64; overload;
function GetOrdProp(Instance: TObject; const PropName: string): Int64; overload;
procedure SetOrdProp(Instance: TObject; PropInfo: PPropInfo; Value: Int64); overload;
procedure SetOrdProp(Instance: TObject; const PropName: string; Value: Int64); overload;
function GetInt64Prop(Instance: TObject; PropInfo: PPropInfo): Int64; overload;
function GetInt64Prop(Instance: TObject; const PropName: string): Int64; overload;
procedure SetInt64Prop(Instance: TObject; PropInfo: PPropInfo; const Value: Int64); overload;
procedure SetInt64Prop(Instance: TObject; const PropName: string; const Value: Int64); overload;
function GetEnumProp(Instance: TObject; const PropInfo: PPropInfo): string; overload;
function GetEnumProp(Instance: TObject; const PropName: string): string; overload;
procedure SetEnumProp(Instance: TObject; const PropInfo: PPropInfo; const Value: string); overload;
procedure SetEnumProp(Instance: TObject; const PropName, Value: string); overload;
function GetSetProp(Instance: TObject; const PropInfo: PPropInfo; Brackets: Boolean): string; overload;
function GetSetProp(Instance: TObject; const PropName: string; Brackets: Boolean = False): string; overload;
procedure SetSetProp(Instance: TObject; const PropInfo: PPropInfo; const Value: string); overload;
procedure SetSetProp(Instance: TObject; const PropName, Value: string); overload;
function GetFloatProp(Instance: TObject; PropInfo: PPropInfo): Extended; overload;
function GetFloatProp(Instance: TObject; const PropName: string): Extended; overload;
procedure SetFloatProp(Instance: TObject; PropInfo: PPropInfo; Value: Extended); overload;
procedure SetFloatProp(Instance: TObject; const PropName: string; Value: Extended); overload;
function GetStrProp(Instance: TObject; PropInfo: PPropInfo): AnsiString; overload;
function GetStrProp(Instance: TObject; const PropName: string): AnsiString; overload;
procedure SetStrProp(Instance: TObject; PropInfo: PPropInfo; const Value: AnsiString); overload;
procedure SetStrProp(Instance: TObject; const PropName: string; const Value: AnsiString); overload;
function GetWideStrProp(Instance: TObject; PropInfo: PPropInfo): WideString; overload;
function GetWideStrProp(Instance: TObject; const PropName: string): WideString; overload;
procedure SetWideStrProp(Instance: TObject; PropInfo: PPropInfo; const Value: WideString); overload;
procedure SetWideStrProp(Instance: TObject; const PropName: string; const Value: WideString); overload;
function GetUnicodeStrProp(Instance: TObject; PropInfo: PPropInfo): UnicodeString; overload;
function GetUnicodeStrProp(Instance: TObject; const PropName: string): UnicodeString; overload;
procedure SetUnicodeStrProp(Instance: TObject; PropInfo: PPropInfo; const Value: UnicodeString); overload;
procedure SetUnicodeStrProp(Instance: TObject; const PropName: string; const Value: UnicodeString); overload;
function GetDynArrayProp(Instance: TObject; PropInfo: PPropInfo): Pointer; overload;
function GetDynArrayProp(Instance: TObject; const PropName: string): Pointer; overload;
procedure SetDynArrayProp(Instance: TObject; PropInfo: PPropInfo; const Value: Pointer); overload;
procedure SetDynArrayProp(Instance: TObject; const PropName: string; const Value: Pointer); overload;
function GetObjectProp(Instance: TObject; PropInfo: PPropInfo; MinClass: TClass = nil): TObject; overload;
function GetObjectProp(Instance: TObject; const PropName: string; MinClass: TClass = nil): TObject; overload;
procedure SetObjectProp(Instance: TObject; PropInfo: PPropInfo; Value: TObject); overload;
procedure SetObjectProp(Instance: TObject; const PropName: string; Value: TObject); overload;
function GetObjectPropClass(Instance: TObject; const PropName: string): TClass; overload;
function GetObjectPropClass(AClass: TClass; const PropName: string): TClass; overload;
function GetMethodProp(Instance: TObject; PropInfo: PPropInfo): TMethod; overload;
function GetMethodProp(Instance: TObject; const PropName: string): TMethod; overload;
procedure SetMethodProp(Instance: TObject; PropInfo: PPropInfo; const Value: TMethod); overload;
procedure SetMethodProp(Instance: TObject; const PropName: string; const Value: TMethod); overload;
function GetInterfaceProp(Instance: TObject; PropInfo: PPropInfo): IInterface; overload;
function GetInterfaceProp(Instance: TObject; const PropName: string): IInterface; overload;
procedure SetInterfaceProp(Instance: TObject; PropInfo: PPropInfo; const Value: IInterface); overload;
procedure SetInterfaceProp(Instance: TObject; const PropName: string; const Value: IInterface); overload;
function GetVariantProp(Instance: TObject; PropInfo: PPropInfo): Variant; overload;
function GetVariantProp(Instance: TObject; const PropName: string): Variant; overload;
procedure SetVariantProp(Instance: TObject; PropInfo: PPropInfo; const Value: Variant); overload;
procedure SetVariantProp(Instance: TObject; const PropName: string; const Value: Variant); overload;
{ Optionally convert enum and set values to text. }
function GetPropValue(Instance: TObject; PropInfo: PPropInfo; PreferStrings: Boolean): Variant; overload;
function GetPropValue(Instance: TObject; const PropName: string; PreferStrings: Boolean = True): Variant; overload;
procedure SetPropValue(Instance: TObject; PropInfo: PPropInfo; const Value: Variant); overload;
procedure SetPropValue(Instance: TObject; const PropName: string; const Value: Variant); overload;

implementation

function VirtualCode(Instance: TObject; Slot: PtrInt): CodePointer; external name 'ps_virtual_code';

function Target(Cell: PPTypeInfo): PTypeInfo;
begin if Cell = nil then Result := nil else Result := Cell^ end;
function TProcedureSignature.GetResultType: PTypeInfo;
begin Result := Target(ResultTypeRef) end;
function TArrayTypeData.GetElType: PTypeInfo;
begin Result := Target(ElTypeRef) end;
function TArrayTypeData.GetDims(Index: Integer): PTypeInfo;
begin Result := Target(DimsRef[Index]) end;
function TManagedField.GetTypeRef: PTypeInfo;
begin Result := Target(TypeRefRef) end;
function TPropInfo.GetPropType: PTypeInfo;
begin Result := Target(PropTypeRef) end;
function TTypeData.GetBaseType: PTypeInfo;
begin Result := Target(BaseTypeRef) end;
function TTypeData.GetCompType: PTypeInfo;
begin Result := Target(CompTypeRef) end;
function TTypeData.GetParentInfo: PTypeInfo;
begin Result := Target(ParentInfoRef) end;
function TTypeData.GetRefType: PTypeInfo;
begin Result := Target(RefTypeRef) end;
function TTypeData.GetInstanceType: PTypeInfo;
begin Result := Target(InstanceTypeRef) end;
function TTypeData.GetIntfParent: PTypeInfo;
begin Result := Target(IntfParentRef) end;
function TTypeData.GetElType: PTypeInfo;
begin Result := Target(ElTypeRef) end;
function TTypeData.GetElType2: PTypeInfo;
begin Result := Target(ElType2Ref) end;

function GetTypeData(Info: PTypeInfo): PTypeData;
begin Result := PTypeData((PtrUInt(Info) + 3 + Length(Info^.Name) + 7) and not PtrUInt(7)) end;
function GetTypeName(Info: PTypeInfo): string;
begin Result := Info^.Name end;

{ Consecutive length-prefixed enum names. }
function FirstName(Info: PTypeInfo; out Low, High: Integer): PShortString;
var Data: PTypeData;
begin
  Data := GetTypeData(Info);
  Low := Data^.MinValue;
  High := Data^.MaxValue;
  Result := @Data^.NameList
end;
function GetEnumName(Info: PTypeInfo; Value: Integer): string;
var Low, High, I: Integer; Name: PShortString;
begin
  if Info^.Kind = tkBool then begin
    if (Value = 0) or (Value = 1) then Exit(BooleanIdents[Value = 1]);
    Exit('')
  end;
  if Info^.Kind = tkInteger then Exit(IntToStr(Value));
  if Info^.Kind <> tkEnumeration then Exit('');
  Name := FirstName(Info,Low,High);
  if (Value < Low) or (Value > High) then Exit('');
  for I := Low+1 to Value do Name := PShortString(PByte(Name)+Length(Name^)+1);
  Result := Name^
end;
function GetEnumValue(Info: PTypeInfo; const Name: string): Integer;
var Low, High: Integer; Known: PShortString;
begin
  if Name = '' then Exit(-1);
  if Info^.Kind = tkBool then begin
    for Result := 0 to 1 do if CompareText(BooleanIdents[Result = 1],Name) = 0 then Exit;
    Exit(-1)
  end;
  if Info^.Kind <> tkEnumeration then Exit(-1);
  Known := FirstName(Info,Low,High);
  for Result := Low to High do begin
    if CompareText(Known^,Name) = 0 then Exit;
    Known := PShortString(PByte(Known)+Length(Known^)+1)
  end;
  Result := -1
end;
function GetEnumNameCount(Info: PTypeInfo): SizeInt;
var Data: PTypeData;
begin
  if Info^.Kind = tkBool then Exit(2);
  if Info^.Kind <> tkEnumeration then Exit(0);
  Data := GetTypeData(Info);
  Result := Data^.MaxValue-Data^.MinValue+1
end;

function SetElements(Data: PTypeData; Value: Pointer; Size: SizeInt): TBytes;
var I,Count: Integer;
begin
  Count := 0;
  SetLength(Result,Size*8);
  for I := 0 to Size*8-1 do
    if PByte(Value)[I div 8] and (1 shl (I mod 8)) <> 0 then begin
      Result[Count] := Data^.SetBase + I;
      Inc(Count)
    end;
  SetLength(Result,Count)
end;
function SetToArray(Info: PTypeInfo; Value: Pointer): TBytes;
var Data: PTypeData;
begin
  Data := GetTypeData(Info);
  Result := SetElements(Data,Value,Data^.SetSize)
end;
function SetToArray(Info: PTypeInfo; Value: LongInt): TBytes;
var Data: PTypeData; Size: SizeInt;
begin
  Data := GetTypeData(Info);
  Size := Data^.SetSize;
  if Size > SizeOf(Value) then Size := SizeOf(Value);
  Result := SetElements(Data,@Value,Size)
end;
function SetToArray(PropInfo: PPropInfo; Value: Pointer): TBytes;
begin Result := SetToArray(PropInfo^.PropType,Value) end;
function SetToArray(PropInfo: PPropInfo; Value: LongInt): TBytes;
begin Result := SetToArray(PropInfo^.PropType,Value) end;
procedure ArrayToSet(Info: PTypeInfo; const Value: array of Byte; Dest: Pointer);
var Data: PTypeData; Element: Byte; I: Integer;
begin
  Data := GetTypeData(Info);
  FillChar(Dest^,Data^.SetSize,0);
  for Element in Value do begin
    I := Integer(Element)-Data^.SetBase;
    if (I >= 0) and (I < 8*Data^.SetSize) then
      PByte(Dest)[I div 8] := PByte(Dest)[I div 8] or (1 shl (I mod 8))
  end
end;
function ArrayToSet(Info: PTypeInfo; const Value: array of Byte): LongInt;
var Bits: array[0..31] of Byte;
begin
  PLongInt(@Bits)^ := 0;
  ArrayToSet(Info,Value,@Bits);
  Result := PLongInt(@Bits)^
end;
procedure ArrayToSet(PropInfo: PPropInfo; const Value: array of Byte; Dest: Pointer);
begin ArrayToSet(PropInfo^.PropType,Value,Dest) end;
function ArrayToSet(PropInfo: PPropInfo; const Value: array of Byte): LongInt;
begin Result := ArrayToSet(PropInfo^.PropType,Value) end;

function SetToString(Info: PTypeInfo; const Value: Pointer; Brackets: Boolean): string;
var Data: PTypeData; I: Integer; Element: PTypeInfo;
begin
  Data := GetTypeData(Info);
  Element := Data^.CompType;
  Result := '';
  for I := 0 to 8*Data^.SetSize-1 do
    if PByte(Value)[I div 8] and (1 shl (I mod 8)) <> 0 then begin
      if Result <> '' then Result := Result + ',';
      Result := Result + GetEnumName(Element,Data^.SetBase+I)
    end;
  if Brackets then Result := '[' + Result + ']'
end;
function SetToString(Info: PTypeInfo; Value: LongInt; Brackets: Boolean): string;
var Bits: Int64;
begin
  Bits := Value;
  Result := SetToString(Info,@Bits,Brackets)
end;
function SetToString(PropInfo: PPropInfo; Value: LongInt; Brackets: Boolean): string;
begin Result := SetToString(PropInfo^.PropType,Value,Brackets) end;
function SetToString(PropInfo: PPropInfo; Value: LongInt): string;
begin Result := SetToString(PropInfo^.PropType,Value,False) end;

procedure StringToSet(Info: PTypeInfo; const Value: string; Result: Pointer);
const Separators = [' ', ',', '[', ']', #9, #10, #13];
var Data: PTypeData; I, Start, Item: Integer; Name: string;
begin
  Data := GetTypeData(Info);
  FillChar(Result^,Data^.SetSize,0);
  I := 1;
  while I <= Length(Value) do begin
    if Value[I] in Separators then begin Inc(I); Continue end;
    Start := I;
    while (I <= Length(Value)) and not (Value[I] in Separators) do Inc(I);
    Name := Copy(Value,Start,I-Start);
    Item := GetEnumValue(Data^.CompType,Name);
    if Item < 0 then Item := StrToIntDef(Name,-1);
    Dec(Item,Data^.SetBase);
    if (Item < 0) or (Item >= 8*Data^.SetSize) then
      raise EPropertyConvertError.CreateFmt('Unknown enumeration value: "%s"',[Name]);
    PByte(Result)[Item div 8] := PByte(Result)[Item div 8] or (1 shl (Item mod 8))
  end
end;
function StringToSet(Info: PTypeInfo; const Value: string): LongInt;
var Bits: array[0..31] of Byte;
begin
  FillChar(Bits,SizeOf(Bits),0);
  StringToSet(Info,Value,@Bits);
  Result := PLongInt(@Bits)^
end;
function StringToSet(PropInfo: PPropInfo; const Value: string): LongInt;
begin Result := StringToSet(PropInfo^.PropType,Value) end;

{ Each class lists only its own declarations. Redeclarations retain the inherited index. }
function GetPropInfo(Info: PTypeInfo; const PropName: string): PPropInfo;
var Data: PTypeData; I: Integer;
begin
  while (Info <> nil) and (Info^.Kind = tkClass) do begin
    Data := GetTypeData(Info);
    for I := 0 to Data^.OwnPropCount-1 do begin
      Result := Data^.Properties^[I];
      if CompareText(Result^.Name,PropName) = 0 then Exit
    end;
    Info := Data^.ParentInfo
  end;
  Result := nil
end;
function GetPropInfo(Info: PTypeInfo; const PropName: string; Kinds: TTypeKinds): PPropInfo;
begin
  Result := GetPropInfo(Info,PropName);
  if (Result <> nil) and (Kinds <> []) and not (Result^.PropType^.Kind in Kinds) then Result := nil
end;
function GetPropInfo(Instance: TObject; const PropName: string): PPropInfo;
begin Result := GetPropInfo(PTypeInfo(Instance.ClassInfo),PropName) end;
function GetPropInfo(Instance: TObject; const PropName: string; Kinds: TTypeKinds): PPropInfo;
begin Result := GetPropInfo(PTypeInfo(Instance.ClassInfo),PropName,Kinds) end;
function GetPropInfo(AClass: TClass; const PropName: string): PPropInfo;
begin Result := GetPropInfo(PTypeInfo(AClass.ClassInfo),PropName) end;
function GetPropInfo(AClass: TClass; const PropName: string; Kinds: TTypeKinds): PPropInfo;
begin Result := GetPropInfo(PTypeInfo(AClass.ClassInfo),PropName,Kinds) end;
function Known(Info: PPropInfo; const PropName: string): PPropInfo;
begin
  if Info = nil then raise EPropertyError.CreateFmt('Unknown property: "%s"',[PropName]);
  Result := Info
end;
function FindPropInfo(Instance: TObject; const PropName: string): PPropInfo;
begin Result := Known(GetPropInfo(Instance,PropName),PropName) end;
function FindPropInfo(Instance: TObject; const PropName: string; Kinds: TTypeKinds): PPropInfo;
begin Result := Known(GetPropInfo(Instance,PropName,Kinds),PropName) end;
function FindPropInfo(AClass: TClass; const PropName: string): PPropInfo;
begin Result := Known(GetPropInfo(AClass,PropName),PropName) end;
function FindPropInfo(AClass: TClass; const PropName: string; Kinds: TTypeKinds): PPropInfo;
begin Result := Known(GetPropInfo(AClass,PropName,Kinds),PropName) end;

procedure GetPropInfos(Info: PTypeInfo; PropList: PPropList);
var Data: PTypeData; I: Integer; Item: PPropInfo;
begin
  Data := GetTypeData(Info);
  if Data^.ParentInfoRef <> nil then GetPropInfos(Data^.ParentInfo,PropList);
  for I := 0 to Data^.OwnPropCount-1 do begin
    Item := Data^.Properties^[I];
    PropList^[Item^.NameIndex] := Item
  end
end;
function GetPropList(Info: PTypeInfo; out PropList: PPropList): SizeInt;
begin
  Result := GetTypeData(Info)^.PropCount;
  PropList := nil;
  if Result = 0 then Exit;
  GetMem(PropList,Result*SizeOf(Pointer));
  GetPropInfos(Info,PropList)
end;
function GetPropList(AClass: TClass; out PropList: PPropList): SizeInt;
begin Result := GetPropList(PTypeInfo(AClass.ClassInfo),PropList) end;
function GetPropList(Instance: TObject; out PropList: PPropList): SizeInt;
begin Result := GetPropList(PTypeInfo(Instance.ClassInfo),PropList) end;
function GetPropList(Info: PTypeInfo; Kinds: TTypeKinds; PropList: PPropList; Sorted: Boolean): LongInt;
var All: PPropList; I, J, Count: Integer; Item: PPropInfo;
begin
  Result := 0;
  Count := GetPropList(Info,All);
  for I := 0 to Count-1 do begin
    Item := All^[I];
    if not (Item^.PropType^.Kind in Kinds) then Continue;
    if PropList <> nil then begin
      J := Result;
      if Sorted then
        while (J > 0) and (CompareStr(PropList^[J-1]^.Name,Item^.Name) > 0) do begin
          PropList^[J] := PropList^[J-1];
          Dec(J)
        end;
      PropList^[J] := Item
    end;
    Inc(Result)
  end;
  if All <> nil then FreeMem(All)
end;

function PropType(Instance: TObject; const PropName: string): TTypeKind;
begin Result := FindPropInfo(Instance,PropName)^.PropType^.Kind end;
function PropType(AClass: TClass; const PropName: string): TTypeKind;
begin Result := FindPropInfo(AClass,PropName)^.PropType^.Kind end;
function PropIsType(Instance: TObject; const PropName: string; Kind: TTypeKind): Boolean;
begin Result := PropType(Instance,PropName) = Kind end;
function PropIsType(AClass: TClass; const PropName: string; Kind: TTypeKind): Boolean;
begin Result := PropType(AClass,PropName) = Kind end;
function IsPublishedProp(Instance: TObject; const PropName: string): Boolean;
begin Result := GetPropInfo(Instance,PropName) <> nil end;
function IsPublishedProp(AClass: TClass; const PropName: string): Boolean;
begin Result := GetPropInfo(AClass,PropName) <> nil end;

{ Accessors use field offsets or methods. All ordinal arguments and
  results fit in one integer register, so method calls use Int64. }
type
  TOrdGetter = function: Int64 of object;
  TOrdIndexGetter = function(Index: LongInt): Int64 of object;
  TOrdSetter = procedure(Value: Int64) of object;
  TOrdIndexSetter = procedure(Index: LongInt; Value: Int64) of object;
  generic TAccess<T> = record
  type
    TGetter = function: T of object;
    TIndexGetter = function(Index: LongInt): T of object;
    TSetter = procedure(Value: T) of object;
    TIndexSetter = procedure(Index: LongInt; Value: T) of object;
    TRefSetter = procedure(constref Value: T) of object;
    TIndexRefSetter = procedure(Index: LongInt; constref Value: T) of object;
    PValue = ^T;
    class function Get(Instance: TObject; Info: PPropInfo): T; static;
    class procedure Put(Instance: TObject; Info: PPropInfo; const Value: T); static;
  end;

function SetterByReference(Info: PPropInfo): Boolean; external name 'ps_setter_by_reference';
function Indexed(Info: PPropInfo): Boolean;
begin Result := Info^.PropProcs and 64 <> 0 end;
{ For non-method accessors, Place is a field address or nil. }
function FindAccessor(Instance: TObject; Kind: Integer; Proc: CodePointer; out Method: TMethod; out Place: Pointer): Boolean;
begin
  Method.Data := Instance;
  Method.Code := Proc;
  Place := nil;
  Result := Kind and 3 in [ptStatic, ptVirtual];
  case Kind and 3 of
    ptField: Place := PByte(Instance)+PtrInt(Proc);
    ptVirtual: Method.Code := VirtualCode(Instance,PtrInt(Proc));
  end
end;
function Getter(Instance: TObject; Info: PPropInfo; out Method: TMethod; out Place: Pointer): Boolean;
begin
  Result := FindAccessor(Instance,Info^.PropProcs,Info^.GetProc,Method,Place);
  if not Result and (Place = nil) then
    raise EPropertyError.CreateFmt('Cannot read property "%s"',[Info^.Name])
end;
function Setter(Instance: TObject; Info: PPropInfo; out Method: TMethod; out Place: Pointer): Boolean;
begin
  Result := FindAccessor(Instance,Info^.PropProcs shr 2,Info^.SetProc,Method,Place);
  if not Result and (Place = nil) then
    raise EPropertyError.CreateFmt('Cannot write to property "%s"',[Info^.Name])
end;

class function TAccess.Get(Instance: TObject; Info: PPropInfo): T;
var Method: TMethod; Place: Pointer;
begin
  if not Getter(Instance,Info,Method,Place) then Result := PValue(Place)^
  else if Indexed(Info) then Result := TIndexGetter(Method)(Info^.Index)
  else Result := TGetter(Method)()
end;
class procedure TAccess.Put(Instance: TObject; Info: PPropInfo; const Value: T);
var Method: TMethod; Place: Pointer;
begin
  if not Setter(Instance,Info,Method,Place) then PValue(Place)^ := Value
  else if SetterByReference(Info) then begin
    if Indexed(Info) then TIndexRefSetter(Method)(Info^.Index,Value)
    else TRefSetter(Method)(Value)
  end else if Indexed(Info) then TIndexSetter(Method)(Info^.Index,Value)
  else TSetter(Method)(Value)
end;

function OrdKind(Info: PTypeInfo): TOrdType;
begin
  case Info^.Kind of
    tkInteger, tkChar, tkEnumeration, tkBool, tkWChar: Result := GetTypeData(Info)^.OrdType;
    tkSet:
      case GetTypeData(Info)^.SetSize of
        1: Result := otUByte;
        2: Result := otUWord;
        4: Result := otSLong;
        else Result := otSQWord
      end;
    else Result := otSQWord
  end
end;
{ FPC sign-extends Cardinal through LongInt. }
function Narrowed(Value: Int64; Kind: TOrdType): Int64;
begin
  case Kind of
    otSByte: Result := ShortInt(Value);
    otUByte: Result := Byte(Value);
    otSWord: Result := SmallInt(Value);
    otUWord: Result := Word(Value);
    otSLong, otULong: Result := LongInt(Value);
    else Result := Value
  end
end;
function LoadOrdinal(Place: Pointer; Kind: TOrdType): Int64;
begin
  case Kind of
    otSByte, otUByte: Result := PByte(Place)^;
    otSWord, otUWord: Result := PWord(Place)^;
    otSLong, otULong: Result := PLongInt(Place)^;
    else Result := PInt64(Place)^
  end;
  Result := Narrowed(Result,Kind)
end;

function GetOrdProp(Instance: TObject; PropInfo: PPropInfo): Int64;
var Method: TMethod; Place: Pointer; Kind: TOrdType;
begin
  if not (PropInfo^.PropType^.Kind in [tkInteger, tkChar, tkEnumeration, tkBool, tkWChar, tkSet, tkInt64, tkQWord,
                                       tkClass, tkClassRef, tkInterfaceRaw, tkDynArray, tkInterface]) then Exit(0);
  if PropInfo^.PropProcs and 3 = ptConst then Exit(0);
  Kind := OrdKind(PropInfo^.PropType);
  if not Getter(Instance,PropInfo,Method,Place) then Result := LoadOrdinal(Place,Kind)
  else if PropInfo^.PropType^.Kind = tkInterface then Result := PtrInt(Pointer(GetInterfaceProp(Instance,PropInfo)))
  else if Indexed(PropInfo) then Result := Narrowed(TOrdIndexGetter(Method)(PropInfo^.Index),Kind)
  else Result := Narrowed(TOrdGetter(Method)(),Kind)
end;
function GetOrdProp(Instance: TObject; const PropName: string): Int64;
begin Result := GetOrdProp(Instance,FindPropInfo(Instance,PropName)) end;
procedure SetOrdProp(Instance: TObject; PropInfo: PPropInfo; Value: Int64);
var Method: TMethod; Place: Pointer; Kind: TOrdType;
begin
  Kind := OrdKind(PropInfo^.PropType);
  if Setter(Instance,PropInfo,Method,Place) then begin
    if Kind = otULong then Value := Cardinal(Value) else Value := Narrowed(Value,Kind);
    if Indexed(PropInfo) then TOrdIndexSetter(Method)(PropInfo^.Index,Value) else TOrdSetter(Method)(Value)
  end else
    case Kind of
      otSByte, otUByte: PByte(Place)^ := Byte(Value);
      otSWord, otUWord: PWord(Place)^ := Word(Value);
      otSLong, otULong: PLongInt(Place)^ := LongInt(Value);
      else PInt64(Place)^ := Value
    end
end;
procedure SetOrdProp(Instance: TObject; const PropName: string; Value: Int64);
begin SetOrdProp(Instance,FindPropInfo(Instance,PropName),Value) end;
function GetInt64Prop(Instance: TObject; PropInfo: PPropInfo): Int64;
begin Result := GetOrdProp(Instance,PropInfo) end;
function GetInt64Prop(Instance: TObject; const PropName: string): Int64;
begin Result := GetOrdProp(Instance,PropName) end;
procedure SetInt64Prop(Instance: TObject; PropInfo: PPropInfo; const Value: Int64);
begin SetOrdProp(Instance,PropInfo,Value) end;
procedure SetInt64Prop(Instance: TObject; const PropName: string; const Value: Int64);
begin SetOrdProp(Instance,PropName,Value) end;

function IsStoredProp(Instance: TObject; PropInfo: PPropInfo): Boolean;
type TStored = function: Boolean of object;
     TIndexStored = function(Index: LongInt): Boolean of object;
var Method: TMethod; Place: Pointer; Kind: Integer;
begin
  Kind := PropInfo^.PropProcs shr 4 and 3;
  if Kind = ptConst then Result := PropInfo^.StoredProc <> nil
  else if not FindAccessor(Instance,Kind,PropInfo^.StoredProc,Method,Place) then Result := PBoolean(Place)^
  else if Indexed(PropInfo) then Result := TIndexStored(Method)(PropInfo^.Index)
  else Result := TStored(Method)()
end;
function IsStoredProp(Instance: TObject; const PropName: string): Boolean;
begin Result := IsStoredProp(Instance,FindPropInfo(Instance,PropName)) end;

function GetEnumProp(Instance: TObject; const PropInfo: PPropInfo): string;
begin Result := GetEnumName(PropInfo^.PropType,GetOrdProp(Instance,PropInfo)) end;
function GetEnumProp(Instance: TObject; const PropName: string): string;
begin Result := GetEnumProp(Instance,FindPropInfo(Instance,PropName)) end;
procedure SetEnumProp(Instance: TObject; const PropInfo: PPropInfo; const Value: string);
var Item: Integer;
begin
  Item := GetEnumValue(PropInfo^.PropType,Value);
  if Item < 0 then raise EPropertyError.CreateFmt('Unknown enumeration value: "%s"',[Value]);
  SetOrdProp(Instance,PropInfo,Item)
end;
procedure SetEnumProp(Instance: TObject; const PropName, Value: string);
begin SetEnumProp(Instance,FindPropInfo(Instance,PropName),Value) end;
function GetSetProp(Instance: TObject; const PropInfo: PPropInfo; Brackets: Boolean): string;
var Bits: Int64;
begin
  Bits := GetOrdProp(Instance,PropInfo);
  Result := SetToString(PropInfo^.PropType,@Bits,Brackets)
end;
function GetSetProp(Instance: TObject; const PropName: string; Brackets: Boolean): string;
begin Result := GetSetProp(Instance,FindPropInfo(Instance,PropName),Brackets) end;
procedure SetSetProp(Instance: TObject; const PropInfo: PPropInfo; const Value: string);
var Bits: Int64;
begin
  Bits := 0;
  StringToSet(PropInfo^.PropType,Value,@Bits);
  SetOrdProp(Instance,PropInfo,Bits)
end;
procedure SetSetProp(Instance: TObject; const PropName, Value: string);
begin SetSetProp(Instance,FindPropInfo(Instance,PropName),Value) end;

function GetFloatProp(Instance: TObject; PropInfo: PPropInfo): Extended;
begin
  if PropInfo^.PropType^.Kind <> tkFloat then Exit(GetOrdProp(Instance,PropInfo));
  case GetTypeData(PropInfo^.PropType)^.FloatType of
    ftSingle: Result := specialize TAccess<Single>.Get(Instance,PropInfo);
    ftCurr: Result := specialize TAccess<Currency>.Get(Instance,PropInfo);
    else Result := specialize TAccess<Double>.Get(Instance,PropInfo)
  end
end;
function GetFloatProp(Instance: TObject; const PropName: string): Extended;
begin Result := GetFloatProp(Instance,FindPropInfo(Instance,PropName)) end;
procedure SetFloatProp(Instance: TObject; PropInfo: PPropInfo; Value: Extended);
begin
  case GetTypeData(PropInfo^.PropType)^.FloatType of
    ftSingle: specialize TAccess<Single>.Put(Instance,PropInfo,Value);
    ftCurr: specialize TAccess<Currency>.Put(Instance,PropInfo,Value);
    else specialize TAccess<Double>.Put(Instance,PropInfo,Value)
  end
end;
procedure SetFloatProp(Instance: TObject; const PropName: string; Value: Extended);
begin SetFloatProp(Instance,FindPropInfo(Instance,PropName),Value) end;

function GetStrProp(Instance: TObject; PropInfo: PPropInfo): AnsiString;
var Method: TMethod; Place: Pointer;
begin
  case PropInfo^.PropType^.Kind of
    { A field can be smaller than a ShortString. }
    tkSString: if Getter(Instance,PropInfo,Method,Place) then Result := specialize TAccess<ShortString>.Get(Instance,PropInfo)
      else SetString(Result,PAnsiChar(Place)+1,PByte(Place)^);
    tkAString: Result := specialize TAccess<AnsiString>.Get(Instance,PropInfo);
    tkUString, tkWString: Result := AnsiString(specialize TAccess<UnicodeString>.Get(Instance,PropInfo));
    else Result := ''
  end
end;
function GetStrProp(Instance: TObject; const PropName: string): AnsiString;
begin Result := GetStrProp(Instance,FindPropInfo(Instance,PropName)) end;
procedure SetStrProp(Instance: TObject; PropInfo: PPropInfo; const Value: AnsiString);
var Short: ShortString; Method: TMethod; Place: Pointer; Limit: Integer;
begin
  case PropInfo^.PropType^.Kind of
    tkSString: begin
      { Respect the declared ShortString capacity. }
      Limit := GetTypeData(PropInfo^.PropType)^.MaxLength;
      Short := Copy(Value,1,Limit);
      if Setter(Instance,PropInfo,Method,Place) then specialize TAccess<ShortString>.Put(Instance,PropInfo,Short)
      else Move(Short,Place^,Length(Short)+1)
    end;
    tkAString: specialize TAccess<AnsiString>.Put(Instance,PropInfo,Value);
    tkUString, tkWString: specialize TAccess<UnicodeString>.Put(Instance,PropInfo,UnicodeString(Value));
  end
end;
procedure SetStrProp(Instance: TObject; const PropName: string; const Value: AnsiString);
begin SetStrProp(Instance,FindPropInfo(Instance,PropName),Value) end;
function GetUnicodeStrProp(Instance: TObject; PropInfo: PPropInfo): UnicodeString;
begin
  if PropInfo^.PropType^.Kind in [tkUString, tkWString] then Result := specialize TAccess<UnicodeString>.Get(Instance,PropInfo)
  else Result := UnicodeString(GetStrProp(Instance,PropInfo))
end;
function GetUnicodeStrProp(Instance: TObject; const PropName: string): UnicodeString;
begin Result := GetUnicodeStrProp(Instance,FindPropInfo(Instance,PropName)) end;
procedure SetUnicodeStrProp(Instance: TObject; PropInfo: PPropInfo; const Value: UnicodeString);
begin
  if PropInfo^.PropType^.Kind in [tkUString, tkWString] then specialize TAccess<UnicodeString>.Put(Instance,PropInfo,Value)
  else SetStrProp(Instance,PropInfo,AnsiString(Value))
end;
procedure SetUnicodeStrProp(Instance: TObject; const PropName: string; const Value: UnicodeString);
begin SetUnicodeStrProp(Instance,FindPropInfo(Instance,PropName),Value) end;
function GetWideStrProp(Instance: TObject; PropInfo: PPropInfo): WideString;
begin Result := GetUnicodeStrProp(Instance,PropInfo) end;
function GetWideStrProp(Instance: TObject; const PropName: string): WideString;
begin Result := GetUnicodeStrProp(Instance,PropName) end;
procedure SetWideStrProp(Instance: TObject; PropInfo: PPropInfo; const Value: WideString);
begin SetUnicodeStrProp(Instance,PropInfo,Value) end;
procedure SetWideStrProp(Instance: TObject; const PropName: string; const Value: WideString);
begin SetUnicodeStrProp(Instance,PropName,Value) end;

{ Method calls use the managed array ABI. Field reads borrow the handle,
  while assignments release the old elements using their actual type. }
type TDynAccess = specialize TAccess<TBytes>;
function GetDynArrayProp(Instance: TObject; PropInfo: PPropInfo): Pointer;
var Method: TMethod; Place: Pointer;
begin
  if PropInfo^.PropType^.Kind <> tkDynArray then Exit(nil);
  if not Getter(Instance,PropInfo,Method,Place) then Result := PPointer(Place)^
  else if Indexed(PropInfo) then Result := Pointer(TDynAccess.TIndexGetter(Method)(PropInfo^.Index))
  else Result := Pointer(TDynAccess.TGetter(Method)())
end;
function GetDynArrayProp(Instance: TObject; const PropName: string): Pointer;
begin Result := GetDynArrayProp(Instance,FindPropInfo(Instance,PropName)) end;
procedure SetDynArrayProp(Instance: TObject; PropInfo: PPropInfo; const Value: Pointer);
var Method: TMethod; Place, Slot: Pointer; OwnsSlot: Boolean;
begin
  if PropInfo^.PropType^.Kind <> tkDynArray then Exit;
  if not Setter(Instance,PropInfo,Method,Place) then begin
    DynArrayAssign(PPointer(Place)^,Value,PropInfo^.PropType);
    Exit
  end;
  { A value parameter owns its handle. The method can replace it with a
    different array, so clean up using the actual element type. }
  OwnsSlot := not SetterByReference(PropInfo);
  if OwnsSlot then begin
    Slot := nil;
    DynArrayAssign(Slot,Value,PropInfo^.PropType)
  end else Slot := Value;
  try
    if Indexed(PropInfo) then TDynAccess.TIndexRefSetter(Method)(PropInfo^.Index,TBytes(Slot))
    else TDynAccess.TRefSetter(Method)(TBytes(Slot))
  finally
    if OwnsSlot then DynArrayClear(Slot,PropInfo^.PropType)
  end
end;
procedure SetDynArrayProp(Instance: TObject; const PropName: string; const Value: Pointer);
begin SetDynArrayProp(Instance,FindPropInfo(Instance,PropName),Value) end;

function GetObjectProp(Instance: TObject; PropInfo: PPropInfo; MinClass: TClass): TObject;
begin
  Result := TObject(Pointer(PtrInt(GetOrdProp(Instance,PropInfo))));
  if (MinClass <> nil) and (Result <> nil) and not Result.InheritsFrom(MinClass) then Result := nil
end;
function GetObjectProp(Instance: TObject; const PropName: string; MinClass: TClass): TObject;
begin Result := GetObjectProp(Instance,FindPropInfo(Instance,PropName),MinClass) end;
procedure SetObjectProp(Instance: TObject; PropInfo: PPropInfo; Value: TObject);
begin SetOrdProp(Instance,PropInfo,PtrInt(Pointer(Value))) end;
procedure SetObjectProp(Instance: TObject; const PropName: string; Value: TObject);
begin SetObjectProp(Instance,FindPropInfo(Instance,PropName),Value) end;
function GetObjectPropClass(Instance: TObject; const PropName: string): TClass;
begin Result := GetTypeData(FindPropInfo(Instance,PropName,[tkClass])^.PropType)^.ClassType end;
function GetObjectPropClass(AClass: TClass; const PropName: string): TClass;
begin Result := GetTypeData(FindPropInfo(AClass,PropName,[tkClass])^.PropType)^.ClassType end;

function GetMethodProp(Instance: TObject; PropInfo: PPropInfo): TMethod;
begin
  if PropInfo^.PropProcs and 3 = ptConst then Exit(Default(TMethod));
  Result := specialize TAccess<TMethod>.Get(Instance,PropInfo)
end;
function GetMethodProp(Instance: TObject; const PropName: string): TMethod;
begin Result := GetMethodProp(Instance,FindPropInfo(Instance,PropName)) end;
procedure SetMethodProp(Instance: TObject; PropInfo: PPropInfo; const Value: TMethod);
type TEvent = procedure of object;
begin specialize TAccess<TEvent>.Put(Instance,PropInfo,TEvent(Value)) end;
procedure SetMethodProp(Instance: TObject; const PropName: string; const Value: TMethod);
begin SetMethodProp(Instance,FindPropInfo(Instance,PropName),Value) end;

function GetInterfaceProp(Instance: TObject; PropInfo: PPropInfo): IInterface;
begin
  if (PropInfo^.PropType^.Kind <> tkInterface) or (PropInfo^.PropProcs and 3 = ptConst) then Exit(nil);
  Result := specialize TAccess<IInterface>.Get(Instance,PropInfo)
end;
function GetInterfaceProp(Instance: TObject; const PropName: string): IInterface;
begin Result := GetInterfaceProp(Instance,FindPropInfo(Instance,PropName)) end;
procedure SetInterfaceProp(Instance: TObject; PropInfo: PPropInfo; const Value: IInterface);
begin specialize TAccess<IInterface>.Put(Instance,PropInfo,Value) end;
procedure SetInterfaceProp(Instance: TObject; const PropName: string; const Value: IInterface);
begin SetInterfaceProp(Instance,FindPropInfo(Instance,PropName),Value) end;

function GetVariantProp(Instance: TObject; PropInfo: PPropInfo): Variant;
begin Result := specialize TAccess<Variant>.Get(Instance,PropInfo) end;
function GetVariantProp(Instance: TObject; const PropName: string): Variant;
begin Result := GetVariantProp(Instance,FindPropInfo(Instance,PropName)) end;
procedure SetVariantProp(Instance: TObject; PropInfo: PPropInfo; const Value: Variant);
begin specialize TAccess<Variant>.Put(Instance,PropInfo,Value) end;
procedure SetVariantProp(Instance: TObject; const PropName: string; const Value: Variant);
begin SetVariantProp(Instance,FindPropInfo(Instance,PropName),Value) end;

procedure WrongType(const Routine: string; PropInfo: PPropInfo);
begin
  raise EPropertyConvertError.CreateFmt('%s: Invalid Property Type %s',[Routine, GetTypeName(PropInfo^.PropType)])
end;
function GetPropValue(Instance: TObject; PropInfo: PPropInfo; PreferStrings: Boolean): Variant;
begin
  case PropInfo^.PropType^.Kind of
    tkInteger, tkChar, tkWChar, tkClass, tkBool, tkInt64: Result := GetOrdProp(Instance,PropInfo);
    tkQWord: Result := QWord(GetOrdProp(Instance,PropInfo));
    tkEnumeration: if PreferStrings then Result := GetEnumProp(Instance,PropInfo) else Result := GetOrdProp(Instance,PropInfo);
    tkSet: if PreferStrings then Result := GetSetProp(Instance,PropInfo,False) else Result := GetOrdProp(Instance,PropInfo);
    tkFloat: Result := GetFloatProp(Instance,PropInfo);
    tkSString, tkLString, tkAString: Result := GetStrProp(Instance,PropInfo);
    tkWString, tkUString: Result := GetUnicodeStrProp(Instance,PropInfo);
    tkVariant: Result := GetVariantProp(Instance,PropInfo);
    tkInterface: Result := GetInterfaceProp(Instance,PropInfo);
    else WrongType('GetPropValue',PropInfo)
  end
end;
function GetPropValue(Instance: TObject; const PropName: string; PreferStrings: Boolean): Variant;
begin Result := GetPropValue(Instance,FindPropInfo(Instance,PropName),PreferStrings) end;

procedure SetPropValue(Instance: TObject; PropInfo: PPropInfo; const Value: Variant);
var Data: PTypeData; Number: Int64; IsText: Boolean;
begin
  Data := GetTypeData(PropInfo^.PropType);
  IsText := (TVarData(Value).VType = varString) or (TVarData(Value).VType = varOleStr);
  case PropInfo^.PropType^.Kind of
    tkInteger, tkChar, tkWChar, tkBool, tkEnumeration:
      if IsText and (PropInfo^.PropType^.Kind = tkEnumeration) then SetEnumProp(Instance,PropInfo,Value)
      else begin
        case PropInfo^.PropType^.Kind of
          tkBool: Number := Ord(Boolean(Value));
          tkChar, tkWChar: if IsText then Number := Ord(WideChar(Value)) else Number := Value;
          else Number := Value
        end;
        if PropInfo^.PropType^.Kind = tkBool then begin
          if not IsText then Number := Abs(Int64(Value));
          if Number > 1 then raise ERangeError.Create('Range error')
        end
        else if (Data^.OrdType <> otULong) and ((Number < Data^.MinValue) or (Number > Data^.MaxValue)) then
          raise ERangeError.Create('Range error');
        SetOrdProp(Instance,PropInfo,Number)
      end;
    tkSet: if IsText then SetSetProp(Instance,PropInfo,Value) else SetOrdProp(Instance,PropInfo,Value);
    tkInt64: SetOrdProp(Instance,PropInfo,Value);
    tkQWord: SetOrdProp(Instance,PropInfo,Int64(QWord(Value)));
    tkFloat: SetFloatProp(Instance,PropInfo,Value);
    tkSString, tkLString, tkAString: SetStrProp(Instance,PropInfo,Value);
    tkWString, tkUString: SetUnicodeStrProp(Instance,PropInfo,Value);
    tkVariant: SetVariantProp(Instance,PropInfo,Value);
    tkInterface: SetInterfaceProp(Instance,PropInfo,Value);
    else WrongType('SetPropValue',PropInfo)
  end
end;
procedure SetPropValue(Instance: TObject; const PropName: string; const Value: Variant);
begin SetPropValue(Instance,FindPropInfo(Instance,PropName),Value) end;
end.
