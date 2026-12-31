unit DateUtils;
interface
uses SysUtils;
const
  UnixEpoch = SysUtils.UnixEpoch;
  DaysPerWeek = 7; WeeksPerFortnight = 2; MonthsPerYear = 12;
  YearsPerDecade = 10; YearsPerCentury = 100; YearsPerMillennium = 1000;
  DayMonday = 1; DayTuesday = 2; DayWednesday = 3; DayThursday = 4;
  DayFriday = 5; DaySaturday = 6; DaySunday = 7;
  MonthJanuary = 1; MonthFebruary = 2; MonthMarch = 3; MonthApril = 4;
  MonthMay = 5; MonthJune = 6; MonthJuly = 7; MonthAugust = 8;
  MonthSeptember = 9; MonthOctober = 10; MonthNovember = 11; MonthDecember = 12;
  OneHour = 1/HoursPerDay;
  OneMinute = 1/MinsPerDay;
  OneSecond = 1/SecsPerDay;
  OneMilliSecond = 1/MSecsPerDay;
  DaysPerYear: array[Boolean] of Word = (365,366);
  DateTimeEpsilon = 1E-10;
  ApproxDaysPerYear = 365.25;
  ApproxDaysPerMonth = 30.4375;
  RecodeLeaveFieldAsIs = High(Word);
function CompareDateTime(A,B: TDateTime): Integer; external name 'ps_compare_date';
function DateTimeToUnix(const Value: TDateTime; InputIsUTC: Boolean = True): Int64; external name 'ps_date_to_unix';
function UnixToDateTime(const Seconds: Int64; ReturnUTC: Boolean = True): TDateTime; external name 'ps_unix_to_date';
function DateOf(const Value: TDateTime): TDateTime;
function TimeOf(const Value: TDateTime): TDateTime;
function Today: TDateTime;
function Yesterday: TDateTime;
function Tomorrow: TDateTime;
function IsToday(const Value: TDateTime): Boolean;
function IsSameDay(const A,B: TDateTime): Boolean;
function IsSameMonth(const A,B: TDateTime): Boolean;
function IsAM(const Value: TDateTime): Boolean;
function IsPM(const Value: TDateTime): Boolean;

function TryEncodeDateTime(Y,M,D,H,N,S,MS: Word; out Value: TDateTime): Boolean;
function EncodeDateTime(Y,M,D,H,N,S,MS: Word): TDateTime;
procedure DecodeDateTime(const Value: TDateTime; out Y,M,D,H,N,S,MS: Word);
function DaysInAMonth(Y,M: Word): Word;
function DaysInMonth(const Value: TDateTime): Word;
function DaysInAYear(Y: Word): Word;
function DaysInYear(const Value: TDateTime): Word;
function IsInLeapYear(const Value: TDateTime): Boolean;
function IsValidDate(Y,M,D: Word): Boolean;
function IsValidTime(H,N,S,MS: Word): Boolean;
function IsValidDateTime(Y,M,D,H,N,S,MS: Word): Boolean;
function IsValidDateDay(Y,Ordinal: Word): Boolean;
function TryEncodeDateDay(Y,Ordinal: Word; out Value: TDateTime): Boolean;
function EncodeDateDay(Y,Ordinal: Word): TDateTime;
procedure DecodeDateDay(const Value: TDateTime; out Y,Ordinal: Word);
function DayOfTheYear(const Value: TDateTime): Word;
function DayOfTheWeek(const Value: TDateTime): Word;

function WeeksInAYear(Y: Word): Word;
function WeeksInYear(const Value: TDateTime): Word;
function IsValidDateWeek(Y,Week,Weekday: Word): Boolean;
function TryEncodeDateWeek(Y,Week: Word; out Value: TDateTime; Weekday: Word = 1): Boolean;
function EncodeDateWeek(Y,Week: Word; Weekday: Word = 1): TDateTime;
procedure DecodeDateWeek(const Value: TDateTime; out Y,Week,Weekday: Word);
function WeekOfTheYear(const Value: TDateTime; out Y: Word): Word; overload;
function WeekOfTheYear(const Value: TDateTime): Word; overload;
function WeekOf(const Value: TDateTime): Word;

function IsValidDateMonthWeek(Y,M,Week,Weekday: Word): Boolean;
function TryEncodeDateMonthWeek(Y,M,Week,Weekday: Word; out Value: TDateTime): Boolean;
function EncodeDateMonthWeek(Y,M,Week,Weekday: Word): TDateTime;
procedure DecodeDateMonthWeek(const Value: TDateTime; out Y,M,Week,Weekday: Word);
function WeekOfTheMonth(const Value: TDateTime; out Y,M: Word): Word; overload;
function WeekOfTheMonth(const Value: TDateTime): Word; overload;
function NthDayOfWeek(const Value: TDateTime): Word;
procedure DecodeDayOfWeekInMonth(const Value: TDateTime; out Y,M,Nth,Weekday: Word);
function TryEncodeDayOfWeekInMonth(Y,M,Nth,Weekday: Word; out Value: TDateTime): Boolean;
function EncodeDayOfWeekInMonth(Y,M,Nth,Weekday: Word): TDateTime;
function PreviousDayOfWeek(Weekday: Word): Word;

function YearOf(const Value: TDateTime): Word;
function MonthOf(const Value: TDateTime): Word;
function DayOf(const Value: TDateTime): Word;
function HourOf(const Value: TDateTime): Word;
function MinuteOf(const Value: TDateTime): Word;
function SecondOf(const Value: TDateTime): Word;
function MilliSecondOf(const Value: TDateTime): Word;

function StartOfAYear(Y: Word): TDateTime;
function EndOfAYear(Y: Word): TDateTime;
function StartOfAMonth(Y,M: Word): TDateTime;
function EndOfAMonth(Y,M: Word): TDateTime;
function StartOfAWeek(Y,Week: Word; Weekday: Word = 1): TDateTime;
function EndOfAWeek(Y,Week: Word; Weekday: Word = 7): TDateTime;
function StartOfADay(Y,M,D: Word): TDateTime; overload;
function StartOfADay(Y,Ordinal: Word): TDateTime; overload;
function EndOfADay(Y,M,D: Word): TDateTime; overload;
function EndOfADay(Y,Ordinal: Word): TDateTime; overload;
function StartOfTheYear(const Value: TDateTime): TDateTime;
function EndOfTheYear(const Value: TDateTime): TDateTime;
function StartOfTheMonth(const Value: TDateTime): TDateTime;
function EndOfTheMonth(const Value: TDateTime): TDateTime;
function StartOfTheWeek(const Value: TDateTime): TDateTime;
function EndOfTheWeek(const Value: TDateTime): TDateTime;
function StartOfTheDay(const Value: TDateTime): TDateTime;
function EndOfTheDay(const Value: TDateTime): TDateTime;

function MonthOfTheYear(const Value: TDateTime): Word;
function DayOfTheMonth(const Value: TDateTime): Word;
function HourOfTheDay(const Value: TDateTime): Word;
function MinuteOfTheHour(const Value: TDateTime): Word;
function SecondOfTheMinute(const Value: TDateTime): Word;
function MilliSecondOfTheSecond(const Value: TDateTime): Word;
function MilliSecondOfTheDay(const Value: TDateTime): LongWord;
function MinuteOfTheDay(const Value: TDateTime): Word;
function SecondOfTheDay(const Value: TDateTime): LongWord;
function SecondOfTheHour(const Value: TDateTime): Word;
function MilliSecondOfTheHour(const Value: TDateTime): LongWord;
function MilliSecondOfTheMinute(const Value: TDateTime): LongWord;
function HourOfTheWeek(const Value: TDateTime): Word;
function MinuteOfTheWeek(const Value: TDateTime): Word;
function SecondOfTheWeek(const Value: TDateTime): LongWord;
function MilliSecondOfTheWeek(const Value: TDateTime): LongWord;
function HourOfTheMonth(const Value: TDateTime): Word;
function MinuteOfTheMonth(const Value: TDateTime): Word;
function SecondOfTheMonth(const Value: TDateTime): LongWord;
function MilliSecondOfTheMonth(const Value: TDateTime): LongWord;
function HourOfTheYear(const Value: TDateTime): Word;
function MinuteOfTheYear(const Value: TDateTime): LongWord;
function SecondOfTheYear(const Value: TDateTime): LongWord;
function MilliSecondOfTheYear(const Value: TDateTime): Int64;

function IncYear(const Value: TDateTime; Count: Integer = 1): TDateTime;
function IncWeek(const Value: TDateTime; Count: Integer = 1): TDateTime;
function IncDay(const Value: TDateTime; Count: Integer = 1): TDateTime; overload;
function IncDay(const Value: TDateTime; Count: Double): TDateTime; overload;
function IncHour(const Value: TDateTime; Count: Int64 = 1): TDateTime; overload;
function IncHour(const Value: TDateTime; Count: Double): TDateTime; overload;
function IncMinute(const Value: TDateTime; Count: Int64 = 1): TDateTime; overload;
function IncMinute(const Value: TDateTime; Count: Double): TDateTime; overload;
function IncSecond(const Value: TDateTime; Count: Int64 = 1): TDateTime; overload;
function IncSecond(const Value: TDateTime; Count: Double): TDateTime; overload;
function IncMilliSecond(const Value: TDateTime; Count: Int64 = 1): TDateTime; overload;
function IncMilliSecond(const Value: TDateTime; Count: Double): TDateTime; overload;

procedure PeriodBetween(const A,B: TDateTime; out Years,Months,Days: Word);
function YearsBetween(const A,B: TDateTime; Exact: Boolean = False): Integer;
function MonthsBetween(const A,B: TDateTime; Exact: Boolean = False): Integer;
function YearSpan(const A,B: TDateTime): Double;
function WithinPastYears(const A,B: TDateTime; Count: Integer): Boolean;
function MonthSpan(const A,B: TDateTime): Double;
function WithinPastMonths(const A,B: TDateTime; Count: Integer): Boolean;
function WeekSpan(const A,B: TDateTime): Double;
function WeeksBetween(const A,B: TDateTime): Integer;
function WithinPastWeeks(const A,B: TDateTime; Count: Integer): Boolean;
function DaySpan(const A,B: TDateTime): Double;
function DaysBetween(const A,B: TDateTime): Integer;
function WithinPastDays(const A,B: TDateTime; Count: Integer): Boolean;
function HourSpan(const A,B: TDateTime): Double;
function HoursBetween(const A,B: TDateTime): Int64;
function WithinPastHours(const A,B: TDateTime; Count: Int64): Boolean;
function MinuteSpan(const A,B: TDateTime): Double;
function MinutesBetween(const A,B: TDateTime): Int64;
function WithinPastMinutes(const A,B: TDateTime; Count: Int64): Boolean;
function SecondSpan(const A,B: TDateTime): Double;
function SecondsBetween(const A,B: TDateTime): Int64;
function WithinPastSeconds(const A,B: TDateTime; Count: Int64): Boolean;
function MilliSecondSpan(const A,B: TDateTime): Double;
function MilliSecondsBetween(const A,B: TDateTime): Int64;
function WithinPastMilliSeconds(const A,B: TDateTime; Count: Int64): Boolean;

function SameDateTime(const A,B: TDateTime): Boolean;
function SameDate(const A,B: TDateTime): Boolean;
function SameTime(const A,B: TDateTime): Boolean;
function CompareDate(const A,B: TDateTime): Integer;
function CompareTime(const A,B: TDateTime): Integer;
function DateTimeInRange(Value,First,Last: TDateTime; Inclusive: Boolean = True): Boolean;
function DateInRange(Value,First,Last: TDate; Inclusive: Boolean = True): Boolean;
function TimeInRange(Value,First,Last: TTime; Inclusive: Boolean = True): Boolean;

function TryRecodeDateTime(const Value: TDateTime; Y,M,D,H,N,S,MS: Word; out Changed: TDateTime): Boolean;
function RecodeDateTime(const Value: TDateTime; Y,M,D,H,N,S,MS: Word): TDateTime;
function RecodeDate(const Value: TDateTime; Y,M,D: Word): TDateTime;
function RecodeTime(const Value: TDateTime; H,N,S,MS: Word): TDateTime;
function RecodeYear(const Value: TDateTime; Field: Word): TDateTime;
function RecodeMonth(const Value: TDateTime; Field: Word): TDateTime;
function RecodeDay(const Value: TDateTime; Field: Word): TDateTime;
function RecodeHour(const Value: TDateTime; Field: Word): TDateTime;
function RecodeMinute(const Value: TDateTime; Field: Word): TDateTime;
function RecodeSecond(const Value: TDateTime; Field: Word): TDateTime;
function RecodeMilliSecond(const Value: TDateTime; Field: Word): TDateTime;

function UniversalTimeToLocal(Value: TDateTime; Offset: Integer): TDateTime; overload;
function UniversalTimeToLocal(Value: TDateTime): TDateTime; overload;
function LocalTimeToUniversal(Value: TDateTime; Offset: Integer): TDateTime; overload;
function LocalTimeToUniversal(Value: TDateTime): TDateTime; overload;

function ScanDateTime(const Pattern,Text: string; StartPos: Integer = 1): TDateTime; overload;
function ScanDateTime(const Pattern,Text: string; const Settings: TFormatSettings; StartPos: Integer = 1): TDateTime; overload;
function DateToISO8601(const Value: TDateTime; InputIsUTC: Boolean = True): string;
function TryISOStrToDate(const Text: string; out Value: TDateTime): Boolean;
function TryISOStrToTime(const Text: string; out Value: TDateTime): Boolean;
function TryISOStrToDateTime(const Text: string; out Value: TDateTime): Boolean;
function TryISOTZStrToTZOffset(const Text: string; out Offset: Integer): Boolean;
function TryISO8601ToDate(const Text: string; out Value: TDateTime; out OffsetHours: Double; ReturnUTC: Boolean = True): Boolean; overload;
function TryISO8601ToDate(const Text: string; out Value: TDateTime; ReturnUTC: Boolean = True): Boolean; overload;
function ISO8601ToDate(const Text: string; ReturnUTC: Boolean = True): TDateTime;
function ISO8601ToDateDef(const Text: string; Default: TDateTime; ReturnUTC: Boolean = True): TDateTime;

implementation
function DateOf(const Value: TDateTime): TDateTime;
begin Result := Trunc(Value) end;
function TimeOf(const Value: TDateTime): TDateTime;
begin Result := Frac(Value) end;
function Today: TDateTime;
begin Result := Date end;
function Yesterday: TDateTime;
begin Result := Date-1 end;
function Tomorrow: TDateTime;
begin Result := Date+1 end;
function IsToday(const Value: TDateTime): Boolean;
begin Result := DateOf(Value)=Date end;
function IsSameDay(const A,B: TDateTime): Boolean;
begin Result := DateOf(A)=DateOf(B) end;
function IsSameMonth(const A,B: TDateTime): Boolean;
begin Result := StartOfTheMonth(A)=StartOfTheMonth(B) end;
function IsAM(const Value: TDateTime): Boolean;
begin Result := HourOf(Value)<12 end;
function IsPM(const Value: TDateTime): Boolean;
begin Result := HourOf(Value)>=12 end;

function TryEncodeDateTime(Y,M,D,H,N,S,MS: Word; out Value: TDateTime): Boolean;
var T: TDateTime;
begin
  Result := TryEncodeDate(Y,M,D,Value) and TryEncodeTime(H,N,S,MS,T);
  if Result then Value := ComposeDateTime(Value,T)
end;
function EncodeDateTime(Y,M,D,H,N,S,MS: Word): TDateTime;
begin
  if not TryEncodeDateTime(Y,M,D,H,N,S,MS,Result) then raise EConvertError.Create('Invalid date or time')
end;
procedure DecodeDateTime(const Value: TDateTime; out Y,M,D,H,N,S,MS: Word);
begin
  DecodeDate(Value,Y,M,D);
  DecodeTime(Value,H,N,S,MS)
end;
function DaysInAMonth(Y,M: Word): Word;
begin
  if (M<1) or (M>12) then raise EConvertError.Create('Invalid month');
  Result := MonthDays[IsLeapYear(Y)][M]
end;
function DaysInMonth(const Value: TDateTime): Word;
var Y,M,D: Word;
begin DecodeDate(Value,Y,M,D); Result := DaysInAMonth(Y,M) end;
function DaysInAYear(Y: Word): Word;
begin Result := DaysPerYear[IsLeapYear(Y)] end;
function DaysInYear(const Value: TDateTime): Word;
begin Result := DaysInAYear(YearOf(Value)) end;
function IsInLeapYear(const Value: TDateTime): Boolean;
begin Result := IsLeapYear(YearOf(Value)) end;
function IsValidDate(Y,M,D: Word): Boolean;
begin Result := (Y>=1) and (Y<=9999) and (M>=1) and (M<=12) and (D>=1) and (D<=DaysInAMonth(Y,M)) end;
function IsValidTime(H,N,S,MS: Word): Boolean;
begin
  // FPC accepts 24:00 as a boundary here, but TryEncodeTime requires a clock time.
  Result := ((H<24) and (N<60) and (S<60) and (MS<1000)) or
            ((H=24) and (N=0) and (S=0) and (MS=0))
end;
function IsValidDateTime(Y,M,D,H,N,S,MS: Word): Boolean;
begin Result := IsValidDate(Y,M,D) and IsValidTime(H,N,S,MS) end;
function IsValidDateDay(Y,Ordinal: Word): Boolean;
begin Result := (Y>=1) and (Y<=9999) and (Ordinal>=1) and (Ordinal<=DaysInAYear(Y)) end;
function TryEncodeDateDay(Y,Ordinal: Word; out Value: TDateTime): Boolean;
begin
  Result := IsValidDateDay(Y,Ordinal);
  if Result then Value := StartOfAYear(Y)+Ordinal-1
end;
function EncodeDateDay(Y,Ordinal: Word): TDateTime;
begin
  if not TryEncodeDateDay(Y,Ordinal,Result) then raise EConvertError.Create('Invalid day of year')
end;
procedure DecodeDateDay(const Value: TDateTime; out Y,Ordinal: Word);
begin Y := YearOf(Value); Ordinal := Trunc(Value)-Trunc(StartOfAYear(Y))+1 end;
function DayOfTheYear(const Value: TDateTime): Word;
var Y: Word;
begin DecodeDateDay(Value,Y,Result) end;
function DayOfTheWeek(const Value: TDateTime): Word;
begin Result := (DayOfWeek(Value)+5) mod 7+1 end;

function WeeksInAYear(Y: Word): Word;
var First: Word;
begin
  First := DayOfTheWeek(StartOfAYear(Y));
  Result := 52;
  if (First=DayThursday) or ((First=DayWednesday) and IsLeapYear(Y)) then Inc(Result)
end;
function WeeksInYear(const Value: TDateTime): Word;
begin Result := WeeksInAYear(YearOf(Value)) end;
function IsValidDateWeek(Y,Week,Weekday: Word): Boolean;
begin
  Result := (Y>=1) and (Y<=9999) and (Weekday>=1) and (Weekday<=7) and
            (Week>=1) and (Week<=WeeksInAYear(Y))
end;

// ISO weeks belong to the year of their Thursday. Week 1 contains January 4.
function FirstMonday(Y,M: Word): TDateTime;
begin Result := StartOfTheWeek(EncodeDate(Y,M,4)) end;
function TryEncodeDateWeek(Y,Week: Word; out Value: TDateTime; Weekday: Word): Boolean;
begin
  Result := IsValidDateWeek(Y,Week,Weekday);
  if Result then Value := FirstMonday(Y,1)+(Week-1)*7+Weekday-1
end;
function EncodeDateWeek(Y,Week: Word; Weekday: Word): TDateTime;
begin
  if not TryEncodeDateWeek(Y,Week,Result,Weekday) then raise EConvertError.Create('Invalid ISO week date')
end;
procedure DecodeDateWeek(const Value: TDateTime; out Y,Week,Weekday: Word);
var Monday: TDateTime;
begin
  Weekday := DayOfTheWeek(Value);
  Monday := DateOf(Value)-Weekday+1;
  Y := YearOf(Monday+3);
  Week := Trunc(Monday-FirstMonday(Y,1)) div 7+1
end;
function WeekOfTheYear(const Value: TDateTime; out Y: Word): Word;
var Weekday: Word;
begin DecodeDateWeek(Value,Y,Result,Weekday) end;
function WeekOfTheYear(const Value: TDateTime): Word;
var Y: Word;
begin Result := WeekOfTheYear(Value,Y) end;
function WeekOf(const Value: TDateTime): Word;
begin Result := WeekOfTheYear(Value) end;

function IsValidDateMonthWeek(Y,M,Week,Weekday: Word): Boolean;
begin
  Result := (Y>=1) and (Y<=9999) and (M>=1) and (M<=12) and (Week>=1) and (Week<=5)
            and (Weekday>=1) and (Weekday<=7)
end;
function TryEncodeDateMonthWeek(Y,M,Week,Weekday: Word; out Value: TDateTime): Boolean;
begin
  Result := IsValidDateMonthWeek(Y,M,Week,Weekday);
  if Result then Value := FirstMonday(Y,M)+(Week-1)*7+Weekday-1
end;
function EncodeDateMonthWeek(Y,M,Week,Weekday: Word): TDateTime;
begin
  if not TryEncodeDateMonthWeek(Y,M,Week,Weekday,Result) then raise EConvertError.Create('Invalid week of month')
end;
procedure DecodeDateMonthWeek(const Value: TDateTime; out Y,M,Week,Weekday: Word);
var D: Word;
begin
  Weekday := DayOfTheWeek(Value);
  DecodeDate(DateOf(Value)+4-Weekday,Y,M,D);
  Week := (D-1) div 7+1
end;
function WeekOfTheMonth(const Value: TDateTime; out Y,M: Word): Word;
var Weekday: Word;
begin DecodeDateMonthWeek(Value,Y,M,Result,Weekday) end;
function WeekOfTheMonth(const Value: TDateTime): Word;
var Y,M: Word;
begin Result := WeekOfTheMonth(Value,Y,M) end;
function NthDayOfWeek(const Value: TDateTime): Word;
begin Result := (DayOf(Value)-1) div 7+1 end;
procedure DecodeDayOfWeekInMonth(const Value: TDateTime; out Y,M,Nth,Weekday: Word);
var D: Word;
begin
  DecodeDate(Value,Y,M,D);
  Nth := (D-1) div 7+1;
  Weekday := DayOfTheWeek(Value)
end;
function TryEncodeDayOfWeekInMonth(Y,M,Nth,Weekday: Word; out Value: TDateTime): Boolean;
var D: Word;
begin
  if not IsValidDateMonthWeek(Y,M,Nth,Weekday) then Exit(False);
  D := (Weekday+7-DayOfTheWeek(StartOfAMonth(Y,M))) mod 7+1+(Nth-1)*7;
  Result := TryEncodeDate(Y,M,D,Value)
end;
function EncodeDayOfWeekInMonth(Y,M,Nth,Weekday: Word): TDateTime;
begin
  if not TryEncodeDayOfWeekInMonth(Y,M,Nth,Weekday,Result) then raise EConvertError.Create('Invalid weekday in month')
end;
function PreviousDayOfWeek(Weekday: Word): Word;
begin
  if (Weekday<1) or (Weekday>7) then raise EConvertError.Create('Invalid weekday');
  Result := (Weekday+5) mod 7+1
end;

function YearOf(const Value: TDateTime): Word;
var M,D: Word;
begin DecodeDate(Value,Result,M,D) end;
function MonthOf(const Value: TDateTime): Word;
var Y,D: Word;
begin DecodeDate(Value,Y,Result,D) end;
function DayOf(const Value: TDateTime): Word;
var Y,M: Word;
begin DecodeDate(Value,Y,M,Result) end;
function HourOf(const Value: TDateTime): Word;
var N,S,MS: Word;
begin DecodeTime(Value,Result,N,S,MS) end;
function MinuteOf(const Value: TDateTime): Word;
var H,S,MS: Word;
begin DecodeTime(Value,H,Result,S,MS) end;
function SecondOf(const Value: TDateTime): Word;
var H,N,MS: Word;
begin DecodeTime(Value,H,N,Result,MS) end;
function MilliSecondOf(const Value: TDateTime): Word;
var H,N,S: Word;
begin DecodeTime(Value,H,N,S,Result) end;

function StartOfAYear(Y: Word): TDateTime;
begin Result := EncodeDate(Y,1,1) end;
function EndOfAYear(Y: Word): TDateTime;
begin Result := EndOfADay(Y,12,31) end;
function StartOfAMonth(Y,M: Word): TDateTime;
begin Result := EncodeDate(Y,M,1) end;
function EndOfAMonth(Y,M: Word): TDateTime;
begin Result := EndOfADay(Y,M,DaysInAMonth(Y,M)) end;
function StartOfAWeek(Y,Week: Word; Weekday: Word): TDateTime;
begin Result := EncodeDateWeek(Y,Week,Weekday) end;
function EndOfAWeek(Y,Week: Word; Weekday: Word): TDateTime;
begin Result := EndOfTheDay(EncodeDateWeek(Y,Week,Weekday)) end;
function StartOfADay(Y,M,D: Word): TDateTime;
begin Result := EncodeDate(Y,M,D) end;
function StartOfADay(Y,Ordinal: Word): TDateTime;
begin Result := EncodeDateDay(Y,Ordinal) end;
function EndOfADay(Y,M,D: Word): TDateTime;
begin Result := EncodeDateTime(Y,M,D,23,59,59,999) end;
function EndOfADay(Y,Ordinal: Word): TDateTime;
begin Result := EndOfTheDay(EncodeDateDay(Y,Ordinal)) end;
function StartOfTheYear(const Value: TDateTime): TDateTime;
begin Result := StartOfAYear(YearOf(Value)) end;
function EndOfTheYear(const Value: TDateTime): TDateTime;
begin Result := EndOfAYear(YearOf(Value)) end;
function StartOfTheMonth(const Value: TDateTime): TDateTime;
begin Result := DateOf(Value)-DayOf(Value)+1 end;
function EndOfTheMonth(const Value: TDateTime): TDateTime;
begin Result := EndOfTheDay(StartOfTheMonth(Value)+DaysInMonth(Value)-1) end;
function StartOfTheWeek(const Value: TDateTime): TDateTime;
begin Result := DateOf(Value)-DayOfTheWeek(Value)+1 end;
function EndOfTheWeek(const Value: TDateTime): TDateTime;
begin Result := EndOfTheDay(StartOfTheWeek(Value)+6) end;
function StartOfTheDay(const Value: TDateTime): TDateTime;
begin Result := DateOf(Value) end;
function EndOfTheDay(const Value: TDateTime): TDateTime;
begin Result := ComposeDateTime(Value,1-OneMilliSecond) end;

function MonthOfTheYear(const Value: TDateTime): Word;
begin Result := MonthOf(Value) end;
function DayOfTheMonth(const Value: TDateTime): Word;
begin Result := DayOf(Value) end;
function HourOfTheDay(const Value: TDateTime): Word;
begin Result := HourOf(Value) end;
function MinuteOfTheHour(const Value: TDateTime): Word;
begin Result := MinuteOf(Value) end;
function SecondOfTheMinute(const Value: TDateTime): Word;
begin Result := SecondOf(Value) end;
function MilliSecondOfTheSecond(const Value: TDateTime): Word;
begin Result := MilliSecondOf(Value) end;
function MilliSecondOfTheDay(const Value: TDateTime): LongWord;
var H,N,S,MS: Word;
begin
  DecodeTime(Value,H,N,S,MS);
  Result := ((H*60+N)*60+S)*1000+MS
end;
function MinuteOfTheDay(const Value: TDateTime): Word;
begin Result := MilliSecondOfTheDay(Value) div 60000 end;
function SecondOfTheDay(const Value: TDateTime): LongWord;
begin Result := MilliSecondOfTheDay(Value) div 1000 end;
function SecondOfTheHour(const Value: TDateTime): Word;
begin Result := SecondOfTheDay(Value) mod 3600 end;
function MilliSecondOfTheHour(const Value: TDateTime): LongWord;
begin Result := MilliSecondOfTheDay(Value) mod 3600000 end;
function MilliSecondOfTheMinute(const Value: TDateTime): LongWord;
begin Result := MilliSecondOfTheDay(Value) mod 60000 end;
function HourOfTheWeek(const Value: TDateTime): Word;
begin Result := (DayOfTheWeek(Value)-1)*24+HourOfTheDay(Value) end;
function MinuteOfTheWeek(const Value: TDateTime): Word;
begin Result := (DayOfTheWeek(Value)-1)*MinsPerDay+MinuteOfTheDay(Value) end;
function SecondOfTheWeek(const Value: TDateTime): LongWord;
begin Result := (DayOfTheWeek(Value)-1)*SecsPerDay+SecondOfTheDay(Value) end;
function MilliSecondOfTheWeek(const Value: TDateTime): LongWord;
begin Result := Int64(DayOfTheWeek(Value)-1)*MSecsPerDay+MilliSecondOfTheDay(Value) end;
function HourOfTheMonth(const Value: TDateTime): Word;
begin Result := (DayOfTheMonth(Value)-1)*24+HourOfTheDay(Value) end;
function MinuteOfTheMonth(const Value: TDateTime): Word;
begin Result := (DayOfTheMonth(Value)-1)*MinsPerDay+MinuteOfTheDay(Value) end;
function SecondOfTheMonth(const Value: TDateTime): LongWord;
begin Result := (DayOfTheMonth(Value)-1)*SecsPerDay+SecondOfTheDay(Value) end;
function MilliSecondOfTheMonth(const Value: TDateTime): LongWord;
begin Result := Int64(DayOfTheMonth(Value)-1)*MSecsPerDay+MilliSecondOfTheDay(Value) end;
function HourOfTheYear(const Value: TDateTime): Word;
begin Result := (DayOfTheYear(Value)-1)*24+HourOfTheDay(Value) end;
function MinuteOfTheYear(const Value: TDateTime): LongWord;
begin Result := (DayOfTheYear(Value)-1)*MinsPerDay+MinuteOfTheDay(Value) end;
function SecondOfTheYear(const Value: TDateTime): LongWord;
begin Result := (DayOfTheYear(Value)-1)*SecsPerDay+SecondOfTheDay(Value) end;
function MilliSecondOfTheYear(const Value: TDateTime): Int64;
begin Result := Int64(DayOfTheYear(Value)-1)*MSecsPerDay+MilliSecondOfTheDay(Value) end;

// Negative TDateTime values encode time as an absolute fraction.
// Convert to continuous days for arithmetic across midnight.
function LinearDate(Value: TDateTime): Double;
begin Result := Trunc(Value)+Abs(Frac(Value)) end;
function CivilDate(Days: Double): TDateTime;
var Midnight: Int64;
begin
  if Days>=0 then Exit(Days);
  // Avoid a one-day error from rounding at midnight.
  Midnight := Round(Days);
  if Abs(Days-Midnight)<DateTimeEpsilon then Exit(Midnight);
  Midnight := Trunc(Days);
  Dec(Midnight);
  Result := Midnight-(Days-Midnight)
end;

function IncYear(const Value: TDateTime; Count: Integer): TDateTime;
begin
  if (Count < -9998) or (Count > 9998) then raise EConvertError.Create('Invalid year');
  Result := IncMonth(Value,Count*12)
end;
function IncWeek(const Value: TDateTime; Count: Integer): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count*7.0) end;
function IncDay(const Value: TDateTime; Count: Integer): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count) end;
function IncDay(const Value: TDateTime; Count: Double): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count) end;
function IncHour(const Value: TDateTime; Count: Int64): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/HoursPerDay) end;
function IncHour(const Value: TDateTime; Count: Double): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/HoursPerDay) end;
function IncMinute(const Value: TDateTime; Count: Int64): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/MinsPerDay) end;
function IncMinute(const Value: TDateTime; Count: Double): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/MinsPerDay) end;
function IncSecond(const Value: TDateTime; Count: Int64): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/SecsPerDay) end;
function IncSecond(const Value: TDateTime; Count: Double): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/SecsPerDay) end;
function IncMilliSecond(const Value: TDateTime; Count: Int64): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/MSecsPerDay) end;
function IncMilliSecond(const Value: TDateTime; Count: Double): TDateTime;
begin Result := CivilDate(LinearDate(Value)+Count/MSecsPerDay) end;

procedure PeriodBetween(const A,B: TDateTime; out Years,Months,Days: Word);
var Y1,M1,D1,Y2,M2,D2: Word; Count: Integer;
begin
  if DateOf(A)>DateOf(B) then begin
    DecodeDate(B,Y1,M1,D1);
    DecodeDate(A,Y2,M2,D2)
  end else begin
    DecodeDate(A,Y1,M1,D1);
    DecodeDate(B,Y2,M2,D2)
  end;
  Count := (Y2-Y1)*12+M2-M1;
  if D2<D1 then begin
    Dec(Count);
    Inc(D2,DaysInAMonth(Y1,M1))
  end;
  Years := Count div 12;
  Months := Count mod 12;
  Days := D2-D1
end;
function YearsBetween(const A,B: TDateTime; Exact: Boolean): Integer;
var Y,M,D: Word;
begin
  if not Exact then Exit(Trunc((DaySpan(A,B)+OneMilliSecond/2)/ApproxDaysPerYear));
  PeriodBetween(A,B,Y,M,D);
  Result := Y
end;
function MonthsBetween(const A,B: TDateTime; Exact: Boolean): Integer;
var Y,M,D: Word;
begin
  if not Exact then Exit(Trunc((DaySpan(A,B)+OneMilliSecond/2)/ApproxDaysPerMonth));
  PeriodBetween(A,B,Y,M,D);
  Result := Y*12+M
end;
function YearSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)/ApproxDaysPerYear end;
function WithinPastYears(const A,B: TDateTime; Count: Integer): Boolean;
begin Result := YearsBetween(A,B)<=Count end;
function MonthSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)/ApproxDaysPerMonth end;
function WithinPastMonths(const A,B: TDateTime; Count: Integer): Boolean;
begin Result := MonthsBetween(A,B)<=Count end;
function WeekSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)/7 end;
function WeeksBetween(const A,B: TDateTime): Integer;
begin Result := DaysBetween(A,B) div 7 end;
function WithinPastWeeks(const A,B: TDateTime; Count: Integer): Boolean;
begin Result := WeeksBetween(A,B)<=Count end;
function DaySpan(const A,B: TDateTime): Double;
begin Result := Abs(LinearDate(A)-LinearDate(B)) end;
function DaysBetween(const A,B: TDateTime): Integer;
begin Result := MilliSecondsBetween(A,B) div MSecsPerDay end;
function WithinPastDays(const A,B: TDateTime; Count: Integer): Boolean;
begin Result := DaysBetween(A,B)<=Count end;
function HourSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)*HoursPerDay end;
function HoursBetween(const A,B: TDateTime): Int64;
begin Result := MilliSecondsBetween(A,B) div 3600000 end;
function WithinPastHours(const A,B: TDateTime; Count: Int64): Boolean;
begin Result := HoursBetween(A,B)<=Count end;
function MinuteSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)*MinsPerDay end;
function MinutesBetween(const A,B: TDateTime): Int64;
begin Result := MilliSecondsBetween(A,B) div 60000 end;
function WithinPastMinutes(const A,B: TDateTime; Count: Int64): Boolean;
begin Result := MinutesBetween(A,B)<=Count end;
function SecondSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)*SecsPerDay end;
function SecondsBetween(const A,B: TDateTime): Int64;
begin Result := MilliSecondsBetween(A,B) div 1000 end;
function WithinPastSeconds(const A,B: TDateTime; Count: Int64): Boolean;
begin Result := SecondsBetween(A,B)<=Count end;
function MilliSecondSpan(const A,B: TDateTime): Double;
begin Result := DaySpan(A,B)*MSecsPerDay end;
function MilliSecondsBetween(const A,B: TDateTime): Int64;
begin Result := Round(MilliSecondSpan(A,B)) end;
function WithinPastMilliSeconds(const A,B: TDateTime; Count: Int64): Boolean;
begin Result := MilliSecondsBetween(A,B)<=Count end;

function SameDateTime(const A,B: TDateTime): Boolean;
begin Result := CompareDateTime(A,B)=0 end;
function SameDate(const A,B: TDateTime): Boolean;
begin Result := IsSameDay(A,B) end;
function SameTime(const A,B: TDateTime): Boolean;
begin Result := Frac(Abs(A-B))<OneMilliSecond end;
function CompareDate(const A,B: TDateTime): Integer;
begin Result := CompareDateTime(DateOf(A),DateOf(B)) end;
function CompareTime(const A,B: TDateTime): Integer;
begin
  if SameTime(A,B) then Result := 0
  else if TimeOf(A)<TimeOf(B) then Result := -1
  else Result := 1
end;
function DateTimeInRange(Value,First,Last: TDateTime; Inclusive: Boolean): Boolean;
begin
  if Inclusive then Result := (First<=Value) and (Value<=Last)
  else Result := (First<Value) and (Value<Last)
end;
function DateInRange(Value,First,Last: TDate; Inclusive: Boolean): Boolean;
begin Result := DateTimeInRange(DateOf(Value),DateOf(First),DateOf(Last),Inclusive) end;
function TimeInRange(Value,First,Last: TTime; Inclusive: Boolean): Boolean;
begin
  First := TimeOf(First);
  Last := TimeOf(Last);
  Value := TimeOf(Value);
  if First<=Last then Result := DateTimeInRange(Value,First,Last,Inclusive)
  else Result := not DateTimeInRange(Value,Last,First,not Inclusive)
end;

function TryRecodeDateTime(const Value: TDateTime; Y,M,D,H,N,S,MS: Word; out Changed: TDateTime): Boolean;
var Year,Month,Day,Hour,Minute,Second,MilliSecond: Word;
begin
  DecodeDateTime(Value,Year,Month,Day,Hour,Minute,Second,MilliSecond);
  if Y=RecodeLeaveFieldAsIs then Y := Year;
  if M=RecodeLeaveFieldAsIs then M := Month;
  if D=RecodeLeaveFieldAsIs then D := Day;
  if H=RecodeLeaveFieldAsIs then H := Hour;
  if N=RecodeLeaveFieldAsIs then N := Minute;
  if S=RecodeLeaveFieldAsIs then S := Second;
  if MS=RecodeLeaveFieldAsIs then MS := MilliSecond;
  Result := TryEncodeDateTime(Y,M,D,H,N,S,MS,Changed)
end;
function RecodeDateTime(const Value: TDateTime; Y,M,D,H,N,S,MS: Word): TDateTime;
begin
  if not TryRecodeDateTime(Value,Y,M,D,H,N,S,MS,Result) then raise EConvertError.Create('Invalid date or time')
end;
const Keep = RecodeLeaveFieldAsIs;
function RecodeDate(const Value: TDateTime; Y,M,D: Word): TDateTime;
begin Result := RecodeDateTime(Value,Y,M,D,Keep,Keep,Keep,Keep) end;
function RecodeTime(const Value: TDateTime; H,N,S,MS: Word): TDateTime;
begin Result := RecodeDateTime(Value,Keep,Keep,Keep,H,N,S,MS) end;
function RecodeYear(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeDate(Value,Field,Keep,Keep) end;
function RecodeMonth(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeDate(Value,Keep,Field,Keep) end;
function RecodeDay(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeDate(Value,Keep,Keep,Field) end;
function RecodeHour(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeTime(Value,Field,Keep,Keep,Keep) end;
function RecodeMinute(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeTime(Value,Keep,Field,Keep,Keep) end;
function RecodeSecond(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeTime(Value,Keep,Keep,Field,Keep) end;
function RecodeMilliSecond(const Value: TDateTime; Field: Word): TDateTime;
begin Result := RecodeTime(Value,Keep,Keep,Keep,Field) end;

function UniversalTimeToLocal(Value: TDateTime; Offset: Integer): TDateTime;
begin Result := IncMinute(Value,Offset) end;
function UniversalTimeToLocal(Value: TDateTime): TDateTime;
begin Result := IncMilliSecond(UnixToDateTime(DateTimeToUnix(Value),False),MilliSecondOf(Value)) end;
function LocalTimeToUniversal(Value: TDateTime; Offset: Integer): TDateTime;
begin Result := IncMinute(Value,-Int64(Offset)) end;
function LocalTimeToUniversal(Value: TDateTime): TDateTime;
begin Result := IncMilliSecond(UnixToDateTime(DateTimeToUnix(Value,False)),MilliSecondOf(Value)) end;

function ScanDateTime(const Pattern,Text: string; StartPos: Integer): TDateTime;
begin Result := ScanDateTime(Pattern,Text,DefaultFormatSettings,StartPos) end;

function ScanDateTime(const Pattern,Text: string; const Settings: TFormatSettings; StartPos: Integer): TDateTime;
var
  P,Y,M,D,H,N,S,MS,HalfDay: Integer;
  HasDate: Boolean;

  procedure Mismatch;
  begin raise EConvertError.CreateFmt('Invalid date or time at position %d',[P]) end;

  procedure Literal(C: Char);
  begin
    if (P > Length(Text)) or (Text[P] <> C) then Mismatch;
    Inc(P)
  end;

  function Number(Width: Integer): Integer;
  var First: Integer;
  begin
    First := P;
    Result := 0;
    while (P-First < Width) and (P <= Length(Text)) and (Text[P] in ['0'..'9']) do begin
      Result := Result * 10 + Ord(Text[P]) - Ord('0');
      Inc(P)
    end;
    if P = First then Mismatch
  end;

  function Named(const Names: array of string): Integer;
  var I: Integer;
  begin
    for I := 0 to High(Names) do
      if (Names[I] <> '') and SameText(Copy(Text,P,Length(Names[I])),Names[I]) then begin
        Inc(P,Length(Names[I]));
        Exit(I+1)
      end;
    Mismatch
  end;

  procedure Scan(const Fmt: string; Depth: Integer);
  var I,First,Width,Base: Integer; Key,Quote: Char; AfterHour: Boolean;
  begin
    if Depth > 8 then Mismatch;
    I := 1;
    AfterHour := False;
    while I <= Length(Fmt) do begin
      First := I;
      Key := UpCase(Fmt[I]);
      Inc(I);
      if Key in ['Y','D','M','H','N','S','Z','T'] then
        while (I <= Length(Fmt)) and (UpCase(Fmt[I]) = Key) do Inc(I);
      Width := I-First;
      if (Key = 'M') and AfterHour and (Width <= 2) then Key := 'N';
      if Key <> ':' then AfterHour := Key = 'H';
      case Key of
        'Y': begin
          HasDate := True;
          if Width <= 2 then begin
            Base := YearOf(Date) - Settings.TwoDigitYearCenturyWindow;
            Y := Base div 100 * 100 + Number(2);
            if (Settings.TwoDigitYearCenturyWindow > 0) and (Y < Base) then Inc(Y,100)
          end else if Width = 3 then Y := Number(3)
          else Y := Number(4)
        end;
        'M': begin
          HasDate := True;
          if Width < 3 then M := Number(2)
          else if Width = 3 then M := Named(Settings.ShortMonthNames)
          else M := Named(Settings.LongMonthNames)
        end;
        'D': case Width of
          1,2: begin HasDate := True; D := Number(2) end;
          3: Named(Settings.ShortDayNames);
          4: Named(Settings.LongDayNames);
          5: Scan(Settings.ShortDateFormat,Depth+1)
          else Scan(Settings.LongDateFormat,Depth+1)
        end;
        'H': H := Number(2);
        'N': N := Number(2);
        'S': S := Number(2);
        'Z': MS := Number(3);
        'A': begin
          if SameText(Copy(Fmt,First,5),'am/pm') then begin
            HalfDay := Named(['AM','PM']);
            Inc(I,4)
          end else if SameText(Copy(Fmt,First,4),'ampm') then begin
            HalfDay := Named([Settings.TimeAMString,Settings.TimePMString]);
            Inc(I,3)
          end else if SameText(Copy(Fmt,First,3),'a/p') then begin
            HalfDay := Named(['A','P']);
            Inc(I,2)
          end else Literal(Fmt[First])
        end;
        'T': if Width = 1 then Scan(Settings.ShortTimeFormat,Depth+1)
             else Scan(Settings.LongTimeFormat,Depth+1);
        'C': begin
          Scan(Settings.ShortDateFormat,Depth+1);
          while (P <= Length(Text)) and (Text[P] = ' ') do Inc(P);
          if P <= Length(Text) then Scan(Settings.LongTimeFormat,Depth+1)
        end;
        '/': Literal(Settings.DateSeparator);
        ':': Literal(Settings.TimeSeparator);
        '?': begin if P > Length(Text) then Mismatch; Inc(P) end;
        #9: while (P <= Length(Text)) and (Text[P] = ' ') do Inc(P);
        '"','''': begin
          Quote := Key;
          while (I <= Length(Fmt)) and (Fmt[I] <> Quote) do begin
            Literal(Fmt[I]);
            Inc(I)
          end;
          if I > Length(Fmt) then Mismatch;
          Inc(I)
        end
        else Literal(Fmt[First])
      end
    end
  end;

begin
  P := StartPos;
  if P < 1 then Mismatch;
  HasDate := False;
  Y := -1; M := 1; D := 1;
  H := 0; N := 0; S := 0; MS := 0; HalfDay := 0;
  Scan(Pattern,0);
  if HalfDay <> 0 then begin
    if H > 12 then Mismatch;
    if (HalfDay = 1) and (H = 12) then H := 0;
    if (HalfDay = 2) and (H > 0) and (H < 12) then Inc(H,12)
  end;
  Result := 0;
  if HasDate then begin
    if Y < 0 then Y := YearOf(Date);
    Result := EncodeDate(Y,M,D)
  end;
  { ScanDateTime accepts elapsed hours and normalizes overflowing time fields. }
  Result := Result + (((H*60+N)*60+S)*1000+MS)/MSecsPerDay
end;

function DateToISO8601(const Value: TDateTime; InputIsUTC: Boolean): string;
var Offset: Integer;
begin
  Result := FormatDateTime('yyyy-mm-dd"T"hh:nn:ss.zzz',Value);
  Offset := 0;
  if not InputIsUTC then Offset := (DateTimeToUnix(Value)-DateTimeToUnix(Value,False)) div 60;
  if Offset=0 then Result := Result+'Z'
  else begin
    if Offset<0 then Result := Result+'-' else Result := Result+'+';
    Result := Result+FormatDateTime('hh:nn',Abs(Offset)/MinsPerDay)
  end
end;

// Read fixed-width ASCII fields without accepting signs or locale separators.
function ReadDigits(const Text: string; var I: Integer; Count: Integer; out Field: Word): Boolean;
begin
  Field := 0;
  while Count>0 do begin
    if (I>Length(Text)) or (Text[I]<'0') or (Text[I]>'9') then Exit(False);
    Field := Field*10+Ord(Text[I])-Ord('0');
    Inc(I);
    Dec(Count)
  end;
  Result := True
end;
function TryISOStrToDate(const Text: string; out Value: TDateTime): Boolean;
var Y,M,D: Word; I: Integer; ExtendedForm: Boolean;
begin
  I := 1;
  if not ReadDigits(Text,I,4,Y) then Exit(False);
  M := 1; D := 1;
  if I<=Length(Text) then begin
    ExtendedForm := Text[I] in ['-','/','.'];
    if ExtendedForm then Inc(I)
    else if Length(Text)<>8 then Exit(False);
    if not ReadDigits(Text,I,2,M) then Exit(False);
    if I<=Length(Text) then begin
      if ExtendedForm then begin
        if not (Text[I] in ['-','/','.']) then Exit(False);
        Inc(I)
      end;
      if not ReadDigits(Text,I,2,D) then Exit(False)
    end
  end;
  Result := (I>Length(Text)) and TryEncodeDate(Y,M,D,Value)
end;
function TryISOStrToTime(const Text: string; out Value: TDateTime): Boolean;
var H,N,S: Word; I: Integer; ExtendedForm: Boolean; UnitSize: Double;
begin
  I := 1;
  if not ReadDigits(Text,I,2,H) then Exit(False);
  if I>Length(Text) then Exit(TryEncodeTime(H,0,0,0,Value));
  ExtendedForm := Text[I]=':';
  if ExtendedForm then Inc(I);
  if not ReadDigits(Text,I,2,N) then Exit(False);
  if I>Length(Text) then Exit(TryEncodeTime(H,N,0,0,Value));
  if ExtendedForm then begin
    if Text[I]<>':' then Exit(False);
    Inc(I)
  end;
  if not ReadDigits(Text,I,2,S) or not TryEncodeTime(H,N,S,0,Value) then Exit(False);
  if I<=Length(Text) then begin
    if not (Text[I] in ['.',',']) then Exit(False);
    Inc(I);
    UnitSize := OneSecond;
    while I<=Length(Text) do begin
      if not ReadDigits(Text,I,1,S) then Exit(False);
      UnitSize := UnitSize/10;
      Value := Value+S*UnitSize
    end
  end;
  Result := True
end;
function TryISOStrToDateTime(const Text: string; out Value: TDateTime): Boolean;
var I: Integer; D,T: TDateTime;
begin
  I := Pos('T',Text);
  if I=0 then I := Pos(' ',Text);
  if I=0 then Exit(TryISOStrToDate(Text,Value));
  D := 0;
  if I<>1 then
    if ((I<>9) and (I<>11)) or not TryISOStrToDate(Copy(Text,1,I-1),D) then Exit(False);
  Result := TryISOStrToTime(Copy(Text,I+1,Length(Text)),T);
  if Result then Value := ComposeDateTime(D,T)
end;
function TryISOTZStrToTZOffset(const Text: string; out Offset: Integer): Boolean;
var H,N: Word; I: Integer;
begin
  Offset := 0;
  if (Text='') or (Text='Z') then Exit(True);
  if not (Text[1] in ['+','-']) then Exit(False);
  I := 2;
  if not ReadDigits(Text,I,2,H) then Exit(False);
  N := 0;
  if I<=Length(Text) then begin
    if Text[I]=':' then Inc(I);
    if not ReadDigits(Text,I,2,N) then Exit(False)
  end;
  if (I<=Length(Text)) or (H>=24) or (N>=60) then Exit(False);
  Offset := H*60+N;
  if Text[1]='+' then Offset := -Offset;
  Result := True
end;
function TryISO8601ToDate(const Text: string; out Value: TDateTime; out OffsetHours: Double; ReturnUTC: Boolean): Boolean;
var I,Offset: Integer; HasTime: Boolean;
begin
  OffsetHours := 0;
  HasTime := False;
  I := 1;
  while I<=Length(Text) do begin
    if (Text[I]='Z') or (HasTime and (Text[I] in ['+','-'])) then Break;
    if Text[I] in ['T',' '] then HasTime := True;
    Inc(I)
  end;
  Result := TryISOStrToDateTime(Copy(Text,1,I-1),Value) and
            TryISOTZStrToTZOffset(Copy(Text,I,Length(Text)),Offset);
  if Result then begin
    OffsetHours := -Offset/60;
    Value := IncMinute(Value,Offset);
    if not ReturnUTC then Value := UniversalTimeToLocal(Value)
  end
end;
function TryISO8601ToDate(const Text: string; out Value: TDateTime; ReturnUTC: Boolean): Boolean;
var Offset: Double;
begin Result := TryISO8601ToDate(Text,Value,Offset,ReturnUTC) end;
function ISO8601ToDate(const Text: string; ReturnUTC: Boolean): TDateTime;
begin
  if not TryISO8601ToDate(Text,Result,ReturnUTC) then raise EConvertError.Create('Invalid ISO 8601 date')
end;
function ISO8601ToDateDef(const Text: string; Default: TDateTime; ReturnUTC: Boolean): TDateTime;
begin
  if not TryISO8601ToDate(Text,Result,ReturnUTC) then Result := Default
end;
end.
