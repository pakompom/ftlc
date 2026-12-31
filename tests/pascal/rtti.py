from pascal.support import check, reject


def test_managed_setter_values(compiler, work):
    source = """
program ManagedProp;
{$mode objfpc}{$H+}{$M+}
uses SysUtils, TypInfo, Rtti;
type
  TNames = array of String;
  TOwner = class
  private
    FTitle: String;
    FNames: TNames;
    procedure WriteTitle(S: String); virtual;
    procedure WriteNames(I: Integer; V: TNames);
  published
    property Title: String read FTitle write WriteTitle;
    property Names: TNames index 3 read FNames write WriteNames;
  end;
procedure TOwner.WriteTitle(S: String);
begin
  FTitle := S;
  S := ''
end;
procedure TOwner.WriteNames(I: Integer; V: TNames);
begin
  if I=3 then FNames := V;
  V := nil
end;
var O: TOwner; N: TNames; S: String; C: TRttiContext; V: TValue;
begin
  O := TOwner.Create;
  S := 'input';
  SetLength(N,1); N[0] := S;
  SetStrProp(O,'Title',S);
  SetDynArrayProp(O,'Names',Pointer(N));
  WriteLn(S,' ',O.Title,' ',DynArrayRefCount(Pointer(N)),' ',O.Names[0]);
  C := TRttiContext.Create;
  S := 'second';
  TValue.Make(@S,TypeInfo(String),V);
  C.GetType(TOwner).GetProperty('Title').SetValue(O,V);
  WriteLn(V.AsString,' ',GetStrProp(O,'Title'));
  O.Free;
  C.Free;
  WriteLn(N[0])
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "input input 2 input\nsecond second\ninput\n", flags=flags)


def test_dynarray_properties(compiler, work):
    check(compiler, work, """
program DynProp;
{$mode objfpc}{$H+}{$M+}
uses SysUtils, TypInfo;
type TNames = array of String;
     TOwner = class
     private
       FNames, FOther: TNames;
       function ReadOthers(I: Integer): TNames;
       procedure WriteOthers(I: Integer; const V: TNames);
     published
       property Names: TNames read FNames write FNames;
       property Others: TNames index 3 read ReadOthers write WriteOthers;
     end;
function TOwner.ReadOthers(I: Integer): TNames;
begin
  if I=3 then Result := FOther
end;
procedure TOwner.WriteOthers(I: Integer; const V: TNames);
begin
  if I=3 then FOther := V
end;
var O: TOwner; N: TNames;
begin
  O := TOwner.Create;
  SetLength(N,2);
  N[1] := 'name';
  SetDynArrayProp(O,'Names',Pointer(N));
  WriteLn(DynArrayRefCount(Pointer(N)), ' ', GetDynArrayProp(O,'Names') = Pointer(N));
  WriteLn(DynArrayRefCount(Pointer(N)));
  SetDynArrayProp(O,'Others',Pointer(N));
  WriteLn(DynArrayRefCount(Pointer(N)), ' ', GetDynArrayProp(O,'Others') = Pointer(N));
  WriteLn(DynArrayRefCount(Pointer(N)));
  N := nil;
  SetDynArrayProp(O,'Names',nil);
  WriteLn(Length(O.Names),' ',O.Others[1]);
  O.Free
end.
""", "2 TRUE\n2\n3 TRUE\n3\n0 name\n")


def test_dynarray_runtime(compiler, work):
    check(compiler, work, """
program DynInfo;
{$mode objfpc}{$H+}
type
  TNames = array of String;
  TGroups = array of TNames;
var
  A, B: TGroups;
  Lens: array[0..1] of SizeInt;
  P: Pointer;
begin
  P := TypeInfo(TGroups);
  Lens[0] := 2; Lens[1] := 3;
  DynArraySetLength(Pointer(A), P, 2, @Lens[0]);
  A[1,2] := 'name' + Chr(65);
  DynArrayAssign(Pointer(B), Pointer(A), P);
  WriteLn(DynArraySize(Pointer(B)), ' ', Length(B[0]), ' ', DynArrayRefCount(Pointer(B)));
  Lens[1] := 4;
  DynArraySetLength(Pointer(B), P, 2, @Lens[0]);
  A[1,2] := 'other';
  DynArrayClear(Pointer(A), P);
  WriteLn(Length(A), ' ', Length(B[1]), ' ', B[1,2], '.', B[1,3], '.', DynArrayRefCount(Pointer(B)));
  Lens[1] := 0;
  DynArraySetLength(Pointer(B[0]), TypeInfo(TNames), 1, @Lens[1]);
  WriteLn(Length(B[0]), ' ', Length(B[1]))
end.
""", "2 3 2\n0 4 nameA..1\n0 4\n")


def test_set_elements(compiler, work):
    check(compiler, work, """
program Sets;
{$mode objfpc}{$packset 1}
uses TypInfo, SysUtils;
type TCount = set of 4..11;
     THigh = set of 12..20;
     TBig = set of Byte;
var A: TCount; H: THigh; B: TBig; V: TBytes; X: Byte;
begin
  A := [5,10];
  V := SetToArray(PTypeInfo(TypeInfo(TCount)),@A);
  for X in V do Write(X,' ');
  WriteLn(ArrayToSet(PTypeInfo(TypeInfo(TCount)),V));
  H := [13,20];
  V := SetToArray(PTypeInfo(TypeInfo(THigh)),@H);
  for X in V do Write(X,' ');
  WriteLn(ArrayToSet(PTypeInfo(TypeInfo(THigh)),V));
  B := [8];
  ArrayToSet(PTypeInfo(TypeInfo(TBig)),[0,43,255],@B);
  V := SetToArray(PTypeInfo(TypeInfo(TBig)),@B);
  for X in V do Write(X,' ');
  WriteLn
end.
""", "5 10 1056\n13 20 4128\n0 43 255 \n")


def test_property_access(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
uses TypInfo, SysUtils, Classes;
type
  TColor = (Red, Green, Blue);
  TColors = set of TColor;
  string10 = string[10];
  TNotify = procedure(Count: Integer) of object;
  {$M+}
  TThing = class
  private
    FByte: Byte; FWord: Cardinal; FLong: Int64; FColor: TColor; FColors: TColors; FText: string;
    FShort: string10; FWide: UnicodeString; FSingle: Single; FDouble: Double; FMoney: Currency;
    FOwner: TPersistent; FOnCount: TNotify; FLink: IInterface; FOn: Boolean;
    function GetPart(Index: Integer): Integer;
    procedure SetPart(Index, Value: Integer);
    function GetColor: TColor; virtual;
    procedure SetColor(Value: TColor);
    function GetText: string; virtual;
    procedure SetText(const Value: string);
    function GetDouble: Double;
    procedure SetDouble(Value: Double);
    function GetMoney: Currency;
    procedure SetMoney(Value: Currency);
    function GetColors: TColors;
    procedure SetColors(Value: TColors);
    function GetLink: IInterface;
    procedure SetLink(Value: IInterface);
    procedure SetOwner(Value: TPersistent);
    function HasText: Boolean;
  published
    property Small: Byte read FByte write FByte default 5;
    property Word: Cardinal read FWord write FWord;
    property Long: Int64 read FLong write FLong;
    property Color: TColor read FColor write FColor;
    property Colors: TColors read FColors write FColors default [Green];
    property Text: string read FText write FText;
    property Short: string10 read FShort write FShort;
    property Wide: UnicodeString read FWide write FWide;
    property Money: Currency read FMoney write FMoney;
    property Owner: TPersistent read FOwner write SetOwner;
    property OnCount: TNotify read FOnCount write FOnCount;
    property IsOn: Boolean read FOn write FOn stored False;
    property Part1: Integer index 1 read GetPart write SetPart;
    property Part2: Integer index 2 read GetPart write SetPart;
    property ColorOf: TColor read GetColor write SetColor default Blue;
    property TextOf: string read GetText write SetText stored HasText;
    property SingleOf: Single read FSingle;
    property DoubleOf: Double read GetDouble write SetDouble stored FOn;
    property MoneyOf: Currency read GetMoney write SetMoney;
    property ColorsOf: TColors read GetColors write SetColors;
    property Link: IInterface read GetLink write SetLink;
    procedure Report(Count: Integer);
  end;
  {$M-}
function TThing.GetPart(Index: Integer): Integer; begin Result := FByte*Index end;
procedure TThing.SetPart(Index, Value: Integer); begin WriteLn('part ', Index, ' ', Value) end;
function TThing.GetColor: TColor; begin Result := FColor end;
procedure TThing.SetColor(Value: TColor); begin WriteLn('color ', Value); FColor := Value end;
function TThing.GetText: string; begin Result := '<' + FText + '>' end;
procedure TThing.SetText(const Value: string); begin FText := Value + '!' end;
function TThing.GetDouble: Double; begin Result := FDouble/2 end;
procedure TThing.SetDouble(Value: Double); begin FDouble := Value end;
function TThing.GetMoney: Currency; begin Result := FMoney+1 end;
procedure TThing.SetMoney(Value: Currency); begin FMoney := Value*2 end;
function TThing.GetColors: TColors; begin Result := FColors + [Blue] end;
procedure TThing.SetColors(Value: TColors); begin FColors := Value - [Red] end;
function TThing.GetLink: IInterface; begin Result := FLink end;
procedure TThing.SetLink(Value: IInterface); begin WriteLn('link ', Value <> nil); FLink := Value end;
procedure TThing.SetOwner(Value: TPersistent); begin FOwner := Value end;
function TThing.HasText: Boolean; begin Result := FText <> '' end;
procedure TThing.Report(Count: Integer); begin WriteLn('report ', Count) end;
procedure Fails(const What: string);
begin WriteLn(What, ': ', Exception(ExceptObject).ClassName, ' ', Exception(ExceptObject).Message) end;
var
  T: TThing; Name: string; List: PPropList; Count, I: Integer; M: TMethod; U: IInterface;
begin
  T := TThing.Create;
  SetOrdProp(T, 'Small', 200);
  SetOrdProp(T, 'Word', 4000000000);
  SetOrdProp(T, 'Long', Int64(1) shl 40);
  SetOrdProp(T, 'Color', 2);
  SetOrdProp(T, 'Colors', 3);
  SetOrdProp(T, 'IsOn', 1);
  WriteLn(T.Small, ' ', T.Word, ' ', T.Long, ' ', T.Color, ' ', Red in T.Colors, ' ', Blue in T.Colors, ' ', T.IsOn);
  for Name in ['Small', 'Long', 'Color', 'Colors', 'ColorsOf', 'IsOn', 'Part1', 'part2', 'ColorOf'] do
    Write(GetOrdProp(T, Name), ' ');
  WriteLn;
  SetOrdProp(T, 'Part2', 42);
  SetOrdProp(T, 'ColorOf', 1);
  SetEnumProp(T, 'Color', 'blue');
  SetSetProp(T, 'Colors', '[Red, Green]');
  WriteLn(GetEnumProp(T, 'ColorOf'), ' ', GetSetProp(T, 'Colors'), ' ', GetSetProp(T, 'ColorsOf', True));
  SetStrProp(T, 'Text', 'text');
  SetStrProp(T, 'Short', 'shorter');
  SetStrProp(T, 'Wide', 'wide');
  WriteLn(GetStrProp(T, 'TextOf'), GetStrProp(T, 'Short'), GetStrProp(T, 'Wide'), GetUnicodeStrProp(T, 'Text'));
  SetStrProp(T, 'TextOf', 'set');
  WriteLn(T.Text);
  T.FSingle := 1.5;
  SetFloatProp(T, 'DoubleOf', 5);
  SetFloatProp(T, 'MoneyOf', 1.25);
  WriteLn(GetFloatProp(T, 'SingleOf'):0:2, ' ', GetFloatProp(T, 'DoubleOf'):0:2, ' ', GetFloatProp(T, 'Money'):0:2, ' ',
    GetFloatProp(T, 'MoneyOf'):0:2);
  SetObjectProp(T, 'Owner', TStringList.Create);
  WriteLn(GetObjectProp(T, 'Owner').ClassName, ' ', GetObjectPropClass(T, 'Owner').ClassName, ' ',
    GetObjectProp(T, 'Owner', TStringList) <> nil);
  M.Code := T.MethodAddress('REPORT');
  M.Data := T;
  SetMethodProp(T, 'OnCount', M);
  T.OnCount(5);
  WriteLn(T.MethodName(GetMethodProp(T, 'OnCount').Code), ' ', T.MethodAddress('GetText') = nil);
  U := TInterfacedObject.Create;
  SetInterfaceProp(T, 'Link', U);
  WriteLn(GetInterfaceProp(T, 'Link') = U);
  WriteLn(IsStoredProp(T, 'Small'), ' ', IsStoredProp(T, 'IsOn'), ' ', IsStoredProp(T, 'TextOf'), ' ', IsStoredProp(T, 'DoubleOf'));
  WriteLn(IsPublishedProp(T, 'small'), ' ', IsPublishedProp(TThing, 'FByte'), ' ', PropIsType(T, 'Small', tkInteger), ' ',
    PropType(TThing, 'Text'), ' ', GetPropInfo(T, 'Small', [tkFloat]) = nil);
  Count := GetPropList(TypeInfo(TThing), [tkInteger, tkFloat], nil);
  GetMem(List, Count*SizeOf(Pointer));
  GetPropList(TypeInfo(TThing), [tkInteger, tkFloat], List);
  for I := 0 to Count-1 do Write(List^[I]^.Name, ' ');
  WriteLn;
  FreeMem(List);
  try GetOrdProp(T, 'Nothing') except Fails('unknown') end;
  try SetFloatProp(T, 'SingleOf', 1) except Fails('read only') end;
  try SetEnumProp(T, 'Color', 'Pink') except Fails('value') end;
end.
""", """200 4000000000 1099511627776 Blue TRUE FALSE TRUE
200 1099511627776 2 3 7 1 200 400 2\x20
part 2 42
color Green
Blue Red,Green [Red,Green,Blue]
<text>shorterwidetext
set!
1.50 2.50 2.50 3.50
TStringList TPersistent TRUE
report 5
Report TRUE
link TRUE
TRUE
TRUE FALSE TRUE TRUE
TRUE FALSE TRUE tkAString TRUE
DoubleOf Money MoneyOf Part1 Part2 SingleOf Small Word\x20
unknown: EPropertyError Unknown property: "Nothing"
read only: EPropertyError Cannot write to property "SingleOf"
value: EPropertyError Unknown enumeration value: "Pink"
""")


def test_published_members(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
program Lists;
uses TypInfo, Classes;
type
  TPlace = record
    X: Integer;
    Label_: record Text: string end;
  end;
  { An explicit published section enables property RTTI without $M+. }
  TPlain = class
    Number: Integer;
  published
    property Count: Integer read Number;
  end;
  {$M+}
  TBase = class
  private
    FPlace: TPlace;
    FNumber: Integer;
  protected
    property Hidden: Integer read FNumber write FNumber default 4;
  published
    Items: TStringList;
    property Title: string read FPlace.Label_.Text write FPlace.Label_.Text;
    property X: Integer read FPlace.X;
    property Number: Integer read FNumber write FNumber;
    procedure Run;
  end;
  {$M-}
  { Inherit $M+ from TBase and republish two properties. }
  TChild = class(TBase)
    More: TStringList;
    procedure Walk;
    property Hidden;
    property Number: Integer read FNumber stored False;
  end;
procedure TBase.Run; begin end;
procedure TChild.Walk; begin end;
procedure Dump(AClass: TClass);
var List: PPropList; Data: PTypeData; Count, I: Integer;
begin
  Data := GetTypeData(AClass.ClassInfo);
  WriteLn(AClass.ClassName, ' in ', Data^.UnitName, ', ', Data^.PropCount, ', from ', Data^.ParentInfo^.Name);
  Count := GetPropList(AClass, List);
  for I := 0 to Count-1 do
    with List^[I]^ do WriteLn('  ', NameIndex, ' ', Name, ': ', PropType^.Name, ' ', Default, ' ', PropProcs);
  if Count > 0 then FreeMem(List)
end;
var C: TChild;
begin
  Dump(TPlain);
  Dump(TBase);
  Dump(TChild);
  C := TChild.Create;
  SetStrProp(C, 'Title', 'nested');
  WriteLn(C.FPlace.Label_.Text);
  WriteLn(C.FieldAddress('items') = @C.Items, ' ', C.FieldAddress('More') = @C.More, ' ', C.FieldAddress('FNumber') = nil);
  WriteLn(C.MethodAddress('walk') <> nil, ' ', TChild.MethodAddress('Run') = TBase.MethodAddress('Run'));
  WriteLn(TChild.UnitName, ' ', TStringList.UnitName, ' ', TObject.UnitName);
  WriteLn(C.ClassInfo = TypeInfo(TChild), ' ', PTypeInfo(TObject.ClassInfo)^.Name);
end.
""", """TPlain in Lists, 1, from TObject
  0 Count: LongInt -2147483648 60
TBase in Lists, 3, from TObject
  0 Title: AnsiString 0 48
  1 X: LongInt -2147483648 60
  2 Number: LongInt -2147483648 48
TChild in Lists, 4, from TBase
  0 Title: AnsiString 0 48
  1 X: LongInt -2147483648 60
  2 Number: LongInt -2147483648 60
  3 Hidden: LongInt 4 48
nested
TRUE TRUE TRUE
TRUE TRUE
Lists Classes System
TRUE TObject
""")


def test_type_data(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
program Kinds;
uses TypInfo;
type
  TLetter = (LetterA, LetterB, LetterC, LetterD);
  TMiddle = LetterB..LetterC;
  TPercent = 0..100;
  TLetters = set of TLetter;
  TChars = set of AnsiChar;
  TGrid = array[0..1, TLetter] of Word;
  TNames = array of string;
  TPair = record First: Integer; Second: string; end;
  PPair = ^TPair;
  TName = string[20];
  IRun = interface ['{0B0A3A38-7A52-4B0F-9C57-3E8C1D1B7A41}'] procedure Run; end;
  TEvent = function(const Name: string; var Count: Integer; Data: array of Byte; Sender: TObject): Boolean of object;
  TCallback = procedure(A, B: Integer);
  TMeta = class of TObject;
procedure Describe(Info: PTypeInfo);
var D: PTypeData; I: Integer;
begin
  D := GetTypeData(Info);
  Write(Info^.Kind, ' ', Info^.Name);
  case Info^.Kind of
    tkInteger, tkChar, tkBool, tkWChar: Write(' ', D^.OrdType, ' ', D^.MinValue, '..', D^.MaxValue);
    tkEnumeration: begin
      Write(' ', D^.OrdType);
      if D^.BaseTypeRef <> nil then Write(' of ', D^.BaseType^.Name);
      for I := D^.MinValue to D^.MaxValue do Write(' ', GetEnumName(Info, I));
      Write(' ', GetEnumValue(Info, 'letterc'), ' ', GetEnumValue(Info, 'none'), ' ', GetEnumNameCount(Info))
    end;
    tkSet: Write(' ', D^.OrdType, ' ', D^.SetSize, ' of ', D^.CompType^.Name);
    tkInt64: Write(' ', D^.MinInt64Value, '..', D^.MaxInt64Value);
    tkQWord: Write(' ', D^.MinQWordValue, '..', D^.MaxQWordValue);
    tkFloat: Write(' ', D^.FloatType);
    tkSString: Write(' ', D^.MaxLength);
    tkArray: Write(' ', D^.ArrayData.Size, ' ', D^.ArrayData.ElCount, ' of ', D^.ArrayData.ElType^.Name, ' ', D^.ArrayData.DimCount,
      ' ', D^.ArrayData.Dims[0]^.Name, ' ', D^.ArrayData.Dims[1]^.Name);
    tkDynArray: Write(' ', D^.ElSize, ' of ', D^.ElType2^.Name, ' ', D^.VarType, ' ', D^.DynUnitName);
    tkRecord: Write(' ', D^.RecSize, ' ', D^.TotalFieldCount);
    tkInterface: Write(' ', D^.IntfParent^.Name, ' ', ifHasGuid in D^.IntfFlags, ' ', D^.GUID.D1, ' ', D^.IntfUnit);
    tkMethod: Write(' ', D^.MethodKind, ' ', D^.ParamCount);
    tkClassRef: Write(' ', D^.InstanceType^.Name);
    tkPointer: Write(' ', D^.RefType^.Name);
    tkClass: Write(' ', D^.ClassType.ClassName, ' ', D^.ParentInfoRef = nil);
  end;
  WriteLn
end;
var Some: TLetters;
begin
  Describe(TypeInfo(TLetter));
  Describe(TypeInfo(TMiddle));
  Describe(TypeInfo(TPercent));
  Describe(TypeInfo(Byte));
  Describe(TypeInfo(Integer));
  Describe(TypeInfo(Int64));
  Describe(TypeInfo(QWord));
  Describe(TypeInfo(AnsiChar));
  Describe(TypeInfo(WideChar));
  Describe(TypeInfo(Boolean));
  Describe(TypeInfo(LongBool));
  Describe(TypeInfo(Single));
  Describe(TypeInfo(Double));
  Describe(TypeInfo(Currency));
  Describe(TypeInfo(string));
  Describe(TypeInfo(TName));
  Describe(TypeInfo(TLetters));
  Describe(TypeInfo(TChars));
  Describe(TypeInfo(TGrid));
  Describe(TypeInfo(TNames));
  Describe(TypeInfo(TPair));
  Describe(TypeInfo(PPair));
  Describe(TypeInfo(IRun));
  Describe(TypeInfo(TEvent));
  Describe(TypeInfo(TCallback));
  Describe(TypeInfo(TMeta));
  Describe(TypeInfo(TObject));
  Some := [LetterA, LetterC];
  WriteLn(SetToString(PTypeInfo(TypeInfo(TLetters)), @Some, True), ' ', SetToString(PTypeInfo(TypeInfo(TLetters)), 10, False), ' ',
    StringToSet(PTypeInfo(TypeInfo(TLetters)), '[LetterB, letterD]'));
end.
""", """tkEnumeration TLetter otULong LetterA LetterB LetterC LetterD 2 -1 4
tkEnumeration TMiddle otULong of TLetter LetterB LetterC 2 -1 2
tkInteger TPercent otSByte 0..100
tkInteger Byte otUByte 0..255
tkInteger LongInt otSLong -2147483648..2147483647
tkInt64 Int64 -9223372036854775808..9223372036854775807
tkQWord QWord 0..18446744073709551615
tkChar AnsiChar otUByte 0..255
tkWChar WideChar otUWord 0..65535
tkBool Boolean otUByte 0..1
tkBool LongBool otSLong -2147483648..2147483647
tkFloat Single ftSingle
tkFloat Double ftDouble
tkFloat Currency ftCurr
tkAString AnsiString
tkSString TName 20
tkSet TLetters otULong 4 of TLetter
tkSet TChars otUByte 32 of AnsiChar
tkArray TGrid 16 8 of Word 2 ShortInt TLetter
tkDynArray TNames 8 of AnsiString 256 Kinds
tkRecord TPair 16 2
tkPointer PPair TPair
tkInterface IRun IUnknown TRUE 185219640 Kinds
tkMethod TEvent mkFunction 6
tkProcVar TCallback
tkClassRef TMeta TObject
tkClass TObject TObject TRUE
[LetterA,LetterC] LetterB,LetterD 10
""")


def test_unpublishable_members(compiler, work):
    source = """
{$mode objfpc}{$H+}
uses Classes;
type
  TGap = (One = 1, Three = 3);
  TMany = array[0..3] of Integer;
  TPair = record A: Integer end;
  {$M+}
  T = class
  private
    Gap: TGap; Many: TMany; Pair: TPair; Place: PInteger; Big: set of Byte; Plain: TProcedure;
    function Item(Index: Integer): Integer;
  published
    { here }
  end;
function T.Item(Index: Integer): Integer; begin Result := Index end;
begin end.
"""
    check(compiler, work, source)
    for member, message in (
            ("property P: TGap read Gap;", "a property of type 'TGap' cannot be published"),
            ("property P: TMany read Many;", "a property of type 'TMany' cannot be published"),
            ("property P: TPair read Pair;", "a property of type 'TPair' cannot be published"),
            ("property P: PInteger read Place;", "cannot be published"),
            ("property P: TProcedure read Plain;", "cannot be published"),
            ("property P[Index: Integer]: Integer read Item;", "cannot be published"),
            ("Count: Integer;", "a field of type 'integer' cannot be published"),
            ("List: TList;", "must be compiled with {$M+}")):
        reject(compiler, work, source.replace("{ here }", member), message)
    reject(compiler, work, source.replace("begin end.", "begin WriteLn(PtrUInt(TypeInfo(TGap))) end."),
           "no type information available")


def test_property_values(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
program p1;
uses SysUtils, Variants, TypInfo;
type
  TKind=(ka,kb,kc); TKinds=set of TKind;
  {$M+}
  TFoo=class
  private FI: Integer; FS: string; FK: TKind; FKs: TKinds; FD: Double; FC: Currency; FB: Boolean; FV: Variant; FL: Int64; FT: TDateTime; FQ: QWord; FCh: Char; FO: TObject; FSm: SmallInt;
  published
    property I: Integer read FI write FI; property S: string read FS write FS; property K: TKind read FK write FK;
    property Ks: TKinds read FKs write FKs; property D: Double read FD write FD; property C: Currency read FC write FC;
    property B: Boolean read FB write FB; property V: Variant read FV write FV; property L: Int64 read FL write FL;
    property T: TDateTime read FT write FT; property Q: QWord read FQ write FQ; property Ch: Char read FCh write FCh; property O: TObject read FO write FO; property Sm: SmallInt read FSm write FSm;
  end;
var f: TFoo; pl: PPropList; n,i: Integer; x: Variant;
procedure SetIt(const name: string; const v: Variant);
begin
  try SetPropValue(f,name,v) except on E: Exception do writeln(name,' ',E.ClassName,' ',E.Message) end;
end;
procedure Show;
var i: Integer; x: Variant;
begin
  for i:=0 to n-1 do begin
    write(pl^[i]^.Name,'=');
    try x := GetPropValue(f,pl^[i]^.Name); write(VarType(x),':',x) except on E: Exception do write(E.ClassName,' ',E.Message) end;
    try x := GetPropValue(f,pl^[i]^.Name,False); write(' ',VarType(x),':',x) except on E: Exception do write(E.ClassName,' ',E.Message) end;
    write('; ');
  end;
  writeln;
end;
begin
  DefaultFormatSettings.DecimalSeparator := '.';
  f := TFoo.Create; n := GetPropList(f,pl);
  Show;
  SetIt('I',5); SetIt('S','abc'); SetIt('K','kb'); SetIt('Ks','ka,kc'); SetIt('D',2.5); SetIt('C','3.25'); SetIt('B',True); SetIt('V','var'); SetIt('L','12345678901'); SetIt('T',45000.5); SetIt('Q',7); SetIt('Ch','z'); SetIt('Sm',9);
  Show;
  SetIt('I','77'); SetIt('S',12); SetIt('K',2); SetIt('Ks',3); SetIt('D','4.5'); SetIt('B','False'); SetIt('Ks','[kb]'); SetIt('K','zz'); SetIt('Sm',100000); SetIt('Nope',1); SetIt('B',2); SetIt('O',1);
  Show;
  f.V := VarArrayOf([1,2]); x := GetVariantProp(f,'V'); writeln(VarType(x)); SetVariantProp(f,'V',3); writeln(f.V);
end.
""", """I=20:0 20:0; S=256: 256:; K=256:ka 20:0; Ks=256: 20:0; D=5:0 5:0; C=5:0 5:0; B=20:0 20:0; V=0: 0:; L=20:0 20:0; T=5:0 5:0; Q=21:0 21:0; Ch=20:0 20:0; O=20:0 20:0; Sm=20:0 20:0;\x20
I=20:5 20:5; S=256:abc 256:abc; K=256:kb 20:1; Ks=256:ka,kc 20:5; D=5:2.5 5:2.5; C=5:3.25 5:3.25; B=20:1 20:1; V=256:var 256:var; L=20:12345678901 20:12345678901; T=5:45000.5 5:45000.5; Q=21:7 21:7; Ch=20:122 20:122; O=20:0 20:0; Sm=20:9 20:9;\x20
K EPropertyError Unknown enumeration value: "zz"
Sm ERangeError Range error
Nope EPropertyError Unknown property: "Nope"
B ERangeError Range error
O EPropertyConvertError SetPropValue: Invalid Property Type TObject
I=20:77 20:77; S=256:12 256:12; K=256:kc 20:2; Ks=256:kb 20:2; D=5:4.5 5:4.5; C=5:3.25 5:3.25; B=20:0 20:0; V=256:var 256:var; L=20:12345678901 20:12345678901; T=5:45000.5 5:45000.5; Q=21:7 21:7; Ch=20:122 20:122; O=20:0 20:0; Sm=20:9 20:9;\x20
8204
3
""")


def test_published_method_table(compiler, work):
    check(compiler, work, """
program Methods;
{$mode objfpc}{$M+}
type
  TBase = class
  published
    procedure First;
  end;
  TChild = class(TBase)
  published
    procedure Second;
    procedure Third;
  end;
  PTable = ^TTable;
  TTable = {$ifndef FPC_REQUIRES_PROPER_ALIGNMENT}packed{$endif} record
    Count: Cardinal;
    Methods: array[0..1] of record
      Name: PShortString;
      Code: CodePointer
    end
  end;
procedure TBase.First; begin end;
procedure TChild.Second; begin end;
procedure TChild.Third; begin end;
var C: PVmt; Table: PTable; I: Integer;
begin
  C := PVmt(TChild);
  while C <> nil do begin
    Table := PTable(C^.vMethodTable);
    if Table <> nil then
      for I := 0 to Table^.Count-1 do
        WriteLn(Table^.Methods[I].Name^,' ',TChild.MethodName(Table^.Methods[I].Code));
    C := C^.vParent
  end
end.
""", "Second Second\nThird Third\nFirst First\n")


def test_finalize_array(compiler, work):
    check(compiler, work, """
program FinalizeRows;
{$mode objfpc}{$H+}
type
  TOutput = record F: Text end;
  TMarker = class(TInterfacedObject)
    ID: Integer;
    destructor Destroy; override;
  end;
  TRow = record
    N: Integer;
    Name: String;
    Marker: IInterface;
  end;
destructor TMarker.Destroy;
begin
  WriteLn(ID);
  inherited Destroy;
end;
var
  OutputFile: TOutput;
  Rows: array[0..1] of TRow;
  M: TMarker;
  I: Integer;
begin
  for I := 0 to 1 do begin
    M := TMarker.Create;
    M.ID := I + 5;
    Rows[I].Marker := M;
    Rows[I].N := I + 7;
    Rows[I].Name := 'row' + Chr(65 + I);
  end;
  FinalizeArray(@OutputFile, TypeInfo(TOutput), 1);
  System.FinalizeArray(@Rows[0], TypeInfo(TRow), 2);
  FinalizeArray(@Rows[0].N, TypeInfo(Integer), 1);
  WriteLn(Rows[0].N, ' ', Rows[1].N, ' ', Length(Rows[0].Name), ' ', Rows[1].Marker = nil);
end.
""", "5\n6\n7 8 0 TRUE\n")


def test_tvalue_arrays(compiler, work):
    check(compiler, work, """
program ArrayValues;
{$mode objfpc}{$H+}
uses Rtti, SysUtils;
type TNames = array of String;
     TFixed = array[3..4] of String;
var
  Ctx: TRttiContext;
  Arr: TRttiDynamicArrayType;
  First, Second, V: TValue;
  Names: TNames;
  Pair: TFixed;
  S: String;
begin
  Ctx := TRttiContext.Create;
  Arr := Ctx.GetType(TypeInfo(TNames)) as TRttiDynamicArrayType;
  WriteLn(Arr.ElementSize = SizeOf(String), ' ', Arr.ElementType.Handle = TypeInfo(String));
  S := 'name' + Chr(65);
  TValue.Make(@S,TypeInfo(String),First);
  S := 'name' + Chr(66);
  TValue.Make(@S,TypeInfo(String),Second);
  V := TValue.FromArray(TypeInfo(TNames),[First,Second]);
  V.ExtractRawData(@Names);
  V.SetArrayElement(1,First);
  PString(V.GetReferenceToRawArrayElement(0))^ := 'zero';
  WriteLn(V.GetArrayLength, ' ', V.GetArrayElement(0).AsString, ' ', Names[1]);
  V := TValue.FromArray(TypeInfo(TFixed),[First,Second]);
  V.ExtractRawData(@Pair);
  V.SetArrayElement(0,Second);
  WriteLn(Pair[3], ' ', V.GetArrayElement(0).AsString, ' ', Pair[4]);
  try V := TValue.FromArray(TypeInfo(TFixed),[First]) except on ERtti do WriteLn('mismatch') end;
  V := TValue.FromArray(TypeInfo(TNames),[]);
  WriteLn(V.GetArrayLength);
  Ctx.Free
end.
""", "TRUE TRUE\n2 zero nameA\nnameA nameB nameB\nmismatch\n0\n")


def test_tvalue_numbers(compiler, work):
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program ValueNumbers;
{$mode objfpc}{$H+}
uses SysUtils, TypInfo, Rtti;
type
  TMark = (mkFirst,mkLast);
  TOffsets = array of Double;
var V: TValue; A: TOffsets; S: String; O: Currency;
begin
  S := StringOfChar('x',7);
  TValue.Make(NativeInt(S),TypeInfo(String),V);
  S := 'changed';
  WriteLn(V.AsString);
  TValue.Make(NativeInt(Ord(True)),TypeInfo(Boolean),V);
  WriteLn(V.AsBoolean,' ',V.AsOrdinal);
  V := TValue.FromOrdinal(TypeInfo(TMark),Ord(mkLast));
  WriteLn(V.IsOrdinal,' ',V.AsOrdinal);
  V := TValue.FromOrdinal(TypeInfo(SmallInt),-5);
  WriteLn(V.AsInteger,' ',V.AsExtended:0:1);
  TValue.specialize Make<Currency>(3.125,V);
  WriteLn(V.AsCurrency:0:3,' ',V.AsExtended:0:3);
  V := TValue.FromArray(TypeInfo(TOffsets),[TValue.specialize From<Integer>(-4),V]);
  V.ExtractRawData(@A);
  WriteLn(A[0]:0:2,' ',A[1]:0:3);
  V.SetArrayElement(1,TValue.specialize From<Single>(17.5));
  WriteLn(A[1]:0:2);
  try V := TValue.FromOrdinal(TypeInfo(String),2) except on EInvalidCast do WriteLn('cast') end;
  V := TValue.specialize From<QWord>(High(QWord));
  WriteLn(V.specialize AsType<Single> > 0);
  V := TValue.specialize From<Int64>(123456789012345);
  O := V.specialize AsType<Currency>;
  WriteLn(O:0:4)
end.
""", "xxxxxxx\nTRUE 1\nTRUE 1\n-5 -5.0\n3.125 3.125\n-4.00 3.125\n17.50\ncast\nTRUE\n123456789012345.0000\n", flags=flags)


def test_tvalue_accessors(compiler, work):
    check(compiler, work, """
program ValueMethods;
{$mode delphi}{$H+}
uses SysUtils, TypInfo, RttiValue;
var V:TValue; N:Cardinal; S:UnicodeString; B:Boolean; R:ShortString;
begin
  N:=4000000000; TValue.Make(@N,TypeInfo(Cardinal),V);
  WriteLn(V.AsInteger,' ',V.AsInt64,' ',V.AsType<Int64>);
  S:='hello'; V:=TValue.From<UnicodeString>(S); WriteLn(V.AsString,' ',V.AsUnicodeString);
  R:='short'; V:=TValue.From<ShortString>(R); WriteLn(V.AsAnsiString);
  B:=True; TValue.Make(@B,TypeInfo(Boolean),V); WriteLn(V.AsBoolean,' ',V.AsOrdinal);
  try WriteLn(V.AsInteger) except on E:EInvalidCast do WriteLn('cast') end;
  V:=TValue.Empty; WriteLn(V.AsType<Integer>)
end.
""", "-294967296 4000000000 4000000000\nhello hello\nshort\nTRUE 1\ncast\n0\n")


def test_tvalue_storage(compiler, work):
    for flags in ((), ("--separate",)):
        check(compiler, work, """
program TestVal;
{$mode delphi}{$H+}
uses RttiValue, TypInfo, SysUtils;
type TPayload=record N: Integer; S: string; A: array of string; end;
     PPayload=^TPayload;
     TNums=array of Integer;
     TCounter=class(TInterfacedObject)
       destructor Destroy; override;
     end;
destructor TCounter.Destroy; begin WriteLn('released'); inherited Destroy end;
procedure Work;
var V,A:TValue; R,T:TPayload; D,E:TNums; I,J:IInterface; N:Integer;
begin
  N:=11; V:=TValue.From<Integer>(N); A:=V; PInteger(V.GetReferenceToRawData)^:=12;
  A.ExtractRawData(@N); WriteLn(N,' ',V.DataSize);
  SetLength(D,2); D[0]:=42;
  V:=TValue.From<TNums>(D); A:=V; V:=TValue.Empty; D:=nil;
  A.ExtractRawData(@E); A:=TValue.Empty; WriteLn(E[0]);
  R.S:=StringOfChar('x',31); R.N:=8; SetLength(R.A,1); R.A[0]:=R.S+'!';
  V:=TValue.From<TPayload>(R); A:=V; R:=Default(TPayload); V:=TValue.Empty;
  T.S:=StringOfChar('y',33); A.ExtractRawData(@T); A:=TValue.Empty;
  WriteLn(T.N,' ',Length(T.S),' ',Length(T.A[0]));
  TValue.Make(nil,TypeInfo(TPayload),A);
  PPayload(A.GetReferenceToRawData)^.S := 'abc'; A.ExtractRawData(@T);
  WriteLn(T.S,' ',Length(T.A));
  I:=TCounter.Create; TValue.Make(@I,TypeInfo(IInterface),V); I:=nil;
  A:=V; V:=TValue.Empty; A.ExtractRawData(@J); A:=TValue.Empty;
  WriteLn(J<>nil); J:=nil;
  TValue.Make(nil,TypeInfo(TCounter),V); WriteLn(V.DataSize)
end;
begin Work end.
""", "11 4\n42\n8 31 32\nabc 0\nTRUE\nreleased\n8\n", flags=flags)


def test_extended_members(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
uses TypInfo, Rtti, Classes;
type
  {$RTTI EXPLICIT PROPERTIES([vcPublic,vcPublished]) FIELDS([vcPrivate,vcPublic])}
  TPayload = record
    Text: string;
    A: array of Integer;
  end;
  TBase = class(TPersistent)
  strict private
    F: TPayload;
    FInt: Integer;
  protected
    function ReadPayload: TPayload; virtual;
    procedure WritePayload(const V: TPayload);
    function ReadVal(I: Integer): Integer;
    procedure WriteVal(I,V: Integer);
  public
    property Value: TPayload read ReadPayload write WritePayload;
    property Part: Integer index 2 read ReadVal write WriteVal;
  published
    property X: Integer read FInt write FInt;
  end;
  {$RTTI INHERIT}
  TSub = class(TBase)
  public
    Flag: Boolean;
    class function GetTitle: string;
    class property Title: string read GetTitle;
    function ReadPayload: TPayload; override;
  end;
function TBase.ReadPayload: TPayload; begin Result:=F end;
procedure TBase.WritePayload(const V: TPayload); begin F:=V end;
function TBase.ReadVal(I: Integer): Integer; begin Result:=FInt+I end;
procedure TBase.WriteVal(I,V: Integer); begin FInt:=V-I end;
class function TSub.GetTitle: string; begin Result:=ClassName end;
function TSub.ReadPayload: TPayload;
begin Result:=inherited; Result.Text:=Result.Text+'!' end;
var C,D: TRttiContext; T: TRttiType; B: TSub; V: TValue; N: Integer; P: TPayload; F: TRttiField;
begin
  C:=TRttiContext.Create;
  WriteLn(Length(C.GetType(TSub).GetProperties),' ', GetPropInfo(TSub,'Value')=nil);
  C.UsePublishedOnly:=False;
  D:=C; C.Free;
  T:=D.GetType(TypeInfo(TSub));
  B:=TSub.Create;
  F:=T.GetField('f');
  WriteLn(F.Name,' ',F.Visibility,' ',F.StrictVisibility,' ',F.Parent.Name);
  WriteLn(Length(T.GetFields),' ',Length(T.GetProperties),' ',T.GetField('Flag').Parent.Name);
  WriteLn(TSub.Title,' ',T.GetProperty('Title').GetValue(nil).AsString);
  N:=10;
  TValue.Make(@N,TypeInfo(Integer),V);
  T.GetProperty('Part').SetValue(B,V);
  WriteLn(B.X,' ',T.GetProperty('Part').GetValue(B).AsInteger);
  P.Text:='a'; P.A:=[1,2,3];
  TValue.Make(@P,TypeInfo(TPayload),V);
  T.GetProperty('Value').SetValue(B,V);
  P:=Default(TPayload);
  V:=T.GetProperty('Value').GetValue(B);
  B.Free;
  V.ExtractRawData(@P);
  WriteLn(P.Text,' ',P.A[1]);
  D.Free
end.
""", "1 TRUE\nF mvPrivate TRUE TBase\n3 4 TSub\nTSub TSub\n8 10\na! 2\n")


def test_file_rtti(compiler, work):
    check(compiler, work, """{$mode objfpc}
uses TypInfo, Rtti;
type
  TNumbers = file of Integer;
  {$RTTI EXPLICIT FIELDS([vcPublic])}
  TSource = class
    Data: File;
    Lines: Text;
    Values: TNumbers;
  end;
var C: TRttiContext; F: TRttiField;
begin
  WriteLn(GetTypeKind(Text),' ',PTypeInfo(TypeInfo(TNumbers))^.Kind);
  C:=TRttiContext.Create(False);
  for F in C.GetType(TSource).GetFields do WriteLn(F.Name,' ',F.DataType.TypeKind);
  C.Free
end.
""", "tkUnknown tkUnknown\nData tkUnknown\nLines tkUnknown\nValues tkUnknown\n")


def test_property_declaration_order(compiler, work):
    check(compiler, work, """{$mode objfpc}{$M+}
uses Rtti;
type
  TBase = class
  private
    F: Integer;
  published
    property A: Integer read F default 7;
    property B: Integer read F default 8;
  end;
  TChild = class(TBase)
  published
    property B default 9;
    property A default 10;
  end;
var C: TRttiContext; T: TRttiType; P: TRttiProperty;
begin
  C := TRttiContext.Create;
  T := C.GetType(TChild);
  for P in T.GetPropertiesInDeclOrder do
    if P.PropertyType.IsOrdinal then Write(P.Name,P.Default);
  WriteLn;
  for P in T.GetProperties do Write(P.Name,P.Default);
  WriteLn;
  C.Free
end.
""", "A7B8B9A10\nB9A10A7B8\n")


def test_rtti_context_pool(compiler, work):
    source = """{$mode objfpc}{$H+}{$modeswitch prefixedattributes}
uses SysUtils, Rtti;
var Live: Integer; Fail: Boolean;
type
  TMarkAttribute = class(TCustomAttribute)
    constructor Create(Last: Boolean);
    destructor Destroy; override;
  end;
  [TMark(False), TMark(True)]
  TItem = class(TObject);
constructor TMarkAttribute.Create(Last: Boolean);
begin
  Inc(Live);
  if Last and Fail then raise Exception.Create('retry')
end;
destructor TMarkAttribute.Destroy;
begin Dec(Live); inherited Destroy end;
function DefaultView: Boolean;
var C: TRttiContext;
begin Result:=C.UsePublishedOnly end;
var C: TRttiContext; T: TRttiType;
begin
  GlobalUsePublishedOnly:=False;
  WriteLn(DefaultView,' ',TRttiContext.Create.UsePublishedOnly);
  T:=TRttiContext.Create.GetType(TItem);
  C:=TRttiContext.Create(False);
  WriteLn(T=C.GetType(TItem),' ',T=TRttiContext.Create(True).GetType(TItem));
  C.Free;
  Fail:=True;
  try T.GetAttributes except on E:Exception do WriteLn(E.Message,' ',Live) end;
  Fail:=False;
  WriteLn(Length(T.GetAttributes));
  WriteLn(Length(TRttiContext.Create.GetType(TItem).GetAttributes),' ',Live)
end.
"""
    for flags in ((), ("--separate",)):
        check(compiler, work, source, "FALSE FALSE\nTRUE FALSE\nretry 0\n2\n2 2\n", flags=flags)
