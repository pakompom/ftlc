unit SysUtils;
interface
type
  Exception = class(TObject)
    Message: string;
    constructor Create(const Msg: string);
    constructor CreateFmt(const Fmt: string; const Args: array of const);
  end;
  ExceptClass = class of Exception;
  EAbort = class(Exception) end;
  EConvertError = class(Exception) end;
  EInvalidCast = class(Exception) end;
  EAbstractError = class(Exception) end;
  ENotImplemented = class(Exception) end;
  EAssertionFailed = class(Exception) end;
  EExternal = class(Exception) end;
  EIntError = class(EExternal) end;
  EDivByZero = class(EIntError) end;
  EIntOverflow = class(EIntError) end;
  ERangeError = class(EIntError) end;
  EMathError = class(EExternal) end;
  EInvalidOp = class(EMathError) end;
  EZeroDivide = class(EMathError) end;
  EOverflow = class(EMathError) end;
  EUnderflow = class(EMathError) end;
  EExternalException = class(EExternal) end;
  EAccessViolation = class(EExternal) end;
  EBusError = class(EAccessViolation) end;
  EPrivilege = class(EExternal) end;
  EStackOverflow = class(EExternal) end;
  EControlC = class(EExternal) end;
  EOutOfMemory = class(Exception) end;
  EInOutError = class(Exception)
    ErrorCode: Integer;
  end;
  EOSError = class(Exception)
    ErrorCode: Integer;
  end;
  EArgumentException = class(Exception) end;
  EArgumentOutOfRangeException = class(EArgumentException) end;
  TBytes = array of Byte;
  EEncodingError = class(Exception) end;
  TEncoding = class
  private
    FCodePage: Integer;
    FStandard: Boolean;
    function Decode(const B: TBytes; Index, Count: Integer): AnsiString;
  public
    class function Default: TEncoding; static;
    class function UTF8: TEncoding; static;
    class function Unicode: TEncoding; static;
    class function BigEndianUnicode: TEncoding; static;
    class function GetEncoding(CodePage: Integer): TEncoding; static;
    class function IsStandardEncoding(E: TEncoding): Boolean; static;
    function GetBytes(const S: UnicodeString): TBytes;
    function GetAnsiBytes(const S: AnsiString): TBytes;
    function GetString(const B: TBytes): UnicodeString; overload;
    function GetString(const B: TBytes; Index, Count: Integer): UnicodeString; overload;
    function GetAnsiString(const B: TBytes): AnsiString; overload;
    function GetAnsiString(const B: TBytes; Index, Count: Integer): AnsiString; overload;
    function GetPreamble: TBytes;
    property CodePage: Integer read FCodePage;
  end;

  TByteArray = array[0..32767] of Byte;
  PByteArray = ^TByteArray;
  TStringArray = array of string;
  TSysCharSet = set of AnsiChar;
  TStringHelper = record helper for string
    class function Join(const Separator: string; const Values: array of string): string; static; overload;
    class function Join(const Separator: string; const Values: array of string; StartIndex, Count: SizeInt): string; static; overload;
  end;
  TEventType = (etCustom,etInfo,etWarning,etError,etDebug);
  TEventTypes = set of TEventType;
  TReplaceFlag = (rfReplaceAll, rfIgnoreCase);
  TReplaceFlags = set of TReplaceFlag;
  THandle = Integer;
  TBackTraceStrFunc = function(Address: Pointer): ShortString;
  TSystemTime = record
    Year,Month,DayOfWeek,Day,Hour,Minute,Second,MilliSecond: Word;
  end;
  TDayTable = array[1..12] of Word;
  TFloatFormat = (ffGeneral,ffExponent,ffFixed,ffNumber,ffCurrency);
  TFormatSettings = record
    DecimalSeparator, ThousandSeparator: Char;
  end;
  TSearchRec = record
    Name: string;
    Time, Size: Int64;
    TimeStamp: TDateTime;
    Attr: Integer;
    FindHandle: Pointer;
  end;
  TUnicodeSearchRec = record
    Name: UnicodeString;
    Time, Size: Int64;
    TimeStamp: TDateTime;
    Attr: Integer;
    FindHandle: Pointer;
  end;
const
  fmOpenRead = 0;
  fmOpenWrite = 1;
  fmOpenReadWrite = 2;
  fmShareExclusive = $10;
  fmShareDenyWrite = $20;
  fmShareDenyNone = $40;
  fsFromBeginning = 0;
  fsFromCurrent = 1;
  fsFromEnd = 2;
  faReadOnly = $01;
  faHidden = $02;
  faSysFile = $04;
  faVolumeID = $08;
  faDirectory = $10;
  faArchive = $20;
  faAnyFile = $3F;
  HoursPerDay = 24;
  MinsPerHour = 60;
  SecsPerMin = 60;
  MSecsPerSec = 1000;
  MinsPerDay = MinsPerHour * HoursPerDay;
  SecsPerHour = SecsPerMin * MinsPerHour;
  SecsPerDay = SecsPerHour * HoursPerDay;
  MSecsPerDay = MSecsPerSec * SecsPerDay;
  DateDelta = 693594;
  UnixDateDelta = 25569;
  UnixEpoch = 25569.0;
  JulianEpoch = -2415018.5;
  MonthDays: array[Boolean] of TDayTable =
    ((31,28,31,30,31,30,31,31,30,31,30,31),
     (31,29,31,30,31,30,31,31,30,31,30,31));
var
  DefaultFormatSettings: TFormatSettings;
  DecimalSeparator: Char absolute DefaultFormatSettings.DecimalSeparator;
  BackTraceStrFunc: TBackTraceStrFunc;
procedure Abort;
procedure OutOfMemoryError;
procedure FreeAndNil(var Obj);
function IntToStr(Value: Int64): string; external name 'ps_int_to_str';
function UIntToStr(Value: QWord): string; external name 'ps_uint_to_str';
function IntToHex(Value: Int64; Digits: Integer): string; external name 'ps_int_to_hex';
function BoolToStr(Value: Boolean; UseBoolStrs: Boolean = False): string;
function FloatToStr(Value: Double): string;
function FloatToStrF(Value: Double; Style: TFloatFormat; Precision,Digits: Integer): string;
function TryStrToInt(const S: string; out Value: Integer): Boolean; external name 'ps_try_int';
function TryStrToInt64(const S: string; out Value: Int64): Boolean; external name 'ps_try_int';
function TryStrToQWord(const S: string; out Value: QWord): Boolean; external name 'ps_try_int';
function TryStrToFloat(const S: string; out Value: Double): Boolean;
function StrToInt(const S: string): Integer;
function StrToInt64(const S: string): Int64;
function StrToIntDef(const S: string; Default: Integer): Integer;
function StrToInt64Def(const S: string; Default: Int64): Int64;
function StrToQWordDef(const S: string; Default: QWord): QWord;
function StrToFloat(const S: string): Double;
function StrToFloatDef(const S: string; Default: Double): Double; overload;
function StrToFloatDef(const S: string; Default: Double; const Settings: TFormatSettings): Double; overload;
function Format(const Fmt: string; const Args: array of const): string;
function UnicodeFormat(const Fmt: UnicodeString; const Args: array of const): UnicodeString;
function Trim(const S: string): string; external name 'ps_trim';
function TrimLeft(const S: string): string; external name 'ps_trim_left';
function TrimRight(const S: string): string; external name 'ps_trim_right';
function UpperCase(const S: string): string; external name 'ps_upper_case';
function LowerCase(const S: string): string; external name 'ps_lower_case';
function WideLowerCase(const S: WideString): WideString; external name 'ps_wide_lower';
function WideUpperCase(const S: WideString): WideString; external name 'ps_wide_upper';
function UnicodeUpperCase(const S: UnicodeString): UnicodeString; external name 'ps_wide_upper';
function UnicodeLowerCase(const S: UnicodeString): UnicodeString; external name 'ps_wide_lower';
function WideCompareStr(const A,B: WideString): Integer; external name 'ps_wide_compare';
function AnsiLowerCase(const S: string): string;
function AnsiUpperCase(const S: string): string;
function CompareText(const A,B: string): Integer; external name 'ps_compare_text';
function CompareStr(const A,B: string): Integer; external name 'ps_compare_str';
function StrPLCopy(Dest: PAnsiChar; const S: string; MaxLen: SizeInt): PAnsiChar; external name 'ps_strplcopy';
function StrPas(P: PAnsiChar): AnsiString; overload;
function StrPas(P: PWideChar): UnicodeString; overload;
function SameText(const A,B: string): Boolean;
function SameStr(const A,B: string): Boolean;
function StringReplace(const S,OldPattern,NewPattern: string; Flags: TReplaceFlags): string;
function UnicodeStringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags): UnicodeString;
function WideStringReplace(const S,OldPattern,NewPattern: WideString; Flags: TReplaceFlags): WideString;
function LastDelimiter(const Delimiters,S: string): Integer;
function GetEnvironmentVariable(const Name: string): string; external name 'ps_getenv';
function GetTickCount64: QWord; external name 'ps_ticks';
procedure Sleep(Milliseconds: Cardinal); external name 'ps_sleep';
function GetLastOSError: Integer; external name 'ps_os_error';
function SysErrorMessage(Code: Integer): string; external name 'ps_os_message';
procedure RaiseLastOSError;
function FileCreate(const Name: string; Rights: Integer = &666): THandle; overload;
function FileCreate(const Name: string; Share, Rights: Integer): THandle; overload; external name 'ps_file_create';
function FileOpen(const Name: string; Mode: Integer): THandle; external name 'ps_file_open';
function FileTruncate(Handle: THandle; Size: Int64): Boolean; external name 'ps_file_truncate';
function FileFlush(Handle: THandle): Boolean; external name 'ps_file_flush';
function FileGetAttr(const Name: string): Integer; external name 'ps_file_attributes';
procedure FileClose(Handle: THandle); external name 'ps_file_close';
function FileRead(Handle: THandle; var Buffer; Count: Integer): Integer; external name 'ps_file_read';
function FileWrite(Handle: THandle; const Buffer; Count: Integer): Integer; external name 'ps_file_write';
function FileSeek(Handle: THandle; Offset: Int64; Origin: Integer): Int64; external name 'ps_file_seek';
function FileAge(const Name: string): Int64; external name 'ps_file_age';
function FileExists(const Name: string): Boolean; external name 'ps_file_exists';
function RenameFile(const OldName,NewName: string): Boolean; external name 'ps_rename_file';
function DeleteFile(const Name: string): Boolean; external name 'ps_delete_file';
function GetCurrentDir: string; external name 'ps_current_dir';
function SetCurrentDir(const Path: string): Boolean; external name 'ps_set_current_dir';
function CreateDir(const Path: string): Boolean; external name 'ps_create_dir';
function RemoveDir(const Path: string): Boolean; external name 'ps_remove_dir';
function DirectoryExists(const Path: string): Boolean; external name 'ps_directory_exists';
function ExpandFileName(const Path: string): string; external name 'ps_expand_file_name';
function IncludeTrailingPathDelimiter(const Path: string): string;
function ExcludeTrailingPathDelimiter(const Path: string): string;
function ExtractFilePath(const Path: string): string;
function ExtractFileDir(const Path: string): string;
function ExtractFileDrive(const Path: string): string;
function ExtractFileName(const Path: string): string;
function ExtractFileExt(const Path: string): string;
function ChangeFileExt(const Path,Extension: string): string;
function ForceDirectories(const Path: string): Boolean;
function GetTempDir(Global: Boolean = False): string;
function GetUserDir: string;
function FindFirst(const Pattern: string; Attr: Integer; out Entry: TSearchRec): Integer; overload;
function FindNext(var Entry: TSearchRec): Integer; overload;
procedure FindClose(var Entry: TSearchRec); overload;
function FindFirst(const Pattern: UnicodeString; Attr: Integer; out Entry: TUnicodeSearchRec): Integer; overload;
function FindNext(var Entry: TUnicodeSearchRec): Integer; overload;
procedure FindClose(var Entry: TUnicodeSearchRec); overload;
function Now: TDateTime; external name 'ps_now';
function Date: TDateTime;
function Time: TDateTime;
function IsLeapYear(Year: Word): Boolean;
function TryEncodeDate(Year,Month,Day: Word; out Value: TDateTime): Boolean; external name 'ps_try_date';
function EncodeDate(Year,Month,Day: Word): TDateTime;
function TryEncodeTime(Hour,Minute,Second,MS: Word; out Value: TDateTime): Boolean;
function EncodeTime(Hour,Minute,Second,MS: Word): TDateTime;
function ComposeDateTime(DatePart,TimePart: TDateTime): TDateTime;
procedure ReplaceDate(var Value: TDateTime; const NewDate: TDateTime);
procedure ReplaceTime(var Value: TDateTime; NewTime: TDateTime);
procedure IncAMonth(var Year,Month,Day: Word; Count: Integer = 1);
function IncMonth(const Value: TDateTime; Count: Integer = 1): TDateTime;
procedure DecodeDate(Value: TDateTime; out Year,Month,Day: Word); external name 'ps_decode_date';
procedure DecodeTime(Value: TDateTime; out Hour,Minute,Second,MS: Word); external name 'ps_decode_time';
function DayOfWeek(Value: TDateTime): Word; external name 'ps_day_of_week';
function FormatDateTime(const Fmt: string; Value: TDateTime): string; external name 'ps_date_format';
procedure DateTimeToString(out S: string; const Fmt: string; Value: TDateTime);
function DateTimeToStr(Value: TDateTime): string;
function DateToStr(Value: TDateTime): string;
function TimeToStr(Value: TDateTime): string;
procedure GetLocalTime(out T: TSystemTime);
implementation
function FormatFloatValue(Value: Double; Style,Precision,Digits: Integer; Sep: Char): string;
  external name 'ps_format_float';
function TryFloat(const S: string; out Value: Double; Sep: Char): Boolean; external name 'ps_try_float';
function LocalTimestamp(Seconds: Int64; UTC: Boolean): TDateTime; external name 'ps_unix_to_date';
function OpenSearch(const Pattern: string; Attr: Integer): Pointer; external name 'ps_find_open';
function NextSearch(Handle: Pointer; out Name: string; out Attr: Integer;
                    out Size,Modified: Int64): Integer; external name 'ps_find_next';
procedure CloseSearch(Handle: Pointer); external name 'ps_find_close';
function TryFormat(const Fmt: string; const Args: array of const; out S: string): Boolean;
  external name 'ps_try_format';
var
  StandardDefault, StandardUTF8, StandardUnicode, StandardBE, Standard1251, Standard1252: Pointer;
class function TEncoding.GetEncoding(CodePage: Integer): TEncoding;
begin
  if CodePage = 0 then CodePage := DefaultSystemCodePage;
  case CodePage of
    65001, 1200, 1201, 1251, 1252: ;
    else raise EEncodingError.Create('Unsupported code page')
  end;
  Result := TEncoding.Create;
  Result.FCodePage := CodePage
end;
class function TEncoding.IsStandardEncoding(E: TEncoding): Boolean;
begin Result := (E <> nil) and E.FStandard end;

{ Publish immutable shared encodings only when requested. }
function StandardEncoding(var Slot: Pointer; Code: Integer): TEncoding;
var Existing: Pointer;
begin
  Result := TEncoding(InterlockedCompareExchange(Slot,nil,nil));
  if Result <> nil then Exit;
  Result := TEncoding.GetEncoding(Code);
  Result.FStandard := True;
  Existing := InterlockedCompareExchange(Slot,Pointer(Result),nil);
  if Existing <> nil then begin
    Result.Free;
    Result := TEncoding(Existing)
  end
end;
class function TEncoding.Default: TEncoding;
begin
  case DefaultSystemCodePage of
    1251: Result := StandardEncoding(Standard1251,1251);
    1252: Result := StandardEncoding(Standard1252,1252);
    0, 65001: Result := StandardEncoding(StandardDefault,65001);
    else raise EEncodingError.Create('Unsupported default code page')
  end
end;
class function TEncoding.UTF8: TEncoding;
begin Result := StandardEncoding(StandardUTF8,65001) end;
class function TEncoding.Unicode: TEncoding;
begin Result := StandardEncoding(StandardUnicode,1200) end;
class function TEncoding.BigEndianUnicode: TEncoding;
begin Result := StandardEncoding(StandardBE,1201) end;

function TEncoding.GetPreamble: TBytes;
begin
  case FCodePage of
    65001: begin SetLength(Result,3); Result[0] := $EF; Result[1] := $BB; Result[2] := $BF end;
    1200: begin SetLength(Result,2); Result[0] := $FF; Result[1] := $FE end;
    1201: begin SetLength(Result,2); Result[0] := $FE; Result[1] := $FF end
  end
end;
function TEncoding.GetBytes(const S: UnicodeString): TBytes;
var I: Integer;
begin
  if (FCodePage <> 1200) and (FCodePage <> 1201) then Exit(GetAnsiBytes(UTF8Encode(S)));
  SetLength(Result,2*Length(S));
  if FCodePage = 1200 then begin
    if Length(S) > 0 then Move(S[1],Result[0],Length(Result))
  end else
    for I := 1 to Length(S) do begin
      Result[2*I-2] := Ord(S[I]) shr 8;
      Result[2*I-1] := Byte(Ord(S[I]))
    end
end;
function TEncoding.GetAnsiBytes(const S: AnsiString): TBytes;
var A: AnsiString;
begin
  if (FCodePage = 1200) or (FCodePage = 1201) then Exit(GetBytes(UnicodeString(S)));
  A := S;
  SetCodePage(A,FCodePage,True);
  SetLength(Result,Length(A));
  if Length(A) > 0 then Move(A[1],Result[0],Length(A))
end;

procedure CheckByteRange(const B: TBytes; Index, Count: Integer);
begin
  if (Index < 0) or (Count < 0) or (Index > Length(B)) or (Count > Length(B)-Index) then
    raise EEncodingError.Create('Byte range outside array')
end;
function TEncoding.Decode(const B: TBytes; Index, Count: Integer): AnsiString;
begin
  CheckByteRange(B,Index,Count);
  if Count = 0 then Exit('');
  SetString(Result,PAnsiChar(@B[Index]),Count);
  SetCodePage(Result,FCodePage,False)
end;
function TEncoding.GetString(const B: TBytes): UnicodeString;
begin Result := GetString(B,0,Length(B)) end;
function TEncoding.GetString(const B: TBytes; Index, Count: Integer): UnicodeString;
var I: Integer;
begin
  if (FCodePage <> 1200) and (FCodePage <> 1201) then Exit(UnicodeString(Decode(B,Index,Count)));
  CheckByteRange(B,Index,Count);
  SetLength(Result,Count div 2);
  if FCodePage = 1200 then begin
    if Count >= 2 then Move(B[Index],Result[1],2*Length(Result))
  end else
    for I := 1 to Length(Result) do
      Result[I] := WideChar(Word(B[Index+2*I-2]) shl 8 or B[Index+2*I-1])
end;
function TEncoding.GetAnsiString(const B: TBytes): AnsiString;
begin Result := GetAnsiString(B,0,Length(B)) end;
function TEncoding.GetAnsiString(const B: TBytes; Index, Count: Integer): AnsiString;
begin
  if (FCodePage = 1200) or (FCodePage = 1201) then Result := UTF8Encode(GetString(B,Index,Count))
  else Result := Decode(B,Index,Count);
  SetCodePage(Result,DefaultSystemCodePage,True)
end;

constructor Exception.Create(const Msg: string);
begin
  inherited Create;
  Message := Msg
end;
constructor Exception.CreateFmt(const Fmt: string; const Args: array of const);
begin
  inherited Create;
  Message := Format(Fmt,Args)
end;
procedure Abort;
begin raise EAbort.Create('Operation aborted') end;
procedure OutOfMemoryError;
begin raise EOutOfMemory.Create('Out of memory') end;
procedure FreeAndNil(var Obj);
var Old: TObject;
begin
  Old := TObject(Obj);
  Pointer(Obj) := nil;
  Old.Free
end;
function Format(const Fmt: string; const Args: array of const): string;
begin
  if not TryFormat(Fmt,Args,Result) then
    raise EConvertError.Create('Invalid format string or argument')
end;
function UnicodeFormat(const Fmt: UnicodeString; const Args: array of const): UnicodeString;
begin Result := UnicodeString(Format(string(Fmt),Args)) end;
function FloatToStr(Value: Double): string;
begin Result := FormatFloatValue(Value,0,15,0,DecimalSeparator) end;
function FloatToStrF(Value: Double; Style: TFloatFormat; Precision,Digits: Integer): string;
begin Result := FormatFloatValue(Value,Ord(Style),Precision,Digits,DecimalSeparator) end;
function TryStrToFloat(const S: string; out Value: Double): Boolean;
begin Result := TryFloat(S,Value,DecimalSeparator) end;
function BoolToStr(Value: Boolean; UseBoolStrs: Boolean): string;
begin
  if UseBoolStrs then begin
    if Value then Result := 'True' else Result := 'False'
  end else if Value then Result := '-1' else Result := '0'
end;
function StrToInt(const S: string): Integer;
begin
  if not TryStrToInt(S,Result) then raise EConvertError.Create('Invalid integer: ' + S)
end;
function StrToInt64(const S: string): Int64;
begin
  if not TryStrToInt64(S,Result) then raise EConvertError.Create('Invalid integer: ' + S)
end;
function StrToFloat(const S: string): Double;
begin
  if not TryStrToFloat(S,Result) then raise EConvertError.Create('Invalid float: ' + S)
end;
function StrToIntDef(const S: string; Default: Integer): Integer;
begin if not TryStrToInt(S,Result) then Result := Default end;
function StrToInt64Def(const S: string; Default: Int64): Int64;
begin if not TryStrToInt64(S,Result) then Result := Default end;
function StrToQWordDef(const S: string; Default: QWord): QWord;
begin if not TryStrToQWord(S,Result) then Result := Default end;
function StrToFloatDef(const S: string; Default: Double): Double;
begin if not TryStrToFloat(S,Result) then Result := Default end;
function StrToFloatDef(const S: string; Default: Double; const Settings: TFormatSettings): Double;
begin if not TryFloat(S,Result,Settings.DecimalSeparator) then Result := Default end;
class function TStringHelper.Join(const Separator: string; const Values: array of string): string;
begin Result := Join(Separator,Values,0,Length(Values)) end;
class function TStringHelper.Join(const Separator: string; const Values: array of string; StartIndex, Count: SizeInt): string;
var I, N, P, SepLen: SizeInt;
begin
  if Count = 0 then Exit('');
  if (StartIndex < 0) or (StartIndex > Length(Values)) or (Count < 0) then
    raise ERangeError.Create('Range check error');
  if Count > Length(Values)-StartIndex then Count := Length(Values)-StartIndex;
  if Count = 0 then Exit('');
  if Count = 1 then Exit(Values[StartIndex]);
  SepLen := Length(Separator);
  if SepLen > High(SizeInt) div (Count-1) then raise EOutOfMemory.Create('String too long');
  N := (Count-1)*SepLen;
  for I := StartIndex to StartIndex+Count-1 do begin
    if Length(Values[I]) > High(SizeInt)-N then raise EOutOfMemory.Create('String too long');
    Inc(N,Length(Values[I]))
  end;
  SetLength(Result,N);
  P := 1;
  for I := StartIndex to StartIndex+Count-1 do begin
    if (I > StartIndex) and (SepLen > 0) then begin
      Move(Separator[1],Result[P],SepLen);
      Inc(P,SepLen)
    end;
    N := Length(Values[I]);
    if N > 0 then begin
      Move(Values[I][1],Result[P],N);
      Inc(P,N)
    end
  end
end;
function StrPas(P: PAnsiChar): AnsiString;
begin Result := P end;
function StrPas(P: PWideChar): UnicodeString;
begin Result := P end;
function SameText(const A,B: string): Boolean;
begin Result := CompareText(A,B) = 0 end;
function AnsiLowerCase(const S: string): string;
begin Result := UTF8Encode(WideLowerCase(UTF8Decode(S))) end;
function AnsiUpperCase(const S: string): string;
begin Result := UTF8Encode(WideUpperCase(UTF8Decode(S))) end;
function SameStr(const A,B: string): Boolean;
begin Result := A = B end;
function StringReplace(const S,OldPattern,NewPattern: string; Flags: TReplaceFlags): string;
var Haystack, Needle: string; I,Start: Integer;
begin
  if Length(OldPattern) = 0 then Exit(S);
  Haystack := S;
  Needle := OldPattern;
  if rfIgnoreCase in Flags then begin
    Haystack := UpperCase(S);
    Needle := UpperCase(OldPattern)
  end;
  Result := '';
  Start := 1;
  repeat
    I := Pos(Needle,Haystack,Start);
    if I = 0 then Break;
    Result := Result + Copy(S,Start,I-Start) + NewPattern;
    Start := I + Length(OldPattern)
  until not (rfReplaceAll in Flags);
  Result := Result + Copy(S,Start,Length(S))
end;
function UnicodeStringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags): UnicodeString;
var Haystack, Needle: UnicodeString; I,Start: SizeInt;
begin
  if Length(OldPattern) = 0 then Exit(S);
  Haystack := S;
  Needle := OldPattern;
  if rfIgnoreCase in Flags then begin
    Haystack := UnicodeUpperCase(S);
    Needle := UnicodeUpperCase(OldPattern)
  end;
  Result := '';
  Start := 1;
  repeat
    I := Pos(Needle,Haystack,Start);
    if I = 0 then Break;
    Result := Result + Copy(S,Start,I-Start) + NewPattern;
    Start := I + Length(OldPattern)
  until not (rfReplaceAll in Flags);
  Result := Result + Copy(S,Start,Length(S))
end;
function WideStringReplace(const S,OldPattern,NewPattern: WideString; Flags: TReplaceFlags): WideString;
begin Result := UnicodeStringReplace(S,OldPattern,NewPattern,Flags) end;
function LastDelimiter(const Delimiters,S: string): Integer;
var I,J: Integer;
begin
  for I := Length(S) downto 1 do
    for J := 1 to Length(Delimiters) do
      if S[I] = Delimiters[J] then Exit(I);
  Result := 0
end;
procedure RaiseLastOSError;
begin raise EOSError.Create(SysErrorMessage(GetLastOSError)) end;
function FileCreate(const Name: string; Rights: Integer): THandle;
begin Result := FileCreate(Name,fmShareDenyNone,Rights) end;
function IncludeTrailingPathDelimiter(const Path: string): string;
begin
  Result := Path;
  if (Length(Path) > 0) and (Path[Length(Path)] <> '/') then Result := Path + '/'
end;
function ExcludeTrailingPathDelimiter(const Path: string): string;
begin
  Result := Path;
  if (Length(Path) > 0) and (Path[Length(Path)] = '/') then Result := Copy(Path,1,Length(Path)-1)
end;
function ExtractFilePath(const Path: string): string;
begin Result := Copy(Path,1,LastDelimiter('/',Path)) end;
function ExtractFileDir(const Path: string): string;
begin
  Result := ExtractFilePath(Path);
  if Length(Result) > 1 then Result := ExcludeTrailingPathDelimiter(Result)
end;
function ExtractFileDrive(const Path: string): string;
var I: Integer;
begin
  Result := '';
  if Length(Path)<2 then Exit;
  if Path[2]=':' then Exit(Copy(Path,1,2));
  if (Path[1]<>'/') or (Path[2]<>'/') then Exit;
  I := 3;
  while (I<=Length(Path)) and (Path[I]<>'/') do Inc(I);
  Inc(I);
  while (I<=Length(Path)) and (Path[I]<>'/') do Inc(I);
  Result := Copy(Path,1,I-1)
end;
function ExtractFileName(const Path: string): string;
begin Result := Copy(Path,LastDelimiter('/',Path)+1,Length(Path)) end;
function ExtractFileExt(const Path: string): string;
var I: Integer;
begin
  I := LastDelimiter('./',Path);
  if (I > 0) and (Path[I] = '.') then Result := Copy(Path,I,Length(Path))
  else Result := ''
end;
function ChangeFileExt(const Path,Extension: string): string;
begin Result := Copy(Path,1,Length(Path)-Length(ExtractFileExt(Path))) + Extension end;
function ForceDirectories(const Path: string): Boolean;
var Parent: string;
begin
  if DirectoryExists(Path) then Exit(True);
  if Path = '' then Exit(False);
  Parent := ExtractFileDir(ExcludeTrailingPathDelimiter(Path));
  if (Parent <> '') and (Parent <> Path) and not ForceDirectories(Parent) then Exit(False);
  Result := CreateDir(Path) or DirectoryExists(Path)
end;
function GetTempDir(Global: Boolean): string;
begin
  Result := '';
  if not Global then Result := GetEnvironmentVariable('TMPDIR');
  if Result = '' then Result := '/tmp';
  Result := IncludeTrailingPathDelimiter(Result)
end;
function GetUserDir: string;
begin Result := IncludeTrailingPathDelimiter(GetEnvironmentVariable('HOME')) end;
function FindFirst(const Pattern: string; Attr: Integer; out Entry: TSearchRec): Integer;
begin
  Entry.FindHandle := OpenSearch(Pattern,Attr);
  Result := FindNext(Entry);
  if Result <> 0 then FindClose(Entry)
end;
function FindNext(var Entry: TSearchRec): Integer;
begin
  Result := NextSearch(Entry.FindHandle,Entry.Name,Entry.Attr,Entry.Size,Entry.Time);
  if Result=0 then Entry.TimeStamp := LocalTimestamp(Entry.Time,False)
end;
procedure FindClose(var Entry: TSearchRec);
begin CloseSearch(Entry.FindHandle); Entry.FindHandle := nil end;
function FindFirst(const Pattern: UnicodeString; Attr: Integer; out Entry: TUnicodeSearchRec): Integer;
begin
  Entry.FindHandle := OpenSearch(UTF8Encode(Pattern),Attr);
  Result := FindNext(Entry);
  if Result <> 0 then FindClose(Entry)
end;
function FindNext(var Entry: TUnicodeSearchRec): Integer;
var Name: UTF8String;
begin
  Result := NextSearch(Entry.FindHandle,Name,Entry.Attr,Entry.Size,Entry.Time);
  if Result=0 then begin
    Entry.Name := UTF8Decode(Name);
    Entry.TimeStamp := LocalTimestamp(Entry.Time,False)
  end
end;
procedure FindClose(var Entry: TUnicodeSearchRec);
begin CloseSearch(Entry.FindHandle); Entry.FindHandle := nil end;
function Date: TDateTime;
begin Result := Trunc(Now) end;
function Time: TDateTime;
begin Result := Frac(Now) end;
function IsLeapYear(Year: Word): Boolean;
begin Result := (Year mod 4=0) and ((Year mod 100<>0) or (Year mod 400=0)) end;
function EncodeDate(Year,Month,Day: Word): TDateTime;
begin
  if not TryEncodeDate(Year,Month,Day,Result) then raise EConvertError.Create('Invalid date')
end;
function TryEncodeTime(Hour,Minute,Second,MS: Word; out Value: TDateTime): Boolean;
begin
  Result := (Hour<24) and (Minute<60) and (MS<1000) and
    ((Second<60) or ((Hour=23) and (Minute=59) and (Second=60)));
  if Result then Value := (((Hour*60+Minute)*60+Second)*1000+MS)/MSecsPerDay
end;
function EncodeTime(Hour,Minute,Second,MS: Word): TDateTime;
begin
  if not TryEncodeTime(Hour,Minute,Second,MS,Result) then raise EConvertError.Create('Invalid time')
end;
function ComposeDateTime(DatePart,TimePart: TDateTime): TDateTime;
begin
  Result := Trunc(DatePart);
  if DatePart<0 then Result := Result-Abs(Frac(TimePart))
  else Result := Result+Abs(Frac(TimePart))
end;
procedure ReplaceDate(var Value: TDateTime; const NewDate: TDateTime);
begin Value := ComposeDateTime(NewDate,Value) end;
procedure ReplaceTime(var Value: TDateTime; NewTime: TDateTime);
begin Value := ComposeDateTime(Value,NewTime) end;
procedure IncAMonth(var Year,Month,Day: Word; Count: Integer);
var Index: Int64; Last: Word;
begin
  Index := (Int64(Year)-1)*12+Month-1+Count;
  if (Index<0) or (Index>=9999*12) then raise EConvertError.Create('Invalid date');
  Year := Index div 12+1;
  Month := Index mod 12+1;
  Last := MonthDays[IsLeapYear(Year)][Month];
  if Day>Last then Day := Last
end;
function IncMonth(const Value: TDateTime; Count: Integer): TDateTime;
var Y,M,D: Word;
begin
  DecodeDate(Value,Y,M,D);
  IncAMonth(Y,M,D,Count);
  Result := ComposeDateTime(EncodeDate(Y,M,D),Value)
end;
function DateTimeToStr(Value: TDateTime): string;
begin Result := FormatDateTime('yyyy-mm-dd hh:nn:ss',Value) end;
procedure DateTimeToString(out S: string; const Fmt: string; Value: TDateTime);
begin S := FormatDateTime(Fmt,Value) end;
function DateToStr(Value: TDateTime): string;
begin Result := FormatDateTime('yyyy-mm-dd',Value) end;
function TimeToStr(Value: TDateTime): string;
begin Result := FormatDateTime('hh:nn:ss',Value) end;
procedure GetLocalTime(out T: TSystemTime);
var Value: TDateTime;
begin
  Value := Now;
  DecodeDate(Value,T.Year,T.Month,T.Day);
  DecodeTime(Value,T.Hour,T.Minute,T.Second,T.MilliSecond);
  T.DayOfWeek := DayOfWeek(Value)-1
end;
function SysBackTraceStr(Address: Pointer): ShortString;
begin Result := '$'+IntToHex(PtrUInt(Address),2*SizeOf(Pointer)) end;
initialization
  BackTraceStrFunc := @SysBackTraceStr;
  DefaultFormatSettings.DecimalSeparator := '.';
  DefaultFormatSettings.ThousandSeparator := ',';
finalization
  TEncoding(StandardDefault).Free;
  TEncoding(StandardUTF8).Free;
  TEncoding(StandardUnicode).Free;
  TEncoding(StandardBE).Free;
  TEncoding(Standard1251).Free;
  TEncoding(Standard1252).Free;
end.
