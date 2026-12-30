unit NumberText;
{ Decimal text of real and Currency values. SysUtils builds its public
  conversion and formatting routines on these. }
interface
type
  { The value 0.Digits * 10^Exponent. Zero has no digits. }
  TDecimal = record
    Digits: AnsiString;
    Exponent: Integer;
    Negative: Boolean;
  end;

const
  MaxDecimals = 18;

{ False for NaN and the infinities, whose text it returns. }
function Finite(Value: Double; out Text: AnsiString): Boolean;
{ Text of up to 15 digits starts from the value rounded to 15 digits. Only
  longer text shows all 17 stored ones. Narrow says that the value was a
  Single, which has 8 and 10 instead. }
function ToDecimal(Value: Double; Precision: Integer; Narrow: Boolean): TDecimal; overload;
function ToDecimal(Value: Currency): TDecimal; overload;
{ Keep the first Count digits, rounding half away from zero. }
procedure RoundDigits(var D: TDecimal; Count: Integer);

function FixedText(Value: Double; Narrow: Boolean; Decimals: Integer): AnsiString; external name 'ps_fixed';
{ Change the point of a fixed text and separate its thousands. Returns False
  for a negative value, and always leaves out the sign. }
function Punctuate(var S: AnsiString; Point, Group: AnsiChar): Boolean;
{ These two leave out the sign. }
function ExponentText(D: TDecimal; Precision, ExponentDigits: Integer; Point: AnsiChar): AnsiString;
function GeneralText(D: TDecimal; Precision: Integer; Point: AnsiChar): AnsiString;
{ Place an amount and a currency symbol as in TFormatSettings. }
function CurrencyText(const Amount, Symbol: AnsiString; Negative: Boolean; Format, NegativeFormat: Byte): AnsiString;
{ One section of a FormatFloat pattern, applied to the magnitude. }
function PatternText(const Pattern: AnsiString; D: TDecimal; Point, Group: AnsiChar): AnsiString;
{ The section of a pattern for a value, or '' for the general format. }
function PatternSection(const Pattern: AnsiString; const D: TDecimal; out Signed: Boolean): AnsiString;
function HasExponent(const Pattern: AnsiString): Boolean;

implementation

function FloatDigits(Value: Double; Narrow, Full: Boolean; out Exponent: Integer): AnsiString; external name 'ps_float_digits';

function Finite(Value: Double; out Text: AnsiString): Boolean;
begin
  Result := (QWord(Value) shr 52) and $7FF <> $7FF;
  if Result then Text := ''
  else if QWord(Value) shl 12 <> 0 then Text := 'Nan'
  else if Value < 0 then Text := '-Inf'
  else Text := '+Inf'
end;

function ToDecimal(Value: Double; Precision: Integer; Narrow: Boolean): TDecimal;
const Reliable: array[Boolean] of Byte = (15, 8);
begin
  Result.Digits := FloatDigits(Value, Narrow, Precision > Reliable[Narrow], Result.Exponent);
  Result.Negative := Value < 0
end;

function ToDecimal(Value: Currency): TDecimal;
var Units: QWord;
begin
  Result.Negative := Value < 0;
  if Result.Negative then Units := QWord(-PInt64(@Value)^) else Units := QWord(PInt64(@Value)^);
  Result.Exponent := 0;
  Result.Digits := '';
  if Units = 0 then Exit;
  Str(Units, Result.Digits);
  Result.Exponent := Length(Result.Digits) - 4;
  RoundDigits(Result, Length(Result.Digits))
end;

procedure RoundDigits(var D: TDecimal; Count: Integer);
var Up: Boolean;
begin
  Up := False;
  if Count < Length(D.Digits) then begin
    Up := (Count >= 0) and (D.Digits[Count + 1] >= '5');
    if Count < 0 then Count := 0;
    SetLength(D.Digits, Count);
    while Up and (Count > 0) do begin
      Up := D.Digits[Count] = '9';
      if not Up then Inc(D.Digits[Count]) else Dec(Count)
    end;
    SetLength(D.Digits, Count);
    if Up then begin
      D.Digits := '1';
      Inc(D.Exponent)
    end
  end;
  Count := Length(D.Digits);
  while (Count > 0) and (D.Digits[Count] = '0') do Dec(Count);
  SetLength(D.Digits, Count);
  if Count = 0 then D.Exponent := 0
end;

function DigitAt(const D: TDecimal; Index: Integer): AnsiChar;
begin
  if (Index >= 1) and (Index <= Length(D.Digits)) then Result := D.Digits[Index] else Result := '0'
end;

function Punctuate(var S: AnsiString; Point, Group: AnsiChar): Boolean;
var I, Whole: Integer; Zero: Boolean; Text: AnsiString;
begin
  Result := S[1] <> '-';
  if not Result then Delete(S, 1, 1);
  Whole := Pos('.', S) - 1;
  if Whole >= 0 then S[Whole + 1] := Point else Whole := Length(S);
  Zero := True;
  for I := 1 to Length(S) do if S[I] in ['1'..'9'] then Zero := False;
  if Zero then Result := True;
  if (Group = #0) or (Whole <= 3) then Exit;
  Text := '';
  for I := 1 to Whole do begin
    Text := Text + S[I];
    if (I < Whole) and ((Whole - I) mod 3 = 0) then Text := Text + Group
  end;
  S := Text + Copy(S, Whole + 1, Length(S))
end;

function ExponentOf(Value, MinDigits: Integer; Plus: Boolean): AnsiString;
begin
  Str(Abs(Value), Result);
  while Length(Result) < MinDigits do Result := '0' + Result;
  if Value < 0 then Result := '-' + Result
  else if Plus then Result := '+' + Result
end;

function ExponentText(D: TDecimal; Precision, ExponentDigits: Integer; Point: AnsiChar): AnsiString;
var I, Exponent: Integer;
begin
  if Precision < 2 then Precision := 2;
  if ExponentDigits > 4 then ExponentDigits := 4;
  RoundDigits(D, Precision);
  Result := DigitAt(D, 1) + Point;
  for I := 2 to Precision do Result := Result + DigitAt(D, I);
  Exponent := D.Exponent - 1;
  if Length(D.Digits) = 0 then Exponent := 0;
  if (Exponent <> 0) or (ExponentDigits > 0) then
    Result := Result + 'E' + ExponentOf(Exponent, ExponentDigits, True)
end;

function GeneralText(D: TDecimal; Precision: Integer; Point: AnsiChar): AnsiString;
var I: Integer;
begin
  if Precision < 2 then Precision := 2;
  RoundDigits(D, Precision);
  if (D.Exponent > Precision) or (D.Exponent < -4) then begin
    Result := D.Digits[1];
    if Length(D.Digits) > 1 then Result := Result + Point + Copy(D.Digits, 2, Length(D.Digits));
    Exit(Result + 'E' + ExponentOf(D.Exponent - 1, 1, False))
  end;
  Result := '';
  if D.Exponent <= 0 then Result := '0';
  for I := 1 to D.Exponent do Result := Result + DigitAt(D, I);
  if Length(D.Digits) > D.Exponent then Result := Result + Point;
  for I := D.Exponent + 1 to Length(D.Digits) do Result := Result + DigitAt(D, I)
end;

function CurrencyText(const Amount, Symbol: AnsiString; Negative: Boolean; Format, NegativeFormat: Byte): AnsiString;
const
  { $ stands for the symbol and 1 for the amount. }
  Forms: array[0..3] of string[3] = ('$1', '1$', '$ 1', '1 $');
  NegativeForms: array[0..15] of string[5] = ('($1)', '-$1', '$-1', '$1-', '(1$)', '-1$', '1-$', '1$-', '-1 $',
    '-$ 1', '1 $-', '$ 1-', '$ -1', '1- $', '($ 1)', '(1 $)');
var Form: ShortString; I: Integer;
begin
  if Negative then Form := NegativeForms[NegativeFormat and 15] else Form := Forms[Format and 3];
  Result := '';
  for I := 1 to Length(Form) do
    if Form[I] = '$' then Result := Result + Symbol
    else if Form[I] = '1' then Result := Result + Amount
    else Result := Result + Form[I]
end;

{ Move past a quoted literal or a single character. }
procedure SkipItem(const S: AnsiString; var I: Integer);
var Quote: AnsiChar;
begin
  Quote := S[I];
  Inc(I);
  if (Quote <> '''') and (Quote <> '"') then Exit;
  while (I <= Length(S)) and (S[I] <> Quote) do Inc(I);
  Inc(I)
end;

function PatternSection(const Pattern: AnsiString; const D: TDecimal; out Signed: Boolean): AnsiString;
var Start, I, Section, Wanted: Integer; Parts: array[0..2] of AnsiString; Count: Integer;
begin
  Count := 0;
  Start := 1;
  I := 1;
  while (I <= Length(Pattern)) and (Count < 2) do
    if Pattern[I] = ';' then begin
      Parts[Count] := Copy(Pattern, Start, I - Start);
      Inc(Count);
      Inc(I);
      Start := I
    end else SkipItem(Pattern, I);
  I := Start;
  while (I <= Length(Pattern)) and (Pattern[I] <> ';') do SkipItem(Pattern, I);
  Parts[Count] := Copy(Pattern, Start, I - Start);
  Wanted := 0;
  if D.Negative then Wanted := 1
  else if Length(D.Digits) = 0 then Wanted := 2;
  Section := 0;
  if Wanted <= Count then Section := Wanted;
  Result := Parts[Section];
  if (Section = 2) and (Result = '') then begin
    Section := 0;
    Result := Parts[0]
  end;
  Signed := D.Negative and ((Section = 0) or (Result = ''))
end;

function ExponentAt(const S: AnsiString; I: Integer): Boolean;
begin
  Result := (S[I] in ['E', 'e']) and (I < Length(S)) and (S[I + 1] in ['+', '-'])
end;

function HasExponent(const Pattern: AnsiString): Boolean;
var I: Integer;
begin
  I := 1;
  while I <= Length(Pattern) do begin
    if ExponentAt(Pattern, I) then Exit(True);
    SkipItem(Pattern, I)
  end;
  Result := False
end;

function PatternText(const Pattern: AnsiString; D: TDecimal; Point, Group: AnsiChar): AnsiString;
var
  I, Start, Places, Decimals, FirstZero, LastZero, Position, Exponent: Integer;
  Fraction, Grouped, Scientific, Started, Vanished: Boolean;

  { Digit of the pattern position N, counted down from the point. }
  procedure Integral(N: Integer);
  begin
    Result := Result + DigitAt(D, D.Exponent - N + 1);
    if Grouped and (N > 1) and ((N - 1) mod 3 = 0) then Result := Result + Group
  end;

begin
  Places := 0;
  Decimals := 0;
  FirstZero := 0;
  LastZero := 0;
  Fraction := False;
  Grouped := False;
  Scientific := False;
  I := 1;
  while I <= Length(Pattern) do begin
    case Pattern[I] of
      '0', '#':
        if Fraction then begin
          Inc(Decimals);
          if Pattern[I] = '0' then LastZero := Decimals
        end else begin
          Inc(Places);
          if (Pattern[I] = '0') and (FirstZero = 0) then FirstZero := Places
        end;
      '.': Fraction := True;
      ',': Grouped := Group <> #0;
      'E', 'e':
        if ExponentAt(Pattern, I) then begin
          Scientific := True;
          Inc(I, 2);
          while (I <= Length(Pattern)) and (Pattern[I] = '0') do Inc(I);
          Continue
        end
    end;
    SkipItem(Pattern, I)
  end;
  { Now the number of integer digits that are always shown. }
  if FirstZero > 0 then FirstZero := Places - FirstZero + 1;
  Vanished := Length(D.Digits) > 0;
  Exponent := 0;
  if Scientific then begin
    if Places = 0 then Places := 1;
    RoundDigits(D, Places + Decimals);
    if Length(D.Digits) > 0 then Exponent := D.Exponent - Places;
    D.Exponent := Places;
    FirstZero := Places
  end else RoundDigits(D, D.Exponent + Decimals);
  Vanished := Vanished and (Length(D.Digits) = 0);
  { Decimals after the last required one appear only up to the last digit. }
  if Vanished then LastZero := Decimals
  else if Length(D.Digits) - D.Exponent > LastZero then LastZero := Length(D.Digits) - D.Exponent;

  Result := '';
  Started := False;
  Fraction := False;
  Position := 0;
  I := 1;
  while I <= Length(Pattern) do begin
    case Pattern[I] of
      '0', '#':
        if Fraction then begin
          Inc(Position);
          if Position <= LastZero then Result := Result + DigitAt(D, D.Exponent + Position)
        end else begin
          { The first position also takes the digits in front of it. }
          Start := Places - Position;
          if not Started and (D.Exponent > Start) then Start := D.Exponent;
          Started := True;
          while Start >= Places - Position do begin
            if (Start <= D.Exponent) or (Start <= FirstZero) then Integral(Start);
            Dec(Start)
          end;
          Inc(Position)
        end;
      '.':
        if not Fraction then begin
          Fraction := True;
          Position := 0;
          if LastZero > 0 then Result := Result + Point
        end;
      ',': ;
      '''', '"': begin
        Start := I + 1;
        SkipItem(Pattern, I);
        Result := Result + Copy(Pattern, Start, I - Start - 1);
        Continue
      end;
      'E', 'e':
        if ExponentAt(Pattern, I) then begin
          Result := Result + Pattern[I];
          Start := I + 2;
          Inc(I, 2);
          while (I <= Length(Pattern)) and (Pattern[I] = '0') do Inc(I);
          Result := Result + ExponentOf(Exponent, I - Start, Pattern[Start - 1] = '+');
          Continue
        end else Result := Result + Pattern[I];
      else Result := Result + Pattern[I]
    end;
    Inc(I)
  end
end;
end.
