from pascal.support import check, reject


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
200 1099511627776 2 3 7 1 200 400 2 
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
DoubleOf Money MoneyOf Part1 Part2 SingleOf Small Word 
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
  { Without $M+ a published section is enough. }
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
  { Inherits $M+, and changes two of the properties. }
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
