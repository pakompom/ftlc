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
