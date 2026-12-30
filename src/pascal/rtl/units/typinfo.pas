unit TypInfo;
interface
{$MINENUMSIZE 1}
type
  TTypeKind = System.TTypeKind;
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
