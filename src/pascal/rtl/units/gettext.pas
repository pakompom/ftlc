unit GetText;
interface
uses SysUtils, Classes, Types;
const
  MOFileHeaderMagic = $950412DE;
type
  TMOFileHeader = packed record
    Magic, Revision, NStrings: LongWord;
    OrigTabOffset, TransTabOffset, HashTabSize, HashTabOffset: LongWord;
  end;
  TMOStringInfo = packed record
    Length, Offset: LongWord;
  end;
  EMOFileError = class(Exception);
  TMOFile = class
  private
    Data: TBytes;
    Swapped: Boolean;
    Count, Originals, Translations, HashSize, HashOffset: SizeInt;
    procedure Load(Stream: TStream);
    function Number(Offset: SizeInt): LongWord;
    function Entry(Table, Index: SizeInt): PAnsiChar;
  public
    constructor Create(const FileName: AnsiString); overload;
    constructor Create(Stream: TStream); overload;
    function Translate(const Text: AnsiString): AnsiString; overload;
    function Translate(const Text: AnsiString; AHash: LongWord): AnsiString; overload;
    function Translate(Text: PAnsiChar; Len: Integer; AHash: LongWord): AnsiString; overload;
  end;
  TTranslationErrorHandler = procedure(const FileName, UnitName: AnsiString;
                                       Error: Exception; out ReRaise: Boolean);
var
  OnTranslationError: TTranslationErrorHandler;
function NormalizeLanguageID(const Locale: AnsiString): AnsiString;
function LanguageIDLanguage(const ID: AnsiString): AnsiString;
function GetLanguageIDList(const Language, LCAll, LCMessages, Lang: AnsiString): TStringDynArray; overload;
function GetLanguageIDList: TStringDynArray; overload;
procedure GetLanguageIDs(var Lang, FallbackLang: AnsiString);
procedure TranslateResourceStrings(Catalog: TMOFile); overload;
procedure TranslateResourceStrings(const FileName: AnsiString); overload;
procedure TranslateResourceStrings(const FileName: AnsiString; const IDs: TStringDynArray); overload;
procedure TranslateUnitResourceStrings(const UnitName: AnsiString; Catalog: TMOFile); overload;
procedure TranslateUnitResourceStrings(const UnitName, FileName: AnsiString); overload;
procedure TranslateUnitResourceStrings(const UnitName, FileName: AnsiString; const IDs: TStringDynArray); overload;

implementation
constructor TMOFile.Create(Stream: TStream);
begin Load(Stream) end;
constructor TMOFile.Create(const FileName: AnsiString);
var Stream: TFileStream;
begin
  Stream := TFileStream.Create(FileName, fmOpenRead or fmShareDenyWrite);
  try
    Load(Stream)
  finally
    Stream.Free
  end
end;
function TMOFile.Number(Offset: SizeInt): LongWord;
begin
  Move(Data[Offset], Result, SizeOf(Result));
  if Swapped then Result := SwapEndian(Result)
end;
procedure TMOFile.Load(Stream: TStream);
var N: SizeInt;
begin
  N := Stream.Size - Stream.Position;
  if N < SizeOf(TMOFileHeader) then raise EMOFileError.Create('Incomplete message catalog header');
  SetLength(Data,N);
  Stream.ReadBuffer(Data[0],N);
  Swapped := Number(0) <> MOFileHeaderMagic;
  if Number(0) <> MOFileHeaderMagic then raise EMOFileError.Create('Invalid message catalog signature');
  Count := Number(8);
  Originals := Number(12);
  Translations := Number(16);
  HashSize := Number(20);
  HashOffset := Number(24);
  if (Originals + SizeOf(TMOStringInfo)*Count > N) or (Translations + SizeOf(TMOStringInfo)*Count > N) then
    raise EMOFileError.Create('Invalid message catalog string table');
  if (HashSize > 0) and (HashOffset + SizeOf(LongWord)*HashSize > N) then
    raise EMOFileError.Create('Invalid message catalog hash table')
end;
function TMOFile.Entry(Table, Index: SizeInt): PAnsiChar;
var Start, Stop: SizeInt;
begin
  Inc(Table, Index*SizeOf(TMOStringInfo));
  Start := Number(Table+4);
  Stop := Start + Number(Table);
  if (Stop >= Length(Data)) or (Data[Stop] <> 0) then
    raise EMOFileError.Create('Invalid message catalog string');
  Result := PAnsiChar(@Data[Start])
end;

function TMOFile.Translate(const Text: AnsiString): AnsiString;
begin Result := Translate(Text,Hash(Text)) end;
function TMOFile.Translate(const Text: AnsiString; AHash: LongWord): AnsiString;
var L, H, M, C, Slot, Step, I: SizeInt;
begin
  { The empty key holds the catalog header. }
  if Text = '' then Exit('');
  if HashSize > 2 then begin
    Slot := AHash mod HashSize;
    Step := 1 + AHash mod (HashSize-2);
    { GNU MO hash slots hold one-based string indices. Bound the probe
      count in case a malformed table has no empty slot. }
    for I := 1 to HashSize do begin
      M := Number(HashOffset + Slot*SizeOf(LongWord));
      if M = 0 then Exit('');
      if M > Count then raise EMOFileError.Create('Invalid message catalog hash entry');
      if StrComp(Entry(Originals,M-1),PAnsiChar(Text)) = 0 then
        Exit(AnsiString(Entry(Translations,M-1)));
      Inc(Slot,Step);
      if Slot >= HashSize then Dec(Slot,HashSize)
    end;
    Exit('')
  end;
  { Hashless catalogs require sorted keys. }
  L := 0;
  H := Count;
  while L < H do begin
    M := (L+H) div 2;
    C := StrComp(Entry(Originals,M),PAnsiChar(Text));
    if C = 0 then Exit(AnsiString(Entry(Translations,M)));
    if C < 0 then L := M+1 else H := M
  end;
  Result := ''
end;
function TMOFile.Translate(Text: PAnsiChar; Len: Integer; AHash: LongWord): AnsiString;
var S: AnsiString;
begin
  SetString(S,Text,Len);
  Result := Translate(S,AHash)
end;

function NormalizeLanguageID(const Locale: AnsiString): AnsiString;
var I: Integer;
begin
  Result := Trim(Locale);
  for I := 1 to Length(Result) do
    if Result[I] in ['.','@'] then begin SetLength(Result,I-1); Break end;
  if (Result = 'C') or (Result = 'POSIX') then Result := ''
end;
function LanguageIDLanguage(const ID: AnsiString): AnsiString;
var Sep: Integer;
begin
  Sep := Pos('_',ID);
  if Sep = 0 then Result := ID else Result := Copy(ID,1,Sep-1)
end;
procedure AddID(var IDs: TStringDynArray; const ID: AnsiString);
var I: Integer;
begin
  if ID = '' then Exit;
  for I := 0 to High(IDs) do if IDs[I] = ID then Exit;
  SetLength(IDs,Length(IDs)+1);
  IDs[High(IDs)] := ID
end;
function GetLanguageIDList(const Language, LCAll, LCMessages, Lang: AnsiString): TStringDynArray;
var List, ID: AnsiString; I, Start: Integer;
begin
  Result := nil;
  if LCAll <> '' then List := LCAll
  else if LCMessages <> '' then List := LCMessages
  else List := Lang;
  if NormalizeLanguageID(List) = '' then Exit;
  if Language <> '' then List := Language;
  Start := 1;
  for I := 1 to Length(List)+1 do
    if (I > Length(List)) or (List[I] = ':') then begin
      ID := NormalizeLanguageID(Copy(List,Start,I-Start));
      AddID(Result,ID);
      AddID(Result,LanguageIDLanguage(ID));
      Start := I+1
    end
end;
function GetLanguageIDList: TStringDynArray;
begin
  Result := GetLanguageIDList(GetEnvironmentVariable('LANGUAGE'), GetEnvironmentVariable('LC_ALL'),
                              GetEnvironmentVariable('LC_MESSAGES'), GetEnvironmentVariable('LANG'))
end;
procedure GetLanguageIDs(var Lang, FallbackLang: AnsiString);
var IDs: TStringDynArray;
begin
  IDs := GetLanguageIDList;
  if Length(IDs) > 0 then Lang := IDs[0] else Lang := '';
  FallbackLang := LanguageIDLanguage(Lang)
end;

function Lookup(Name, Value: AnsiString; ID: LongInt; Arg: Pointer): AnsiString;
begin Result := TMOFile(Arg).Translate(Value,LongWord(ID)) end;
procedure TranslateUnitResourceStrings(const UnitName: AnsiString; Catalog: TMOFile);
begin SetUnitResourceStrings(UnitName, @Lookup, Pointer(Catalog)) end;
procedure TranslateResourceStrings(Catalog: TMOFile);
begin TranslateUnitResourceStrings('',Catalog) end;
procedure TranslateUnitResourceStrings(const UnitName, FileName: AnsiString; const IDs: TStringDynArray);
var I: Integer; Path: AnsiString; Catalog: TMOFile; ReRaise: Boolean;
begin
  { Apply more specific translations over the fallback catalog. }
  for I := High(IDs) downto 0 do begin
    Path := Format(FileName,[IDs[I]]);
    if not FileExists(Path) then Continue;
    try
      Catalog := TMOFile.Create(Path);
      try
        TranslateUnitResourceStrings(UnitName,Catalog)
      finally
        Catalog.Free
      end
    except
      on E: Exception do begin
        ReRaise := False;
        if Assigned(OnTranslationError) then OnTranslationError(Path,UnitName,E,ReRaise);
        if ReRaise then raise
      end
    end
  end
end;
procedure TranslateResourceStrings(const FileName: AnsiString; const IDs: TStringDynArray);
begin TranslateUnitResourceStrings('',FileName,IDs) end;
procedure TranslateUnitResourceStrings(const UnitName, FileName: AnsiString);
begin TranslateUnitResourceStrings(UnitName,FileName,GetLanguageIDList) end;
procedure TranslateResourceStrings(const FileName: AnsiString);
begin TranslateResourceStrings(FileName,GetLanguageIDList) end;
end.
