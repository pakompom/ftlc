from pascal.support import check


def test_numeric_strings(compiler, work):
    check(compiler, work, """
program ParseText;
{$mode objfpc}{$H+}
uses SysUtils;
var
  N: Integer;
  D: Double;
  B: Boolean;
begin
  WriteLn(StrToInt(#9'-x2F'),' ',StrToInt('XCAFE'),' ',StrToInt('17'#0' bytes'));
  WriteLn(TryStrToInt('x'#0'2',N),' ',TryStrToInt('12s',N));
  if not TryStrToFloat('2.5'#0' seconds',D) then Halt(1);
  WriteLn(Trunc(10*D),' ',TryStrToFloat('2.5x',D));
  if not TryStrToFloat('4.9406564584124654E-324',D) or (D <> Double.Epsilon) then Halt(3);
  if not TryStrToFloat('1E-324',D) or (D <> 0) then Halt(4);
  if TryStrToFloat('1E400',D) then Halt(5);
  if not TryStrToBool('0'#0'flag',B) then Halt(2);
  WriteLn(B)
end.
""", "-47 51966 17\nFALSE FALSE\n25 FALSE\nFALSE\n")


def test_number_helpers(compiler, work):
    check(compiler, work, """
program NumberText;
{$mode objfpc}{$H+}
uses SysUtils;
var
  S: ShortInt; B: Byte; I: SmallInt; W: Word;
  J: Integer; D: Cardinal; L: Int64; Q: QWord;
  Flag: Boolean;
begin
  S := -42; B := 255; I := -42; W := 256;
  J := -42; D := High(Cardinal); L := Low(Int64); Q := High(QWord);
  WriteLn(S.ToHexString,' ',B.ToString,' ',I.ToHexString,' ',W.ToHexString);
  WriteLn(J.ToString,' ',D.ToString,' ',L.ToString,' ',Q.ToString);
  WriteLn(S.ToHexString(2),' ',J.ToHexString(10),' ',L.ToHexString,' ',Q.ToHexString);
  Flag := True;
  WriteLn(Flag.ToInteger,' ',Flag.ToString,' ',Flag.ToString(TUseBoolStrs.True),
          ' ',Boolean.ToString(False),' ',Integer.ToString(-42))
end.
""", """D6 255 FFD6 0100
-42 4294967295 -9223372036854775808 18446744073709551615
FFFFFFD6 00FFFFFFD6 8000000000000000 FFFFFFFFFFFFFFFF
1 -1 True 0 -42
""")


def test_currency_arithmetic(compiler, work):
    check(compiler, work, """program Money;
{$mode objfpc}{$H+}
uses SysUtils, Math;
procedure Pick(X: Currency); overload; begin Write('currency ') end;
procedure Pick(X: Double); overload; begin Write('double ') end;
procedure Pick(X: Int64); overload; begin Write('int64 ') end;
const
  Largest: Currency = 922337203685477.5807;
  Rates: array[0..3] of Currency = (0.0001,0.5,-2.7182,99999.9999);
type TItem = record Tag: Byte; Price: Currency end;
var A,B,C: Currency; I: Integer; D: Double; S: string; Item: TItem;
begin
  A := 1.23456; B := 2.5;
  WriteLn(A,' ',B:0:2,' ',Largest:0:4,' ',A:12:3);
  WriteLn(A+B:0:6,' ',A-B:0:6,' ',A*B:0:6,' ',A/B:0:6,' ',A*3:0:6,' ',A/3:0:6,' ',A*1.1:0:8);
  D := A*B; WriteLn(D:0:8); D := A/B; WriteLn(D:0:8);
  C := 0.33335; WriteLn(C:0:4); C := 0.33345; WriteLn(C:0:4); C := -0.00005; WriteLn(C:0:4);
  D := 2.00005; C := D; WriteLn(C:0:4);
  for I := 0 to 3 do begin
    C := Rates[I]*Rates[1]; Write(C:0:4,' ');
    C := Rates[I]*7; Write(C:0:4,' ');
    C := Rates[I]/3; Write(C:0:4,' ');
    WriteLn(Round(Rates[I]),' ',Trunc(Rates[I]))
  end;
  C := 1; for I := 1 to 5 do C := C*1.05; WriteLn(C:0:4);
  WriteLn(SizeOf(Item),' ',Int64(A),' ',A > B,A = 1.2346,' ',Max(A,B):0:4,' ',Abs(-A):0:4,' ',Sqr(B):0:4,' ',Frac(A):0:4,Int(A):0:4);
  Pick(A); Pick(A+B); Pick(A*2); Pick(A*1.5); Pick(A/B); Pick(2); WriteLn;
  Str(A,S); WriteLn(S); Val('1.23456',C,I); WriteLn(C:0:4,I);
  WriteLn(CurrToStr(Largest),' ',CurrToStr(-A),' ',CurrToStrF(A,ffCurrency,2),' ',FormatCurr('#,##0.00',12345.678),' ',FloatToStr(A));
  WriteLn(StrToCurr('922337203685477.5807'):0:4,' ',StrToCurrDef('922337203685477.5808',-1):0:4,' ',StrToCurrDef('x',2):0:4,' ',StrToCurr('-1.5e3'):0:2)
end.
""", """ 1.234600000000000000E+00 2.50 922337203685477.5807        1.235
3.734600 -1.265400 3.086500 0.493840 3.703800 0.411533 1.35806000
3.08650000
0.49384000
0.3334
0.3335
-0.0001
2.0000
0.0000 0.0007 0.0000 0 0
0.2500 3.5000 0.1667 0 0
-1.3591 -19.0274 -0.9061 -3 -2
50000.0000 699999.9993 33333.3333 100000 99999
1.2763
16 1 FALSETRUE 2.5000 1.2346 6.2500 0.23461.0000
currency currency currency double double int64\x20
 1.234600000000000000E+00
1.23460
922337203685477.5807 -1.2346 1.23$ 12,345.68 1.2346
922337203685477.5807 -1.0000 2.0000 -1500.00
""")


def test_format_specifiers(compiler, work):
    check(compiler, work, """program Formats;
{$mode objfpc}{$H+}
uses SysUtils;
type
  TEnum = (eOne,eTwo);
procedure Kinds(const List: array of const);
var I: Integer;
begin
  for I := 0 to High(List) do Write(List[I].VType,' ');
  WriteLn
end;
procedure Try_(const Fmt: string; const List: array of const);
begin
  try
    WriteLn(Fmt,' => ',Format(Fmt,List))
  except
    on E: EConvertError do WriteLn(Fmt,' ! ',E.Message)
  end
end;
var
  C: Cardinal = 4000000000; Q: QWord = High(QWord); L: Int64 = -5;
  S: string = 'abc'; Short: ShortString = 'short'; Wide: UnicodeString = 'uni';
  Chars: array[0..3] of Char = 'arr'; P: PChar = 'pch'; Money: Currency = 1.25;
begin
  Kinds([1,C,Q,L,S,Short,'x',WideChar('y'),Wide,P,Chars,Money,nil,TObject,1.5,True,'lit',eTwo,S+'x',5000000000,@S]);
  Try_('%d',[]); Try_('%d',['x']); Try_('%s',[1]); Try_('abc%5',[1]); Try_('%2:d',[1]);
  Try_('%5.3d|%-5d|%.10d',[7,8,-42]); Try_('%x %x %.4x %x',[-1,255,10,L]); Try_('%u %u %d',[C,-1,Q]);
  Try_('%1:s %0:s',['a','b']); Try_('%d %0:d %d',[1,2]); Try_('%*d|%-*d|%.*f',[5,1,5,2,3,1.23456]);
  Try_('100%% %s%',['x']); Try_('%s %s %s %s %s',[Short,'c',Wide,P,Chars]); Try_('%p %10.2s|',[Pointer(255),'abc']);
  Try_('%m %n %f',[-1234.5,1234567.891,2.675]); Try_('%m %g',[Money,Money]);
  Try_('%g %e %8.3e %.3g',[1e-5,1234.5,1234.5,1234.5])
end.
""", """0 0 17 16 11 4 2 9 18 6 6 12 5 8 3 1 11 0 11 16 5\x20
%d => %d ! Invalid argument index in format "%d"
%d => %d ! Invalid argument index in format "%d"
%s => %s ! Invalid argument index in format "%s"
abc%5 => abc%5 ! Invalid format specifier : "abc%5"
%2:d => %2:d ! Invalid argument index in format "%2:d"
%5.3d|%-5d|%.10d =>   007|8    |-0000000042
%x %x %.4x %x => FFFFFFFF FF 000A FFFFFFFFFFFFFFFB
%u %u %d => 4000000000 4294967295 -1
%1:s %0:s => b a
%d %0:d %d => 1 1 2
%*d|%-*d|%.*f =>     1|2    |1.235
100%% %s% => 100% x
%s %s %s %s %s => short c uni pch arr
%p %10.2s| => 00000000000000FF         ab|
%m %n %f => -1,234.50$ 1,234,567.89 2.68
%m %g => 1.25$ 1.25
%g %e %8.3e %.3g => 0.00001 1.23450000000000E+003 1.23E+003 1.23E3
""")


def test_float_to_decimal(compiler, work):
    check(compiler, work, """
program Decimal;
{$mode objfpc}{$H+}
uses SysUtils, Math;
var R: TFloatRec; S: Single; C: Currency; X: Double;
procedure Dump;
begin WriteLn(R.Exponent, ' ', R.Negative, ' [', PAnsiChar(@R.Digits[0]), ']') end;
begin
  FloatToDecimal(R, -9.9999, 3, 2); Dump;
  FloatToDecimal(R, -0.001, 2, 1); Dump;
  S := 1.1; FloatToDecimal(R, S, fvSingle, 17, 9999); Dump;
  C := 123.4567; FloatToDecimal(R, C, fvCurrency, 19, 3); Dump;
  X := 0.1; FloatToDecimal(R, X, fvExtended, 17, 9999); Dump;
  FloatToDecimal(R, X, fvDouble, 17, 9999); Dump;
  FloatToDecimal(R, NaN, 17, 9999); Dump;
  FloatToDecimal(R, NegInfinity, 17, 9999); Dump
end.
""", """2 TRUE [1]
-2 TRUE []
1 FALSE [1100000024]
3 FALSE [123457]
0 FALSE [10000000000000001]
0 FALSE [1]
-32768 FALSE []
32767 TRUE []
""")


def test_format_float(compiler, work):
    check(compiler, work, """program FloatText;
{$mode objfpc}{$H+}
uses SysUtils;
const
  Values: array[0..9] of Double = (0,1,-1234.5678,0.0001234,2.675,99999.995,1234567.891,-0.001,1e20,5e-5);
  Patterns: array[0..15] of string = ('0','0.00','#.##','#,##0.00','0.00;(0.00);zero','0.00;;-','0.###E+00',
    '##0.0E-0','"a;b"0''x''','0,000','000.0','0.0 %','$,0.0','','#','0.0.0');
var V: Double; P: string; S: Single; F: TFormatSettings; Style: TFloatFormat;
begin
  for V in Values do begin
    for P in Patterns do Write(FormatFloat(P,V),'|');
    WriteLn
  end;
  for V in Values do begin
    for Style in TFloatFormat do Write(FloatToStrF(V,Style,15,2),' ',FloatToStrF(V,Style,4,3),' ',FloatToStrF(V,Style,18,4),'|');
    WriteLn
  end;
  S := 0.1; WriteLn(FloatToStr(S),' ',FloatToStr(0.1),' ',FloatToStr(1/3),' ',FloatToStr(1E15),' ',FloatToStr(Int64(1234567890123456789)));
  WriteLn(0.1:0:18,' ',2.675:0:2,' ',S:0:12,' ',1234567.891:0:10);
  F := DefaultFormatSettings; F.DecimalSeparator := ','; F.ThousandSeparator := '.';
  F.CurrencyString := 'EUR'; F.CurrencyFormat := 3; F.NegCurrFormat := 8; F.CurrencyDecimals := 3;
  WriteLn(FloatToStr(1.5,F),' ',FormatFloat('#,##0.00',12345.678,F),' ',Format('%m %n %f',[-12345.678,12345.678,1.5],F),' ',StrToFloat('1,5',F):0:2);
  WriteLn(BoolToStr(True),BoolToStr(False,True))
end.
""", """0|0.00||0.00|zero|-|0E+00|000.0E0|a;b0x|0,000|000.0|0.0 %|$0.0|0||0.00|
1|1.00|1|1.00|1.00|1.00|1E+00|100.0E-2|a;b1x|0,001|001.0|1.0 %|$1.0|1|1|1.00|
-1235|-1234.57|-1234.57|-1,234.57|(1234.57)|-1234.5678|-1.235E+03|-123.5E1|-a;b1235x|-1,235|-1234.6|-1234.6 %|-$1,234.6|-1234.5678|-1235|-1234.57|
0|0.00|.00|0.00|0.00|0.00|1.234E-04|123.4E-6|a;b0x|0,000|000.0|0.0 %|$0.0|0.0001234||0.00|
3|2.67|2.67|2.67|2.67|2.67|2.675E+00|267.5E-2|a;b3x|0,003|002.7|2.7 %|$2.7|2.675|3|2.67|
100000|99999.99|99999.99|99,999.99|99999.99|99999.99|1E+05|100.0E3|a;b100000x|100,000|100000.0|100000.0 %|$100,000.0|99999.995|100000|99999.99|
1234568|1234567.89|1234567.89|1,234,567.89|1234567.89|1234567.89|1.235E+06|123.5E4|a;b1234568x|1,234,568|1234567.9|1234567.9 %|$1,234,567.9|1234567.891|1234568|1234567.89|
-0|-0.00|-.00|-0.00|(0.00)|-0.001|-1E-03|-100.0E-5|-a;b0x|-0,000|-000.0|-0.0 %|-$0.0|-0.001|-|-0.00|
1E20|1E20|1E20|1E20|1E20|1E20|1E+20|100.0E18|1E20|1E20|1E20|1E20|1E20|1E20|1E20|1E20|
0|0.00|.00|0.00|0.00|0.00|5E-05|500.0E-7|a;b0x|0,000|000.0|0.0 %|$0.0|0.00005||0.00|
0 0 0|0.00000000000000E+00 0.000E+000 0.0000000000000000E+0000|0.00 0.000 0.0000|0.00 0.000 0.0000|0.00$ 0.000$ 0.0000$|
1 1 1|1.00000000000000E+00 1.000E+000 1.0000000000000000E+0000|1.00 1.000 1.0000|1.00 1.000 1.0000|1.00$ 1.000$ 1.0000$|
-1234.5678 -1235 -1234.5678|-1.23456780000000E+03 -1.235E+003 -1.2345678000000000E+0003|-1234.57 -1234.568 -1234.5678|-1,234.57 -1,234.568 -1,234.5678|-1,234.57$ -1,234.568$ -1,234.5678$|
0.0001234 0.0001234 0.00012339999999999999|1.23400000000000E-04 1.234E-004 1.2339999999999999E-0004|0.00 0.000 0.0001|0.00 0.000 0.0001|0.00$ 0.000$ 0.0001$|
2.675 2.675 2.6749999999999998|2.67500000000000E+00 2.675E+000 2.6749999999999998E+0000|2.68 2.675 2.6750|2.68 2.675 2.6750|2.68$ 2.675$ 2.6750$|
99999.995 1E5 99999.994999999995|9.99999950000000E+04 1.000E+005 9.9999994999999995E+0004|100000.00 99999.995 99999.9950|100,000.00 99,999.995 99,999.9950|100,000.00$ 99,999.995$ 99,999.9950$|
1234567.891 1.235E6 1234567.8910000001|1.23456789100000E+06 1.235E+006 1.2345678910000001E+0006|1234567.89 1234567.891 1234567.8910|1,234,567.89 1,234,567.891 1,234,567.8910|1,234,567.89$ 1,234,567.891$ 1,234,567.8910$|
-0.001 -0.001 -0.001|-1.00000000000000E-03 -1.000E-003 -1.0000000000000000E-0003|0.00 -0.001 -0.0010|0.00 -0.001 -0.0010|0.00$ -0.001$ -0.0010$|
1E20 1E20 1E20|1.00000000000000E+20 1.000E+020 1.0000000000000000E+0020|100000000000000000000.00 100000000000000000000.000 100000000000000000000.0000|100,000,000,000,000,000,000.00 100,000,000,000,000,000,000.000 100,000,000,000,000,000,000.0000|100,000,000,000,000,000,000.00$ 100,000,000,000,000,000,000.000$ 100,000,000,000,000,000,000.0000$|
0.00005 0.00005 0.000050000000000000002|5.00000000000000E-05 5.000E-005 5.0000000000000002E-0005|0.00 0.000 0.0001|0.00 0.000 0.0001|0.00$ 0.000$ 0.0001$|
0.1000000015 0.1 0.333333333333333 1E15 1.234567890123457E18
0.100000000000000010 2.68 0.100000001500 1234567.8910000001
1,5 12.345,68 -12.345,678 EUR 12.345,68 1,50 1.50
-1False
""")


def test_date_text(compiler, work):
    check(compiler, work, """program DateText;
{$mode objfpc}{$H+}
uses SysUtils;
const Patterns: array[0..20] of string = ('c','d dd ddd dddd','ddddd','dddddd','m mm mmm mmmm','y yy yyyy','h:n:s','hh:mm:ss.zzz',
  'h:m','t tt','hh ampm','h:nn am/pm','h a/p','"day" d''x''','yyyy/mm/dd','yyyymmdd"T"hhnnss','mm hh mm','[h]:nn','x','','z');
var D: TDateTime; P: string; F: TFormatSettings; I: Integer;
procedure Parse(const S: string);
begin
  try
    WriteLn(S,' ',StrToDateTime(S):0:9)
  except
    on E: EConvertError do WriteLn(E.Message)
  end
end;
begin
  for I := 1 to 3 do begin
    case I of
      1: D := EncodeDate(2021,3,7) + EncodeTime(4,5,6,78);
      2: D := EncodeDate(1999,12,31) + EncodeTime(23,59,59,999);
      else D := EncodeDate(2005,1,2)
    end;
    WriteLn(DateToStr(D),'|',TimeToStr(D),'|',DateTimeToStr(D),'|',DateTimeToStr(D,True));
    for P in Patterns do Write(FormatDateTime(P,D),'|');
    WriteLn
  end;
  Parse('5-6-20 1:2'); Parse('1:2:3.4'); Parse('5-6-20'); Parse('5-6-1999 12:30 am'); Parse('5-6-20 1:2 pm'); Parse('5/6/20');
  Parse('5-6-20 25:00'); Parse('31-2-20'); Parse('13:00 pm'); Parse('');
  F := DefaultFormatSettings; F.ShortDateFormat := 'yyyy.mm.dd'; F.DateSeparator := '/'; F.LongTimeFormat := 'h:nn ampm';
  WriteLn(DateTimeToStr(44000.25,F),' ',DateToStr(44000,F),' ',TimeToStr(0.75,F),' ',StrToDate('2020/5/6',F):0:0);
  F.TimePMString := 'post';
  if StrToTime('post 4 : 15',F) <> EncodeTime(16,15,0,0) then Halt(1);
  if TryStrToTime('4:15'#9'pm',D,F) or TryStrToTime('pm4am',D,F) then Halt(2);
  try D := EncodeDate(2021,2,30) except on E: EConvertError do WriteLn(E.Message) end;
  with DateTimeToTimeStamp(EncodeDate(2020,1,2)+0.5) do WriteLn(Date,' ',Time)
end.
""", """7-3-21|04:05:06|7-3-21 04:05:06|7-3-21 04:05:06
7-3-21 04:05:06|7 07 Sun Sunday|7-3-21|07 March 2021|3 03 Mar March|21 21 2021|4:5:6|04:05:06.078|4:5|04:05 04:05:06|04 AM|4:05 am|4 a|day 7x|2021-03-07|20210307T040506|03 04 03|[4]:05|X|7-3-21 04:05:06|78|
31-12-99|23:59:59|31-12-99 23:59:59|31-12-99 23:59:59
31-12-99 23:59:59|31 31 Fri Friday|31-12-99|31 December 1999|12 12 Dec December|99 99 1999|23:59:59|23:59:59.999|23:59|23:59 23:59:59|11 PM|11:59 pm|11 p|day 31x|1999-12-31|19991231T235959|12 23 12|[23]:59|X|31-12-99 23:59:59|999|
2-1-05|00:00:00|2-1-05|2-1-05 00:00:00
2-1-05|2 02 Sun Sunday|2-1-05|02 January 2005|1 01 Jan January|05 05 2005|0:0:0|00:00:00.000|0:0|00:00 00:00:00|12 AM|12:00 am|12 a|day 2x|2005-01-02|20050102T000000|01 00 01|[0]:00|X|2-1-05|0|
5-6-20 1:2 43987.043055556
1:2:3.4 0.043090324
5-6-20 43987.000000000
5-6-1999 12:30 am 36316.020833333
5-6-20 1:2 pm 43987.543055556
5/6/20 "5/6/20" is not a valid date format
5-6-20 25:00 "25:00" is not a valid time
31-2-20 Invalid date
13:00 pm "pm" is not a valid time
 "" is not a valid date format
2020.06.18 6:00 AM 2020.06.18 6:00 PM 43957
2021-2-30 is not a valid date specification
737426 43200000
""")


def test_sysutils_text(compiler, work):
    check(compiler, work, """program Texts;
{$mode objfpc}{$H+}
uses SysUtils;
var P: PAnsiChar; S: string; Buf: array[0..63] of AnsiChar; B: TBytes;
begin
  WriteLn(QuotedStr('a''b'),' ',AnsiQuotedStr('a"b','"'),' ',AnsiDequotedStr('"a""b"','"'),' ',AnsiDequotedStr('ab','"'));
  S := '"x""y",z'; P := PAnsiChar(S); WriteLn(AnsiExtractQuotedStr(P,'"'),' ',P);
  WriteLn(IsValidIdent('a1'),IsValidIdent('1a'),IsValidIdent(''),IsValidIdent('a.b'),IsValidIdent('a.b',True));
  WriteLn(StrCopy(Buf,'hello'),' ',StrCat(Buf,' world'),' ',StrLCopy(Buf,'hello',3),' ',StrECopy(Buf,'xyz')-PAnsiChar(Buf),' ',
    StrComp('a','b') < 0,' ',StrIComp('AB','ab'),' ',StrLComp('abc','abd',2),' ',StrLIComp('ABC','abd',2));
  if AnsiStrLComp('a'#0'b','a'#0'c',3) >= 0 then Halt(1);
  if AnsiStrLIComp('A'#0'b','a'#0'C',3) >= 0 then Halt(2);
  StrCopy(Buf,'Hello World');
  WriteLn(StrScan(Buf,'o'),' ',StrRScan(Buf,'o'),' ',StrPos(Buf,'Wor'),' ',StrPos(Buf,'zz') = nil,' ',StrUpper(Buf),' ',StrLen(Buf));
  P := StrAlloc(10); WriteLn(StrBufSize(P)); StrDispose(P);
  WriteLn(IntToHex(255),' ',IntToHex(Int64(255)),' ',IntToHex(Byte(200)),' ',IntToHex(-1,4),' ',IntToHex(QWord(5),3));
  B := BytesOf('abc'); WriteLn(Length(B),' ',StringOf(B));
  WriteLn(SetDirSeparators('a\\b/c'),' ',ExtractRelativePath('/a/b/c/','/a/d/e.x'),' ',ConcatPaths(['a','b/','/c']),' ',ChangeFilePath('/x/y.z','/q'),' ',IsDelimiter('.,','a,b',2));
  Write(AdjustLineBreaks('a'#13#10'b'#13'c'#10)); WriteLn(WrapText('the quick brown fox jumps over the lazy dog',10));
  WriteLn(AdjustLineBreaks('x'#13#10'y'#10'z',tlbsCR) = 'x'#13'y'#13'z');
  WriteLn(WrapText('orange-''tea cake'' today','|',[' ','-'],4));
  WriteLn(WrapText(' moon::a bb cc','::',[' '],5));
  try StrToInt('zz') except on E: EConvertError do WriteLn(E.Message) end
end.
""", """'a''b' "a""b" a"b ab
x"y ,z
TRUEFALSEFALSEFALSETRUE
hello hello world hel 3 TRUE 0 0 0
o World orld World TRUE HELLO WORLD 11
10
FF 00000000000000FF C8 FFFFFFFF 005
3 abc
a/b/c ../../d/e.x a/b/c /q/y.z TRUE
a
b
c
the quick\x20
brown fox\x20
jumps\x20
over the\x20
lazy dog
TRUE
orange-|'tea cake' |today
 moon::a bb ::cc
"zz" is an invalid integer
""")


def test_math_statistics(compiler, work):
    check(compiler, work, """{$mode objfpc}{$H+}
uses math,sysutils;
var a: array[0..4] of double=(1.5,2.5,-3,8,0.25); f: array[0..2] of single=(1.1,2.2,3.3); b: array[0..3] of integer=(5,3,9,-1); i: integer; q,r: integer; m,s: Math.Float; e: double; w1,w2: word; sg: single; c: currency;
begin
  writeln(comparevalue(1,2),comparevalue(int64(3),2),comparevalue(1.0,1.0000001),comparevalue(1.0,1.2,0.5),' ',sign(-3),sign(2.5),sign(0));
  e:=1; for i:=1 to 18 do begin e:=e/10; write(samevalue(1.0,1.0+e),samevalue(1000.0,1000.0+e*1000),iszero(e),samevalue(double(0),e),' '); sg:=e; write(samevalue(single(1.0),single(1.0)+sg),iszero(sg),samevalue(single(0),sg),samevalue(single(1000),single(1000)+sg*1000)) end; writeln;
  writeln(simpleroundto(2.345):0:6,' ',simpleroundto(-2.345,-1):0:6,' ',simpleroundto(1234.5,2):0:3,' ',roundto(single(2.345),-2):0:6,' ',roundto(1250,2):0:3);
  writeln(fmod(7.5,2):0:4,' ',fmod(-7.5,2):0:4); divmod(17,5,q,r); writeln(q,' ',r); divmod(-17,5,q,r); writeln(q,' ',r); divmod(100000,7,w1,w2); writeln(w1,' ',w2);
  writeln(sum(a):0:5,' ',mean(a):0:5,' ',stddev(a):0:8,' ',popnstddev(a):0:8,' ',variance(a):0:8,' ',popnvariance(a):0:8,' ',totalvariance(a):0:8,' ',norm(a):0:8,' ',sumofsquares(a):0:8,' ',minvalue(a):0:2,maxvalue(a):0:2,' ',minvalue(b),maxvalue(b),minintvalue(b),maxintvalue(b),' ',sumint(b),' ',mean(b):0:4);
  meanandstddev(a,m,s); writeln(m:0:6,' ',s:0:6); sumsandsquares(a,m,s); writeln(m:0:6,' ',s:0:6); writeln(sum(f):0:6,' ',mean(f):0:6,' ',maxvalue(f):0:4);
  randseed:=42; for i:=1 to 5 do write(randg(10,2):0:10,' '); writeln(randomrange(5,10),' ',randomrange(10,-10),' ',randomfrom(b)); writeln(random:0:10,' ',random(100),' ',random(int64(1) shl 40));
  frexp(10.0,m,i); writeln(m:0:6,' ',i); writeln(ldexp(1.5,4):0:2,' ',degnormalize(-30):0:3,' ',degnormalize(750):0:3,' ',radtograd(1):0:8,' ',gradtorad(1):0:8,' ',cycletorad(1):0:8,' ',radtocycle(1):0:8,' ',degtograd(90):0:4);
  writeln(ensurerange(5,1,3),' ',inrange(2,1,3),' ',ifthen(true,1,2),' ',maxdouble,' ',isnan(nan),isinfinite(neginfinity));
  writeln(logn(2,8):0:5,' ',log2(8):0:5,' ',power(2,3):0:10,' ',intpower(1.5,3):0:5,' ',ceil(1.2),floor(-1.2)); c:=2.5; writeln(max(c,1.5):0:4,' ',comparevalue(c,2.5),' ',sign(c));
end.
""", """-11-10 -110
FALSEFALSEFALSEFALSE FALSEFALSEFALSEFALSEFALSEFALSEFALSEFALSE FALSEFALSEFALSEFALSEFALSEFALSEFALSEFALSE FALSEFALSEFALSEFALSEFALSEFALSEFALSEFALSE FALSETRUETRUETRUEFALSEFALSEFALSEFALSE TRUETRUETRUETRUEFALSEFALSEFALSEFALSE TRUETRUETRUETRUEFALSEFALSEFALSEFALSE TRUETRUETRUETRUEFALSEFALSEFALSEFALSE TRUETRUETRUETRUEFALSEFALSEFALSEFALSE TRUETRUETRUETRUEFALSEFALSEFALSEFALSE TRUETRUETRUETRUEFALSEFALSEFALSEFALSE TRUETRUETRUETRUEFALSETRUEFALSEFALSE TRUETRUETRUETRUETRUETRUETRUETRUE TRUETRUETRUETRUETRUETRUETRUETRUE TRUETRUETRUETRUETRUETRUETRUETRUE TRUETRUETRUETRUETRUETRUETRUETRUE TRUETRUETRUETRUETRUETRUETRUETRUE TRUETRUETRUETRUETRUETRUETRUETRUE TRUETRUETRUETRUE
2.350000 -2.300000 1200.000 2.350000 1200.000
1.5000 -1.5000
3 2
-3 -2
14285 5
9.25000 1.85000 4.01403787 3.59026461 16.11250000 12.89000000 64.45000000 9.03119593 81.56250000 -3.008.00 -19-19 16 4.0000
1.850000 4.014038
9.250000 81.562500
6.600000 2.200000 3.3000
9.2698177276 9.1743689407 15.4323417581 9.8456663317 12.1972479804 9 -1 5
0.8574019670 85 0
0.625000 4
24.00 330.000 30.000 63.66197724 0.01570796 6.28318548 0.15915494 100.0000
3 TRUE 1  1.7976931348623157E+308 TRUETRUE
3.00000 3.00000 8.0000000000 3.37500 2-2
2.5000 0 1
""")


def test_real_precision(compiler, work):
    check(compiler, work, """program Precision;
{$mode objfpc}{$H+}
{ Real operations keep the precision of their widest operand. }
const
  Third = 1.0/3.0; { both are exact as Single }
  Tenth = 0.1;
procedure Pick(A,B: Single); overload;
begin Write('single ') end;
procedure Pick(A,B: Double); overload;
begin Write('double ') end;
var S: Single; D: Double; I: Integer; C: Currency;
begin
  S := 1.1; D := 1.1; I := 3; C := 2;
  WriteLn(S*2,S*S,S/I);
  WriteLn(S*D,S*1.1,I/3,1/2);
  WriteLn(S*1.5,S*C,Sqrt(S));
  WriteLn(SizeOf(S*2),SizeOf(S*D),SizeOf(0.5),SizeOf(0.1),SizeOf(1/2));
  D := Third; WriteLn(D);
  D := Tenth + 0.2; WriteLn(D,Tenth + 0.2 = 0.3);
  WriteLn(Trunc(0.7/0.1),' ',Sqr(1.1));
  Pick(S*2,S); Pick(1.0,1.0+D); Pick(0.5,1.5); Pick(0.1,S); Pick(1,2);
  WriteLn
end.
""", """ 2.200000048E+00 1.210000038E+00 3.666666746E-01
 1.2100000262260437E+000 1.2100000262260437E+000 1.0000000000000000E+000 5.0000000000000000E-001
 1.650000095E+00 2.200000048E+00 1.048808813E+00
48488
 3.3333334326744080E-001
 3.0000000000000004E-001FALSE
6  1.2100000000000002E+000
single double single double single\x20
""")


def test_power_operator(compiler, work):
    check(compiler, work, """{$mode objfpc}
type r=record x: integer end;
operator **(a: r; n: integer) z: r; begin z.x:=a.x*100+n end;
operator ><(a,b: r) z: boolean; begin z:=a.x<>b.x end;
operator in(a: integer; b: r) z: boolean; begin z:=a=b.x end;
var a,b: r;
begin a.x:=3; b.x:=4; writeln((a**2).x,' ',a><b,' ',4 in b); end.
""", """302 TRUE TRUE
""")


def test_currency_division(compiler, work):
    check(compiler, work, """program CurrencyDivision;
{$mode objfpc}{$H+}{$Q+}
uses SysUtils;
var A,B: Currency; I: Integer; D: Double;
begin
  A := 17.75; B := 2.5; I := 3;
  WriteLn(A div B:0:4,' ',A mod B:0:4,' ',-A div B:0:4,' ',-A mod B:0:4,' ',A div I:0:4,' ',A mod I:0:4,' ',I div B:0:4);
  WriteLn((A mod B)+1:0:4,' ',I*A:0:4,' ',A*I:0:4);
  D := 17.750001; WriteLn(A = D,A <> D,A < 18);
  B := 922337203685477.5807;
  try A := B+1; WriteLn(A:0:4) except on E: EIntOverflow do WriteLn(E.ClassName) end;
  try A := B*2; WriteLn(A:0:4) except on E: EIntOverflow do WriteLn(E.ClassName) end;
  WriteLn(IsManagedType(string),IsManagedType(Integer),IsManagedType(TFormatSettings),' ',GetTypeKind(Currency) = tkFloat)
end.
""", """7.0000 0.2500 -7.0000 -0.2500 5.0000 2.7500 1.0000
1.2500 53.2500 53.2500
TRUEFALSETRUE
EIntOverflow
EIntOverflow
TRUEFALSETRUE TRUE
""")


def test_sscanf(compiler, work):
    check(compiler, work, """
program ScanFields;
{$mode objfpc}{$H+}
uses SysUtils;
var
  X, Y, Count: LongInt;
  N: Cardinal;
  Name: string;
  Suffix: Char;
  Value: Extended;
begin
  Count := SScanf(' -12: +34', '%d:%d', [@X, @Y]);
  WriteLn(Count, ' ', X, ' ', Y);
  Count := SScanf('8/2', '%d:%d', [@X, @Y]);
  WriteLn(Count, ' ', X, ' ', Y);
  Count := SScanf('ok 4000000000% 1.5e1!', '%s %u%% %f%c', [@Name, @N, @Value, @Suffix]);
  WriteLn(Count, ' ', Name, ' ', N, ' ', Value:0:1, Suffix);
  if SScanf('-1', '%u', [@N]) <> 0 then Halt(1);
  if N <> 4000000000 then Halt(2);
  try
    SScanf('abc', '%x', [@X])
  except
    on EFormatError do WriteLn('bad format')
  end
end.
""", "2 -12 34\n1 8 34\n4 ok 4000000000 15.0!\nbad format\n")


def test_strfmt(compiler, work):
    check(compiler, work, """
program FormatBuffer;
{$mode objfpc}{$H+}
uses SysUtils;
var B: array[0..63] of AnsiChar; P: PAnsiChar; FS: TFormatSettings;
begin
  FS := DefaultFormatSettings;
  FS.DecimalSeparator := ',';
  P := StrFmt(@B[0],'%.2x %d',[10,20]);
  WriteLn(P = PChar(@B[0]), ' ', P);
  FillChar(B,SizeOf(B),$58);
  P := StrLFmt(@B[0],3,'%.2f',[4.5],FS);
  WriteLn(P = PChar(@B[0]), ' ', P, ' ', Ord(B[3]), ' ', B[4]);
  P := StrLFmt(@B[0],0,'a',[]);
  WriteLn(P = PChar(@B[0]), ' ', Ord(B[0]))
end.
""", "TRUE 0A 20\nTRUE 4,5 0 X\nTRUE 0\n")


def test_display_width(compiler, work):
    check(compiler, work, """
{$mode objfpc}{$H+}
uses SysUtils;
var Note: UnicodeString; F: TFormatSettings;
begin
  Note := UnicodeString(#$D834#$DD1E);
  F := DefaultFormatSettings;
  F.DecimalSeparator := ',';
  WriteLn(UTF8Encode(UnicodeFormat('%3s/%3.1t/%.1f',[Note,Note+'!',2.5],F)));
  StringDisplayWidthFunc := nil;
  WriteLn(Format('%.2t!',['éclair']))
end.
""", " 𝄞/  𝄞/2,5\néc!\n", flags=("--separate",))


def test_wide_strcomp(compiler, work):
    check(compiler, work, """
program WCmp;
{$mode delphiunicode}
uses CWString, SysUtils;
var A, B:PWideChar;
begin
 A:='Écx'; B:='éCy';
 WriteLn(StrComp(A,B),' ',StrIComp(A,B),' ',StrLComp(A,B,2),' ',StrLIComp(A,B,2));
 WriteLn(StrLComp(A,B,0),' ',StrLIComp(A,B,3));
 A:='x'#0'other'; B:='X'#0'more';
 WriteLn(StrIComp(A,B),' ',StrLIComp(A,B,7));
end.
""", "-32 -32 -32 0\n0 -1\n0 0\n")
