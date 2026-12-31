unit SysUtils;
interface
type
  TTextRec = TextRec;
  TFileRec = FileRec;
  TExecuteFlags = set of (ExecInheritsHandles);
  Exception = class(TObject)
    Message: string;
    HelpContext: LongInt;
    constructor Create(const Msg: string);
    constructor CreateHelp(const Msg: string; Context: LongInt);
    constructor CreateFmt(const Fmt: string; const Args: array of const);
  end;
  ExceptClass = class of Exception;
  EAbort = class(Exception) end;
  EConvertError = class(Exception) end;
  EFormatError = class(Exception) end;
  EVariantError = class(Exception) end;
  EPropReadOnly = class(Exception) end;
  EPropWriteOnly = class(Exception) end;
  EIntfCastError = class(Exception) end;
  EObjectCheck = class(Exception) end;
  EPackageError = class(Exception) end;
  EPathTooLongException = class(Exception) end;
  ENotSupportedException = class(Exception) end;
  EDirectoryNotFoundException = class(Exception) end;
  EFileNotFoundException = class(Exception) end;
  EPathNotFoundException = class(Exception) end;
  EObjectDisposed = class(Exception) end;
  EOperationCancelled = class(Exception) end;
  EListError = class(Exception) end;
  EInvalidContainer = class(Exception) end;
  ECFError = class(Exception) end;
  ENoDynLibsSupport = class(Exception) end;
  EProgrammerNotFound = class(Exception) end;
  EMonitor = class(Exception) end;
  ENoMonitorSupportException = class(Exception) end;
  EMonitorLockException = class(EMonitor) end;
  EInvalidInsert = class(Exception) end;
  ENoThreadSupport = class(Exception) end;
  ENoWideStringSupport = class(Exception) end;
  ENoConstructException = class(Exception) end;
  EInvalidOpException = class(Exception) end;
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
  EHeapMemoryError = class(Exception) end;
  EOutOfMemory = class(EHeapMemoryError) end;
  EInvalidPointer = class(EHeapMemoryError) end;
  ESafecallException = class(Exception) end;
  EInOutError = class(Exception)
    ErrorCode: Integer;
  end;
  EOSError = class(Exception)
    ErrorCode: Integer;
  end;
  EArgumentException = class(Exception) end;
  EArgumentOutOfRangeException = class(EArgumentException) end;
  EArgumentNilException = class(EArgumentException) end;
  TBytes = array of Byte;
  EEncodingError = class(Exception) end;
  TEncoding = class
  private
    FCodePage: Integer;
    FStandard: Boolean;
    function Decode(const B: TBytes; Index, Count: Integer): AnsiString;
  public
    class function Default: TEncoding; static;
    class function ANSI: TEncoding; static;
    class function ASCII: TEncoding; static;
    class function UTF8: TEncoding; static;
    class function Unicode: TEncoding; static;
    class function BigEndianUnicode: TEncoding; static;
    class function GetEncoding(CodePage: Integer): TEncoding; static;
    function Clone: TEncoding; virtual;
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
  TAnsiStringArray = TStringArray;
  {$push}{$scopedenums on}
  TStringSplitOptions = (None,ExcludeEmpty,ExcludeLastEmpty);
  {$pop}
  TSysCharSet = set of AnsiChar;
  TWordArray = array[0..16383] of Word;
  PWordArray = ^TWordArray;
  TIntegerSet = set of 0..31;
  TFileName = type string;
  TProcedure = procedure;
  WordRec = packed record
    case Integer of
      0: (Lo, Hi: Byte);
      1: (Bytes: array[0..1] of Byte)
  end;
  LongRec = packed record
    case Integer of
      0: (Lo, Hi: Word);
      1: (Words: array[0..1] of Word);
      2: (Bytes: array[0..3] of Byte)
  end;
  Int64Rec = packed record
    case Integer of
      0: (Lo, Hi: Cardinal);
      1: (Cardinals: array[0..1] of Cardinal);
      2: (Words: array[0..3] of Word);
      3: (Bytes: array[0..7] of Byte)
  end;
  TTimeStamp = record
    Time, Date: LongInt
  end;
  TAnsiStringBuilder = class
  public type
    TCharEnumerator = record
      Builder: TAnsiStringBuilder;
      Index: Integer;
      function MoveNext: Boolean;
      function GetCurrent: AnsiChar;
      property Current: AnsiChar read GetCurrent;
    end;
  private
    FData: array of AnsiChar;
    FCount: Integer;
    function GetCapacity: Integer;
    procedure Reserve(Extra: SizeInt);
    function GetChar(Index: Integer): AnsiChar;
    procedure SetChar(Index: Integer; Value: AnsiChar);
    function AppendBytes(Source: PAnsiChar; Count: SizeInt): TAnsiStringBuilder;
  public
    constructor Create(InitialCapacity: Integer = 64);
    function Append(Value: AnsiChar): TAnsiStringBuilder; overload;
    function Append(const Value: AnsiString): TAnsiStringBuilder; overload;
    function Append(const Value: array of AnsiChar): TAnsiStringBuilder; overload;
    function Append(const Value: array of AnsiChar; Start, Count: Integer): TAnsiStringBuilder; overload;
    function AppendFormat(const Fmt: string; const Args: array of const): TAnsiStringBuilder;
    procedure Clear;
    function Remove(Start, Count: Integer): TAnsiStringBuilder;
    function Replace(const OldValue, NewValue: string): TAnsiStringBuilder; overload;
    function Replace(const OldValue, NewValue: string; Start, Count: Integer): TAnsiStringBuilder; overload;
    function Equals(Other: TAnsiStringBuilder): Boolean; reintroduce;
    function GetEnumerator: TCharEnumerator;
    function ToString: AnsiString; overload; override;
    function ToString(UpdateCapacity: Boolean): AnsiString; overload;
    function ToString(Start, Count: Integer): AnsiString; overload;
    property Length: Integer read FCount;
    property Capacity: Integer read GetCapacity;
    property Chars[Index: Integer]: AnsiChar read GetChar write SetChar; default;
  end;
  TStringBuilder = TAnsiStringBuilder;

  TStringHelper = record helper for string
    function Trim: string;
    function TrimLeft: string;
    function TrimRight: string;
    function Substring(StartIndex: SizeInt; Count: SizeInt = High(SizeInt)): string;
    function IndexOf(const Value: string; StartIndex: SizeInt = 0; Count: SizeInt = High(SizeInt)): SizeInt;
    function IndexOfAny(const Values: array of Char; StartIndex: SizeInt = 0; Count: SizeInt = High(SizeInt)): SizeInt; overload;
    function IndexOfAny(const Values: array of string; StartIndex: SizeInt = 0; Count: SizeInt = High(SizeInt)): SizeInt; overload;
    function IndexOfAny(const Values: array of string; StartIndex, Count: SizeInt; out Match: SizeInt): SizeInt; overload;
    function IndexOfUnquoted(const Value: string; QuoteStart, QuoteEnd: Char; StartIndex: SizeInt = 0): SizeInt;
    function IndexOfAnyUnquoted(const Values: array of Char; QuoteStart, QuoteEnd: Char; StartIndex: SizeInt = 0; Count: SizeInt = High(SizeInt)): SizeInt; overload;
    function IndexOfAnyUnquoted(const Values: array of string; QuoteStart, QuoteEnd: Char; StartIndex: SizeInt; out Match: SizeInt): SizeInt; overload;
    function LastIndexOf(const Value: string; StartIndex: SizeInt = High(SizeInt); Count: SizeInt = High(SizeInt)): SizeInt;
    function StartsWith(const Value: string; IgnoreCase: Boolean = False): Boolean;
    function EndsWith(const Value: string; IgnoreCase: Boolean = False): Boolean;
    class function Join(const Separator: string; const Values: array of string): string; static; overload;
    class function Join(const Separator: string; const Values: array of string; StartIndex, Count: SizeInt): string; static; overload;
    function CountChar(const C: Char): SizeInt;
    function Split(const Separators: array of Char; Count: SizeInt = 0; Options: TStringSplitOptions = TStringSplitOptions.None): TStringArray; overload;
    function Split(const Separators: array of Char; Options: TStringSplitOptions): TStringArray; overload;
    function Split(const Separators: array of Char; Quote: Char): TStringArray; overload;
    function Split(const Separators: array of Char; QuoteStart, QuoteEnd: Char; Count: SizeInt = 0; Options: TStringSplitOptions = TStringSplitOptions.None): TStringArray; overload;
    function Split(const Separators: array of Char; QuoteStart, QuoteEnd: Char; Options: TStringSplitOptions): TStringArray; overload;
    function Split(const Separators: array of string; Count: SizeInt = 0; Options: TStringSplitOptions = TStringSplitOptions.None): TStringArray; overload;
    function Split(const Separators: array of string; Options: TStringSplitOptions): TStringArray; overload;
    function Split(const Separators: array of string; Quote: Char): TStringArray; overload;
    function Split(const Separators: array of string; QuoteStart, QuoteEnd: Char; Count: SizeInt = 0; Options: TStringSplitOptions = TStringSplitOptions.None): TStringArray; overload;
    function Split(const Separators: array of string; QuoteStart, QuoteEnd: Char; Options: TStringSplitOptions): TStringArray; overload;
  end;
  TEventType = (etCustom,etInfo,etWarning,etError,etDebug);
  TEventTypes = set of TEventType;
  TReplaceFlag = (rfReplaceAll, rfIgnoreCase);
  {$push}{$packset 4}
  TReplaceFlags = set of TReplaceFlag;
  {$pop}
  TDoubleHelper = record helper for Double
    const
      MaxValue = 1.7976931348623157E+308;
      MinValue = -1.7976931348623157E+308;
      Epsilon = 4.9406564584124654E-324;
  end;
  TShortIntHelper = record helper for ShortInt
    function ToString: string; overload;
    class function ToString(const Value: ShortInt): string; static; overload;
    function ToHexString: string; overload;
    function ToHexString(Digits: Integer): string; overload;
  end;
  TByteHelper = record helper for Byte
    function ToString: string; overload;
    class function ToString(const Value: Byte): string; static; overload;
    function ToHexString: string; overload;
    function ToHexString(Digits: Integer): string; overload;
  end;
  TSmallIntHelper = record helper for SmallInt
    function ToString: string; overload;
    class function ToString(const Value: SmallInt): string; static; overload;
    function ToHexString: string; overload;
    function ToHexString(Digits: Integer): string; overload;
  end;
  TWordHelper = record helper for Word
    function ToString: string; overload;
    class function ToString(const Value: Word): string; static; overload;
    function ToHexString: string; overload;
    function ToHexString(Digits: Integer): string; overload;
  end;
  TIntegerHelper = record helper for Integer
    function ToString: string; overload;
    class function ToString(const Value: Integer): string; static; overload;
    function ToHexString: string; overload;
    function ToHexString(Digits: Integer): string; overload;
  end;
  TCardinalHelper = record helper for Cardinal
    function ToString: string; overload;
    class function ToString(const Value: Cardinal): string; static; overload;
    function ToHexString: string; overload;
    function ToHexString(Digits: Integer): string; overload;
  end;
  TInt64Helper = record helper for Int64
    function ToString: string; overload;
    class function ToString(const Value: Int64): string; static; overload;
    function ToHexString: string; overload;
    function ToHexString(Digits: Integer): string; overload;
  end;
  TQWordHelper = record helper for QWord
    function ToString: string; overload;
    class function ToString(const Value: QWord): string; static; overload;
    function ToHexString: string; overload;
    function ToHexString(Digits: Integer): string; overload;
  end;
  TLongIntHelper = TIntegerHelper;
  TDWordHelper = TCardinalHelper;
  {$push}{$scopedenums on}
  TUseBoolStrs = (False,True);
  {$pop}
  TBooleanHelper = record helper for Boolean
    function ToInteger: Integer;
    function ToString(UseBoolStrs: TUseBoolStrs = TUseBoolStrs.False): string; overload;
    class function ToString(const Value: Boolean; UseBoolStrs: TUseBoolStrs = TUseBoolStrs.False): string; static; overload;
  end;
  THandle = Integer;
  TBackTraceStrFunc = function(Address: Pointer): ShortString;
  TSystemTime = record
    Year,Month,DayOfWeek,Day,Hour,Minute,Second,MilliSecond: Word;
  end;
  TDayTable = array[1..12] of Word;
  TFloatFormat = (ffGeneral,ffExponent,ffFixed,ffNumber,ffCurrency);
  TFloatValue = (fvExtended, fvCurrency, fvSingle, fvReal, fvDouble, fvComp);
  TFloatRec = record
    Exponent: Integer;
    Negative: Boolean;
    Digits: array[0..20] of AnsiChar;
  end;
  TMonthNameArray = array[1..12] of string;
  TWeekNameArray = array[1..7] of string;
  TFormatSettings = record
    CurrencyFormat, NegCurrFormat: Byte;
    ThousandSeparator, DecimalSeparator: Char;
    CurrencyDecimals: Byte;
    DateSeparator, TimeSeparator, ListSeparator: Char;
    CurrencyString, ShortDateFormat, LongDateFormat: string;
    TimeAMString, TimePMString, ShortTimeFormat, LongTimeFormat: string;
    ShortMonthNames, LongMonthNames: TMonthNameArray;
    ShortDayNames, LongDayNames: TWeekNameArray;
    TwoDigitYearCenturyWindow: Word
  end;
  TFormatDateTimeOption = (fdoInterval);
  TFormatDateTimeOptions = set of TFormatDateTimeOption;
  TSearchRec = record
    Name: string;
    Time, Size: Int64;
    TimeStamp: TDateTime;
    Attr: Integer;
    FindHandle: Pointer;
  end;
  TRawByteSearchRec = TSearchRec;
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
  DriveDelim = DriveSeparator;
  PathSep = PathSeparator;
  faReadOnly = $01;
  faHidden = $02;
  faSysFile = $04;
  faVolumeID = $08;
  faDirectory = $10;
  faArchive = $20;
  faNormal = $80;
  faTemporary = $100;
  faAnyFile = $1FF;
  faSymLink = $400;
  feInvalidHandle = THandle(-1);
  HoursPerDay = 24;
  MinsPerHour = 60;
  SecsPerMin = 60;
  MSecsPerSec = 1000;
  MinsPerDay = MinsPerHour * HoursPerDay;
  SecsPerHour = SecsPerMin * MinsPerHour;
  SecsPerDay = SecsPerHour * HoursPerDay;
  MSecsPerDay = MSecsPerSec * SecsPerDay;
  DateDelta = 693594;
  MinDateTime: TDateTime = -693593.99999999;
  MaxDateTime: TDateTime = 2958465.99999999;
  UnixDateDelta = 25569;
  UnixEpoch = 25569.0;
  JulianEpoch = -2415018.5;
  MonthDays: array[Boolean] of TDayTable =
    ((31,28,31,30,31,30,31,31,30,31,30,31),
     (31,29,31,30,31,30,31,31,30,31,30,31));
var
  DefaultFormatSettings: TFormatSettings = (
    CurrencyFormat: 1; NegCurrFormat: 5;
    ThousandSeparator: ','; DecimalSeparator: '.';
    CurrencyDecimals: 2;
    DateSeparator: '-'; TimeSeparator: ':'; ListSeparator: ',';
    CurrencyString: '$'; ShortDateFormat: 'd/m/y'; LongDateFormat: 'dd" "mmmm" "yyyy';
    TimeAMString: 'AM'; TimePMString: 'PM'; ShortTimeFormat: 'hh:nn'; LongTimeFormat: 'hh:nn:ss';
    ShortMonthNames: ('Jan','Feb','Mar','Apr','May','Jun','Jul','Aug','Sep','Oct','Nov','Dec');
    LongMonthNames: ('January','February','March','April','May','June','July','August','September',
      'October','November','December');
    ShortDayNames: ('Sun','Mon','Tue','Wed','Thu','Fri','Sat');
    LongDayNames: ('Sunday','Monday','Tuesday','Wednesday','Thursday','Friday','Saturday');
    TwoDigitYearCenturyWindow: 50);
  FormatSettings: TFormatSettings absolute DefaultFormatSettings;
  CurrencyFormat: Byte absolute DefaultFormatSettings.CurrencyFormat;
  NegCurrFormat: Byte absolute DefaultFormatSettings.NegCurrFormat;
  ThousandSeparator: Char absolute DefaultFormatSettings.ThousandSeparator;
  DecimalSeparator: Char absolute DefaultFormatSettings.DecimalSeparator;
  CurrencyDecimals: Byte absolute DefaultFormatSettings.CurrencyDecimals;
  DateSeparator: Char absolute DefaultFormatSettings.DateSeparator;
  TimeSeparator: Char absolute DefaultFormatSettings.TimeSeparator;
  ListSeparator: Char absolute DefaultFormatSettings.ListSeparator;
  CurrencyString: string absolute DefaultFormatSettings.CurrencyString;
  ShortDateFormat: string absolute DefaultFormatSettings.ShortDateFormat;
  LongDateFormat: string absolute DefaultFormatSettings.LongDateFormat;
  TimeAMString: string absolute DefaultFormatSettings.TimeAMString;
  TimePMString: string absolute DefaultFormatSettings.TimePMString;
  ShortTimeFormat: string absolute DefaultFormatSettings.ShortTimeFormat;
  LongTimeFormat: string absolute DefaultFormatSettings.LongTimeFormat;
  ShortMonthNames: TMonthNameArray absolute DefaultFormatSettings.ShortMonthNames;
  LongMonthNames: TMonthNameArray absolute DefaultFormatSettings.LongMonthNames;
  ShortDayNames: TWeekNameArray absolute DefaultFormatSettings.ShortDayNames;
  LongDayNames: TWeekNameArray absolute DefaultFormatSettings.LongDayNames;
  TwoDigitYearCenturyWindow: Word absolute DefaultFormatSettings.TwoDigitYearCenturyWindow;
  { Boolean spellings default to TRUE and FALSE for empty lists. }
  TrueBoolStrs, FalseBoolStrs: array of string;
  BackTraceStrFunc: TBackTraceStrFunc;
  OnShowException: procedure(Msg: ShortString);
procedure ShowException(E: TObject; Addr: Pointer);
procedure Abort;
procedure OutOfMemoryError;
procedure FreeAndNil(var Obj);
function IfThen<T>(Condition: Boolean; const Yes,No: T): T; overload;
function EnsureOrder<T>(var A,B: T): Boolean;
function IntToStr(Value: Int64): string; overload; external name 'ps_int_to_str';
function IntToStr(Value: QWord): string; overload; external name 'ps_uint_to_str';
function UIntToStr(Value: QWord): string; external name 'ps_uint_to_str';
function IntToHex(Value: Int64; Digits: Integer): string; overload; external name 'ps_int_to_hex';
function IntToHex(Value: QWord; Digits: Integer): string; overload; external name 'ps_int_to_hex';
function IntToHex(Value: Integer; Digits: Integer): string; overload;
function IntToHex(Value: Byte): string; overload;
function IntToHex(Value: ShortInt): string; overload;
function IntToHex(Value: Word): string; overload;
function IntToHex(Value: SmallInt): string; overload;
function IntToHex(Value: Cardinal): string; overload;
function IntToHex(Value: Integer): string; overload;
function IntToHex(Value: Int64): string; overload;
function IntToHex(Value: QWord): string; overload;
function BoolToStr(Value: Boolean; UseBoolStrs: Boolean = False): string; overload;
function BoolToStr(Value: Boolean; const TrueText, FalseText: string): string; overload;
function TryStrToBool(const S: string; out Value: Boolean): Boolean; overload;
function TryStrToBool(const S: string; out Value: Boolean; const Settings: TFormatSettings): Boolean; overload;
function StrToBool(const S: string): Boolean; overload;
function StrToBool(const S: string; const Settings: TFormatSettings): Boolean; overload;
function StrToBoolDef(const S: string; Default: Boolean): Boolean;

procedure FloatToDecimal(out R: TFloatRec; const Value; ValueType: TFloatValue; Precision,Decimals: Integer); overload;
procedure FloatToDecimal(out R: TFloatRec; Value: Extended; Precision,Decimals: Integer); overload;
function FloatToStr(Value: Double): string; overload;
function FloatToStr(Value: Single): string; overload;
function FloatToStr(Value: Currency): string; overload;
function FloatToStr(Value: Int64): string; overload;
function FloatToStr(Value: Double; const Settings: TFormatSettings): string; overload;
function FloatToStr(Value: Single; const Settings: TFormatSettings): string; overload;
function FloatToStr(Value: Currency; const Settings: TFormatSettings): string; overload;
function FloatToStr(Value: Int64; const Settings: TFormatSettings): string; overload;
function FloatToStrF(Value: Double; Style: TFloatFormat; Precision, Digits: Integer): string; overload;
function FloatToStrF(Value: Single; Style: TFloatFormat; Precision, Digits: Integer): string; overload;
function FloatToStrF(Value: Currency; Style: TFloatFormat; Precision, Digits: Integer): string; overload;
function FloatToStrF(Value: Int64; Style: TFloatFormat; Precision, Digits: Integer): string; overload;
function FloatToStrF(Value: Double; Style: TFloatFormat; Precision, Digits: Integer; const Settings: TFormatSettings): string; overload;
function FloatToStrF(Value: Single; Style: TFloatFormat; Precision, Digits: Integer; const Settings: TFormatSettings): string; overload;
function FloatToStrF(Value: Currency; Style: TFloatFormat; Precision, Digits: Integer; const Settings: TFormatSettings): string; overload;
function FloatToStrF(Value: Int64; Style: TFloatFormat; Precision, Digits: Integer; const Settings: TFormatSettings): string; overload;
function FormatFloat(const Pattern: string; Value: Double): string; overload;
function FormatFloat(const Pattern: string; Value: Currency): string; overload;
function FormatFloat(const Pattern: string; Value: Int64): string; overload;
function FormatFloat(const Pattern: string; Value: Double; const Settings: TFormatSettings): string; overload;
function FormatFloat(const Pattern: string; Value: Currency; const Settings: TFormatSettings): string; overload;
function FormatFloat(const Pattern: string; Value: Int64; const Settings: TFormatSettings): string; overload;
function FormatCurr(const Pattern: string; Value: Currency): string; overload;
function FormatCurr(const Pattern: string; Value: Currency; const Settings: TFormatSettings): string; overload;
function CurrToStr(Value: Currency): string; overload;
function CurrToStr(Value: Currency; const Settings: TFormatSettings): string; overload;
function CurrToStrF(Value: Currency; Style: TFloatFormat; Digits: Integer): string; overload;
function CurrToStrF(Value: Currency; Style: TFloatFormat; Digits: Integer; const Settings: TFormatSettings): string; overload;

function TryStrToInt(const S: string; out Value: Integer): Boolean; external name 'ps_try_int';
function StrToInt(const S: string): Integer;
function StrToIntDef(const S: string; Default: Integer): Integer;
function TryStrToInt64(const S: string; out Value: Int64): Boolean; external name 'ps_try_int';
function StrToInt64(const S: string): Int64;
function StrToInt64Def(const S: string; Default: Int64): Int64;
function TryStrToQWord(const S: string; out Value: QWord): Boolean; external name 'ps_try_int';
function StrToQWord(const S: string): QWord;
function StrToQWordDef(const S: string; Default: QWord): QWord;
function TryStrToUInt64(const S: string; out Value: QWord): Boolean; external name 'ps_try_int';
function StrToUInt64(const S: string): QWord;
function StrToUInt64Def(const S: string; Default: QWord): QWord;
function TryStrToDWord(const S: string; out Value: Cardinal): Boolean; external name 'ps_try_int';
function StrToDWord(const S: string): Cardinal;
function StrToDWordDef(const S: string; Default: Cardinal): Cardinal;
function TryStrToUInt(const S: string; out Value: Cardinal): Boolean; external name 'ps_try_int';
function StrToUInt(const S: string): Cardinal;
function StrToUIntDef(const S: string; Default: Cardinal): Cardinal;
function TryStrToFloat(const S: string; out Value: Double): Boolean; overload;
function TryStrToFloat(const S: string; out Value: Single): Boolean; overload;
function TryStrToFloat(const S: string; out Value: Double; const Settings: TFormatSettings): Boolean; overload;
function TryStrToFloat(const S: string; out Value: Single; const Settings: TFormatSettings): Boolean; overload;
function StrToFloat(const S: string): Double; overload;
function StrToFloat(const S: string; const Settings: TFormatSettings): Double; overload;
function StrToFloatDef(const S: string; Default: Double): Double; overload;
function StrToFloatDef(const S: string; Default: Double; const Settings: TFormatSettings): Double; overload;
function TextToFloat(Buffer: PAnsiChar; out Value: Double): Boolean; overload;
function TextToFloat(Buffer: PAnsiChar; out Value: Double; const Settings: TFormatSettings): Boolean; overload;
function TryStrToCurr(const S: string; out Value: Currency): Boolean; overload;
function TryStrToCurr(const S: string; out Value: Currency; const Settings: TFormatSettings): Boolean; overload;
function StrToCurr(const S: string): Currency; overload;
function StrToCurr(const S: string; const Settings: TFormatSettings): Currency; overload;
function StrToCurrDef(const S: string; Default: Currency): Currency; overload;
function StrToCurrDef(const S: string; Default: Currency; const Settings: TFormatSettings): Currency; overload;

type
  TStringDisplayWidthFunc = function(const Text: UnicodeString; MaxWidth: SizeInt; out Width: SizeInt): SizeInt;
function CodePointDisplayWidth(const Text: UnicodeString; MaxWidth: SizeInt; out Width: SizeInt): SizeInt;
var
  StringDisplayWidthFunc: TStringDisplayWidthFunc = @CodePointDisplayWidth;

function SScanf(const S, Fmt: string; const Pointers: array of Pointer): SizeInt;
function SafeFormat(const Fmt: string; const Args: array of const): string; overload;
function SafeFormat(const Fmt: string; const Args: array of const; const Settings: TFormatSettings): string; overload;
function Format(const Fmt: string; const Args: array of const): string; overload;
function Format(const Fmt: string; const Args: array of const; const Settings: TFormatSettings): string; overload;
procedure FmtStr(var S: string; const Fmt: string; const Args: array of const);
function UnicodeFormat(const Fmt: UnicodeString; const Args: array of const): UnicodeString; overload;
function UnicodeFormat(const Fmt: UnicodeString; const Args: array of const; const Settings: TFormatSettings): UnicodeString; overload;
function WideFormat(const Fmt: WideString; const Args: array of const): WideString; overload;
function WideFormat(const Fmt: WideString; const Args: array of const; const Settings: TFormatSettings): WideString; overload;
function Trim(const S: string): string; external name 'ps_trim';
function TrimLeft(const S: string): string; external name 'ps_trim_left';
function TrimRight(const S: string): string; external name 'ps_trim_right';
function UpperCase(const S: string): string; external name 'ps_upper_case';
function LowerCase(const S: string): string; overload; external name 'ps_lower_case';
function WideLowerCase(const S: WideString): WideString; external name 'ps_wide_lower';
function WideUpperCase(const S: WideString): WideString; external name 'ps_wide_upper';
function UnicodeUpperCase(const S: UnicodeString): UnicodeString; external name 'ps_wide_upper';
function UnicodeLowerCase(const S: UnicodeString): UnicodeString; external name 'ps_wide_lower';
procedure AppendStr(var Dest: string; const S: string);
function UnicodeCompareText(const A,B: UnicodeString): PtrInt; external name 'ps_wide_compare_text';
function UnicodeCompareStr(const A,B: UnicodeString): PtrInt; external name 'ps_wide_compare';
function UnicodeSameText(const A,B: UnicodeString): Boolean;
function UnicodeSameStr(const A,B: UnicodeString): Boolean;
function WideCompareText(const A,B: WideString): Integer; external name 'ps_wide_compare_text';
function WideSameText(const A,B: WideString): Boolean;
function WideSameStr(const A,B: WideString): Boolean;
function WideCompareStr(const A,B: WideString): Integer; external name 'ps_wide_compare';
function AnsiLowerCase(const S: string): string;
function AnsiUpperCase(const S: string): string;
function CompareText(const A,B: string): Integer; external name 'ps_compare_text';
function CompareStr(const A,B: string): Integer; external name 'ps_compare_str';
function AnsiCompareStr(const A,B: string): Integer;
function AnsiCompareText(const A,B: string): Integer; external name 'ps_ansi_compare_text';
function AnsiSameStr(const A,B: string): Boolean;
function AnsiSameText(const A,B: string): Boolean;
function CompareMem(P1,P2: Pointer; Length: PtrUInt): Boolean;
function CompareMemRange(P1,P2: Pointer; Length: PtrUInt): Integer;
function LeftStr(const S: string; Count: Integer): string;
function RightStr(const S: string; Count: Integer): string;
function QuotedStr(const S: string): string;
function AnsiQuotedStr(const S: string; Quote: Char): string;
function AnsiExtractQuotedStr(var Source: PAnsiChar; Quote: Char): string;
function AnsiDequotedStr(const S: string; Quote: Char): string;
function IsValidIdent(const Ident: string; AllowDots: Boolean = False; StrictDots: Boolean = False): Boolean;
function IsDelimiter(const Delimiters,S: string; Index: Integer): Boolean;
function CharInSet(C: AnsiChar; const Chars: TSysCharSet): Boolean; overload;
function CharInSet(C: WideChar; const Chars: TSysCharSet): Boolean; overload;
function AdjustLineBreaks(const S: string): string; overload;
function AdjustLineBreaks(const S: string; Style: TTextLineBreakStyle): string; overload;
function WrapText(const Line,BreakStr: string; const BreakChars: TSysCharSet; MaxCol: Integer): string; overload;
function WrapText(const Line: string; MaxCol: Integer = 78): string; overload;
function BytesOf(const S: AnsiString): TBytes; overload;
function BytesOf(C: AnsiChar): TBytes; overload;
function BytesOf(const S: UnicodeString): TBytes; overload;
function BytesOf(C: WideChar): TBytes; overload;
function StringOf(const B: TBytes): AnsiString;
function WideBytesOf(const S: UnicodeString): TBytes;
function WideStringOf(const B: TBytes): UnicodeString;
function StrLen(P: PAnsiChar): SizeInt; overload;
function StrLen(P: PWideChar): SizeInt; overload;
function StrEnd(P: PAnsiChar): PAnsiChar;
function StrCopy(Dest,Source: PAnsiChar): PAnsiChar; overload;
function StrCopy(Dest,Source: PWideChar): PWideChar; overload;
function StrECopy(Dest,Source: PAnsiChar): PAnsiChar;
function StrLCopy(Dest,Source: PAnsiChar; MaxLen: SizeInt): PAnsiChar; overload;
function StrLCopy(Dest,Source: PWideChar; MaxLen: SizeInt): PWideChar; overload;
function StrMove(Dest,Source: PAnsiChar; Count: SizeInt): PAnsiChar;
function StrFmt(Buffer, Fmt: PAnsiChar; const Args: array of const): PAnsiChar; overload;
function StrFmt(Buffer, Fmt: PAnsiChar; const Args: array of const; const Settings: TFormatSettings): PAnsiChar; overload;
function StrLFmt(Buffer: PAnsiChar; MaxLen: Cardinal; Fmt: PAnsiChar; const Args: array of const): PAnsiChar; overload;
function StrLFmt(Buffer: PAnsiChar; MaxLen: Cardinal; Fmt: PAnsiChar; const Args: array of const; const Settings: TFormatSettings): PAnsiChar; overload;
function StrPCopy(Dest: PAnsiChar; const Source: string): PAnsiChar;
function StrCat(Dest,Source: PAnsiChar): PAnsiChar;
function StrLCat(Dest,Source: PAnsiChar; MaxLen: SizeInt): PAnsiChar;
function StrComp(A,B: PAnsiChar): SizeInt; overload;
function StrComp(A,B: PWideChar): SizeInt; overload;
function StrIComp(A,B: PAnsiChar): SizeInt; overload;
function StrIComp(A,B: PWideChar): SizeInt; overload;
function AnsiStrComp(A,B: PAnsiChar): Integer;
function AnsiStrIComp(A,B: PAnsiChar): Integer;
function AnsiStrLComp(A,B: PAnsiChar; MaxLen: SizeUInt): Integer;
function AnsiStrLIComp(A,B: PAnsiChar; MaxLen: SizeUInt): Integer;
function StrLComp(A,B: PAnsiChar; MaxLen: SizeInt): SizeInt; overload;
function StrLComp(A,B: PWideChar; MaxLen: SizeInt): SizeInt; overload;
function StrLIComp(A,B: PAnsiChar; MaxLen: SizeInt): SizeInt; overload;
function StrLIComp(A,B: PWideChar; MaxLen: SizeInt): SizeInt; overload;
function StrScan(P: PAnsiChar; C: AnsiChar): PAnsiChar;
function StrRScan(P: PAnsiChar; C: AnsiChar): PAnsiChar;
function StrPos(P,Part: PAnsiChar): PAnsiChar;
function StrUpper(P: PAnsiChar): PAnsiChar;
function StrLower(P: PAnsiChar): PAnsiChar;
{ StrAlloc stores the buffer size immediately before the returned pointer. }
function StrAlloc(Size: Cardinal): PAnsiChar;
function WideStrAlloc(Size: Cardinal): PWideChar;
function StrBufSize(P: PAnsiChar): Cardinal; overload;
function StrBufSize(P: PWideChar): Cardinal; overload;
function StrNew(P: PAnsiChar): PAnsiChar; overload;
function StrNew(P: PWideChar): PWideChar; overload;
procedure StrDispose(P: PAnsiChar); overload;
procedure StrDispose(P: PWideChar); overload;
function StrPLCopy(Dest: PAnsiChar; const S: string; MaxLen: SizeInt): PAnsiChar; external name 'ps_strplcopy';
function StrPas(P: PAnsiChar): AnsiString; overload;
function StrPas(P: PWideChar): UnicodeString; overload;
function SameText(const A,B: string): Boolean;
function SameStr(const A,B: string): Boolean;
function StringReplace(const S,OldPattern,NewPattern: string; Flags: TReplaceFlags; out Count: SizeInt): string; overload;
function StringReplace(const S,OldPattern,NewPattern: string; Flags: TReplaceFlags; out Count: Integer): string; overload;
function StringReplace(const S,OldPattern,NewPattern: string; Flags: TReplaceFlags): string; overload;
function UnicodeStringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags; out Count: SizeInt): UnicodeString; overload;
function UnicodeStringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags; out Count: Integer): UnicodeString; overload;
function UnicodeStringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags): UnicodeString; overload;
function WideStringReplace(const S,OldPattern,NewPattern: WideString; Flags: TReplaceFlags; out Count: SizeInt): WideString; overload;
function WideStringReplace(const S,OldPattern,NewPattern: WideString; Flags: TReplaceFlags; out Count: Integer): WideString; overload;
function WideStringReplace(const S,OldPattern,NewPattern: WideString; Flags: TReplaceFlags): WideString; overload;
function StringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags; out Count: SizeInt): UnicodeString; overload;
function StringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags; out Count: Integer): UnicodeString; overload;
function StringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags): UnicodeString; overload;
function LastDelimiter(const Delimiters,S: string): Integer;
function GetEnvironmentVariable(const Name: string): string; external name 'ps_getenv';
function GetEnvironmentVariableCount: Integer; external name 'ps_env_count';
function GetEnvironmentString(Index: Integer): string; external name 'ps_env_entry';
function GetTickCount64: QWord; external name 'ps_ticks';
procedure Sleep(Milliseconds: Cardinal); external name 'ps_sleep';
function GetLastOSError: Integer; external name 'ps_os_error';
function SysErrorMessage(Code: Integer): string; external name 'ps_os_message';
procedure RaiseLastOSError;
function ExecuteProcess(const Path,ComLine: string; Flags: TExecuteFlags = []): Integer; overload;
function ExecuteProcess(const Path: string; const ComLine: array of string; Flags: TExecuteFlags = []): Integer; overload;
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
function FileGetDate(Handle: THandle): Int64; overload; external name 'ps_file_get_date';
function FileGetDate(Handle: THandle; out Value: TDateTime): Boolean; overload;
function FileGetDateUTC(Handle: THandle; out Value: TDateTime): Boolean;
function FileSetDate(Handle: THandle; Age: Int64): Integer; overload; external name 'ps_file_set_handle_date';
function FileSetDate(const Name: string; Age: Int64): Integer; overload; external name 'ps_file_set_date';
function FileAge(const Name: string): Int64; overload; external name 'ps_file_age';
function FileAge(const Name: string; out Value: TDateTime; FollowLink: Boolean = True): Boolean; overload;
function FileExists(const Name: string): Boolean; external name 'ps_file_exists';
function RenameFile(const OldName,NewName: string): Boolean; external name 'ps_rename_file';
function DeleteFile(const Name: string): Boolean; external name 'ps_delete_file';
function GetCurrentDir: string;
function SetCurrentDir(const Path: string): Boolean; external name 'ps_set_current_dir';
function CreateDir(const Path: string): Boolean; external name 'ps_create_dir';
function RemoveDir(const Path: string): Boolean; external name 'ps_remove_dir';
function DirectoryExists(const Path: string): Boolean; external name 'ps_directory_exists';
function ExpandFileName(const Path: string): string; overload; external name 'ps_expand_file_name';
function ExpandFileName(const Path,BasePath: string): string; overload; external name 'ps_expand_file_name_at';
function IncludeTrailingPathDelimiter(const Path: string): string;
function ExcludeTrailingPathDelimiter(const Path: string): string;
function IncludeTrailingBackslash(const Path: string): string;
function ExcludeTrailingBackslash(const Path: string): string;
function IncludeLeadingPathDelimiter(const Path: string): string;
function ExcludeLeadingPathDelimiter(const Path: string): string;
function IsPathDelimiter(const Path: string; Index: Integer): Boolean;
function SetDirSeparators(const Path: string): string;
procedure DoDirSeparators(var Path: string);
function ConcatPaths(const Paths: array of string): string;
function ExtractRelativePath(const Base,Dest: string): string;
function SameFileName(const A,B: string): Boolean;
function FileSearch(const Name,Path: string): string;
function FileIsReadOnly(const Name: string): Boolean;
function ExtractFilePath(const Path: string): string;
function ExtractFileDir(const Path: string): string;
function ExtractFileDrive(const Path: string): string;
function ExtractFileName(const Path: string): string;
function ExtractFileExt(const Path: string): string;
function ChangeFileExt(const Path,Extension: string): string;
function ChangeFilePath(const Name,Path: string): string;
function ForceDirectories(const Path: string): Boolean;
function GetTempDir(Global: Boolean = False): string;
function GetTempFileName: string; overload;
function GetTempFileName(const Dir, Prefix: string): string; overload;
function GetUserDir: string;
function ApplicationName: string;
function GetAppConfigDir(Global: Boolean): string;
function FindFirst(const Pattern: string; Attr: Integer; out Entry: TSearchRec): Integer; overload;
function FindNext(var Entry: TSearchRec): Integer; overload;
procedure FindClose(var Entry: TSearchRec); overload;
function FindFirst(const Pattern: UnicodeString; Attr: Integer; out Entry: TUnicodeSearchRec): Integer; overload;
function FindNext(var Entry: TUnicodeSearchRec): Integer; overload;
procedure FindClose(var Entry: TUnicodeSearchRec); overload;
function Now: TDateTime; external name 'ps_now';
function NowUTC: TDateTime; external name 'ps_now_utc';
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
function DecodeDateFully(const Value: TDateTime; out Year,Month,Day,DOW: Word): Boolean;
procedure DecodeDate(Value: TDateTime; out Year,Month,Day: Word); external name 'ps_decode_date';
procedure DecodeTime(Value: TDateTime; out Hour,Minute,Second,MS: Word); external name 'ps_decode_time';
function DayOfWeek(Value: TDateTime): Word; external name 'ps_day_of_week';
function FormatDateTime(const Fmt: string; Value: TDateTime; Options: TFormatDateTimeOptions = []): string; overload;
function FormatDateTime(const Fmt: string; Value: TDateTime; const Settings: TFormatSettings; Options: TFormatDateTimeOptions = []): string; overload;
procedure DateTimeToString(out S: string; const Fmt: string; Value: TDateTime; Options: TFormatDateTimeOptions = []); overload;
procedure DateTimeToString(out S: string; const Fmt: string; Value: TDateTime; const Settings: TFormatSettings; Options: TFormatDateTimeOptions = []); overload;
function DateTimeToStr(Value: TDateTime; ForceTime: Boolean = False): string; overload;
function DateTimeToStr(Value: TDateTime; const Settings: TFormatSettings; ForceTime: Boolean = False): string; overload;
function DateToStr(Value: TDateTime): string; overload;
function DateToStr(Value: TDateTime; const Settings: TFormatSettings): string; overload;
function TimeToStr(Value: TDateTime): string; overload;
function TimeToStr(Value: TDateTime; const Settings: TFormatSettings): string; overload;
function TryStrToDate(const S: string; out Value: TDateTime): Boolean; overload;
function TryStrToDate(const S: string; out Value: TDateTime; Separator: Char): Boolean; overload;
function TryStrToDate(const S: string; out Value: TDateTime; const Pattern: string; Separator: Char = #0): Boolean; overload;
function TryStrToDate(const S: string; out Value: TDateTime; const Settings: TFormatSettings): Boolean; overload;
function TryStrToTime(const S: string; out Value: TDateTime; Separator: Char = #0): Boolean; overload;
function TryStrToTime(const S: string; out Value: TDateTime; const Settings: TFormatSettings): Boolean; overload;
function TryStrToDateTime(const S: string; out Value: TDateTime): Boolean; overload;
function TryStrToDateTime(const S: string; out Value: TDateTime; const Settings: TFormatSettings): Boolean; overload;
function StrToDate(const S: string): TDateTime; overload;
function StrToDate(const S: string; Separator: Char): TDateTime; overload;
function StrToDate(const S,Pattern: string; Separator: Char = #0): TDateTime; overload;
function StrToDate(const S: string; const Settings: TFormatSettings): TDateTime; overload;
function StrToTime(const S: string; Separator: Char = #0): TDateTime; overload;
function StrToTime(const S: string; const Settings: TFormatSettings): TDateTime; overload;
function StrToDateTime(const S: string): TDateTime; overload;
function StrToDateTime(const S: string; const Settings: TFormatSettings): TDateTime; overload;
function StrToDateDef(const S: string; Default: TDateTime): TDateTime;
function StrToTimeDef(const S: string; Default: TDateTime; Separator: Char = #0): TDateTime;
function StrToDateTimeDef(const S: string; Default: TDateTime): TDateTime;
function DateTimeToTimeStamp(Value: TDateTime): TTimeStamp;
function TimeStampToDateTime(const Value: TTimeStamp): TDateTime;
function MSecsToTimeStamp(MSecs: Comp): TTimeStamp;
function TimeStampToMSecs(const Value: TTimeStamp): Comp;
function FileDateToDateTime(FileDate: Int64): TDateTime;
function DateTimeToFileDate(Value: TDateTime): Int64;
procedure DateTimeToSystemTime(Value: TDateTime; out T: TSystemTime);
function SystemTimeToDateTime(const T: TSystemTime): TDateTime;
procedure GetLocalTime(out T: TSystemTime);
function Supports(const Instance: IInterface; const IID: TGUID; out Intf): Boolean; overload;
function Supports(const Instance: TObject; const IID: TGUID; out Intf): Boolean; overload;
function Supports(const Instance: IInterface; const IID: TGUID): Boolean; overload;
function Supports(const Instance: TObject; const IID: TGUID): Boolean; overload;
function Supports(const Instance: TObject; const IID: ShortString; out Intf): Boolean; overload;
function Supports(const Instance: TObject; const IID: ShortString): Boolean; overload;
function Supports(const AClass: TClass; const IID: TGUID): Boolean; overload;
function Supports(const AClass: TClass; const IID: ShortString): Boolean; overload;
function CreateGUID(out Id: TGUID): Integer;
function IsEqualGUID(const A,B: TGUID): Boolean;
function GUIDToString(const Id: TGUID): string;
function TryStringToGUID(const S: string; out Id: TGUID): Boolean;
function StringToGUID(const S: string): TGUID;
implementation
uses NumberText, Strings, ProcessSupport;
function TryFloat(const S: string; out Value: Double; Sep: Char): Boolean; external name 'ps_try_float';
function LocalTimestamp(Seconds: Int64; UTC: Boolean): TDateTime; external name 'ps_unix_to_date';
function UnixTimestamp(Value: TDateTime; UTC: Boolean): Int64; external name 'ps_date_to_unix';
function HasGUID(AClass: TClass; const IID: TGUID): Boolean; external name 'ps_class_has_guid';
function HasNamed(AClass: TClass; const IID: ShortString): Boolean; external name 'ps_class_has_name';
function RandomByte: Byte; external name 'ps_random_byte';
function OpenSearch(const Pattern: string; Attr: Integer): Pointer; external name 'ps_find_open';
function NextSearch(Handle: Pointer; out Name: string; out Attr: Integer;
                    out Size,Modified: Int64): Integer; external name 'ps_find_next';
procedure CloseSearch(Handle: Pointer); external name 'ps_find_close';
var
  StandardDefault, StandardANSI, StandardASCII, StandardUTF8, StandardUnicode, StandardBE, Standard1251, Standard1252: Pointer;
class function TEncoding.GetEncoding(CodePage: Integer): TEncoding;
begin
  if CodePage = 0 then CodePage := DefaultSystemCodePage;
  case CodePage of
    65001, 1200, 1201, 1251, 1252, CP_ASCII: ;
    else raise EEncodingError.Create('Unsupported code page')
  end;
  Result := TEncoding.Create;
  Result.FCodePage := CodePage
end;
function TEncoding.Clone: TEncoding;
begin
  Result := TEncoding.Create;
  Result.FCodePage := FCodePage
end;
class function TEncoding.IsStandardEncoding(E: TEncoding): Boolean;
begin Result := (E <> nil) and E.FStandard end;

{ Publish immutable shared encodings only when requested. }
function StandardEncoding(var Slot: Pointer; Code: Integer): TEncoding;
var Existing: Pointer;
begin
  Result := TEncoding(InterlockedCompareExchange(Slot,nil,nil));
  if Result <> nil then Exit;
  Result := TEncoding.Create;
  Result.FCodePage := Code;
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
    CP_ASCII: Result := ASCII;
    1251: Result := StandardEncoding(Standard1251,1251);
    1252: Result := StandardEncoding(Standard1252,1252);
    0, 65001: Result := StandardEncoding(StandardDefault,65001);
    else raise EEncodingError.Create('Unsupported default code page')
  end
end;
class function TEncoding.ANSI: TEncoding;
begin Result := StandardEncoding(StandardANSI,0) end;
class function TEncoding.ASCII: TEncoding;
begin Result := StandardEncoding(StandardASCII,CP_ASCII) end;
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
constructor Exception.CreateHelp(const Msg: string; Context: LongInt);
begin
  inherited Create;
  Message := Msg;
  HelpContext := Context
end;
constructor Exception.CreateFmt(const Fmt: string; const Args: array of const);
begin
  inherited Create;
  Message := Format(Fmt,Args)
end;
procedure ShowException(E: TObject; Addr: Pointer);
var Msg: ShortString;
begin
  Msg := 'Exception at ' + HexStr(Addr) + ': ' + E.ClassName;
  if E is Exception then Msg := Msg + ':' + LineEnding + Exception(E).Message;
  if Msg[Length(Msg)] <> '.' then Msg := Msg + '.';
  if IsConsole then WriteLn(Msg)
  else if Assigned(OnShowException) then OnShowException(Msg)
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
{ Fixed formats use the same digits as Write. Other formats use TDecimal. }
function FixedStyle(S: string; Style: TFloatFormat; const Settings: TFormatSettings): string;
var Positive: Boolean; Group: Char;
begin
  if Style = ffFixed then Group := #0 else Group := Settings.ThousandSeparator;
  Positive := Punctuate(S,Settings.DecimalSeparator,Group);
  if Style = ffCurrency then
    Result := CurrencyText(S,Settings.CurrencyString,not Positive,Settings.CurrencyFormat,Settings.NegCurrFormat)
  else if Positive then Result := S
  else Result := '-' + S
end;
function DecimalStyle(const D: TDecimal; Style: TFloatFormat; Precision, Digits: Integer;
  const Settings: TFormatSettings): string;
begin
  if Style = ffExponent then Result := ExponentText(D,Precision,Digits,Settings.DecimalSeparator)
  else Result := GeneralText(D,Precision,Settings.DecimalSeparator);
  if D.Negative then Result := '-' + Result
end;
function RealText(Value: Double; Narrow: Boolean; Style: TFloatFormat; Precision, Digits: Integer;
  const Settings: TFormatSettings): string;
begin
  if not Finite(Value,Result) then begin
    if Style = ffCurrency then
      Result := CurrencyText(Result,Settings.CurrencyString,False,Settings.CurrencyFormat,0);
    Exit
  end;
  if Narrow and (Precision > 10) then Precision := 10
  else if Precision > 17 then Precision := 17;
  if Digits > MaxDecimals then Digits := MaxDecimals;
  if Style in [ffGeneral,ffExponent] then
    Result := DecimalStyle(ToDecimal(Value,Precision,Narrow),Style,Precision,Digits,Settings)
  else Result := FixedStyle(FixedText(Value,Narrow,Digits),Style,Settings)
end;
function CurrencyStyle(Value: Currency; Style: TFloatFormat; Precision, Digits: Integer;
  const Settings: TFormatSettings): string;
begin
  if Digits > MaxDecimals then Digits := MaxDecimals;
  if Style = ffExponent then
    if Precision > 17 then Precision := 17;
  if Style in [ffGeneral,ffExponent] then
    Exit(DecimalStyle(ToDecimal(Value),Style,Precision,Digits,Settings));
  if Digits < 0 then Digits := 0;
  Str(Value:0:Digits,Result);
  Result := FixedStyle(Result,Style,Settings)
end;
function PatternStyle(const Pattern: string; Value: Double; const D: TDecimal; const Settings: TFormatSettings): string;
var Section: string; Signed: Boolean;
begin
  if Finite(Value,Result) then begin
    Section := PatternSection(Pattern,D,Signed);
    if (Section = '') or ((D.Exponent > 17) and not HasExponent(Section)) then
      Result := RealText(Value,False,ffGeneral,15,0,Settings)
    else begin
      Result := PatternText(Section,D,Settings.DecimalSeparator,Settings.ThousandSeparator);
      if Signed then Result := '-' + Result
    end
  end else if Value <> Value then Result := 'NaN'
end;
procedure FloatToDecimal(out R: TFloatRec; const Value; ValueType: TFloatValue; Precision,Decimals: Integer);
const MaxDigits: array[TFloatValue] of Integer = (17,19,10,16,16,17);
var D: TDecimal; X: Double; Special: string; N: Integer; Limit: Int64;
begin
  { FPC interprets fvComp as scaled integer storage on non-x87 targets. }
  if ValueType in [fvCurrency,fvComp] then
    D := ToDecimal(PCurrency(@Value)^)
  else begin
    if ValueType = fvSingle then X := PSingle(@Value)^ else X := PDouble(@Value)^;
    if not Finite(X,Special) then begin
      if X <> X then R.Exponent := -32768 else R.Exponent := 32767;
      R.Negative := X < 0;
      R.Digits[0] := #0;
      Exit
    end;
    D := ToDecimal(X,17,ValueType = fvSingle)
  end;
  R.Negative := D.Negative;
  R.Exponent := D.Exponent;
  if Precision > MaxDigits[ValueType] then Precision := MaxDigits[ValueType];
  Limit := Int64(Decimals) + D.Exponent;
  if Limit < 0 then Precision := -1 else if Limit < Precision then Precision := Limit;
  RoundDigits(D,Precision);
  N := Length(D.Digits);
  if N > 0 then begin
    R.Exponent := D.Exponent;
    Move(D.Digits[1],R.Digits[0],N)
  end;
  R.Digits[N] := #0
end;

procedure FloatToDecimal(out R: TFloatRec; Value: Extended; Precision,Decimals: Integer);
begin FloatToDecimal(R,Value,fvExtended,Precision,Decimals) end;

function FloatToStr(Value: Double): string;
begin Result := RealText(Value,False,ffGeneral,15,0,DefaultFormatSettings) end;
function FloatToStrF(Value: Double; Style: TFloatFormat; Precision, Digits: Integer): string;
begin Result := RealText(Value,False,Style,Precision,Digits,DefaultFormatSettings) end;
function FormatFloat(const Pattern: string; Value: Double): string;
begin Result := PatternStyle(Pattern,Value,ToDecimal(Double(Value),17,False),DefaultFormatSettings) end;
function FloatToStr(Value: Single): string;
begin Result := RealText(Value,True,ffGeneral,15,0,DefaultFormatSettings) end;
function FloatToStrF(Value: Single; Style: TFloatFormat; Precision, Digits: Integer): string;
begin Result := RealText(Value,True,Style,Precision,Digits,DefaultFormatSettings) end;
function FloatToStr(Value: Currency): string;
begin Result := CurrencyStyle(Value,ffGeneral,15,0,DefaultFormatSettings) end;
function FloatToStrF(Value: Currency; Style: TFloatFormat; Precision, Digits: Integer): string;
begin Result := CurrencyStyle(Value,Style,Precision,Digits,DefaultFormatSettings) end;
function FormatFloat(const Pattern: string; Value: Currency): string;
begin Result := PatternStyle(Pattern,Value,ToDecimal(Double(Value),17,False),DefaultFormatSettings) end;
function FloatToStr(Value: Int64): string;
begin Result := RealText(Value,False,ffGeneral,16,0,DefaultFormatSettings) end;
function FloatToStrF(Value: Int64; Style: TFloatFormat; Precision, Digits: Integer): string;
begin Result := RealText(Value,False,Style,Precision+1,Digits,DefaultFormatSettings) end;
function FormatFloat(const Pattern: string; Value: Int64): string;
begin Result := PatternStyle(Pattern,Value,ToDecimal(Double(Value),17,False),DefaultFormatSettings) end;
function FormatCurr(const Pattern: string; Value: Currency): string;
begin Result := PatternStyle(Pattern,Value,ToDecimal(Value),DefaultFormatSettings) end;
function CurrToStr(Value: Currency): string;
begin Result := CurrencyStyle(Value,ffGeneral,19,0,DefaultFormatSettings) end;
function CurrToStrF(Value: Currency; Style: TFloatFormat; Digits: Integer): string;
begin Result := CurrencyStyle(Value,Style,19,Digits,DefaultFormatSettings) end;
function FloatToStr(Value: Double; const Settings: TFormatSettings): string;
begin Result := RealText(Value,False,ffGeneral,15,0,Settings) end;
function FloatToStrF(Value: Double; Style: TFloatFormat; Precision, Digits: Integer; const Settings: TFormatSettings): string;
begin Result := RealText(Value,False,Style,Precision,Digits,Settings) end;
function FormatFloat(const Pattern: string; Value: Double; const Settings: TFormatSettings): string;
begin Result := PatternStyle(Pattern,Value,ToDecimal(Double(Value),17,False),Settings) end;
function FloatToStr(Value: Single; const Settings: TFormatSettings): string;
begin Result := RealText(Value,True,ffGeneral,15,0,Settings) end;
function FloatToStrF(Value: Single; Style: TFloatFormat; Precision, Digits: Integer; const Settings: TFormatSettings): string;
begin Result := RealText(Value,True,Style,Precision,Digits,Settings) end;
function FloatToStr(Value: Currency; const Settings: TFormatSettings): string;
begin Result := CurrencyStyle(Value,ffGeneral,15,0,Settings) end;
function FloatToStrF(Value: Currency; Style: TFloatFormat; Precision, Digits: Integer; const Settings: TFormatSettings): string;
begin Result := CurrencyStyle(Value,Style,Precision,Digits,Settings) end;
function FormatFloat(const Pattern: string; Value: Currency; const Settings: TFormatSettings): string;
begin Result := PatternStyle(Pattern,Value,ToDecimal(Double(Value),17,False),Settings) end;
function FloatToStr(Value: Int64; const Settings: TFormatSettings): string;
begin Result := RealText(Value,False,ffGeneral,16,0,Settings) end;
function FloatToStrF(Value: Int64; Style: TFloatFormat; Precision, Digits: Integer; const Settings: TFormatSettings): string;
begin Result := RealText(Value,False,Style,Precision+1,Digits,Settings) end;
function FormatFloat(const Pattern: string; Value: Int64; const Settings: TFormatSettings): string;
begin Result := PatternStyle(Pattern,Value,ToDecimal(Double(Value),17,False),Settings) end;
function FormatCurr(const Pattern: string; Value: Currency; const Settings: TFormatSettings): string;
begin Result := PatternStyle(Pattern,Value,ToDecimal(Value),Settings) end;
function CurrToStr(Value: Currency; const Settings: TFormatSettings): string;
begin Result := CurrencyStyle(Value,ffGeneral,19,0,Settings) end;
function CurrToStrF(Value: Currency; Style: TFloatFormat; Digits: Integer; const Settings: TFormatSettings): string;
begin Result := CurrencyStyle(Value,Style,19,Digits,Settings) end;
function TShortIntHelper.ToString: string;
begin Result := IntToStr(Self) end;
class function TShortIntHelper.ToString(const Value: ShortInt): string;
begin Result := IntToStr(Value) end;
function TShortIntHelper.ToHexString: string;
begin Result := IntToHex(Self) end;
function TShortIntHelper.ToHexString(Digits: Integer): string;
begin Result := IntToHex(Integer(Self),Digits) end;

function TByteHelper.ToString: string;
begin Result := IntToStr(Self) end;
class function TByteHelper.ToString(const Value: Byte): string;
begin Result := IntToStr(Value) end;
function TByteHelper.ToHexString: string;
begin Result := IntToHex(Self) end;
function TByteHelper.ToHexString(Digits: Integer): string;
begin Result := IntToHex(Integer(Self),Digits) end;

function TSmallIntHelper.ToString: string;
begin Result := IntToStr(Self) end;
class function TSmallIntHelper.ToString(const Value: SmallInt): string;
begin Result := IntToStr(Value) end;
function TSmallIntHelper.ToHexString: string;
begin Result := IntToHex(Self) end;
function TSmallIntHelper.ToHexString(Digits: Integer): string;
begin Result := IntToHex(Integer(Self),Digits) end;

function TWordHelper.ToString: string;
begin Result := IntToStr(Self) end;
class function TWordHelper.ToString(const Value: Word): string;
begin Result := IntToStr(Value) end;
function TWordHelper.ToHexString: string;
begin Result := IntToHex(Self) end;
function TWordHelper.ToHexString(Digits: Integer): string;
begin Result := IntToHex(Integer(Self),Digits) end;

function TIntegerHelper.ToString: string;
begin Result := IntToStr(Self) end;
class function TIntegerHelper.ToString(const Value: Integer): string;
begin Result := IntToStr(Value) end;
function TIntegerHelper.ToHexString: string;
begin Result := IntToHex(Self) end;
function TIntegerHelper.ToHexString(Digits: Integer): string;
begin Result := IntToHex(Self,Digits) end;

function TCardinalHelper.ToString: string;
begin Result := IntToStr(Self) end;
class function TCardinalHelper.ToString(const Value: Cardinal): string;
begin Result := IntToStr(Value) end;
function TCardinalHelper.ToHexString: string;
begin Result := IntToHex(Self) end;
function TCardinalHelper.ToHexString(Digits: Integer): string;
begin Result := IntToHex(Self,Digits) end;

function TInt64Helper.ToString: string;
begin Result := IntToStr(Self) end;
class function TInt64Helper.ToString(const Value: Int64): string;
begin Result := IntToStr(Value) end;
function TInt64Helper.ToHexString: string;
begin Result := IntToHex(Self) end;
function TInt64Helper.ToHexString(Digits: Integer): string;
begin Result := IntToHex(Self,Digits) end;

function TQWordHelper.ToString: string;
begin Result := IntToStr(Self) end;
class function TQWordHelper.ToString(const Value: QWord): string;
begin Result := IntToStr(Value) end;
function TQWordHelper.ToHexString: string;
begin Result := IntToHex(Self) end;
function TQWordHelper.ToHexString(Digits: Integer): string;
begin Result := IntToHex(Self,Digits) end;

function TBooleanHelper.ToInteger: Integer;
begin Result := Ord(Self) end;
function TBooleanHelper.ToString(UseBoolStrs: TUseBoolStrs): string;
begin Result := BoolToStr(Self,UseBoolStrs=TUseBoolStrs.True) end;
class function TBooleanHelper.ToString(const Value: Boolean; UseBoolStrs: TUseBoolStrs): string;
begin Result := BoolToStr(Value,UseBoolStrs=TUseBoolStrs.True) end;

function IntToHex(Value: Byte): string;
begin Result := IntToHex(Int64(Value),2) end;
function IntToHex(Value: ShortInt): string;
begin Result := IntToHex(Int64(Byte(Value)),2) end;
function IntToHex(Value: Word): string;
begin Result := IntToHex(Int64(Value),4) end;
function IntToHex(Value: SmallInt): string;
begin Result := IntToHex(Int64(Word(Value)),4) end;
function IntToHex(Value: Cardinal): string;
begin Result := IntToHex(Int64(Value),8) end;
function IntToHex(Value: Integer): string;
begin Result := IntToHex(Cardinal(Value),8) end;
function IntToHex(Value: Int64): string;
begin Result := IntToHex(Value,16) end;
function IntToHex(Value: QWord): string;
begin Result := IntToHex(Value,16) end;
function IfThen<T>(Condition: Boolean; const Yes,No: T): T;
begin
  if Condition then Result := Yes else Result := No
end;
function EnsureOrder<T>(var A,B: T): Boolean;
var Temp: T;
begin
  Result := A > B;
  if Result then begin
    Temp := A;
    A := B;
    B := Temp
  end
end;
function IntToHex(Value: Integer; Digits: Integer): string;
begin Result := IntToHex(Int64(Cardinal(Value)),Digits) end;

function BoolToStr(Value: Boolean; const TrueText, FalseText: string): string;
begin if Value then Result := TrueText else Result := FalseText end;
function BoolToStr(Value: Boolean; UseBoolStrs: Boolean): string;
begin
  if not UseBoolStrs then Result := BoolToStr(Value,'-1','0')
  else if Value and (Length(TrueBoolStrs) > 0) then Result := TrueBoolStrs[0]
  else if not Value and (Length(FalseBoolStrs) > 0) then Result := FalseBoolStrs[0]
  else Result := BoolToStr(Value,'True','False')
end;
function Listed(const S: string; const Values: array of string; const Default: string): Boolean;
var I: Integer;
begin
  if Length(Values) = 0 then Exit(CompareText(S,Default) = 0);
  for I := 0 to High(Values) do if CompareText(S,Values[I]) = 0 then Exit(True);
  Result := False
end;
function TryStrToBool(const S: string; out Value: Boolean; const Settings: TFormatSettings): Boolean;
var Number: Double;
begin
  Result := True;
  Value := False;
  if TryStrToFloat(S,Number,Settings) then Value := Number <> 0
  else if Listed(S,TrueBoolStrs,'TRUE') then Value := True
  else Result := Listed(S,FalseBoolStrs,'FALSE')
end;
function TryStrToBool(const S: string; out Value: Boolean): Boolean;
begin Result := TryStrToBool(S,Value,DefaultFormatSettings) end;
function StrToBool(const S: string; const Settings: TFormatSettings): Boolean;
begin
  if not TryStrToBool(S,Result,Settings) then raise EConvertError.Create('"' + S + '" is not a valid boolean.')
end;
function StrToBool(const S: string): Boolean;
begin Result := StrToBool(S,DefaultFormatSettings) end;
function StrToBoolDef(const S: string; Default: Boolean): Boolean;
begin if not TryStrToBool(S,Result) then Result := Default end;

procedure InvalidNumber(const S, Kind: string);
begin raise EConvertError.Create('"' + S + '" is an invalid ' + Kind) end;
function StrToInt(const S: string): Integer;
begin if not TryStrToInt(S,Result) then InvalidNumber(S,'integer') end;
function StrToIntDef(const S: string; Default: Integer): Integer;
begin if not TryStrToInt(S,Result) then Result := Default end;
function StrToInt64(const S: string): Int64;
begin if not TryStrToInt64(S,Result) then InvalidNumber(S,'integer') end;
function StrToInt64Def(const S: string; Default: Int64): Int64;
begin if not TryStrToInt64(S,Result) then Result := Default end;
function StrToQWord(const S: string): QWord;
begin if not TryStrToQWord(S,Result) then InvalidNumber(S,'integer') end;
function StrToQWordDef(const S: string; Default: QWord): QWord;
begin if not TryStrToQWord(S,Result) then Result := Default end;
function StrToUInt64(const S: string): QWord;
begin if not TryStrToUInt64(S,Result) then InvalidNumber(S,'integer') end;
function StrToUInt64Def(const S: string; Default: QWord): QWord;
begin if not TryStrToUInt64(S,Result) then Result := Default end;
function StrToDWord(const S: string): Cardinal;
begin if not TryStrToDWord(S,Result) then InvalidNumber(S,'integer') end;
function StrToDWordDef(const S: string; Default: Cardinal): Cardinal;
begin if not TryStrToDWord(S,Result) then Result := Default end;
function StrToUInt(const S: string): Cardinal;
begin if not TryStrToUInt(S,Result) then InvalidNumber(S,'integer') end;
function StrToUIntDef(const S: string; Default: Cardinal): Cardinal;
begin if not TryStrToUInt(S,Result) then Result := Default end;
function TryStrToFloat(const S: string; out Value: Double; const Settings: TFormatSettings): Boolean;
begin Result := TryFloat(S,Value,Settings.DecimalSeparator) end;
function TryStrToFloat(const S: string; out Value: Double): Boolean;
begin Result := TryFloat(S,Value,DecimalSeparator) end;
function TryStrToFloat(const S: string; out Value: Single; const Settings: TFormatSettings): Boolean;
var Wide: Double;
begin
  Value := 0;
  Result := TryFloat(S,Wide,Settings.DecimalSeparator);
  if Result then Value := Wide
end;
function TryStrToFloat(const S: string; out Value: Single): Boolean;
begin Result := TryStrToFloat(S,Value,DefaultFormatSettings) end;
function StrToFloat(const S: string; const Settings: TFormatSettings): Double;
begin if not TryStrToFloat(S,Result,Settings) then InvalidNumber(S,'float') end;
function StrToFloat(const S: string): Double;
begin Result := StrToFloat(S,DefaultFormatSettings) end;
function StrToFloatDef(const S: string; Default: Double; const Settings: TFormatSettings): Double;
begin if not TryStrToFloat(S,Result,Settings) then Result := Default end;
function StrToFloatDef(const S: string; Default: Double): Double;
begin Result := StrToFloatDef(S,Default,DefaultFormatSettings) end;
function TextToFloat(Buffer: PAnsiChar; out Value: Double; const Settings: TFormatSettings): Boolean;
begin Result := TryStrToFloat(StrPas(Buffer),Value,Settings) end;
function TextToFloat(Buffer: PAnsiChar; out Value: Double): Boolean;
begin Result := TextToFloat(Buffer,Value,DefaultFormatSettings) end;

function TryStrToCurr(const S: string; out Value: Currency; const Settings: TFormatSettings): Boolean;
var T: string; I, Code: Integer;
begin
  T := Trim(S);
  if Settings.DecimalSeparator <> '.' then
    for I := 1 to Length(T) do
      if T[I] = Settings.DecimalSeparator then T[I] := '.'
      else if T[I] = '.' then begin
        Value := 0;
        Exit(False)
      end;
  Val(T,Value,Code);
  Result := Code = 0
end;
function TryStrToCurr(const S: string; out Value: Currency): Boolean;
begin Result := TryStrToCurr(S,Value,DefaultFormatSettings) end;
function StrToCurr(const S: string; const Settings: TFormatSettings): Currency;
begin if not TryStrToCurr(S,Result,Settings) then InvalidNumber(S,'float') end;
function StrToCurr(const S: string): Currency;
begin Result := StrToCurr(S,DefaultFormatSettings) end;
function StrToCurrDef(const S: string; Default: Currency; const Settings: TFormatSettings): Currency;
begin if not TryStrToCurr(S,Result,Settings) then Result := Default end;
function StrToCurrDef(const S: string; Default: Currency): Currency;
begin Result := StrToCurrDef(S,Default,DefaultFormatSettings) end;

function SScanf(const S, Fmt: string; const Pointers: array of Pointer): SizeInt;
var
  I, F, First: SizeInt;
  Kind: Char;
  Dest: Pointer;
begin
  I := 1;
  F := 1;
  Result := 0;
  while (F <= Length(Fmt)) and (Result < Length(Pointers)) do begin
    Kind := Fmt[F];
    Inc(F);
    if Kind = ' ' then begin
      while (I <= Length(S)) and (S[I] = ' ') do Inc(I);
      Continue
    end;
    if (Kind <> '%') or ((F <= Length(Fmt)) and (Fmt[F] = '%')) then begin
      if (I > Length(S)) or (S[I] <> Kind) then Exit;
      if Kind = '%' then Inc(F);
      Inc(I);
      Continue
    end;
    if (F > Length(Fmt)) or not (Fmt[F] in ['d','u','s','f','c']) then
      raise EFormatError.Create('Invalid format specifier : "' + Fmt + '"');
    Kind := Fmt[F];
    Inc(F);
    if Kind <> 'c' then
      while (I <= Length(S)) and (S[I] = ' ') do Inc(I);
    if I > Length(S) then Exit;
    First := I;
    Dest := Pointers[Result];
    case Kind of
      'c': begin
        PChar(Dest)^ := S[I];
        Inc(I)
      end;
      's': begin
        while (I <= Length(S)) and (S[I] <> ' ') do Inc(I);
        PString(Dest)^ := Copy(S,First,I-First)
      end;
      'd','u': begin
        if (S[I] = '+') or ((Kind = 'd') and (S[I] = '-')) then Inc(I);
        if (I > Length(S)) or not (S[I] in ['0'..'9']) then Exit;
        repeat Inc(I) until (I > Length(S)) or not (S[I] in ['0'..'9']);
        if Kind = 'd' then PLongInt(Dest)^ := StrToInt(Copy(S,First,I-First))
        else PCardinal(Dest)^ := StrToDWord(Copy(S,First,I-First))
      end;
      'f': begin
        while (I <= Length(S)) and ((S[I] in ['0'..'9','+','-','e','E']) or
          (S[I] = DecimalSeparator)) do Inc(I);
        if I = First then Exit;
        PExtended(Dest)^ := StrToFloat(Copy(S,First,I-First))
      end
    end;
    Inc(Result)
  end
end;

function CodePointDisplayWidth(const Text: UnicodeString; MaxWidth: SizeInt; out Width: SizeInt): SizeInt;
begin
  Result := 0;
  Width := 0;
  while (Result < Length(Text)) and ((MaxWidth < 0) or (Width < MaxWidth)) do begin
    Inc(Result);
    if (Result < Length(Text)) and (Ord(Text[Result]) and $FC00 = $D800) and
       (Ord(Text[Result+1]) and $FC00 = $DC00) then Inc(Result);
    Inc(Width)
  end
end;

{ An explicit index in %[index:][-][width][.precision]type resets the argument cursor. }
function FormatText<T>(const Fmt: T; const Args: array of const; const Settings: TFormatSettings): T;
var
  P, Start, Next, Width, Precision: Integer;
  Left, Given: Boolean;
  Kind: Char;
  Item: T;
  Columns: SizeInt;

  procedure BadArgument;
  begin raise EConvertError.Create('Invalid argument index in format "' + Fmt + '"') end;

  function At(C: Char): Boolean;
  begin
    Result := (P <= Length(Fmt)) and (Fmt[P] = C);
    if Result then Inc(P)
  end;

  function Number(var N: Integer): Boolean;
  begin
    Result := True;
    if At('*') then begin
      if Next > High(Args) then BadArgument;
      case Args[Next].VType of
        vtInteger: N := Args[Next].VInteger;
        vtInt64, vtQWord: N := Args[Next].VInt64^
        else BadArgument
      end;
      Inc(Next);
      Exit
    end;
    Result := (P <= Length(Fmt)) and (Fmt[P] in ['0'..'9']);
    if not Result then Exit;
    N := 0;
    while (P <= Length(Fmt)) and (Fmt[P] in ['0'..'9']) do begin
      N := N*10 + Ord(Fmt[P]) - Ord('0');
      Inc(P)
    end
  end;

  function IntegerText(const Arg: TVarRec): string;
  var Value: Int64; Sign: string;
  begin
    case Arg.VType of
      vtInteger: if Kind = 'D' then Value := Arg.VInteger else Value := Cardinal(Arg.VInteger);
      vtInt64: Value := Arg.VInt64^;
      vtQWord: Value := Int64(Arg.VQWord^);
      else BadArgument
    end;
    Sign := '';
    if Kind = 'X' then Result := IntToHex(Value,1)
    else if (Kind = 'D') and (Value < 0) then begin
      Sign := '-';
      Result := UIntToStr(QWord(-Value))
    end else Result := UIntToStr(QWord(Value));
    while Length(Result) < Precision do Result := '0' + Result;
    Result := Sign + Result
  end;

  function FloatText(const Arg: TVarRec): string;
  var Style: TFloatFormat; Digits, Decimals: Integer;
  begin
    Digits := 15;
    Decimals := 2;
    case Kind of
      'E': begin Style := ffExponent; Decimals := 3 end;
      'F': Style := ffFixed;
      'G': begin
        Style := ffGeneral;
        if Arg.VType = vtCurrency then Digits := 19
      end;
      'N': Style := ffNumber;
      else begin Style := ffCurrency; Decimals := Settings.CurrencyDecimals end
    end;
    if Precision >= 0 then
      if Style in [ffGeneral,ffExponent] then Digits := Precision else Decimals := Precision;
    case Arg.VType of
      vtExtended: Result := RealText(Arg.VExtended^,False,Style,Digits,Decimals,Settings);
      vtCurrency: Result := CurrencyStyle(Arg.VCurrency^,Style,Digits,Decimals,Settings);
      else BadArgument
    end
  end;

  procedure MeasureText;
  var Text: UnicodeString; Units: SizeInt;
  begin
    Text := UnicodeString(Item);
    if Assigned(StringDisplayWidthFunc) then Units := StringDisplayWidthFunc(Text,Precision,Columns)
    else Units := CodePointDisplayWidth(Text,Precision,Columns);
    if Units < Length(Text) then Item := Copy(Text,1,Units)
  end;

  function StringText(const Arg: TVarRec): T;
  begin
    case Arg.VType of
      vtChar: Result := Arg.VChar;
      vtString: Result := Arg.VString^;
      vtPChar: Result := Arg.VPChar;
      vtAnsiString: Result := AnsiString(Arg.VAnsiString);
      vtWideChar: Result := UnicodeString(Arg.VWideChar);
      vtPWideChar: Result := UnicodeString(Arg.VPWideChar);
      vtWideString: Result := WideString(Arg.VWideString);
      vtUnicodeString: Result := UnicodeString(Arg.VUnicodeString);
      else BadArgument
    end;
    if (Kind = 'S') and (Precision >= 0) and (Length(Result) > Precision) then SetLength(Result,Precision)
  end;

begin
  Result := '';
  Next := 0;
  P := 1;
  while P <= Length(Fmt) do begin
    Start := P;
    while (P <= Length(Fmt)) and (Fmt[P] <> '%') do Inc(P);
    if P > Start then Result := Result + Copy(Fmt,Start,P-Start);
    Inc(P);
    if P > Length(Fmt) then Break;
    if At('%') then begin
      Result := Result + '%';
      Continue
    end;
    Width := 0;
    Precision := -1;
    Given := Number(Width);
    if At(':') then begin
      Next := Width;
      Width := 0;
      Given := False
    end;
    Left := not Given and At('-');
    if not Given then Number(Width);
    if At('.') then begin
      Precision := 0;
      Number(Precision)
    end;
    if P > Length(Fmt) then raise EConvertError.Create('Invalid format specifier : "' + Fmt + '"');
    Kind := UpCase(Char(Fmt[P]));
    Inc(P);
    if not (Kind in ['D','U','X','E','F','G','N','M','S','T','P']) then Continue;
    if (Next < 0) or (Next > High(Args)) then BadArgument;
    case Kind of
      'D','U','X': Item := IntegerText(Args[Next]);
      'S','T': Item := StringText(Args[Next]);
      'P': begin
        if Args[Next].VType <> vtPointer then BadArgument;
        Item := IntToHex(PtrUInt(Args[Next].VPointer),2*SizeOf(Pointer))
      end
      else Item := FloatText(Args[Next])
    end;
    Inc(Next);
    if Kind = 'T' then MeasureText else Columns := Length(Item);
    if Columns >= Width then Result := Result + Item
    else if Left then Result := Result + Item + StringOfChar(' ',Width-Columns)
    else Result := Result + StringOfChar(' ',Width-Columns) + Item
  end
end;
function Format(const Fmt: string; const Args: array of const; const Settings: TFormatSettings): string;
begin Result := FormatText<string>(Fmt,Args,Settings) end;
function Format(const Fmt: string; const Args: array of const): string;
begin Result := Format(Fmt,Args,DefaultFormatSettings) end;
function SafeFormat(const Fmt: string; const Args: array of const; const Settings: TFormatSettings): string;
var I: Integer; S: string;
begin
  try
    Result := Format(Fmt,Args,Settings)
  except
    on E: Exception do begin
      Result := 'Error "' + E.ClassName + '" during format(' + QuotedStr(Fmt) + ',[';
      for I := 0 to High(Args) do begin
        case Args[I].VType of
          vtInteger: S := IntToStr(Args[I].VInteger);
          vtInt64: S := IntToStr(Args[I].VInt64^);
          vtQWord: S := UIntToStr(Args[I].VQWord^);
          vtBoolean: S := IntToStr(-Ord(Args[I].VBoolean));
          vtPointer: S := '0x' + IntToHex(PtrUInt(Args[I].VPointer),8);
          vtExtended: S := FloatToStr(Args[I].VExtended^,Settings);
          vtCurrency: S := CurrToStr(Args[I].VCurrency^,Settings);
          vtChar, vtString, vtPChar, vtAnsiString, vtWideChar, vtPWideChar,
          vtWideString, vtUnicodeString: S := Format('%'+IntToStr(I)+':s',Args,Settings);
          else S := '?'
        end;
        if I <> 0 then Result := Result + ',';
        Result := Result + '{' + S + '}'
      end;
      Result := Result + ']) : ' + E.Message
    end
  end
end;
function SafeFormat(const Fmt: string; const Args: array of const): string;
begin Result := SafeFormat(Fmt,Args,DefaultFormatSettings) end;
procedure FmtStr(var S: string; const Fmt: string; const Args: array of const);
begin S := Format(Fmt,Args) end;
function StrFmt(Buffer, Fmt: PAnsiChar; const Args: array of const): PAnsiChar;
begin Result := StrFmt(Buffer,Fmt,Args,DefaultFormatSettings) end;
function StrFmt(Buffer, Fmt: PAnsiChar; const Args: array of const; const Settings: TFormatSettings): PAnsiChar;
begin Result := StrPLCopy(Buffer,Format(Fmt,Args,Settings),High(SizeInt)) end;
function StrLFmt(Buffer: PAnsiChar; MaxLen: Cardinal; Fmt: PAnsiChar; const Args: array of const): PAnsiChar;
begin Result := StrLFmt(Buffer,MaxLen,Fmt,Args,DefaultFormatSettings) end;
function StrLFmt(Buffer: PAnsiChar; MaxLen: Cardinal; Fmt: PAnsiChar; const Args: array of const; const Settings: TFormatSettings): PAnsiChar;
begin Result := StrPLCopy(Buffer,Format(Fmt,Args,Settings),MaxLen) end;
function UnicodeFormat(const Fmt: UnicodeString; const Args: array of const): UnicodeString;
begin Result := UnicodeFormat(Fmt,Args,DefaultFormatSettings) end;
function UnicodeFormat(const Fmt: UnicodeString; const Args: array of const; const Settings: TFormatSettings): UnicodeString;
begin Result := FormatText<UnicodeString>(Fmt,Args,Settings) end;
function WideFormat(const Fmt: WideString; const Args: array of const): WideString;
begin Result := UnicodeFormat(Fmt,Args,DefaultFormatSettings) end;
function WideFormat(const Fmt: WideString; const Args: array of const; const Settings: TFormatSettings): WideString;
begin Result := FormatText<UnicodeString>(Fmt,Args,Settings) end;
procedure CheckTextRange(Start, Count, Limit: SizeInt);
begin
  if (Start < 0) or (Count < 0) or (Count > Limit-Start) then
    raise ERangeError.Create('String builder index out of range')
end;

constructor TAnsiStringBuilder.Create(InitialCapacity: Integer);
begin
  if InitialCapacity < 0 then raise EArgumentOutOfRangeException.Create('Negative capacity');
  SetLength(FData,InitialCapacity)
end;
function TAnsiStringBuilder.GetCapacity: Integer;
begin Result := System.Length(FData) end;
procedure TAnsiStringBuilder.Reserve(Extra: SizeInt);
var N: SizeInt;
begin
  if Extra > High(Integer)-FCount then raise ERangeError.Create('String builder capacity exceeded');
  N := System.Length(FData);
  if Extra <= N-FCount then Exit;
  N := N*2;
  if N < 64 then N := 64;
  if N < FCount+Extra then N := FCount+Extra;
  if N > High(Integer) then N := High(Integer);
  SetLength(FData,N)
end;
function TAnsiStringBuilder.GetChar(Index: Integer): AnsiChar;
begin
  CheckTextRange(Index,1,FCount);
  Result := FData[Index]
end;
procedure TAnsiStringBuilder.SetChar(Index: Integer; Value: AnsiChar);
begin
  CheckTextRange(Index,1,FCount);
  FData[Index] := Value
end;
function TAnsiStringBuilder.Append(Value: AnsiChar): TAnsiStringBuilder;
begin
  if FCount = System.Length(FData) then Reserve(1);
  FData[FCount] := Value;
  Inc(FCount);
  Result := Self
end;
function TAnsiStringBuilder.AppendBytes(Source: PAnsiChar; Count: SizeInt): TAnsiStringBuilder;
begin
  if Count > 0 then begin
    Reserve(Count);
    Move(Source^,FData[FCount],Count);
    Inc(FCount,Count)
  end;
  Result := Self
end;
function TAnsiStringBuilder.Append(const Value: AnsiString): TAnsiStringBuilder;
begin Result := AppendBytes(PAnsiChar(Value),System.Length(Value)) end;
function TAnsiStringBuilder.Append(const Value: array of AnsiChar): TAnsiStringBuilder;
var N: SizeInt;
begin
  N := 0;
  while (N < System.Length(Value)) and (Value[N] <> #0) do Inc(N);
  Result := Append(Value,0,N)
end;
function TAnsiStringBuilder.Append(const Value: array of AnsiChar; Start, Count: Integer): TAnsiStringBuilder;
begin
  CheckTextRange(Start,Count,System.Length(Value));
  if Count = 0 then Exit(Self);
  Result := AppendBytes(@Value[Start],Count)
end;
function TAnsiStringBuilder.AppendFormat(const Fmt: string; const Args: array of const): TAnsiStringBuilder;
begin Result := Append(Format(Fmt,Args)) end;
procedure TAnsiStringBuilder.Clear;
begin FCount := 0 end;
function TAnsiStringBuilder.Equals(Other: TAnsiStringBuilder): Boolean;
begin
  Result := (Other <> nil) and (FCount = Other.FCount) and
    ((FCount = 0) or CompareMem(@FData[0],@Other.FData[0],FCount))
end;
function TAnsiStringBuilder.Remove(Start, Count: Integer): TAnsiStringBuilder;
begin
  CheckTextRange(Start,Count,FCount);
  Dec(FCount,Count);
  if Start < FCount then Move(FData[Start+Count],FData[Start],FCount-Start);
  Result := Self
end;
function TAnsiStringBuilder.Replace(const OldValue, NewValue: string): TAnsiStringBuilder;
begin Result := Replace(OldValue,NewValue,0,FCount) end;
function TAnsiStringBuilder.Replace(const OldValue, NewValue: string; Start, Count: Integer): TAnsiStringBuilder;
var Text: string; N, Tail: SizeInt;
begin
  if OldValue = '' then raise EArgumentException.Create('Empty search string');
  Text := StringReplace(ToString(Start,Count),OldValue,NewValue,[rfReplaceAll]);
  N := System.Length(Text);
  if N > Count then Reserve(N-Count);
  Tail := FCount-Start-Count;
  if (Tail > 0) and (N <> Count) then Move(FData[Start+Count],FData[Start+N],Tail);
  if N > 0 then Move(Text[1],FData[Start],N);
  FCount := Start+N+Tail;
  Result := Self
end;
function TAnsiStringBuilder.ToString: AnsiString;
begin Result := ToString(0,FCount) end;
function TAnsiStringBuilder.ToString(UpdateCapacity: Boolean): AnsiString;
begin
  if UpdateCapacity then SetLength(FData,FCount);
  Result := ToString(0,FCount)
end;
function TAnsiStringBuilder.ToString(Start, Count: Integer): AnsiString;
begin
  CheckTextRange(Start,Count,FCount);
  if Count > 0 then SetString(Result,PAnsiChar(@FData[Start]),Count)
end;
function TAnsiStringBuilder.GetEnumerator: TCharEnumerator;
begin
  Result.Builder := Self;
  Result.Index := -1
end;
function TAnsiStringBuilder.TCharEnumerator.MoveNext: Boolean;
begin
  Inc(Index);
  Result := Index < Builder.Length
end;
function TAnsiStringBuilder.TCharEnumerator.GetCurrent: AnsiChar;
begin Result := Builder[Index] end;

function TStringHelper.Trim: string;
begin Result := SysUtils.Trim(Self) end;
function TStringHelper.TrimLeft: string;
begin Result := SysUtils.TrimLeft(Self) end;
function TStringHelper.TrimRight: string;
begin Result := SysUtils.TrimRight(Self) end;
function TStringHelper.Substring(StartIndex, Count: SizeInt): string;
begin
  if StartIndex >= Length(Self) then Exit('');
  Result := Copy(Self,StartIndex+1,Count)
end;
function TStringHelper.IndexOf(const Value: string; StartIndex, Count: SizeInt): SizeInt;
var I, N: SizeInt;
begin
  N := Length(Value);
  if StartIndex < 0 then StartIndex := 0;
  if (N = 0) or (N > Count) or (StartIndex > Length(Self)-N) then Exit(-1);
  if Count > Length(Self)-StartIndex then Count := Length(Self)-StartIndex;
  for I := StartIndex+1 to StartIndex+Count-N+1 do
    if (Self[I] = Value[1]) and (CompareByte(Self[I],Value[1],N) = 0) then Exit(I-1);
  Result := -1
end;
function TStringHelper.LastIndexOf(const Value: string; StartIndex, Count: SizeInt): SizeInt;
var I, N, First: SizeInt;
begin
  N := Length(Value);
  if (N = 0) or (N > Count) or (StartIndex < 0) then Exit(-1);
  First := 0;
  if (Count <> High(SizeInt)) and (Count <= StartIndex) then First := StartIndex-Count+1;
  if First >= Length(Self) then Exit(-1);
  if StartIndex >= Length(Self) then StartIndex := Length(Self)-1;
  for I := StartIndex-N+2 downto First+1 do
    if (Self[I] = Value[1]) and (CompareByte(Self[I],Value[1],N) = 0) then Exit(I-1);
  Result := -1
end;
function MatchesAt(const S,Value: string; I: SizeInt; IgnoreCase: Boolean): Boolean;
begin
  if Length(Value) = 0 then Exit(True);
  if Length(Value) > Length(S) then Exit(False);
  if IgnoreCase then Exit(CompareText(Copy(S,I,Length(Value)),Value) = 0);
  Result := CompareByte(S[I],Value[1],Length(Value)) = 0
end;
function TStringHelper.StartsWith(const Value: string; IgnoreCase: Boolean): Boolean;
begin Result := MatchesAt(Self,Value,1,IgnoreCase) end;
function TStringHelper.EndsWith(const Value: string; IgnoreCase: Boolean): Boolean;
begin Result := MatchesAt(Self,Value,Length(Self)-Length(Value)+1,IgnoreCase) end;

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

function TStringHelper.CountChar(const C: Char): SizeInt;
var I: SizeInt;
begin
  Result := 0;
  for I := 1 to Length(Self) do
    if Self[I] = C then Inc(Result)
end;

function DelimiterSet(const Chars: array of Char): TSysCharSet;
var I: SizeInt;
begin
  Result := [];
  for I := 0 to High(Chars) do Include(Result,Chars[I])
end;

// String helpers use zero-based offsets. Match identifies the separator for string arrays.
function FindDelimiter(const S: string; const Chars: TSysCharSet; const Strings: array of string;
                       QuoteStart, QuoteEnd: Char; Start, Count: SizeInt; out Match: SizeInt): SizeInt;
var I, J, Last, Depth, L: SizeInt;
begin
  Match := -1;
  if Start < 0 then Start := 0;
  if (Count <= 0) or (Start >= Length(S)) then Exit(-1);
  Last := Length(S);
  if Count < Last-Start then Last := Start+Count;
  Depth := 0;
  for I := Start+1 to Last do begin
    if (Depth > 0) and (S[I] = QuoteEnd) then Dec(Depth)
    else if (QuoteStart <> #0) and (S[I] = QuoteStart) then Inc(Depth)
    else if Depth = 0 then begin
      if S[I] in Chars then Exit(I-1);
      for J := 0 to High(Strings) do begin
        L := Length(Strings[J]);
        if (L > 0) and (L <= Last-I+1) and (S[I] = Strings[J][1]) and
           (CompareByte(S[I],Strings[J][1],L) = 0) then begin
          Match := J;
          Exit(I-1)
        end
      end
    end
  end;
  Result := -1
end;

function TStringHelper.IndexOfAny(const Values: array of Char; StartIndex, Count: SizeInt): SizeInt;
var Match: SizeInt;
begin Result := FindDelimiter(Self,DelimiterSet(Values),[],#0,#0,StartIndex,Count,Match) end;
function TStringHelper.IndexOfAny(const Values: array of string; StartIndex, Count: SizeInt): SizeInt;
var Match: SizeInt;
begin Result := FindDelimiter(Self,[],Values,#0,#0,StartIndex,Count,Match) end;
function TStringHelper.IndexOfAny(const Values: array of string; StartIndex, Count: SizeInt; out Match: SizeInt): SizeInt;
begin Result := FindDelimiter(Self,[],Values,#0,#0,StartIndex,Count,Match) end;
function TStringHelper.IndexOfUnquoted(const Value: string; QuoteStart, QuoteEnd: Char; StartIndex: SizeInt): SizeInt;
var Match: SizeInt;
begin Result := FindDelimiter(Self,[],[Value],QuoteStart,QuoteEnd,StartIndex,Length(Self),Match) end;
function TStringHelper.IndexOfAnyUnquoted(const Values: array of Char; QuoteStart, QuoteEnd: Char; StartIndex, Count: SizeInt): SizeInt;
var Match: SizeInt;
begin Result := FindDelimiter(Self,DelimiterSet(Values),[],QuoteStart,QuoteEnd,StartIndex,Count,Match) end;
function TStringHelper.IndexOfAnyUnquoted(const Values: array of string; QuoteStart, QuoteEnd: Char; StartIndex: SizeInt; out Match: SizeInt): SizeInt;
begin Result := FindDelimiter(Self,[],Values,QuoteStart,QuoteEnd,StartIndex,Length(Self),Match) end;

function SplitText(const S: string; const Chars: array of Char; const Strings: array of string;
                   QuoteStart, QuoteEnd: Char; Count: SizeInt; Options: TStringSplitOptions): TStringArray;
var
  Delimiters: TSysCharSet;
  I, Match, Start, N: SizeInt;
begin
  Result := nil;
  if Count < 0 then Exit;
  Delimiters := DelimiterSet(Chars);
  N := 0;
  Start := 0;
  repeat
    I := FindDelimiter(S,Delimiters,Strings,QuoteStart,QuoteEnd,Start,Length(S),Match);
    if I < 0 then I := Length(S);
    if (I > Start) or (Options <> TStringSplitOptions.ExcludeEmpty) then begin
      if N = Length(Result) then SetLength(Result,N*2+4);
      Result[N] := Copy(S,Start+1,I-Start);
      Inc(N);
      if N = Count then Break
    end;
    if I = Length(S) then Break;
    if Match < 0 then Start := I+1 else Start := I+Length(Strings[Match])
  until False;
  if (Options = TStringSplitOptions.ExcludeLastEmpty) and (N > 0) and (Result[N-1] = '') then Dec(N);
  SetLength(Result,N)
end;

function TStringHelper.Split(const Separators: array of Char; Count: SizeInt; Options: TStringSplitOptions): TStringArray;
begin Result := SplitText(Self,Separators,[],#0,#0,Count,Options) end;
function TStringHelper.Split(const Separators: array of Char; Options: TStringSplitOptions): TStringArray;
begin Result := SplitText(Self,Separators,[],#0,#0,0,Options) end;
function TStringHelper.Split(const Separators: array of Char; Quote: Char): TStringArray;
begin Result := SplitText(Self,Separators,[],Quote,Quote,0,TStringSplitOptions.None) end;
function TStringHelper.Split(const Separators: array of Char; QuoteStart, QuoteEnd: Char; Count: SizeInt; Options: TStringSplitOptions): TStringArray;
begin Result := SplitText(Self,Separators,[],QuoteStart,QuoteEnd,Count,Options) end;
function TStringHelper.Split(const Separators: array of Char; QuoteStart, QuoteEnd: Char; Options: TStringSplitOptions): TStringArray;
begin Result := SplitText(Self,Separators,[],QuoteStart,QuoteEnd,0,Options) end;
function TStringHelper.Split(const Separators: array of string; Count: SizeInt; Options: TStringSplitOptions): TStringArray;
begin Result := SplitText(Self,[],Separators,#0,#0,Count,Options) end;
function TStringHelper.Split(const Separators: array of string; Options: TStringSplitOptions): TStringArray;
begin Result := SplitText(Self,[],Separators,#0,#0,0,Options) end;
function TStringHelper.Split(const Separators: array of string; Quote: Char): TStringArray;
begin Result := SplitText(Self,[],Separators,Quote,Quote,0,TStringSplitOptions.None) end;
function TStringHelper.Split(const Separators: array of string; QuoteStart, QuoteEnd: Char; Count: SizeInt; Options: TStringSplitOptions): TStringArray;
begin Result := SplitText(Self,[],Separators,QuoteStart,QuoteEnd,Count,Options) end;
function TStringHelper.Split(const Separators: array of string; QuoteStart, QuoteEnd: Char; Options: TStringSplitOptions): TStringArray;
begin Result := SplitText(Self,[],Separators,QuoteStart,QuoteEnd,0,Options) end;

function StrPas(P: PAnsiChar): AnsiString;
begin Result := P end;
function StrPas(P: PWideChar): UnicodeString;
begin Result := P end;
function AnsiCompareStr(const A,B: string): Integer;
begin Result := CompareStr(A,B) end;
procedure AppendStr(var Dest: string; const S: string);
begin Dest := Dest + S end;
function UnicodeSameText(const A,B: UnicodeString): Boolean;
begin Result := UnicodeCompareText(A,B) = 0 end;
function UnicodeSameStr(const A,B: UnicodeString): Boolean;
begin Result := UnicodeCompareStr(A,B) = 0 end;
function WideSameText(const A,B: WideString): Boolean;
begin Result := WideCompareText(A,B) = 0 end;
function WideSameStr(const A,B: WideString): Boolean;
begin Result := WideCompareStr(A,B) = 0 end;
function AnsiSameStr(const A,B: string): Boolean;
begin Result := A = B end;
function AnsiSameText(const A,B: string): Boolean;
begin Result := AnsiCompareText(A,B) = 0 end;
function CompareMemRange(P1,P2: Pointer; Length: PtrUInt): Integer;
begin Result := CompareByte(P1^,P2^,Length) end;
function CompareMem(P1,P2: Pointer; Length: PtrUInt): Boolean;
begin Result := CompareByte(P1^,P2^,Length) = 0 end;
function AnsiQuotedStr(const S: string; Quote: Char): string;
begin Result := Quote + StringReplace(S,Quote,Quote+Quote,[rfReplaceAll]) + Quote end;
function LeftStr(const S: string; Count: Integer): string;
begin Result := Copy(S,1,Count) end;
function RightStr(const S: string; Count: Integer): string;
begin
  if Count >= Length(S) then Exit(S);
  Result := Copy(S,Length(S)-Count+1,Count)
end;
function QuotedStr(const S: string): string;
begin Result := AnsiQuotedStr(S,'''') end;
function AnsiExtractQuotedStr(var Source: PAnsiChar; Quote: Char): string;
begin
  Result := '';
  if (Source = nil) or (Source^ <> Quote) then Exit;
  Inc(Source);
  while Source^ <> #0 do begin
    if Source^ = Quote then begin
      Inc(Source);
      if Source^ <> Quote then Exit
    end;
    Result := Result + Source^;
    Inc(Source)
  end
end;
function AnsiDequotedStr(const S: string; Quote: Char): string;
var P: PAnsiChar;
begin
  if (Length(S) < 2) or (S[1] <> Quote) or (S[Length(S)] <> Quote) then Exit(S);
  P := PAnsiChar(S);
  Result := AnsiExtractQuotedStr(P,Quote)
end;
function IsValidIdent(const Ident: string; AllowDots, StrictDots: Boolean): Boolean;
var I: Integer; Start: Boolean;
begin
  Result := False;
  Start := True;
  for I := 1 to Length(Ident) do begin
    case Ident[I] of
      'A'..'Z','a'..'z','_': Start := False;
      '0'..'9': if Start and ((I = 1) or StrictDots) then Exit;
      '.': begin
        if not AllowDots or (Start and StrictDots) then Exit;
        Start := True
      end
      else Exit
    end
  end;
  Result := (Length(Ident) > 0) and not (Start and StrictDots)
end;
function IsDelimiter(const Delimiters,S: string; Index: Integer): Boolean;
begin Result := (Index > 0) and (Index <= Length(S)) and (Pos(S[Index],Delimiters) > 0) end;
function CharInSet(C: AnsiChar; const Chars: TSysCharSet): Boolean;
begin Result := C in Chars end;
function CharInSet(C: WideChar; const Chars: TSysCharSet): Boolean;
begin Result := (Ord(C) < 256) and (AnsiChar(Ord(C)) in Chars) end;
function AdjustLineBreaks(const S: string): string;
begin Result := AdjustLineBreaks(S,DefaultTextLineBreakStyle) end;
function AdjustLineBreaks(const S: string; Style: TTextLineBreakStyle): string;
const Endings: array[TTextLineBreakStyle] of string = (#10,#13#10,#13);
var I, Start: SizeInt;
begin
  Result := '';
  Start := 1;
  I := 1;
  while I <= Length(S) do begin
    if S[I] in [#10,#13] then begin
      Result := Result + Copy(S,Start,I-Start) + Endings[Style];
      if (S[I] = #13) and (I < Length(S)) and (S[I+1] = #10) then Inc(I);
      Start := I+1
    end;
    Inc(I)
  end;
  if Start = 1 then Exit(S);
  Result := Result + Copy(S,Start,Length(S))
end;
function WrapText(const Line,BreakStr: string; const BreakChars: TSysCharSet; MaxCol: Integer): string;
var I, Start, SplitAt, Pending, Width: SizeInt; Quote, C: Char;
begin
  Width := Length(BreakStr);
  if Width = 0 then Exit(Line);
  Result := '';
  Start := 1;
  Pending := 1;
  SplitAt := 0;
  Quote := #0;
  I := 1;
  while I <= Length(Line) do begin
    C := Line[I];
    if Quote <> #0 then begin
      if C = Quote then Quote := #0
    end else if C in ['''','"'] then Quote := C
    else if (C = BreakStr[1]) and (Length(Line)-I+1 >= Width) and
            CompareMem(@Line[I],@BreakStr[1],Width) then begin
      Inc(I,Width);
      Start := I;
      Continue
    end;
    if Quote = #0 then begin
      // Keep an overlong word intact and take the first separator after it.
      if (SplitAt <= Start) and (I < Length(Line)) and (C in BreakChars) then SplitAt := I;
      if (I-Start >= MaxCol) and (SplitAt > Start) then begin
        Result := Result + Copy(Line,Pending,SplitAt-Pending+1) + BreakStr;
        Start := SplitAt+1;
        Pending := Start
      end;
      if C in BreakChars then SplitAt := I
    end;
    Inc(I)
  end;
  if Pending = 1 then Exit(Line);
  Result := Result + Copy(Line,Pending,Length(Line))
end;
function WrapText(const Line: string; MaxCol: Integer): string;
begin Result := WrapText(Line,LineEnding,[' ','-',#9],MaxCol) end;
function BytesOf(const S: AnsiString): TBytes;
begin
  SetLength(Result,Length(S));
  if Length(S) > 0 then Move(S[1],Result[0],Length(S))
end;
function BytesOf(C: AnsiChar): TBytes;
begin
  SetLength(Result,1);
  Result[0] := Ord(C)
end;
function BytesOf(const S: UnicodeString): TBytes;
begin Result := BytesOf(AnsiString(S)) end;
function BytesOf(C: WideChar): TBytes;
begin Result := BytesOf(UnicodeString(C)) end;
function StringOf(const B: TBytes): AnsiString;
begin
  SetLength(Result,Length(B));
  if Length(B) > 0 then Move(B[0],Result[1],Length(B))
end;
function WideBytesOf(const S: UnicodeString): TBytes;
begin
  SetLength(Result,2*Length(S));
  if Length(S) > 0 then Move(S[1],Result[0],2*Length(S))
end;
function WideStringOf(const B: TBytes): UnicodeString;
begin
  SetLength(Result,Length(B) div 2);
  if Length(Result) > 0 then Move(B[0],Result[1],2*Length(Result))
end;
function StrLen(P: PAnsiChar): SizeInt;
begin Result := Strings.StrLen(P) end;
function StrLen(P: PWideChar): SizeInt;
begin
  Result := 0;
  if P <> nil then while P[Result] <> #0 do Inc(Result)
end;
function StrEnd(P: PAnsiChar): PAnsiChar;
begin Result := Strings.StrEnd(P) end;
function StrCopy(Dest,Source: PAnsiChar): PAnsiChar;
begin Result := Strings.StrCopy(Dest,Source) end;
function StrCopy(Dest,Source: PWideChar): PWideChar;
begin Result := StrLCopy(Dest,Source,High(SizeInt)) end;
function StrECopy(Dest,Source: PAnsiChar): PAnsiChar;
begin Result := Strings.StrECopy(Dest,Source) end;
function StrLCopy(Dest,Source: PAnsiChar; MaxLen: SizeInt): PAnsiChar;
begin Result := Strings.StrLCopy(Dest,Source,MaxLen) end;
function StrLCopy(Dest,Source: PWideChar; MaxLen: SizeInt): PWideChar;
begin
  Result := Dest;
  while (MaxLen > 0) and (Source^ <> #0) do begin
    Dest^ := Source^;
    Inc(Dest);
    Inc(Source);
    Dec(MaxLen)
  end;
  Dest^ := #0
end;
function StrMove(Dest,Source: PAnsiChar; Count: SizeInt): PAnsiChar;
begin Result := Strings.StrMove(Dest,Source,Count) end;
function StrPCopy(Dest: PAnsiChar; const Source: string): PAnsiChar;
begin Result := StrCopy(Dest,PAnsiChar(Source)) end;
function StrCat(Dest,Source: PAnsiChar): PAnsiChar;
begin Result := Strings.StrCat(Dest,Source) end;
function StrLCat(Dest,Source: PAnsiChar; MaxLen: SizeInt): PAnsiChar;
begin Result := Strings.StrLCat(Dest,Source,MaxLen) end;
function StrComp(A,B: PAnsiChar): SizeInt;
begin Result := Strings.StrComp(A,B) end;
type TWideComparison = (wcOrdinal, wcAscii, wcUnicode);
function CompareWideChars(A,B: PWideChar; MaxLen: SizeInt; Mode: TWideComparison): SizeInt;
  function AsciiUpper(C: WideChar): SizeInt;
  begin
    Result := Ord(C);
    if (C >= 'a') and (C <= 'z') then Dec(Result,32)
  end;
begin
  while MaxLen > 0 do begin
    if A^ <> B^ then begin
      case Mode of
        wcOrdinal: Exit(Ord(A^) - Ord(B^));
        wcAscii: Result := AsciiUpper(A^) - AsciiUpper(B^);
        wcUnicode: Result := Ord(UpCase(A^)) - Ord(UpCase(B^))
      end;
      if Result <> 0 then Exit
    end;
    if A^ = #0 then Break;
    Inc(A); Inc(B); Dec(MaxLen)
  end;
  Result := 0
end;
function StrComp(A,B: PWideChar): SizeInt;
begin Result := CompareWideChars(A,B,High(SizeInt),wcOrdinal) end;
function StrLComp(A,B: PWideChar; MaxLen: SizeInt): SizeInt;
begin Result := CompareWideChars(A,B,MaxLen,wcOrdinal) end;
// FPC folds only ASCII in StrIComp. The bounded variant handles wide case pairs.
function StrIComp(A,B: PWideChar): SizeInt;
begin Result := CompareWideChars(A,B,High(SizeInt),wcAscii) end;
function StrLIComp(A,B: PWideChar; MaxLen: SizeInt): SizeInt;
begin Result := CompareWideChars(A,B,MaxLen,wcUnicode) end;
function StrIComp(A,B: PAnsiChar): SizeInt;
begin Result := Strings.StrIComp(A,B) end;
function AnsiStrComp(A,B: PAnsiChar): Integer;
begin Result := AnsiCompareStr(A,B) end;
function AnsiStrIComp(A,B: PAnsiChar): Integer;
begin Result := AnsiCompareText(A,B) end;
// The AnsiStrL routines compare counted spans, including embedded nulls.
function AnsiStrLComp(A,B: PAnsiChar; MaxLen: SizeUInt): Integer;
begin Result := CompareByte(A^,B^,MaxLen) end;
function AnsiStrLIComp(A,B: PAnsiChar; MaxLen: SizeUInt): Integer;
var Left, Right: AnsiString;
begin
  SetString(Left,A,MaxLen);
  SetString(Right,B,MaxLen);
  Result := AnsiCompareText(Left,Right)
end;
function StrLComp(A,B: PAnsiChar; MaxLen: SizeInt): SizeInt;
begin Result := Strings.StrLComp(A,B,MaxLen) end;
function StrLIComp(A,B: PAnsiChar; MaxLen: SizeInt): SizeInt;
begin Result := Strings.StrLIComp(A,B,MaxLen) end;
function StrScan(P: PAnsiChar; C: AnsiChar): PAnsiChar;
begin Result := Strings.StrScan(P,C) end;
function StrRScan(P: PAnsiChar; C: AnsiChar): PAnsiChar;
begin Result := Strings.StrRScan(P,C) end;
function StrPos(P,Part: PAnsiChar): PAnsiChar;
begin Result := Strings.StrPos(P,Part) end;
function StrUpper(P: PAnsiChar): PAnsiChar;
begin Result := Strings.StrUpper(P) end;
function StrLower(P: PAnsiChar): PAnsiChar;
begin Result := Strings.StrLower(P) end;
function StrAlloc(Size: Cardinal): PAnsiChar;
begin
  GetMem(Result,Size+SizeOf(Cardinal));
  PCardinal(Result)^ := Size;
  Inc(Result,SizeOf(Cardinal))
end;
function WideStrAlloc(Size: Cardinal): PWideChar;
begin
  if Size > High(Cardinal) div SizeOf(WideChar) then raise EOutOfMemory.Create('String too long');
  Result := PWideChar(StrAlloc(Size*SizeOf(WideChar)))
end;
function StrBufSize(P: PWideChar): Cardinal;
begin Result := StrBufSize(PAnsiChar(P)) end;
function StrBufSize(P: PAnsiChar): Cardinal;
begin if P = nil then Result := 0 else Result := PCardinal(P-SizeOf(Cardinal))^ end;
function StrNew(P: PAnsiChar): PAnsiChar;
begin
  Result := nil;
  if P <> nil then Result := StrCopy(StrAlloc(StrLen(P)+1),P)
end;
function StrNew(P: PWideChar): PWideChar;
begin
  Result := nil;
  if P <> nil then Result := StrCopy(WideStrAlloc(StrLen(P)+1),P)
end;
procedure StrDispose(P: PWideChar);
begin StrDispose(PAnsiChar(P)) end;
procedure StrDispose(P: PAnsiChar);
begin if P <> nil then FreeMem(P-SizeOf(Cardinal)) end;
function SameText(const A,B: string): Boolean;
begin Result := CompareText(A,B) = 0 end;
function AnsiLowerCase(const S: string): string;
begin Result := UTF8Encode(WideLowerCase(UTF8Decode(S))) end;
function AnsiUpperCase(const S: string): string;
begin Result := UTF8Encode(WideUpperCase(UTF8Decode(S))) end;
function SameStr(const A,B: string): Boolean;
begin Result := A = B end;
{ Count non-overlapping matches before allocating the result. Search may
  be case-folded, but the copied spans always come from the original text. }
function ReplaceMatches<T>(const S,Search,Needle,Replacement: T; All: Boolean; out Count: SizeInt): T;
var First,I,J,Start,Dest,N,Delta: SizeInt;
begin
  Count := 0;
  First := Pos(Needle,Search);
  if First = 0 then Exit(S);
  I := First;
  repeat
    Inc(Count);
    if not All then Break;
    I := Pos(Needle,Search,I+Length(Needle))
  until I = 0;

  Delta := Length(Replacement)-Length(Needle);
  if (Delta > 0) and (Count > (High(SizeInt) div SizeOf(S[1])-Length(S)) div Delta) then
    raise EOutOfMemory.Create('String too long');
  SetLength(Result,Length(S)+Count*Delta);
  Start := 1;
  Dest := 1;
  I := First;
  for J := 1 to Count do begin
    N := I-Start;
    if N > 0 then Move(S[Start],Result[Dest],N*SizeOf(S[1]));
    Inc(Dest,N);
    if Length(Replacement) > 0 then
      Move(Replacement[1],Result[Dest],Length(Replacement)*SizeOf(S[1]));
    Inc(Dest,Length(Replacement));
    Start := I+Length(Needle);
    if J < Count then I := Pos(Needle,Search,Start)
  end;
  if Start <= Length(S) then Move(S[Start],Result[Dest],(Length(S)-Start+1)*SizeOf(S[1]))
end;
function StringReplace(const S,OldPattern,NewPattern: string; Flags: TReplaceFlags; out Count: SizeInt): string;
begin
  if rfIgnoreCase in Flags then
    Result := ReplaceMatches<string>(S,UpperCase(S),UpperCase(OldPattern),NewPattern,rfReplaceAll in Flags,Count)
  else Result := ReplaceMatches<string>(S,S,OldPattern,NewPattern,rfReplaceAll in Flags,Count)
end;
function StringReplace(const S,OldPattern,NewPattern: string; Flags: TReplaceFlags; out Count: Integer): string;
var N: SizeInt;
begin
  Result := StringReplace(S,OldPattern,NewPattern,Flags,N);
  Count := N
end;
function StringReplace(const S,OldPattern,NewPattern: string; Flags: TReplaceFlags): string;
var Count: SizeInt;
begin Result := StringReplace(S,OldPattern,NewPattern,Flags,Count) end;
function UnicodeStringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags; out Count: SizeInt): UnicodeString;
begin
  if rfIgnoreCase in Flags then
    Result := ReplaceMatches<UnicodeString>(S,UnicodeUpperCase(S),UnicodeUpperCase(OldPattern),NewPattern,rfReplaceAll in Flags,Count)
  else Result := ReplaceMatches<UnicodeString>(S,S,OldPattern,NewPattern,rfReplaceAll in Flags,Count)
end;
function UnicodeStringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags; out Count: Integer): UnicodeString;
var N: SizeInt;
begin
  Result := UnicodeStringReplace(S,OldPattern,NewPattern,Flags,N);
  Count := N
end;
function UnicodeStringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags): UnicodeString;
var Count: SizeInt;
begin Result := UnicodeStringReplace(S,OldPattern,NewPattern,Flags,Count) end;
function WideStringReplace(const S,OldPattern,NewPattern: WideString; Flags: TReplaceFlags; out Count: SizeInt): WideString;
begin Result := UnicodeStringReplace(S,OldPattern,NewPattern,Flags,Count) end;
function WideStringReplace(const S,OldPattern,NewPattern: WideString; Flags: TReplaceFlags; out Count: Integer): WideString;
begin Result := UnicodeStringReplace(S,OldPattern,NewPattern,Flags,Count) end;
function WideStringReplace(const S,OldPattern,NewPattern: WideString; Flags: TReplaceFlags): WideString;
begin Result := UnicodeStringReplace(S,OldPattern,NewPattern,Flags) end;
function StringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags; out Count: SizeInt): UnicodeString;
begin Result := UnicodeStringReplace(S,OldPattern,NewPattern,Flags,Count) end;
function StringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags; out Count: Integer): UnicodeString;
begin Result := UnicodeStringReplace(S,OldPattern,NewPattern,Flags,Count) end;
function StringReplace(const S,OldPattern,NewPattern: UnicodeString; Flags: TReplaceFlags): UnicodeString;
begin Result := UnicodeStringReplace(S,OldPattern,NewPattern,Flags) end;
function LastDelimiter(const Delimiters,S: string): Integer;
var I,J: Integer;
begin
  for I := Length(S) downto 1 do
    for J := 1 to Length(Delimiters) do
      if S[I] = Delimiters[J] then Exit(I);
  Result := 0
end;
function ExecuteProcess(const Path,ComLine: string; Flags: TExecuteFlags): Integer;
begin Result := ExecuteProcess(Path,SplitCommand(ComLine),Flags) end;
function ExecuteProcess(const Path: string; const ComLine: array of string; Flags: TExecuteFlags): Integer;
var PID,Status: Integer; E: EOSError;
begin
  PID := Spawn(Path,'',ComLine,False,-1,-1,-1);
  if PID < 0 then Result := 127
  else begin
    if WaitProcess(PID,Status,True) < 0 then RaiseLastOSError;
    Result := (Status shr 8) and $FF
  end;
  if Result = 127 then begin
    E := EOSError.Create('Cannot execute ' + Path);
    E.ErrorCode := 127;
    raise E
  end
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
function IncludeTrailingBackslash(const Path: string): string;
begin Result := IncludeTrailingPathDelimiter(Path) end;
function ExcludeTrailingBackslash(const Path: string): string;
begin Result := ExcludeTrailingPathDelimiter(Path) end;
function IncludeLeadingPathDelimiter(const Path: string): string;
begin if Copy(Path,1,1) = '/' then Result := Path else Result := '/' + Path end;
function ExcludeLeadingPathDelimiter(const Path: string): string;
begin if Copy(Path,1,1) = '/' then Result := Copy(Path,2,Length(Path)) else Result := Path end;
function IsPathDelimiter(const Path: string; Index: Integer): Boolean;
begin Result := (Index > 0) and (Index <= Length(Path)) and (Path[Index] = '/') end;
procedure DoDirSeparators(var Path: string);
var I: Integer;
begin
  for I := 1 to Length(Path) do
    if Path[I] in AllowDirectorySeparators then Path[I] := '/'
end;
function SetDirSeparators(const Path: string): string;
begin
  Result := Path;
  DoDirSeparators(Result)
end;
function ConcatPaths(const Paths: array of string): string;
var I: Integer;
begin
  Result := '';
  for I := 0 to High(Paths) do
    if Result = '' then Result := Paths[I]
    else if Paths[I] <> '' then
      Result := IncludeTrailingPathDelimiter(Result) + ExcludeLeadingPathDelimiter(Paths[I])
end;
function ExtractRelativePath(const Base,Dest: string): string;
var I, Common: Integer; From, Target: string;
begin
  From := ExtractFilePath(SetDirSeparators(Base));
  Target := ExtractFilePath(SetDirSeparators(Dest));
  Common := 0;
  I := 1;
  while (I <= Length(From)) and (I <= Length(Target)) and (From[I] = Target[I]) do begin
    if From[I] = '/' then Common := I;
    Inc(I)
  end;
  Result := '';
  for I := Common+1 to Length(From) do if From[I] = '/' then Result := Result + '../';
  Result := Result + Copy(Dest,Common+1,Length(Dest))
end;
function SameFileName(const A,B: string): Boolean;
begin Result := A = B end;
function FileSearch(const Name,Path: string): string;
var I, Start: Integer; Folder: string;
begin
  if FileExists(Name) then Exit(Name);
  Start := 1;
  for I := 1 to Length(Path)+1 do
    if (I > Length(Path)) or (Path[I] = PathSeparator) then begin
      Folder := Copy(Path,Start,I-Start);
      Start := I+1;
      if Folder <> '' then begin
        Result := IncludeTrailingPathDelimiter(Folder) + Name;
        if FileExists(Result) then Exit
      end
    end;
  Result := ''
end;
function FileIsReadOnly(const Name: string): Boolean;
var Attributes: Integer;
begin
  Attributes := FileGetAttr(Name);
  Result := (Attributes <> -1) and (Attributes and faReadOnly <> 0)
end;
function ChangeFilePath(const Name,Path: string): string;
begin Result := IncludeTrailingPathDelimiter(Path) + ExtractFileName(Name) end;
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
function GetTempFileName: string;
begin Result := GetTempFileName('','') end;
function GetTempFileName(const Dir, Prefix: string): string;
var Base, Digits: string; I: Int64;
begin
  if Dir = '' then Base := GetTempDir else Base := IncludeTrailingPathDelimiter(Dir);
  if Prefix = '' then Base := Base + 'TMP' else Base := Base + Prefix;
  I := 0;
  repeat
    Digits := IntToStr(I);
    Result := Base + Copy('00000',1,5-Length(Digits)) + Digits + '.tmp';
    Inc(I)
  until FileGetAttr(Result) = -1
end;
function GetUserDir: string;
begin Result := IncludeTrailingPathDelimiter(GetEnvironmentVariable('HOME')) end;
function ApplicationName: string;
begin Result := ChangeFileExt(ExtractFileName(ParamStr(0)), '') end;
function GetAppConfigDir(Global: Boolean): string;
begin
  if Global then Result := '/etc'
  else begin
    Result := GetEnvironmentVariable('XDG_CONFIG_HOME');
    if Result = '' then Result := GetUserDir + '.config'
  end;
  Result := IncludeTrailingPathDelimiter(Result) + ApplicationName + '/'
end;
function GetCurrentDir: string;
begin GetDir(0,Result) end;
function FindFirst(const Pattern: string; Attr: Integer; out Entry: TSearchRec): Integer;
begin
  Entry.FindHandle := OpenSearch(ToSingleByteFileSystemEncodedFileName(Pattern),Attr);
  Result := FindNext(Entry);
  if Result <> 0 then FindClose(Entry)
end;
function FindNext(var Entry: TSearchRec): Integer;
begin
  Result := NextSearch(Entry.FindHandle,Entry.Name,Entry.Attr,Entry.Size,Entry.Time);
  if Result=0 then begin
    SetCodePage(Entry.Name,DefaultFileSystemCodePage,False);
    SetCodePage(Entry.Name,DefaultRTLFileSystemCodePage);
    Entry.TimeStamp := LocalTimestamp(Entry.Time,False)
  end
end;
procedure FindClose(var Entry: TSearchRec);
begin CloseSearch(Entry.FindHandle); Entry.FindHandle := nil end;
function FindFirst(const Pattern: UnicodeString; Attr: Integer; out Entry: TUnicodeSearchRec): Integer;
begin
  Entry.FindHandle := OpenSearch(ToSingleByteFileSystemEncodedFileName(Pattern),Attr);
  Result := FindNext(Entry);
  if Result <> 0 then FindClose(Entry)
end;
function FindNext(var Entry: TUnicodeSearchRec): Integer;
var Name: AnsiString;
begin
  Result := NextSearch(Entry.FindHandle,Name,Entry.Attr,Entry.Size,Entry.Time);
  if Result=0 then begin
    SetCodePage(Name,DefaultFileSystemCodePage,False);
    Entry.Name := UnicodeString(Name);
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
  if not TryEncodeDate(Year,Month,Day,Result) then raise EConvertError.CreateFmt('%d-%d-%d is not a valid date specification',[Year,Month,Day])
end;
function TryEncodeTime(Hour,Minute,Second,MS: Word; out Value: TDateTime): Boolean;
begin
  Result := (Hour<24) and (Minute<60) and (MS<1000) and
    ((Second<60) or ((Hour=23) and (Minute=59) and (Second=60)));
  if Result then Value := (((Hour*60+Minute)*60+Second)*1000+MS)/MSecsPerDay
end;
function EncodeTime(Hour,Minute,Second,MS: Word): TDateTime;
begin
  if not TryEncodeTime(Hour,Minute,Second,MS,Result) then raise EConvertError.CreateFmt('%d:%d:%d.%d is not a valid time specification',[Hour,Minute,Second,MS])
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
function Shorter(A, B: Integer): Integer;
begin if A < B then Result := A else Result := B end;
procedure CheckDateTime(Value: TDateTime);
begin
  if not ((Value >= MinDateTime) and (Value <= MaxDateTime)) then
    raise EConvertError.Create('Date and time out of range')
end;
{ After an hour field, m denotes minutes. Separators preserve this context. }
function DateText(const Fmt: string; Value: TDateTime; const Settings: TFormatSettings;
  Options: TFormatDateTimeOptions; ForceTime: Boolean): string;
var Year,Month,Day,Hour,Minute,Second,MS: Word;

  procedure AddNumber(N: Int64; Width: Integer);
  var S: string;
  begin
    Str(N,S);
    while Length(S) < Width do S := '0' + S;
    Result := Result + S
  end;

  procedure Expand(const F: string);
  var I, Start, Count: Integer; Key, Last: Char; HalfDay: Boolean;

    function Marker(const Text: string): Boolean;
    begin Result := CompareText(Copy(F,I,Length(Text)),Text) = 0 end;

    procedure Elapsed;
    var Kind: Char;
    begin
      Start := I;
      Kind := UpCase(F[I]);
      while (I <= Length(F)) and (UpCase(F[I]) = Kind) do Inc(I);
      case Kind of
        'H': AddNumber(Trunc(Abs(Value))*HoursPerDay+Hour,I-Start);
        'N','M': AddNumber(Trunc(Abs(Value))*MinsPerDay+Hour*60+Minute,I-Start);
        else AddNumber(Trunc(Abs(Value))*SecsPerDay+(Hour*60+Minute)*60+Second,I-Start)
      end;
      if Copy(F,I,1) = ']' then Inc(I);
      Last := Kind
    end;

  begin
    HalfDay := False;
    I := 1;
    while I <= Length(F) do begin
      if F[I] in ['"',''''] then begin
        Key := F[I];
        repeat Inc(I) until (I > Length(F)) or (F[I] = Key)
      end else if (F[I] in ['a','A']) and (Marker('am/pm') or Marker('a/p') or Marker('ampm')) then HalfDay := True;
      Inc(I)
    end;
    Last := ' ';
    I := 1;
    while I <= Length(F) do begin
      Key := UpCase(F[I]);
      Start := I;
      case Key of
        '"','''': begin
          Inc(I);
          while (I <= Length(F)) and (F[I] <> Key) do Inc(I);
          Result := Result + Copy(F,Start+1,I-Start-1);
          Inc(I);
          Last := ' ';
          Continue
        end;
        '/': begin Result := Result + Settings.DateSeparator; Inc(I); Continue end;
        ':': begin Result := Result + Settings.TimeSeparator; Inc(I); Continue end;
        'A': begin
          if Marker('ampm') then begin
            if Hour < 12 then Result := Result + Settings.TimeAMString else Result := Result + Settings.TimePMString;
            Inc(I,4)
          end else if Marker('am/pm') then begin
            Result := Result + Copy(F,I+3*Ord(Hour >= 12),2);
            Inc(I,5)
          end else if Marker('a/p') then begin
            Result := Result + F[I+2*Ord(Hour >= 12)];
            Inc(I,3)
          end else raise EConvertError.Create('Illegal character in format string');
          Last := ' ';
          Continue
        end;
        '[': if (fdoInterval in Options) and (I < Length(F)) and (UpCase(F[I+1]) in ['H','N','M','S']) then begin
          Inc(I);
          Elapsed;
          Continue
        end
      end;
      if not (Key in ['Y','M','D','H','N','S','Z','T','C']) then begin
        Result := Result + Key;
        Inc(I);
        Last := ' ';
        Continue
      end;
      while (I <= Length(F)) and (UpCase(F[I]) = Key) do Inc(I);
      Count := I-Start;
      if (Key = 'M') and (Last = 'H') then Key := 'N';
      Last := Key;
      case Key of
        'Y': if Count > 2 then AddNumber(Year,4) else AddNumber(Year mod 100,2);
        'M': case Count of
          1,2: AddNumber(Month,Count);
          3: Result := Result + Settings.ShortMonthNames[Month]
          else Result := Result + Settings.LongMonthNames[Month]
        end;
        'D': case Count of
          1,2: AddNumber(Day,Count);
          3: Result := Result + Settings.ShortDayNames[DayOfWeek(Value)];
          4: Result := Result + Settings.LongDayNames[DayOfWeek(Value)];
          5: Expand(Settings.ShortDateFormat)
          else Expand(Settings.LongDateFormat)
        end;
        'H': if HalfDay then AddNumber((Hour+11) mod 12+1,Shorter(Count,2)) else AddNumber(Hour,Shorter(Count,2));
        'N': AddNumber(Minute,Shorter(Count,2));
        'S': AddNumber(Second,Shorter(Count,2));
        'Z': if Count = 1 then AddNumber(MS,1) else AddNumber(MS,3);
        'T': if Count = 1 then Expand(Settings.ShortTimeFormat) else Expand(Settings.LongTimeFormat);
        'C': begin
          Expand(Settings.ShortDateFormat);
          if ForceTime or (Frac(Value) <> 0) then begin
            Result := Result + ' ';
            Expand(Settings.LongTimeFormat)
          end
        end
      end
    end
  end;

begin
  CheckDateTime(Value);
  DecodeDate(Value,Year,Month,Day);
  DecodeTime(Value,Hour,Minute,Second,MS);
  Result := '';
  if Fmt = '' then Expand('c') else Expand(Fmt)
end;
function FormatDateTime(const Fmt: string; Value: TDateTime; Options: TFormatDateTimeOptions): string;
begin Result := DateText(Fmt,Value,DefaultFormatSettings,Options,False) end;
procedure DateTimeToString(out S: string; const Fmt: string; Value: TDateTime; Options: TFormatDateTimeOptions);
begin S := DateText(Fmt,Value,DefaultFormatSettings,Options,False) end;
function DateTimeToStr(Value: TDateTime; ForceTime: Boolean): string;
begin Result := DateText('c',Value,DefaultFormatSettings,[],ForceTime) end;
function DateToStr(Value: TDateTime): string;
begin Result := DateText('ddddd',Value,DefaultFormatSettings,[],False) end;
function TimeToStr(Value: TDateTime): string;
begin Result := DateText('tt',Value,DefaultFormatSettings,[],False) end;
function FormatDateTime(const Fmt: string; Value: TDateTime; const Settings: TFormatSettings; Options: TFormatDateTimeOptions): string;
begin Result := DateText(Fmt,Value,Settings,Options,False) end;
procedure DateTimeToString(out S: string; const Fmt: string; Value: TDateTime; const Settings: TFormatSettings; Options: TFormatDateTimeOptions);
begin S := DateText(Fmt,Value,Settings,Options,False) end;
function DateTimeToStr(Value: TDateTime; const Settings: TFormatSettings; ForceTime: Boolean): string;
begin Result := DateText('c',Value,Settings,[],ForceTime) end;
function DateToStr(Value: TDateTime; const Settings: TFormatSettings): string;
begin Result := DateText('ddddd',Value,Settings,[],False) end;
function TimeToStr(Value: TDateTime; const Settings: TFormatSettings): string;
begin Result := DateText('tt',Value,Settings,[],False) end;

type
  TDateParse = (dpValid,dpFormat,dpRange);
{ Default missing fields to the current date. The two-digit year window
  starts TwoDigitYearCenturyWindow years before the current year. }
function ParseDate(const S,Pattern: string; Separator: Char; out Value: TDateTime): TDateParse;
var
  Fields: array[1..3] of Integer;
  Order: string;
  I, Count, Base, Y, M, D: Integer;
  CurrentYear, CurrentMonth, CurrentDay: Word;
  Text: string;
  Digit: Boolean;
begin
  Value := 0;
  Result := dpFormat;
  Order := '';
  for I := 1 to Length(Pattern) do
    if (UpCase(Pattern[I]) in ['D','M','Y']) and (Pos(UpCase(Pattern[I]),Order) = 0) then Order := Order + UpCase(Pattern[I]);
  if Length(Order) <> 3 then Order := 'DMY';
  Text := Trim(S);
  Count := 0;
  Digit := False;
  for I := 1 to Length(Text) do
    if Text[I] in ['0'..'9'] then begin
      if not Digit then begin
        if Count = 3 then Exit;
        Inc(Count);
        Fields[Count] := 0
      end;
      Digit := True;
      Fields[Count] := Fields[Count]*10 + Ord(Text[I]) - Ord('0');
      if Fields[Count] > 9999 then Exit
    end else if ((Text[I] = Separator) or (Text[I] = ' ')) and Digit then Digit := False
    else Exit;
  if Count = 0 then Exit;
  DecodeDate(Date,CurrentYear,CurrentMonth,CurrentDay);
  Y := CurrentYear;
  M := CurrentMonth;
  D := Fields[1];
  if Count = 2 then Delete(Order,Pos('Y',Order),1);
  if Count > 1 then
    for I := 1 to Count do
      case Order[I] of
        'D': D := Fields[I];
        'M': M := Fields[I];
        else begin
          Y := Fields[I];
          if Y < 100 then begin
            Base := CurrentYear - TwoDigitYearCenturyWindow;
            Y := Y + Base div 100*100;
            if (TwoDigitYearCenturyWindow > 0) and (Y < Base) then Inc(Y,100)
          end
        end
      end;
  if TryEncodeDate(Y,M,D,Value) then Result := dpValid else Result := dpRange
end;
function TryStrToDate(const S: string; out Value: TDateTime; const Pattern: string; Separator: Char): Boolean;
begin
  if Separator = #0 then Separator := DateSeparator;
  Result := ParseDate(S,Pattern,Separator,Value) = dpValid
end;
function TryStrToDate(const S: string; out Value: TDateTime; const Settings: TFormatSettings): Boolean;
begin Result := TryStrToDate(S,Value,Settings.ShortDateFormat,Settings.DateSeparator) end;
function TryStrToDate(const S: string; out Value: TDateTime; Separator: Char): Boolean;
begin Result := TryStrToDate(S,Value,ShortDateFormat,Separator) end;
function TryStrToDate(const S: string; out Value: TDateTime): Boolean;
begin Result := TryStrToDate(S,Value,DefaultFormatSettings) end;
function StrToDate(const S,Pattern: string; Separator: Char): TDateTime;
begin
  if Separator = #0 then Separator := DateSeparator;
  case ParseDate(S,Pattern,Separator,Result) of
    dpFormat: raise EConvertError.Create('"' + S + '" is not a valid date format');
    dpRange: raise EConvertError.Create('Invalid date')
  end
end;
function StrToDate(const S: string; const Settings: TFormatSettings): TDateTime;
begin Result := StrToDate(S,Settings.ShortDateFormat,Settings.DateSeparator) end;
function StrToDate(const S: string; Separator: Char): TDateTime;
begin Result := StrToDate(S,ShortDateFormat,Separator) end;
function StrToDate(const S: string): TDateTime;
begin Result := StrToDate(S,DefaultFormatSettings) end;

{ hours[:minutes[:seconds[.milliseconds]]] with an optional AM or PM. }
function ParseTime(const S: string; Separator: Char; const Settings: TFormatSettings; out Value: TDateTime): Boolean;
var
  Fields: array[0..3] of Integer;
  I, Count: SizeInt;
  HalfDay, Afternoon: Boolean;

  procedure SkipSpaces;
  begin
    while (I <= Length(S)) and (S[I] = ' ') do Inc(I)
  end;

  function ReadMark: Boolean;
  var Start: SizeInt; Mark: string;
  begin
    Start := I;
    while (I <= Length(S)) and not (S[I] in ['0'..'9',' ',Separator,Settings.DecimalSeparator]) do Inc(I);
    if I = Start then Exit(False);
    Mark := Copy(S,Start,I-Start);
    Afternoon := (CompareText(Mark,Settings.TimePMString) = 0) or (CompareText(Mark,'PM') = 0);
    Result := Afternoon or (CompareText(Mark,Settings.TimeAMString) = 0) or (CompareText(Mark,'AM') = 0);
    SkipSpaces
  end;

begin
  Value := 0;
  Result := False;
  I := 1;
  SkipSpaces;
  HalfDay := (I <= Length(S)) and not (S[I] in ['0'..'9']);
  if HalfDay and not ReadMark then Exit;
  for Count := 0 to 3 do Fields[Count] := 0;
  Count := 0;
  repeat
    if (I > Length(S)) or not (S[I] in ['0'..'9']) then Exit;
    repeat
      Fields[Count] := Fields[Count]*10 + Ord(S[I]) - Ord('0');
      if Fields[Count] > 999 then Exit;
      Inc(I)
    until (I > Length(S)) or not (S[I] in ['0'..'9']);
    Inc(Count);
    SkipSpaces;
    if I > Length(S) then Break;
    if ((Count < 3) and (S[I] = Separator)) or ((Count = 3) and (S[I] = Settings.DecimalSeparator)) then begin
      Inc(I);
      SkipSpaces
    end else begin
      if HalfDay or not ReadMark or (I <= Length(S)) then Exit;
      HalfDay := True;
      Break
    end
  until False;
  if HalfDay then begin
    if (Fields[0] < 1) or (Fields[0] > 12) then Exit;
    Fields[0] := Fields[0] mod 12 + 12*Ord(Afternoon)
  end;
  Result := TryEncodeTime(Fields[0],Fields[1],Fields[2],Fields[3],Value)
end;
function TryStrToTime(const S: string; out Value: TDateTime; Separator: Char): Boolean;
begin
  if Separator = #0 then Separator := TimeSeparator;
  Result := ParseTime(S,Separator,DefaultFormatSettings,Value)
end;
function TryStrToTime(const S: string; out Value: TDateTime; const Settings: TFormatSettings): Boolean;
begin Result := ParseTime(S,Settings.TimeSeparator,Settings,Value) end;
procedure InvalidTime(const S: string);
begin raise EConvertError.Create('"' + S + '" is not a valid time') end;
function StrToTime(const S: string; Separator: Char): TDateTime;
begin if not TryStrToTime(S,Result,Separator) then InvalidTime(S) end;
function StrToTime(const S: string; const Settings: TFormatSettings): TDateTime;
begin if not TryStrToTime(S,Result,Settings) then InvalidTime(S) end;

{ Parse a single field as a time if it contains a time separator. }
procedure SplitDateTime(const S: string; Separator: Char; out DatePart,TimePart: string);
var I: Integer;
begin
  DatePart := Trim(S);
  TimePart := '';
  I := Pos(' ',DatePart);
  if I > 0 then begin
    TimePart := Trim(Copy(DatePart,I,Length(DatePart)));
    SetLength(DatePart,I-1)
  end else if Pos(Separator,DatePart) > 0 then begin
    TimePart := DatePart;
    DatePart := ''
  end
end;
function TryStrToDateTime(const S: string; out Value: TDateTime; const Settings: TFormatSettings): Boolean;
var D, T: string; TimeValue: TDateTime;
begin
  Value := 0;
  TimeValue := 0;
  SplitDateTime(S,Settings.TimeSeparator,D,T);
  Result := ((D = '') and (T <> '') or TryStrToDate(D,Value,Settings)) and
    ((T = '') or TryStrToTime(T,TimeValue,Settings));
  if Result then Value := ComposeDateTime(Value,TimeValue)
end;
function TryStrToDateTime(const S: string; out Value: TDateTime): Boolean;
begin Result := TryStrToDateTime(S,Value,DefaultFormatSettings) end;
function StrToDateTime(const S: string; const Settings: TFormatSettings): TDateTime;
var D, T: string;
begin
  SplitDateTime(S,Settings.TimeSeparator,D,T);
  Result := 0;
  if T <> '' then Result := StrToTime(T,Settings);
  if (D <> '') or (T = '') then Result := ComposeDateTime(StrToDate(D,Settings),Result)
end;
function StrToDateTime(const S: string): TDateTime;
begin Result := StrToDateTime(S,DefaultFormatSettings) end;
function StrToDateDef(const S: string; Default: TDateTime): TDateTime;
begin if not TryStrToDate(S,Result) then Result := Default end;
function StrToTimeDef(const S: string; Default: TDateTime; Separator: Char): TDateTime;
begin if not TryStrToTime(S,Result,Separator) then Result := Default end;
function StrToDateTimeDef(const S: string; Default: TDateTime): TDateTime;
begin if not TryStrToDateTime(S,Result) then Result := Default end;
function DateTimeToTimeStamp(Value: TDateTime): TTimeStamp;
begin
  CheckDateTime(Value);
  Result.Date := Trunc(Value) + DateDelta;
  Result.Time := Round(Abs(Frac(Value))*MSecsPerDay)
end;
function TimeStampToDateTime(const Value: TTimeStamp): TDateTime;
begin Result := ComposeDateTime(Value.Date-DateDelta,Value.Time/MSecsPerDay) end;
function MSecsToTimeStamp(MSecs: Comp): TTimeStamp;
begin
  Result.Date := Int64(MSecs) div MSecsPerDay;
  Result.Time := Int64(MSecs) mod MSecsPerDay
end;
function TimeStampToMSecs(const Value: TTimeStamp): Comp;
begin Result := Int64(Value.Date)*MSecsPerDay + Value.Time end;
function TryHandleDate(Handle: THandle; out Value: TDateTime; UTC: Boolean): Boolean;
var Stamp: Int64;
begin
  Stamp := FileGetDate(Handle);
  Result := Stamp >= 0;
  if Result then Value := LocalTimestamp(Stamp,UTC)
end;
function FileGetDate(Handle: THandle; out Value: TDateTime): Boolean;
begin Result := TryHandleDate(Handle,Value,False) end;
function FileGetDateUTC(Handle: THandle; out Value: TDateTime): Boolean;
begin Result := TryHandleDate(Handle,Value,True) end;
function TryFileAge(const Name: string; out Stamp: Int64; FollowLink: Boolean): Boolean; external name 'ps_try_file_age';
function FileAge(const Name: string; out Value: TDateTime; FollowLink: Boolean): Boolean;
var Stamp: Int64;
begin
  Result := TryFileAge(Name,Stamp,FollowLink);
  if Result then Value := FileDateToDateTime(Stamp)
end;
function DecodeDateFully(const Value: TDateTime; out Year,Month,Day,DOW: Word): Boolean;
begin
  DecodeDate(Value,Year,Month,Day);
  DOW := DayOfWeek(Value);
  Result := IsLeapYear(Year)
end;
function FileDateToDateTime(FileDate: Int64): TDateTime;
begin Result := LocalTimestamp(FileDate,False) end;
function DateTimeToFileDate(Value: TDateTime): Int64;
begin Result := UnixTimestamp(Value,False) end;
procedure DateTimeToSystemTime(Value: TDateTime; out T: TSystemTime);
begin
  DecodeDate(Value,T.Year,T.Month,T.Day);
  DecodeTime(Value,T.Hour,T.Minute,T.Second,T.MilliSecond);
  T.DayOfWeek := DayOfWeek(Value)-1
end;
function SystemTimeToDateTime(const T: TSystemTime): TDateTime;
begin
  Result := ComposeDateTime(EncodeDate(T.Year,T.Month,T.Day),
    EncodeTime(T.Hour,T.Minute,T.Second,T.MilliSecond))
end;
procedure GetLocalTime(out T: TSystemTime);
begin DateTimeToSystemTime(Now,T) end;
function Supports(const Instance: IInterface; const IID: TGUID; out Intf): Boolean;
begin Result := (Instance <> nil) and (Instance.QueryInterface(IID,Intf) = S_OK) end;
function Supports(const Instance: TObject; const IID: TGUID; out Intf): Boolean;
var Itself: IInterface;
begin
  { Use the object's QueryInterface implementation when available. }
  if Instance = nil then Exit(False);
  if Instance.GetInterface(IInterface,Itself) then Result := Itself.QueryInterface(IID,Intf) = S_OK
  else Result := Instance.GetInterface(IID,Intf)
end;
function Supports(const Instance: IInterface; const IID: TGUID): Boolean;
var Found: IInterface;
begin Result := Supports(Instance,IID,Found) end;
function Supports(const Instance: TObject; const IID: TGUID): Boolean;
var Found: IInterface;
begin Result := Supports(Instance,IID,Found) end;
function Supports(const Instance: TObject; const IID: ShortString; out Intf): Boolean;
begin Result := (Instance <> nil) and Instance.GetInterface(IID,Intf) end;
function Supports(const Instance: TObject; const IID: ShortString): Boolean;
begin Result := (Instance <> nil) and HasNamed(Instance.ClassType,IID) end;
function Supports(const AClass: TClass; const IID: TGUID): Boolean;
begin Result := HasGUID(AClass,IID) end;
function Supports(const AClass: TClass; const IID: ShortString): Boolean;
begin Result := HasNamed(AClass,IID) end;
function CreateGUID(out Id: TGUID): Integer;
var I: Integer; Bytes: array[0..15] of Byte absolute Id;
begin
  for I := 0 to 15 do Bytes[I] := RandomByte;
  { Random UUID (RFC 4122 version 4). }
  Id.D3 := Id.D3 and $0FFF or $4000;
  Id.D4[0] := Id.D4[0] and $3F or $80;
  Result := 0
end;
function IsEqualGUID(const A,B: TGUID): Boolean;
begin Result := CompareMem(@A,@B,SizeOf(TGUID)) end;
function GUIDToString(const Id: TGUID): string;
var I: Integer;
begin
  Result := '{' + IntToHex(Id.D1,8) + '-' + IntToHex(Id.D2,4) + '-' + IntToHex(Id.D3,4) + '-';
  for I := 0 to 7 do begin
    if I = 2 then Result := Result + '-';
    Result := Result + IntToHex(Id.D4[I],2)
  end;
  Result := Result + '}'
end;
function TryStringToGUID(const S: string; out Id: TGUID): Boolean;
begin Result := TGUID.FromString(S,Id) end;
function StringToGUID(const S: string): TGUID;
begin if not TryStringToGUID(S,Result) then raise EConvertError.CreateFmt('"%s" is not a valid GUID value',[S]) end;
function SysBackTraceStr(Address: Pointer): ShortString;
begin Result := '$'+IntToHex(PtrUInt(Address),2*SizeOf(Pointer)) end;
initialization
  BackTraceStrFunc := @SysBackTraceStr;
finalization
  TEncoding(StandardDefault).Free;
  TEncoding(StandardANSI).Free;
  TEncoding(StandardASCII).Free;
  TEncoding(StandardUTF8).Free;
  TEncoding(StandardUnicode).Free;
  TEncoding(StandardBE).Free;
  TEncoding(Standard1251).Free;
  TEncoding(Standard1252).Free;
end.
