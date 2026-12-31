unit Dos;
interface
uses SysUtils;
const
  FileNameLen = 255;
  ReadOnly = faReadOnly; Hidden = faHidden; SysFile = faSysFile;
  VolumeID = faVolumeID; Directory = faDirectory; Archive = faArchive;
  AnyFile = faAnyFile;
type
  PathStr = string[FileNameLen];
  DirStr = PathStr;
  NameStr = PathStr;
  ExtStr = PathStr;
  SearchRec = record
    DirPtr: Pointer;
    SearchAttr, Attr: Byte;
    Time, Size: LongInt;
    Name: NameStr;
  end;
  DateTime = packed record
    Year, Month, Day, Hour, Min, Sec: Word;
  end;
threadvar
  DosError: Integer;
procedure FindFirst(const Path: PathStr; Attr: Word; var F: SearchRec);
procedure FindNext(var F: SearchRec);
procedure FindClose(var F: SearchRec);
function FSearch(Path: PathStr; DirList: ShortString): PathStr;
function FExpand(const Path: PathStr): PathStr;
procedure FSplit(Path: PathStr; var Dir: DirStr; var Name: NameStr; var Ext: ExtStr);
function GetEnv(Name: ShortString): ShortString;
procedure GetDate(var Year, Month, Day, WeekDay: Word);
procedure GetTime(var Hour, Minute, Second, Hundredths: Word);
procedure PackTime(var T: DateTime; var PackedTime: LongInt);
procedure UnpackTime(PackedTime: LongInt; var T: DateTime);
function GetMsCount: Int64;
implementation

procedure PackTime(var T: DateTime; var PackedTime: LongInt);
begin
  PackedTime := ((T.Year - 1980) shl 25) or (T.Month shl 21) or (T.Day shl 16)
                or (T.Hour shl 11) or (T.Min shl 5) or (T.Sec shr 1)
end;
procedure UnpackTime(PackedTime: LongInt; var T: DateTime);
begin
  T.Year := 1980 + (LongWord(PackedTime) shr 25);
  T.Month := (PackedTime shr 21) and 15;
  T.Day := (PackedTime shr 16) and 31;
  T.Hour := (PackedTime shr 11) and 31;
  T.Min := (PackedTime shr 5) and 63;
  T.Sec := (PackedTime and 31) shl 1
end;
procedure GetDate(var Year, Month, Day, WeekDay: Word);
var D: TDateTime;
begin
  D := Date;
  DecodeDate(D, Year, Month, Day);
  WeekDay := DayOfWeek(D) - 1
end;
procedure GetTime(var Hour, Minute, Second, Hundredths: Word);
begin
  DecodeTime(Now, Hour, Minute, Second, Hundredths);
  Hundredths := Hundredths div 10
end;
function GetMsCount: Int64;
begin Result := GetTickCount64 end;

procedure RecordMatch(var F: SearchRec; var Match: TSearchRec; Status: Integer);
var T: DateTime; MS: Word;
begin
  { Dos considers "." and ".." hidden, whereas SysUtils lists both. }
  while (Status = 0) and ((Match.Name = '.') or (Match.Name = '..')) do begin
    if F.SearchAttr and Hidden <> 0 then begin
      Match.Attr := Match.Attr or Hidden;
      Break
    end;
    Status := SysUtils.FindNext(Match)
  end;
  F.DirPtr := Match.FindHandle;
  if Status <> 0 then begin DosError := 18; Exit end;
  DosError := 0;
  F.Name := Match.Name;
  F.Attr := Match.Attr;
  F.Size := Match.Size;
  DecodeDate(Match.TimeStamp, T.Year, T.Month, T.Day);
  DecodeTime(Match.TimeStamp, T.Hour, T.Min, T.Sec, MS);
  PackTime(T, F.Time)
end;
procedure FindFirst(const Path: PathStr; Attr: Word; var F: SearchRec);
var Match: TSearchRec; Status: Integer;
begin
  F.SearchAttr := Attr;
  F.Name := '';
  F.Size := 0;
  F.Time := 0;
  F.Attr := 0;
  if (Length(Path) > 0) and (Path[Length(Path)] = '/') then begin
    Status := SysUtils.FindFirst(Path + '.', Attr, Match);
    Match.Name := ''
  end else Status := SysUtils.FindFirst(Path, Attr, Match);
  { A literal name has no further matches. Release its directory immediately. }
  if (Pos('*', Path) = 0) and (Pos('?', Path) = 0) then SysUtils.FindClose(Match);
  RecordMatch(F, Match, Status)
end;
procedure FindNext(var F: SearchRec);
var Match: TSearchRec; Status: Integer;
begin
  Match.FindHandle := F.DirPtr;
  Status := SysUtils.FindNext(Match);
  RecordMatch(F, Match, Status)
end;
procedure FindClose(var F: SearchRec);
var Match: TSearchRec;
begin
  Match.FindHandle := F.DirPtr;
  SysUtils.FindClose(Match);
  F.DirPtr := nil
end;
function FSearch(Path: PathStr; DirList: ShortString): PathStr;
begin Result := FileSearch(Path, StringReplace(DirList, ';', PathSeparator, [rfReplaceAll])) end;
function FExpand(const Path: PathStr): PathStr;
begin Result := ExpandFileName(Path) end;
procedure FSplit(Path: PathStr; var Dir: DirStr; var Name: NameStr; var Ext: ExtStr);
var S: string;
begin
  S := SetDirSeparators(Path);
  Dir := ExtractFilePath(S);
  Name := ChangeFileExt(ExtractFileName(S), '');
  Ext := ExtractFileExt(S)
end;
function GetEnv(Name: ShortString): ShortString;
begin Result := GetEnvironmentVariable(Name) end;
end.
