unit StrUtils;
interface
uses SysUtils, Types;

type
  TRawByteStringArray = array of RawByteString;
  TUnicodeStringArray = array of UnicodeString;

const
  DigitChars = ['0'..'9'];
  Brackets = ['(',')','[',']','{','}'];
  StdWordDelims = [#0..' ',',','.',';','/',#92,':',#39,#34,#96] + Brackets;
  StdSwitchChars = ['-','/'];

function HexToBin(Text: PAnsiChar; Dest: Pointer; Count: Integer): Integer; overload;
function HexToBin(Text: PWideChar; Dest: Pointer; Count: Integer): Integer; overload;
function HexToBin(Text: PAnsiChar; var Dest; Count: Integer): Integer; overload;
function HexToBin(Text: PWideChar; var Dest; Count: Integer): Integer; overload;
function HexToBin(const Text: PWideChar; Offset: Integer; var Dest: TBytes; Start, Count: Integer): Integer; overload;
function HexToBin(const Text: TBytes; Offset: Integer; var Dest: TBytes; Start, Count: Integer): Integer; overload;
function SplitCommandLine(S: RawByteString): TRawByteStringArray; overload;
function SplitCommandLine(S: UnicodeString): TUnicodeStringArray; overload;
function PosEx(const SubStr, S: AnsiString; Offset: SizeInt = 1): SizeInt; overload;
function PosEx(const SubStr, S: UnicodeString; Offset: SizeInt = 1): SizeInt; overload;
function PosEx(C: AnsiChar; const S: AnsiString; Offset: SizeInt): SizeInt; overload;
function PosEx(C: WideChar; const S: UnicodeString; Offset: SizeInt): SizeInt; overload;
function RPos(C: AnsiChar; const S: AnsiString): SizeInt; overload;
function RPosEx(C: AnsiChar; const S: AnsiString; Offset: SizeInt): SizeInt; overload;
function RPos(const SubStr, S: AnsiString): SizeInt; overload;
function RPos(C: WideChar; const S: UnicodeString): SizeInt; overload;
function RPosEx(C: WideChar; const S: UnicodeString; Offset: SizeInt): SizeInt; overload;
function RPos(const SubStr, S: UnicodeString): SizeInt; overload;
function RPosEx(const SubStr, S: AnsiString; Offset: SizeInt): SizeInt; overload;
function RPosEx(const SubStr, S: UnicodeString; Offset: SizeInt): SizeInt; overload;
function NPos(const SubStr, S: string; N: Integer): SizeInt;
function PosSet(const Chars: TSysCharSet; const S: string): SizeInt; overload;
function PosSet(const Chars, S: string): SizeInt; overload;
function PosSetEx(const Chars: TSysCharSet; const S: string; Offset: Integer): SizeInt; overload;
function PosSetEx(const Chars, S: string; Offset: Integer): SizeInt; overload;
function FindPart(const Pattern, S: string): SizeInt;
function IsWild(S, Pattern: string; IgnoreCase: Boolean): Boolean;

function StartsStr(const Prefix, S: string): Boolean;
function EndsStr(const Suffix, S: string): Boolean;
function ContainsStr(const S, Part: string): Boolean;
function StartsText(const Prefix, S: string): Boolean;
function EndsText(const Suffix, S: string): Boolean;
function ContainsText(const S, Part: string): Boolean;
function AnsiStartsStr(const Prefix, S: string): Boolean; overload;
function AnsiEndsStr(const Suffix, S: string): Boolean; overload;
function AnsiContainsStr(const S, Part: string): Boolean; overload;
function AnsiStartsStr(const Prefix, S: UnicodeString): Boolean; overload;
function AnsiEndsStr(const Suffix, S: UnicodeString): Boolean; overload;
function AnsiContainsStr(const S, Part: UnicodeString): Boolean; overload;
function AnsiStartsText(const Prefix, S: string): Boolean;
function AnsiEndsText(const Suffix, S: string): Boolean; overload;
function AnsiEndsText(const Suffix, S: UnicodeString): Boolean; overload;
function AnsiContainsText(const S, Part: string): Boolean;
function ReplaceStr(const S, Old, NewText: string): string;
function ReplaceText(const S, Old, NewText: string): string;
function AnsiReplaceStr(const S, Old, NewText: string): string;
function AnsiReplaceText(const S, Old, NewText: string): string;
function StringsReplace(const S: string; const Old, NewText: array of string; Flags: TReplaceFlags): string;

function IndexStr(const S: string; const Values: array of string): Integer; overload;
function IndexText(const S: string; const Values: array of string): Integer; overload;
function MatchStr(const S: string; const Values: array of string): Boolean; overload;
function MatchText(const S: string; const Values: array of string): Boolean; overload;
function IndexStr(const S: UnicodeString; const Values: array of UnicodeString): Integer; overload;
function IndexText(const S: UnicodeString; const Values: array of UnicodeString): Integer; overload;
function MatchStr(const S: UnicodeString; const Values: array of UnicodeString): Boolean; overload;
function MatchText(const S: UnicodeString; const Values: array of UnicodeString): Boolean; overload;
function AnsiIndexStr(const S: string; const Values: array of string): Integer;
function AnsiIndexText(const S: string; const Values: array of string): Integer;
function AnsiMatchStr(const S: string; const Values: array of string): Boolean;
function AnsiMatchText(const S: string; const Values: array of string): Boolean;
function IfThen(Condition: Boolean; const Yes: string; const No: string = ''): string; overload;
function IfThen(Condition: Boolean; const Yes: TStringDynArray; const No: TStringDynArray = nil): TStringDynArray; overload;
function RandomFrom(const Values: array of string): string; overload;
function SplitString(const S, Delimiters: string): TRTLStringDynArray;

function LeftStr(const S: AnsiString; Count: SizeInt): AnsiString; overload;
function RightStr(const S: AnsiString; Count: SizeInt): AnsiString; overload;
function MidStr(const S: AnsiString; Start, Count: SizeInt): AnsiString; overload;
function LeftStr(const S: WideString; Count: SizeInt): WideString; overload;
function RightStr(const S: WideString; Count: SizeInt): WideString; overload;
function MidStr(const S: WideString; Start, Count: SizeInt): WideString; overload;
function AnsiLeftStr(const S: string; Count: SizeInt): string;
function AnsiRightStr(const S: string; Count: SizeInt): string;
function AnsiMidStr(const S: string; Start, Count: SizeInt): string;
function LeftBStr(const S: string; Count: SizeInt): string;
function RightBStr(const S: string; Count: SizeInt): string;
function MidBStr(const S: string; Start, Count: SizeInt): string;
function ReverseString(const S: string): string;
function AnsiReverseString(const S: string): string;
function DupeString(const S: string; Count: Integer): string;
function StuffString(const S: string; Start, Count: Cardinal; const Text: string): string;

function AddChar(C: AnsiChar; const S: string; Width: Integer): string;
function AddCharR(C: AnsiChar; const S: string; Width: Integer): string;
function PadLeft(const S: string; Width: Integer): string;
function PadRight(const S: string; Width: Integer): string;
function PadCenter(const S: string; Width: SizeInt): string;
function IsEmptyStr(const S: string; const Chars: TSysCharSet): Boolean;
function DelSpace(const S: string): string;
function DelSpace1(const S: string): string;
function DelChars(const S: string; C: Char): string; overload;
function DelChars(const S: string; Chars: TSysCharSet): string; overload;
function Tab2Space(const S: string; Width: Byte): string;
function TrimLeftSet(const S: string; const Chars: TSysCharSet): string;
function TrimRightSet(const S: string; const Chars: TSysCharSet): string;
function TrimSet(const S: string; const Chars: TSysCharSet): string;
procedure RemoveLeadingChars(var S: string; const Chars: TSysCharSet); overload;
procedure RemoveLeadingChars(var S: UnicodeString; const Chars: TSysCharSet); overload;
procedure RemoveTrailingChars(var S: string; const Chars: TSysCharSet); overload;
procedure RemoveTrailingChars(var S: UnicodeString; const Chars: TSysCharSet); overload;
procedure RemovePadChars(var S: string; const Chars: TSysCharSet); overload;
procedure RemovePadChars(var S: UnicodeString; const Chars: TSysCharSet); overload;

function Copy2Symb(const S: string; C: AnsiChar): string;
function Copy2SymbDel(var S: string; C: AnsiChar): string;
function Copy2Space(const S: string): string;
function Copy2SpaceDel(var S: string): string;
function AnsiProperCase(const S: string; const Delims: TSysCharSet): string;
function WordCount(const S: string; const Delims: TSysCharSet): SizeInt;
function WordPosition(N: Integer; const S: string; const Delims: TSysCharSet): SizeInt;
function IsWordPresent(const Word, S: string; const Delims: TSysCharSet): Boolean;
function ExtractWord(N: Integer; const S: string; const Delims: TSysCharSet): string;
function ExtractWordPos(N: Integer; const S: string; const Delims: TSysCharSet; out P: Integer): string; overload;
function ExtractWordPos(N: Integer; const S: string; const Delims: TSysCharSet; out P: SizeInt): string; overload;
function ExtractDelimited(N: Integer; const S: string; const Delims: TSysCharSet): string;
function ExtractSubstr(const S: string; var P: Integer; const Delims: TSysCharSet): string; overload;
function ExtractSubstr(const S: string; var P: SizeInt; const Delims: TSysCharSet): string; overload;

implementation

function HexDigit(Code: Integer): Integer;
begin
  case Code of
    Ord('0')..Ord('9'): Result := Code-Ord('0');
    Ord('a')..Ord('f'): Result := Code-Ord('a')+10;
    Ord('A')..Ord('F'): Result := Code-Ord('A')+10
  else Result := -1
  end
end;

function DecodeHex<T>(Text: T; Dest: PByte; Count: Integer): Integer;
var A, B: Integer;
begin
  Result := 0;
  while Result < Count do begin
    A := HexDigit(Ord(Text[0]));
    if A < 0 then Break;
    B := HexDigit(Ord(Text[1]));
    if B < 0 then Break;
    Dest[Result] := (A shl 4) or B;
    Inc(Text,2);
    Inc(Result)
  end
end;

function HexToBin(Text: PAnsiChar; Dest: Pointer; Count: Integer): Integer;
begin Result := DecodeHex<PAnsiChar>(Text,Dest,Count) end;
function HexToBin(Text: PWideChar; Dest: Pointer; Count: Integer): Integer;
begin Result := DecodeHex<PWideChar>(Text,Dest,Count) end;
function HexToBin(Text: PAnsiChar; var Dest; Count: Integer): Integer;
begin Result := DecodeHex<PAnsiChar>(Text,@Dest,Count) end;
function HexToBin(Text: PWideChar; var Dest; Count: Integer): Integer;
begin Result := DecodeHex<PWideChar>(Text,@Dest,Count) end;
function HexToBin(const Text: PWideChar; Offset: Integer; var Dest: TBytes; Start, Count: Integer): Integer;
begin
  if (Start < 0) or (Start >= Length(Dest)) or (Offset < 0) or (Offset >= StrLen(Text)) then Exit(0);
  if Count > Length(Dest)-Start then Count := Length(Dest)-Start;
  Result := DecodeHex<PWideChar>(Text+Offset,@Dest[Start],Count)
end;
function HexToBin(const Text: TBytes; Offset: Integer; var Dest: TBytes; Start, Count: Integer): Integer;
begin
  if (Start < 0) or (Start >= Length(Dest)) or (Offset < 0) or (Offset >= Length(Text)) then Exit(0);
  if Count > Length(Dest)-Start then Count := Length(Dest)-Start;
  if Count > (Length(Text)-Offset) div 2 then Count := (Length(Text)-Offset) div 2;
  Result := DecodeHex<PAnsiChar>(PAnsiChar(@Text[Offset]),@Dest[Start],Count)
end;

function ParseCommandLine<TText,TArgs>(S: TText): TArgs;
var I,First,P,N: SizeInt; Ch,Quote: Word;
begin
  Result := nil;
  I := 1;
  N := 0;
  while I <= Length(S) do begin
    First := I;
    P := I;
    Quote := 0;
    while I <= Length(S) do begin
      Ch := Ord(S[I]);
      if (Quote = 0) and (Ch in [9,10,13,32]) then Break;
      if (Quote = 0) and (Ch in [34,39]) then Quote := Ch
      else if (Quote <> 0) and (Ch = Quote) then Quote := 0
      else begin
        if P <> I then S[P] := S[I];
        Inc(P)
      end;
      Inc(I)
    end;
    if P > First then begin
      if N = Length(Result) then SetLength(Result,2*N+4);
      Result[N] := Copy(S,First,P-First);
      Inc(N)
    end;
    Inc(I)
  end;
  SetLength(Result,N)
end;
function SplitCommandLine(S: RawByteString): TRawByteStringArray;
begin Result := ParseCommandLine<RawByteString,TRawByteStringArray>(S) end;
function SplitCommandLine(S: UnicodeString): TUnicodeStringArray;
begin Result := ParseCommandLine<UnicodeString,TUnicodeStringArray>(S) end;

function PosEx(C: AnsiChar; const S: AnsiString; Offset: SizeInt): SizeInt;
begin Result := Pos(C,S,Offset) end;
function PosEx(C: WideChar; const S: UnicodeString; Offset: SizeInt): SizeInt;
begin Result := Pos(C,S,Offset) end;
function PosEx(const SubStr, S: AnsiString; Offset: SizeInt): SizeInt;
begin Result := Pos(SubStr,S,Offset) end;
function PosEx(const SubStr, S: UnicodeString; Offset: SizeInt): SizeInt;
begin Result := Pos(SubStr,S,Offset) end;

// Offset bounds the end of the match, not its first character.
function RPosEx(const SubStr, S: AnsiString; Offset: SizeInt): SizeInt;
begin
  if Offset < 1 then Exit(0);
  Result := S.LastIndexOf(SubStr,Offset-1)+1
end;
function RPosEx(const SubStr, S: UnicodeString; Offset: SizeInt): SizeInt;
var I,N: SizeInt;
begin
  N := Length(SubStr);
  if Offset > Length(S) then Offset := Length(S);
  if (N = 0) or (N > Offset) then Exit(0);
  for I := Offset-N+1 downto 1 do
    if (S[I] = SubStr[1]) and (CompareByte(S[I],SubStr[1],N*SizeOf(WideChar)) = 0) then Exit(I);
  Result := 0
end;
function RPosEx(C: AnsiChar; const S: AnsiString; Offset: SizeInt): SizeInt;
var I: SizeInt;
begin
  if (Offset < 1) or (Offset > Length(S)) then Exit(0);
  for I := Offset downto 1 do if S[I] = C then Exit(I);
  Result := 0
end;
function RPos(C: AnsiChar; const S: AnsiString): SizeInt;
begin Result := RPosEx(C,S,Length(S)) end;
function RPos(const SubStr, S: AnsiString): SizeInt;
begin Result := RPosEx(SubStr,S,Length(S)) end;
function RPosEx(C: WideChar; const S: UnicodeString; Offset: SizeInt): SizeInt;
var I: SizeInt;
begin
  if (Offset < 1) or (Offset > Length(S)) then Exit(0);
  for I := Offset downto 1 do if S[I] = C then Exit(I);
  Result := 0
end;
function RPos(C: WideChar; const S: UnicodeString): SizeInt;
begin Result := RPosEx(C,S,Length(S)) end;
function RPos(const SubStr, S: UnicodeString): SizeInt;
begin Result := RPosEx(SubStr,S,Length(S)) end;
function NPos(const SubStr, S: string; N: Integer): SizeInt;
begin
  Result := 0;
  while N > 0 do begin
    Result := Pos(SubStr,S,Result+1);
    if Result = 0 then Exit;
    Dec(N)
  end
end;

function CharSetOf(const S: string): TSysCharSet;
var I: SizeInt;
begin
  Result := [];
  for I := 1 to Length(S) do Include(Result,S[I])
end;
function PosSetEx(const Chars: TSysCharSet; const S: string; Offset: Integer): SizeInt;
var I: SizeInt;
begin
  if Offset < 1 then Offset := 1;
  for I := Offset to Length(S) do if S[I] in Chars then Exit(I);
  Result := 0
end;
function PosSetEx(const Chars, S: string; Offset: Integer): SizeInt;
begin Result := PosSetEx(CharSetOf(Chars),S,Offset) end;
function PosSet(const Chars: TSysCharSet; const S: string): SizeInt;
begin Result := PosSetEx(Chars,S,1) end;
function PosSet(const Chars, S: string): SizeInt;
begin Result := PosSetEx(Chars,S,1) end;

// FindPart treats '*' literally. Only '?' matches an arbitrary character.
function FindPart(const Pattern, S: string): SizeInt;
var I,J: SizeInt;
begin
  if Pattern = '' then Exit(0);
  for I := 1 to Length(S)-Length(Pattern)+1 do begin
    J := 1;
    while (J <= Length(Pattern)) and ((Pattern[J] = '?') or (Pattern[J] = S[I+J-1])) do Inc(J);
    if J > Length(Pattern) then Exit(I)
  end;
  Result := 0
end;

function IsWild(S, Pattern: string; IgnoreCase: Boolean): Boolean;
var I,J,Star,Resume: SizeInt;
begin
  if IgnoreCase then begin
    S := UpperCase(S);
    Pattern := UpperCase(Pattern)
  end;
  I := 1;
  J := 1;
  Star := 0;
  while I <= Length(S) do begin
    if (J <= Length(Pattern)) and (Pattern[J] = '*') then begin
      Star := J;
      Resume := I;
      Inc(J)
    end else if (J <= Length(Pattern)) and ((Pattern[J] = '?') or (Pattern[J] = S[I])) then begin
      Inc(I);
      Inc(J)
    end else if Star <> 0 then begin
      // Let the last star consume one more character and retry the suffix.
      Inc(Resume);
      I := Resume;
      J := Star+1
    end else Exit(False)
  end;
  while (J <= Length(Pattern)) and (Pattern[J] = '*') do Inc(J);
  Result := J > Length(Pattern)
end;

function StartsStr(const Prefix, S: string): Boolean;
begin Result := Copy(S,1,Length(Prefix)) = Prefix end;
function EndsStr(const Suffix, S: string): Boolean;
begin Result := RightStr(S,Length(Suffix)) = Suffix end;
function ContainsStr(const S, Part: string): Boolean;
begin Result := Pos(Part,S) <> 0 end;
function StartsText(const Prefix, S: string): Boolean;
begin Result := SameText(Copy(S,1,Length(Prefix)),Prefix) end;
function EndsText(const Suffix, S: string): Boolean;
begin Result := SameText(RightStr(S,Length(Suffix)),Suffix) end;
function ContainsText(const S, Part: string): Boolean;
begin Result := Pos(UpperCase(Part),UpperCase(S)) <> 0 end;
function AnsiStartsStr(const Prefix, S: string): Boolean;
begin Result := StartsStr(Prefix,S) end;
function AnsiEndsStr(const Suffix, S: string): Boolean;
begin Result := EndsStr(Suffix,S) end;
function AnsiContainsStr(const S, Part: string): Boolean;
begin Result := ContainsStr(S,Part) end;
function AnsiStartsStr(const Prefix, S: UnicodeString): Boolean;
begin Result := Copy(S,1,Length(Prefix)) = Prefix end;
function AnsiEndsStr(const Suffix, S: UnicodeString): Boolean;
begin Result := RightStr(S,Length(Suffix)) = Suffix end;
function AnsiContainsStr(const S, Part: UnicodeString): Boolean;
begin Result := Pos(Part,S) <> 0 end;
function AnsiStartsText(const Prefix, S: string): Boolean;
begin Result := AnsiSameText(Copy(S,1,Length(Prefix)),Prefix) end;
function AnsiEndsText(const Suffix, S: string): Boolean;
begin Result := AnsiSameText(RightStr(S,Length(Suffix)),Suffix) end;
function AnsiEndsText(const Suffix, S: UnicodeString): Boolean;
begin Result := UnicodeSameText(RightStr(S,Length(Suffix)),Suffix) end;
function AnsiContainsText(const S, Part: string): Boolean;
begin Result := Pos(AnsiUpperCase(Part),AnsiUpperCase(S)) <> 0 end;
function ReplaceStr(const S, Old, NewText: string): string;
begin Result := StringsReplace(S,[Old],[NewText],[rfReplaceAll]) end;
function ReplaceText(const S, Old, NewText: string): string;
begin Result := StringsReplace(S,[Old],[NewText],[rfReplaceAll,rfIgnoreCase]) end;
function AnsiReplaceStr(const S, Old, NewText: string): string;
begin Result := ReplaceStr(S,Old,NewText) end;
function AnsiReplaceText(const S, Old, NewText: string): string;
begin Result := ReplaceText(S,Old,NewText) end;

// Scan the input once. Replacement text is never searched again, and the
// first matching pattern in the caller's list takes precedence.
function StringsReplace(const S: string; const Old, NewText: array of string; Flags: TReplaceFlags): string;
var Haystack: string; Patterns: TStringDynArray; FirstChars: TSysCharSet;
    I,J,N,P,Start,Before: SizeInt;
  procedure Append(const Text: string; Index, Count: SizeInt);
  begin
    if Count = 0 then Exit;
    if Count > Length(Result)-P then SetLength(Result,P+Count+P div 2);
    Move(Text[Index],Result[P+1],Count);
    Inc(P,Count)
  end;
begin
  if Length(Old) <> Length(NewText) then raise Exception.Create('Pattern and replacement counts differ');
  Haystack := S;
  if rfIgnoreCase in Flags then Haystack := UpperCase(S);
  SetLength(Patterns,Length(Old));
  FirstChars := [];
  for J := 0 to High(Old) do begin
    if rfIgnoreCase in Flags then Patterns[J] := UpperCase(Old[J])
    else Patterns[J] := Old[J];
    if Length(Patterns[J]) > 0 then Include(FirstChars,Patterns[J][1])
  end;
  I := 1;
  Start := 1;
  P := 0;
  while I <= Length(S) do begin
    if Haystack[I] in FirstChars then begin
      Before := I;
      for J := 0 to High(Patterns) do begin
        N := Length(Patterns[J]);
        if (N > 0) and (N <= Length(S)-I+1) and (CompareByte(Haystack[I],Patterns[J][1],N) = 0) then begin
          Append(S,Start,I-Start);
          Append(NewText[J],1,Length(NewText[J]));
          Inc(I,N);
          Start := I;
          Break
        end
      end;
      if I <> Before then begin
        if not (rfReplaceAll in Flags) then Break;
        Continue
      end
    end;
    Inc(I)
  end;
  if Start = 1 then Exit(S);
  Append(S,Start,Length(S)-Start+1);
  SetLength(Result,P)
end;

function IndexStr(const S: string; const Values: array of string): Integer;
var I: Integer;
begin
  for I := 0 to High(Values) do if Values[I] = S then Exit(I);
  Result := -1
end;
function IndexText(const S: string; const Values: array of string): Integer;
var I: Integer;
begin
  for I := 0 to High(Values) do if SameText(Values[I],S) then Exit(I);
  Result := -1
end;
function MatchStr(const S: string; const Values: array of string): Boolean;
begin Result := IndexStr(S,Values) >= 0 end;
function MatchText(const S: string; const Values: array of string): Boolean;
begin Result := IndexText(S,Values) >= 0 end;
function IndexStr(const S: UnicodeString; const Values: array of UnicodeString): Integer;
var I: Integer;
begin
  for I := 0 to High(Values) do if Values[I] = S then Exit(I);
  Result := -1
end;
function IndexText(const S: UnicodeString; const Values: array of UnicodeString): Integer;
var I: Integer; Key: UnicodeString;
begin
  Key := UnicodeUpperCase(S);
  for I := 0 to High(Values) do if UnicodeUpperCase(Values[I]) = Key then Exit(I);
  Result := -1
end;
function MatchStr(const S: UnicodeString; const Values: array of UnicodeString): Boolean;
begin Result := IndexStr(S,Values) >= 0 end;
function MatchText(const S: UnicodeString; const Values: array of UnicodeString): Boolean;
begin Result := IndexText(S,Values) >= 0 end;
function AnsiIndexStr(const S: string; const Values: array of string): Integer;
begin Result := IndexStr(S,Values) end;
function AnsiIndexText(const S: string; const Values: array of string): Integer;
begin Result := IndexText(S,Values) end;
function AnsiMatchStr(const S: string; const Values: array of string): Boolean;
begin Result := MatchStr(S,Values) end;
function AnsiMatchText(const S: string; const Values: array of string): Boolean;
begin Result := MatchText(S,Values) end;
function IfThen(Condition: Boolean; const Yes: string; const No: string): string;
begin if Condition then Result := Yes else Result := No end;
function IfThen(Condition: Boolean; const Yes: TStringDynArray; const No: TStringDynArray): TStringDynArray;
begin if Condition then Result := Yes else Result := No end;
function RandomFrom(const Values: array of string): string;
begin
  if Length(Values) = 0 then Exit('');
  Result := Values[Random(Length(Values))]
end;

function SplitString(const S, Delimiters: string): TRTLStringDynArray;
var I,Start,Count: SizeInt; Chars: TSysCharSet;
begin
  Chars := CharSetOf(Delimiters);
  Count := 1;
  for I := 1 to Length(S) do if S[I] in Chars then Inc(Count);
  SetLength(Result,Count);
  Start := 1;
  Count := 0;
  for I := 1 to Length(S) do
    if S[I] in Chars then begin
      Result[Count] := Copy(S,Start,I-Start);
      Inc(Count);
      Start := I+1
    end;
  Result[Count] := Copy(S,Start,Length(S)-Start+1)
end;

function LeftStr(const S: AnsiString; Count: SizeInt): AnsiString;
begin Result := Copy(S,1,Count) end;
function RightStr(const S: AnsiString; Count: SizeInt): AnsiString;
begin
  if Count <= 0 then Exit('');
  if Count >= Length(S) then Exit(S);
  Result := Copy(S,Length(S)-Count+1,Count)
end;
function MidStr(const S: AnsiString; Start, Count: SizeInt): AnsiString;
begin Result := Copy(S,Start,Count) end;
function LeftStr(const S: WideString; Count: SizeInt): WideString;
begin Result := Copy(S,1,Count) end;
function RightStr(const S: WideString; Count: SizeInt): WideString;
begin
  if Count <= 0 then Exit('');
  if Count >= Length(S) then Exit(S);
  Result := Copy(S,Length(S)-Count+1,Count)
end;
function MidStr(const S: WideString; Start, Count: SizeInt): WideString;
begin Result := Copy(S,Start,Count) end;
function AnsiLeftStr(const S: string; Count: SizeInt): string;
begin Result := LeftStr(S,Count) end;
function AnsiRightStr(const S: string; Count: SizeInt): string;
begin Result := RightStr(S,Count) end;
function AnsiMidStr(const S: string; Start, Count: SizeInt): string;
begin Result := MidStr(S,Start,Count) end;
function LeftBStr(const S: string; Count: SizeInt): string;
begin Result := LeftStr(S,Count) end;
function RightBStr(const S: string; Count: SizeInt): string;
begin Result := RightStr(S,Count) end;
function MidBStr(const S: string; Start, Count: SizeInt): string;
begin Result := MidStr(S,Start,Count) end;
function ReverseString(const S: string): string;
var I,N: SizeInt;
begin
  N := Length(S);
  SetLength(Result,N);
  for I := 1 to N do Result[I] := S[N-I+1]
end;
function AnsiReverseString(const S: string): string;
begin Result := ReverseString(S) end;
function DupeString(const S: string; Count: Integer): string;
var N,I: SizeInt;
begin
  N := Length(S);
  if (Count < 1) or (N = 0) then Exit('');
  if Count > High(SizeInt) div N then raise EOutOfMemory.Create('String too long');
  SetLength(Result,N*Count);
  for I := 0 to Count-1 do Move(S[1],Result[I*N+1],N)
end;
function StuffString(const S: string; Start, Count: Cardinal; const Text: string): string;
var P: SizeInt;
begin
  P := Start;
  if P < 1 then Exit(S);
  Result := Copy(S,1,P-1) + Text + Copy(S,P+Count,Length(S))
end;

function AddChar(C: AnsiChar; const S: string; Width: Integer): string;
begin
  if Width <= Length(S) then Exit(S);
  Result := StringOfChar(C,Width-Length(S)) + S
end;
function AddCharR(C: AnsiChar; const S: string; Width: Integer): string;
begin
  if Width <= Length(S) then Exit(S);
  Result := S + StringOfChar(C,Width-Length(S))
end;
function PadLeft(const S: string; Width: Integer): string;
begin Result := AddChar(' ',S,Width) end;
function PadRight(const S: string; Width: Integer): string;
begin Result := AddCharR(' ',S,Width) end;
function PadCenter(const S: string; Width: SizeInt): string;
var N: SizeInt;
begin
  if Width <= Length(S) then Exit(S);
  N := Width-Length(S);
  Result := StringOfChar(' ',(N+1) div 2) + S + StringOfChar(' ',N div 2)
end;
function IsEmptyStr(const S: string; const Chars: TSysCharSet): Boolean;
var I: SizeInt;
begin
  for I := 1 to Length(S) do if not (S[I] in Chars) then Exit(False);
  Result := True
end;
function DelChars(const S: string; Chars: TSysCharSet): string;
var I,N: SizeInt;
begin
  SetLength(Result,Length(S));
  N := 0;
  for I := 1 to Length(S) do
    if not (S[I] in Chars) then begin
      Inc(N);
      Result[N] := S[I]
    end;
  SetLength(Result,N)
end;
function DelChars(const S: string; C: Char): string;
begin Result := DelChars(S,[C]) end;
function DelSpace(const S: string): string;
begin Result := DelChars(S,' ') end;
function DelSpace1(const S: string): string;
var I,N: SizeInt;
begin
  SetLength(Result,Length(S));
  N := 0;
  for I := 1 to Length(S) do
    if (I = 1) or (S[I] <> ' ') or (S[I-1] <> ' ') then begin
      Inc(N);
      Result[N] := S[I]
    end;
  SetLength(Result,N)
end;
function Tab2Space(const S: string; Width: Byte): string;
begin
  if Width = 0 then Width := 1;
  Result := ReplaceStr(S,#9,StringOfChar(' ',Width))
end;
function TrimLeftSet(const S: string; const Chars: TSysCharSet): string;
var I: SizeInt;
begin
  I := 1;
  while (I <= Length(S)) and (S[I] in Chars) do Inc(I);
  Result := Copy(S,I,Length(S))
end;
function TrimRightSet(const S: string; const Chars: TSysCharSet): string;
var I: SizeInt;
begin
  I := Length(S);
  while (I > 0) and (S[I] in Chars) do Dec(I);
  Result := Copy(S,1,I)
end;
function TrimSet(const S: string; const Chars: TSysCharSet): string;
var I,J: SizeInt;
begin
  I := 1;
  J := Length(S);
  while (I <= J) and (S[I] in Chars) do Inc(I);
  while (J >= I) and (S[J] in Chars) do Dec(J);
  Result := Copy(S,I,J-I+1)
end;
procedure RemoveLeadingChars(var S: string; const Chars: TSysCharSet);
begin S := TrimLeftSet(S,Chars) end;
procedure RemoveTrailingChars(var S: string; const Chars: TSysCharSet);
begin S := TrimRightSet(S,Chars) end;
procedure RemovePadChars(var S: string; const Chars: TSysCharSet);
begin S := TrimSet(S,Chars) end;
procedure RemoveLeadingChars(var S: UnicodeString; const Chars: TSysCharSet);
var I: SizeInt;
begin
  I := 1;
  while (I <= Length(S)) and (Ord(S[I]) < 256) and (S[I] in Chars) do Inc(I);
  if I > 1 then Delete(S,1,I-1)
end;
procedure RemoveTrailingChars(var S: UnicodeString; const Chars: TSysCharSet);
var I: SizeInt;
begin
  I := Length(S);
  while (I > 0) and (Ord(S[I]) < 256) and (S[I] in Chars) do Dec(I);
  if I < Length(S) then SetLength(S,I)
end;
procedure RemovePadChars(var S: UnicodeString; const Chars: TSysCharSet);
begin
  RemoveTrailingChars(S,Chars);
  RemoveLeadingChars(S,Chars)
end;

function Copy2Symb(const S: string; C: AnsiChar): string;
var P: SizeInt;
begin
  P := Pos(C,S);
  if P = 0 then Exit(S);
  Result := Copy(S,1,P-1)
end;
function Copy2SymbDel(var S: string; C: AnsiChar): string;
begin
  Result := Copy2Symb(S,C);
  Delete(S,1,Length(Result)+1)
end;
function Copy2Space(const S: string): string;
begin Result := Copy2Symb(S,' ') end;
function Copy2SpaceDel(var S: string): string;
begin Result := Copy2SymbDel(S,' ') end;

// Advance to the character after the next word. Return its start, or zero.
function NextWord(const S: string; const Delims: TSysCharSet; var I: SizeInt): SizeInt;
begin
  while (I <= Length(S)) and (S[I] in Delims) do Inc(I);
  if I > Length(S) then Exit(0);
  Result := I;
  while (I <= Length(S)) and not (S[I] in Delims) do Inc(I)
end;
function AnsiProperCase(const S: string; const Delims: TSysCharSet): string;
var I,P: SizeInt;
begin
  Result := LowerCase(S);
  I := 1;
  repeat
    P := NextWord(S,Delims,I);
    if P <> 0 then Result[P] := UpCase(Result[P])
  until P = 0
end;
function WordCount(const S: string; const Delims: TSysCharSet): SizeInt;
var I: SizeInt;
begin
  I := 1;
  Result := 0;
  while NextWord(S,Delims,I) <> 0 do Inc(Result)
end;
function WordPosition(N: Integer; const S: string; const Delims: TSysCharSet): SizeInt;
var I: SizeInt;
begin
  I := 1;
  Result := 0;
  while N > 0 do begin
    Result := NextWord(S,Delims,I);
    if Result = 0 then Exit;
    Dec(N)
  end
end;
function IsWordPresent(const Word, S: string; const Delims: TSysCharSet): Boolean;
var I,P: SizeInt;
begin
  I := 1;
  repeat
    P := NextWord(S,Delims,I);
    if P = 0 then Exit(False);
    if (I-P = Length(Word)) and (CompareByte(S[P],Word[1],I-P) = 0) then Exit(True)
  until False
end;
function ExtractWordPos(N: Integer; const S: string; const Delims: TSysCharSet; out P: SizeInt): string;
var I: SizeInt;
begin
  P := WordPosition(N,S,Delims);
  if P = 0 then Exit('');
  I := P;
  while (I <= Length(S)) and not (S[I] in Delims) do Inc(I);
  Result := Copy(S,P,I-P)
end;
function ExtractWordPos(N: Integer; const S: string; const Delims: TSysCharSet; out P: Integer): string;
var Start: SizeInt;
begin
  Result := ExtractWordPos(N,S,Delims,Start);
  P := Start
end;
function ExtractWord(N: Integer; const S: string; const Delims: TSysCharSet): string;
var P: SizeInt;
begin Result := ExtractWordPos(N,S,Delims,P) end;
function ExtractDelimited(N: Integer; const S: string; const Delims: TSysCharSet): string;
var I,Start: SizeInt;
begin
  if N <= 0 then Exit('');
  Start := 1;
  for I := 1 to Length(S) do
    if S[I] in Delims then begin
      if N = 1 then Exit(Copy(S,Start,I-Start));
      Start := I+1;
      Dec(N)
    end;
  if N = 1 then Result := Copy(S,Start,Length(S)) else Result := ''
end;
function ExtractSubstr(const S: string; var P: SizeInt; const Delims: TSysCharSet): string;
var Start: SizeInt;
begin
  if P < 1 then P := 1;
  Start := P;
  while (P <= Length(S)) and not (S[P] in Delims) do Inc(P);
  Result := Copy(S,Start,P-Start);
  while (P <= Length(S)) and (S[P] in Delims) do Inc(P)
end;
function ExtractSubstr(const S: string; var P: Integer; const Delims: TSysCharSet): string;
var I: SizeInt;
begin
  I := P;
  Result := ExtractSubstr(S,I,Delims);
  P := I
end;
end.
