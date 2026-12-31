"""Calendar and interval behavior of the embedded DateUtils unit."""

from pascal.support import check


def test_scan_date_time(compiler, work):
    check(compiler, work, """
program Dates;
uses DateUtils, SysUtils;
var F: TFormatSettings; D: TDateTime;
begin
  F := DefaultFormatSettings;
  F.ShortMonthNames[3] := 'Mar';
  F.DateSeparator := '-';
  F.TimeSeparator := ':';
  F.ShortDateFormat := 'yyyy/mm/dd';
  F.LongTimeFormat := 'hh:mm:ss.zzz';
  D := ScanDateTime('dd?mmm?yyyy "at" h:nn am/pm','x3.MAR.2024 at 4:05 pm',F,2);
  WriteLn(FormatDateTime('yyyy-mm-dd hh:nn',D,F));
  D := ScanDateTime('ddddd tt','2000-02-29 12:34:56.007',F);
  WriteLn(FormatDateTime('yyyy-mm-dd hh:nn:ss.zzz',D,F));
  D := ScanDateTime('yy','24');
  WriteLn(YearOf(D) mod 100);
  try
    D := ScanDateTime('yyyy-mm-dd','2023-02-29')
  except on EConvertError do WriteLn('invalid') end
end.
""", "2024-03-03 16:05\n2000-02-29 12:34:56.007\n24\ninvalid\n")


def test_calendar_boundaries(compiler, work):
    check(compiler, work, """
program Dates;
{$mode delphi}
uses SysUtils, DateUtils;
var A,B: TDateTime; Y,M,D,H,N,S,MS: Word;
begin
  WriteLn(DaysInAMonth(1900,2),' ',DaysInAMonth(2000,2),' ',DaysInAYear(2100));
  A := EncodeDateTime(2024,1,31,23,59,58,7);
  B := IncMonth(A);
  DecodeDateTime(B,Y,M,D,H,N,S,MS);
  WriteLn(Y,' ',M,' ',D,' ',H,' ',N,' ',S,' ',MS);
  WriteLn(DateToISO8601(IncYear(B)),' ',DateToISO8601(IncMonth(A,-14)));
  WriteLn(DateToISO8601(EndOfTheMonth(A)),' ',DateToISO8601(EndOfTheYear(A)));
  WriteLn(DateToISO8601(EndOfADay(2024,60)),' ',DayOfTheYear(B),' ',DaysInYear(B));
  WriteLn(MilliSecondOfTheYear(EndOfTheYear(A)),' ',MilliSecondOfTheMonth(EndOfTheMonth(A)));
  if TryEncodeDateTime(1900,2,29,0,0,0,0,A) then Halt(1);
  if TryEncodeDateDay(2023,366,A) or IsValidDate(2023,13,1) then Halt(2);
  WriteLn(IsValidTime(24,0,0,0),' ',TryEncodeTime(24,0,0,0,A),' ',TryEncodeTime(23,59,60,0,A));
  try
    B := RecodeYear(B,2023);
    Halt(3)
  except
    on E: EConvertError do WriteLn('bad date')
  end;
  WriteLn(DateToISO8601(RecodeMinute(RecodeDay(B,2),10)))
end.
""", """28 29 365
2024 2 29 23 59 58 7
2025-02-28T23:59:58.007Z 2022-11-30T23:59:58.007Z
2024-01-31T23:59:59.999Z 2024-12-31T23:59:59.999Z
2024-02-29T23:59:59.999Z 60 366
31622399999 2678399999
TRUE FALSE TRUE
bad date
2024-02-02T23:10:58.007Z
""")


def test_iso_week_dates(compiler, work):
    check(compiler, work, """
program Dates;
{$mode delphi}
uses SysUtils, DateUtils;
var A,B: TDateTime; Y,M,W,D: Word; I: Integer;
begin
  A := EncodeDate(2021,1,1);
  DecodeDateWeek(A,Y,W,D);
  WriteLn(Y,' ',W,' ',D,' ',WeeksInAYear(2020),' ',WeeksInAYear(2021));
  WriteLn(DateToISO8601(StartOfTheWeek(A)),' ',DateToISO8601(EndOfTheWeek(A)));
  WriteLn(DateToISO8601(StartOfAWeek(2020,53)),' ',DateToISO8601(EndOfAWeek(2020,53)));
  A := EncodeDate(2018,12,31);
  W := WeekOfTheYear(A,Y);
  WriteLn(Y,' ',W,' ',DayOfTheWeek(A),' ',DayOfWeek(A));
  W := WeekOfTheMonth(A,Y,M);
  WriteLn(Y,' ',M,' ',W,' ',NthDayOfWeek(A));
  WriteLn(DateToISO8601(EncodeDayOfWeekInMonth(2024,2,5,DayThursday)));
  if TryEncodeDayOfWeekInMonth(2023,2,5,DayThursday,B) then Halt(1);
  if TryEncodeDateWeek(2021,53,B) then Halt(2);
  for I := 0 to 1600 do begin
    B := IncDay(A,I);
    DecodeDateWeek(B,Y,W,D);
    if not SameDate(EncodeDateWeek(Y,W,D),B) then Halt(3);
    DecodeDateMonthWeek(B,Y,M,W,D);
    if not SameDate(EncodeDateMonthWeek(Y,M,W,D),B) then Halt(4)
  end;
  WriteLn('ok')
end.
""", """2020 53 5 53 52
2020-12-28T00:00:00.000Z 2021-01-03T23:59:59.999Z
2020-12-28T00:00:00.000Z 2021-01-03T23:59:59.999Z
2019 1 1 2
2019 1 1 5
2024-02-29T00:00:00.000Z
ok
""", flags=("--separate",))


def test_datetime_arithmetic(compiler, work):
    check(compiler, work, """
program Dates;
{$mode delphi}
uses SysUtils, DateUtils;
var A,B: TDateTime; Y,M,D: Word;
begin
  if Abs(DateTimeToUnix(NowUTC,True)-DateTimeToUnix(Now,False)) > 5 then Halt(1);
  A := EncodeDateTime(1899,12,29,23,59,59,999);
  B := IncMilliSecond(A);
  WriteLn(DateToISO8601(A),' ',DateToISO8601(B),' ',Round(TimeOf(A)*MSecsPerDay));
  WriteLn(DateToISO8601(IncHour(B,-1)),' ',DateToISO8601(IncDay(A,1.5)));
  WriteLn(CompareDateTime(IncHour(A,-1),A),' ',MilliSecondsBetween(A,B),' ',MilliSecondsBetween(B,A));
  WriteLn(DateTimeToUnix(IncMilliSecond(UnixToDateTime(0),-1)));
  A := IncDay(EncodeDate(2024,5,3),0.25);
  B := IncMinute(IncWeek(A),95);
  WriteLn(WeeksBetween(A,B),' ',DaysBetween(A,B),' ',HoursBetween(A,B),' ',MinutesBetween(A,B));
  WriteLn(Round(SecondSpan(B,A)),' ',WithinPastMinutes(A,B,10174),' ',WithinPastMinutes(A,B,10175));
  WriteLn(TimeInRange(TimeOf(A),EncodeTime(23,0,0,0),EncodeTime(7,0,0,0)),' ',DateInRange(A,A,B,False));
  A := EncodeDate(2020,2,29);
  B := EncodeDate(2023,2,28);
  PeriodBetween(A,B,Y,M,D);
  WriteLn(Y,' ',M,' ',D,' ',YearsBetween(B,A,True),' ',MonthsBetween(B,A,True))
end.
""", """1899-12-29T23:59:59.999Z 1899-12-30T00:00:00.000Z -86399999
1899-12-29T23:00:00.000Z 1899-12-31T11:59:59.999Z
-1 1 1
-1
1 7 169 10175
610500 FALSE TRUE
TRUE FALSE
2 11 28 2 35
""")


def test_datetime_conversion_edges(compiler, work):
    check(compiler, work, """
program DateEdges;
{$mode objfpc}{$H+}
uses SysUtils, DateUtils;
var
  Value: TDateTime;
  Offset: Double;
  Stamp: TTimeStamp;
begin
  Offset := 19;
  if TryISO8601ToDate('200002',Value,Offset) then Halt(1);
  WriteLn(Offset:1:0);
  WriteLn(DateToISO8601(ISO8601ToDate('2000/02/29T17:20:30.+01:30')));
  WriteLn(DateToISO8601(ISO8601ToDate('2000.02')));
  Stamp := DateTimeToTimeStamp(EncodeDateTime(1,1,1,18,0,0,0));
  WriteLn(Stamp.Date,' ',Stamp.Time);
  try
    Stamp := DateTimeToTimeStamp(MinDateTime-1);
    Halt(2)
  except on E: EConvertError do WriteLn('before') end;
  try
    WriteLn(DateTimeToStr(MaxDateTime+1));
    Halt(3)
  except on E: EConvertError do WriteLn('after') end
end.
""", """0
2000-02-29T15:50:30.000Z
2000-02-01T00:00:00.000Z
1 64800000
before
after
""")


def test_iso8601_conversion(compiler, work):
    check(compiler, work, """
program Dates;
{$mode delphi}
uses SysUtils, DateUtils, Clock;
var A: TDateTime; Offset: Double;
begin
  if not TryISO8601ToDate('2024-03-01T00:15:01.123+05:30',A,Offset) then Halt(1);
  WriteLn(DateToISO8601(A),' ',Round(Offset*60));
  WriteLn(NormalizeUTC('20231231T234500.7-0130'));
  WriteLn(NormalizeUTC('2000-02-29'));
  WriteLn(NormalizeUTC('2024-01-02T03:04:05.001Z'));
  WriteLn(DateToISO8601(ISO8601ToDateDef('2023-02-29',UnixEpoch)));
  if TryISO8601ToDate('2000-02-29T23:60:00Z',A) then Halt(2);
  if TryISO8601ToDate('2023-03-01T12:23:00abcd',A) then Halt(3);
  try
    A := ISO8601ToDate('not a date');
    Halt(4)
  except
    on E: EConvertError do WriteLn('bad ISO')
  end
end.
""", """2024-02-29T18:45:01.123Z 330
2024-01-01T01:15:00.700Z
2000-02-29T00:00:00.000Z
2024-01-02T03:04:05.001Z
1970-01-01T00:00:00.000Z
bad ISO
""", flags=("--separate",), files={"clock.pas": """
unit Clock;
{$mode delphi}
interface
function NormalizeUTC(const Stamp: string): string;
implementation
uses DateUtils;
function NormalizeUTC(const Stamp: string): string;
begin Result := DateToISO8601(ISO8601ToDate(Stamp)) end;
end.
"""})
