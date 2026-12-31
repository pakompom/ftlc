unit System;
{ Implicit declarations shared by all Pascal programs. }
interface
type
  TGUID = packed record
    class function FromString(const S: ShortString; out Id: TGUID): Boolean; static;
    case Integer of
      0: (D1: LongWord; D2, D3: Word; D4: array[0..7] of Byte);
      1: (Data1: LongWord; Data2, Data3: Word; Data4: array[0..7] of Byte);
  end;
  PGUID = ^TGUID;
  { Distinct Double aliases for Variant conversion and RTTI. }
  TDateTime = type Double;
  TDate = type TDateTime;
  TTime = type TDateTime;
  PDateTime = ^TDateTime;
  PDate = ^TDate;
  PTime = ^TTime;
  IntegerArray = array[0..$effffff] of Integer;
  PIntegerArray = ^IntegerArray;
  TThreadHandle = TThreadID;
  TThreadFunc = function(Parameter: Pointer): PtrInt;
  PRTLEvent = type Pointer;
  PMethod = ^TMethod;
  PVmt = ^TVmt;
  TVmt = record
    vParent: PVmt;
    function GetMethodTable: Pointer; external name 'ps_method_table';
    property vMethodTable: Pointer read GetMethodTable;
  end;
  TMethod = record
    Code: CodePointer;
    Data: Pointer
  end;
  { The runtime depends on the first five virtual method slots. }
  TObject = class
  public
    destructor Destroy; virtual; external name 'ps_object_destroy';
    class function NewInstance: TObject; virtual; external name 'ps_new_instance';
    procedure FreeInstance; virtual; external name 'ps_free_instance';
    procedure AfterConstruction; virtual; external name 'ps_after_construction';
    procedure BeforeDestruction; virtual; external name 'ps_before_destruction';
    procedure DefaultHandler(var Message); virtual;
    procedure DefaultHandlerStr(var Message); virtual;
    function Equals(Obj: TObject): Boolean; virtual;
    function GetHashCode: PtrInt; virtual;
    function ToString: AnsiString; virtual;
    class function InitInstance(Instance: Pointer): TObject; external name 'ps_init_instance';
    procedure CleanupInstance; external name 'ps_cleanup_instance';
    constructor Create; external name 'ps_object_create';
    procedure Free; external name 'ps_free';
    class function ClassName: AnsiString; external name 'ps_class_name';
    class function ClassNameIs(const Name: AnsiString): Boolean;
    class function ClassType: TClass; external name 'ps_class_type';
    class function ClassParent: TClass; external name 'ps_class_parent';
    class function InstanceSize: Int64; external name 'ps_instance_size';
    class function InheritsFrom(AClass: TClass): Boolean; external name 'ps_inherits';
    function GetInterface(const IID: TGUID; out Obj): Boolean; overload; external name 'ps_get_interface';
    function GetInterface(const IID: ShortString; out Obj): Boolean; overload; external name 'ps_get_interface_by_text';
    function GetInterfaceWeak(const IID: TGUID; out Obj): Boolean; external name 'ps_get_interface_weak';
    class function ClassInfo: Pointer; external name 'ps_class_info';
    class function UnitName: AnsiString; external name 'ps_unit_name';
    class function MethodAddress(const Name: ShortString): CodePointer; external name 'ps_method_address';
    class function MethodName(Address: CodePointer): ShortString; external name 'ps_method_name';
    function FieldAddress(const Name: ShortString): Pointer; external name 'ps_field_address';
    function GetInterfaceByStr(const IID: ShortString; out Obj): Boolean; external name 'ps_get_interface_by_text';
  end;
  TCustomAttribute = class(TObject);
  IUnknown = interface ['{00000000-0000-0000-C000-000000000046}']
    function QueryInterface(constref IID: TGUID; out Obj): LongInt; cdecl;
    function _AddRef: LongInt; cdecl;
    function _Release: LongInt; cdecl;
  end;
  IInterface = IUnknown;
  PUnknown = ^IUnknown;
  PPUnknown = ^PUnknown;
  PInterface = PUnknown;
  {$M+}
  IInvokable = interface(IInterface)
  end;
  {$M-}
  IDispatch = interface(IUnknown) ['{00020400-0000-0000-C000-000000000046}']
    function GetTypeInfoCount(out Count: LongInt): HRESULT; stdcall;
    function GetTypeInfo(Index, LocaleID: LongInt; out TypeInfo): HRESULT; stdcall;
    function GetIDsOfNames(const IID: TGUID; Names: Pointer; NameCount, LocaleID: LongInt;
                           DispIDs: Pointer): HRESULT; stdcall;
    function Invoke(DispID: LongInt; const IID: TGUID; LocaleID: LongInt; Flags: Word; var Params;
                    VarResult, ExcepInfo, ArgErr: Pointer): HRESULT; stdcall;
  end;
  TInterfacedObject = class(TObject, IInterface)
  protected
    FRefCount: LongInt; { fixed offset in the runtime ABI }
    function QueryInterface(constref IID: TGUID; out Obj): LongInt; cdecl; external name 'ps_query_interface';
    function _AddRef: LongInt; cdecl; external name 'ps_count_up';
    function _Release: LongInt; cdecl; external name 'ps_count_down';
  public
    class function NewInstance: TObject; override; external name 'ps_iface_new';
    procedure AfterConstruction; override; external name 'ps_iface_after';
    property RefCount: LongInt read FRefCount;
  end;
  TInterfacedClass = class of TInterfacedObject;
  { Delegate reference counting to the owning controller. }
  TAggregatedObject = class(TObject)
  private
    FController: Pointer; { weak reference to avoid a cycle }
    function GetController: IInterface;
  protected
    function QueryInterface(constref IID: TGUID; out Obj): LongInt; cdecl;
    function _AddRef: LongInt; cdecl;
    function _Release: LongInt; cdecl;
  public
    constructor Create(const AController: IInterface);
    property Controller: IInterface read GetController;
  end;
  { Handle QueryInterface locally. }
  TContainedObject = class(TAggregatedObject, IInterface)
  protected
    function QueryInterface(constref IID: TGUID; out Obj): LongInt; virtual; cdecl;
  end;
  TArray<T> = array of T;
  TVarRec = record
    case VType: SizeInt of
      0: (VInteger: LongInt);
      1: (VBoolean: Boolean);
      2: (VChar: AnsiChar);
      9: (VWideChar: WideChar);
      3: (VExtended: PExtended);
      4: (VString: PShortString);
      5: (VPointer: Pointer);
      6: (VPChar: PAnsiChar);
      7: (VObject: TObject);
      8: (VClass: TClass);
      10: (VPWideChar: PWideChar);
      11: (VAnsiString: Pointer);
      12: (VCurrency: PCurrency);
      13: (VVariant: PVariant);
      14: (VInterface: Pointer);
      15: (VWideString: Pointer);
      16: (VInt64: PInt64);
      18: (VUnicodeString: Pointer);
      17: (VQWord: PQWord);
  end;
  PVarRec = ^TVarRec;
  { The base type identifies the element type for varArray and the
    referent type for varByRef. }
  TVarType = Word;
  PVarType = ^TVarType;
  TVarArrayBound = packed record
    ElementCount, LowBound: LongInt
  end;
  PVarArrayBound = ^TVarArrayBound;
  TVarArrayBoundArray = array[0..255] of TVarArrayBound;
  PVarArrayBoundArray = ^TVarArrayBoundArray;
  TVarArrayCoorArray = array[0..255] of LongInt;
  PVarArrayCoorArray = ^TVarArrayCoorArray;
  TVarArray = record
    DimCount, Flags: Word;
    ElementSize, LockCount: LongInt;
    Data: Pointer;
    Bounds: TVarArrayBoundArray
  end;
  PVarArray = ^TVarArray;
  PPVarArray = ^PVarArray;
  TVarData = packed record
    VType: TVarType;
    Res1, Res2, Res3: Word;
    case Integer of
      0: (VSmallInt: SmallInt);
      1: (VInteger: LongInt);
      2: (VSingle: Single);
      3: (VDouble: Double);
      4: (VDate: TDateTime);
      5: (VCurrency: Currency);
      6: (VOleStr: PWideChar);
      7: (VDispatch: Pointer);
      8: (VError: HRESULT);
      9: (VBoolean: WordBool);
      10: (VUnknown: Pointer);
      11: (VShortInt: ShortInt);
      12: (VByte: Byte);
      13: (VWord: Word);
      14: (VLongWord: LongWord);
      15: (VInt64: Int64);
      16: (VQWord: QWord);
      17: (VString: Pointer);
      18: (VAny: Pointer);
      19: (VArray: PVarArray);
      20: (VPointer: Pointer);
      21: (VUString: Pointer);
      22: (VRecord, PRecInfo: Pointer);
  end;
  PVarData = ^TVarData;
  PRawByteString = ^RawByteString;
  TDynArrayIndex = SizeInt;
  PDynArrayIndex = ^TDynArrayIndex;
  {$push}{$packenum 1}
  TTypeKind = (tkUnknown, tkInteger, tkChar, tkEnumeration, tkFloat,
    tkSet, tkMethod, tkSString, tkLString, tkAString, tkWString, tkVariant,
    tkArray, tkRecord, tkInterface, tkClass, tkObject, tkWChar, tkBool,
    tkInt64, tkQWord, tkDynArray, tkInterfaceRaw, tkProcVar, tkUString,
    tkUChar, tkHelper, tkFile, tkClassRef, tkPointer);
  TVisibilityClass = (vcPrivate, vcProtected, vcPublic, vcPublished);
  {$packset 4}
  TVisibilityClasses = set of TVisibilityClass;
  {$pop}
  THandle = Integer;
const
  FileRecNameLength = 255;
  TextRecNameLength = 256;
  TextRecBufSize = 256;
type
  TLineEndStr = string[3];
  TFileTextRecChar = WideChar;
  PFileTextRecChar = ^TFileTextRecChar;
  FileRec = record
    Handle: THandle;
    Mode: LongInt;
    RecSize: SizeInt;
    _Private: array[1..64] of Byte;
    UserData: array[1..32] of Byte;
    Name: array[0..FileRecNameLength] of TFileTextRecChar;
    FullName: Pointer;
  end;
  TextBuf = array[0..TextRecBufSize-1] of AnsiChar;
  TTextBuf = TextBuf;
  { Text is accessed through this record by Pascal device drivers. }
  TextRec = record
    Handle: THandle;
    Mode: LongInt;
    BufSize, _Private, BufPos, BufEnd: SizeInt;
    BufPtr: ^TextBuf;
    OpenFunc, InOutFunc, FlushFunc, CloseFunc: CodePointer;
    UserData: array[1..32] of Byte;
    Name: array[0..TextRecNameLength-1] of TFileTextRecChar;
    LineEnd: TLineEndStr;
    Buffer: TextBuf;
    CodePage: TSystemCodePage;
    FullName: Pointer;
    ReadUTF16Buf: procedure(var F: TextRec);
    WriteUTF16Buf: procedure(var F: TextRec; Final: Boolean);
    UTF16Rest: array[0..3] of Byte;
  end;
  TProcedure = procedure;
  PText = ^Text;
  PPPointer = ^PPointer;
  PCodePointer = ^CodePointer;
  CodePtrInt = PtrInt;
  CodePtrUInt = PtrUInt;
  PPWideChar = ^PWideChar;
  UCS4Char = 0..$10FFFF;
  PUCS4Char = ^UCS4Char;
  UCS4String = array of UCS4Char;
  PPByte = ^PByte;
  PBoolean8 = ^Boolean;
  PNativeInt = ^NativeInt;
  PNativeUInt = ^NativeUInt;
  HMODULE = PtrInt;
  TExitCode = LongInt;
  jmp_buf = record
    Context: array[0..39] of QWord; { glibc on Linux AArch64 needs 312 bytes }
  end;
  pjmp_buf = ^jmp_buf;
  TTextLineBreakStyle = (tlbsLF, tlbsCRLF, tlbsCR);
  {$push}{$packenum 4}
  TRuntimeError = (reNone, reOutOfMemory, reInvalidPtr, reDivByZero, reRangeError,
    reIntOverflow, reInvalidOp, reZeroDivide, reOverflow, reUnderflow, reInvalidCast,
    reAccessViolation, rePrivInstruction, reControlBreak, reStackOverflow, reVarTypeCast,
    reVarInvalidOp, reVarDispatch, reVarArrayCreate, reVarNotArray, reVarArrayBounds,
    reAssertionFailed, reExternalException, reIntfCastError, reSafeCallError, reQuit,
    reCodesetConversion, reNoDynLibsSupport, reThreadError);
  {$pop}
const
  RuntimeErrorExitCodes: array[TRuntimeError] of Byte = (
    0, 203, 204, 200, 201, 215, 207, 200, 205, 206, 219, 216, 218, 217, 202, 220,
    221, 222, 223, 224, 225, 227, 212, 228, 229, 233, 234, 235, 236);
  sLineBreak = LineEnding;
  DefaultTextLineBreakStyle: TTextLineBreakStyle = tlbsLF;
  AllowDirectorySeparators: set of AnsiChar = ['/','\'];
  ExtensionSeparator = '.';
  DriveSeparator = '';
  AllFilesMask = '*';
  LFNSupport = True;
  CtrlZMarksEOF: Boolean = False;
  MaxPathLen = 1024;
  UnusedHandle = -1;
  varEmpty = 0;
  varNull = 1;
  varSmallInt = 2;
  varInteger = 3;
  varSingle = 4;
  varDouble = 5;
  varCurrency = 6;
  varDate = 7;
  varOleStr = 8;
  varDispatch = 9;
  varError = 10;
  varBoolean = 11;
  varVariant = 12;
  varUnknown = 13;
  varDecimal = 14;
  varShortInt = 16;
  varByte = 17;
  varWord = 18;
  varLongWord = 19;
  varInt64 = 20;
  varQWord = 21;
  varUInt64 = varQWord;
  varRecord = 36;
  varStrArg = $48;
  varString = $100;
  varAny = $101;
  varUString = $102;
  varTypeMask = $FFF;
  varArray = $2000;
  varByRef = $4000;
  vtInteger = 0;
  vtBoolean = 1;
  vtChar = 2;
  vtExtended = 3;
  vtString = 4;
  vtPointer = 5;
  vtPChar = 6;
  vtObject = 7;
  vtClass = 8;
  vtWideChar = 9;
  vtPWideChar = 10;
  vtAnsiString = 11;
  vtCurrency = 12;
  vtVariant = 13;
  vtInterface = 14;
  vtWideString = 15;
  vtInt64 = 16;
  vtQWord = 17;
  vtUnicodeString = 18;
  DefaultStackSize = 4*1024*1024;
  CREATE_SUSPENDED = 4;
  STACK_SIZE_PARAM_IS_A_RESERVATION = $10000;
  CP_ACP = 0;
  CP_OEMCP = 1;
  CP_UTF16 = 1200;
  CP_UTF16BE = 1201;
  CP_UTF7 = 65000;
  CP_ASCII = 20127;
  fmClosed = $D7B0;
  fmInput = $D7B1;
  fmOutput = $D7B2;
  fmInOut = $D7B3;
  fmAppend = $D7B4;
  S_OK = 0;
  S_FALSE = 1;
  E_NOINTERFACE = HRESULT($80004002);
  E_NOTIMPL = HRESULT($80004001);
  E_UNEXPECTED = HRESULT($8000FFFF);
var
  DefaultFileSystemCodePage: TSystemCodePage = CP_UTF8;
  DefaultRTLFileSystemCodePage: TSystemCodePage = CP_UTF8;
  UTF8CompareLocale: TSystemCodePage;
  ErrorAddr: CodePointer;
  ErrorCode: Word;
  IsLibrary: Boolean = False;
  IsConsole: Boolean = True;
  IsMultiThread: Boolean = False;
  ReturnNilIfGrowHeapFails: Boolean = False;

// Call SetJmp directly. LongJmp bypasses cleanup in intervening frames.
// Do not jump across managed locals or try/finally blocks.
function SetJmp(var Buf: jmp_buf): LongInt; external name 'ps_setjmp';
procedure LongJmp(var Buf: jmp_buf; Value: LongInt); external name 'ps_longjmp';

procedure Prefetch(const Data); external name 'ps_prefetch';
function Align(Addr, Alignment: PtrUInt): PtrUInt; overload; inline;
function Align(Addr: Pointer; Alignment: PtrUInt): Pointer; overload; inline;

function InitMultiThreading: Boolean; inline;
function BeginThread(Func: TThreadFunc; Param: Pointer = nil): TThreadHandle; overload;
function BeginThread(Func: TThreadFunc; Param: Pointer; var ID: TThreadID): TThreadHandle; overload;
function BeginThread(Func: TThreadFunc; Param: Pointer; var ID: TThreadID; const StackSize: SizeUInt): TThreadHandle; overload;
function BeginThread(Func: TThreadFunc; Param: Pointer; var ID: TThreadID; Suspended: Boolean;
  const StackSize: SizeUInt = DefaultStackSize): TThreadHandle; overload;
function BeginThread(SA: Pointer; StackSize: SizeUInt; Func: TThreadFunc; Param: Pointer;
  CreationFlags: DWord; var ID: TThreadID): TThreadHandle; overload;
function WaitForThreadTerminate(Handle: TThreadHandle; TimeoutMs: LongInt): DWord; external name 'ps_join_thread';
function ResumeThread(Handle: TThreadHandle): DWord; external name 'ps_resume_thread';
function CloseThread(Handle: TThreadHandle): DWord; inline;
function KillThread(Handle: TThreadHandle): DWord; external name 'ps_kill_thread';
procedure ThreadSwitch; external name 'ps_thread_yield';
function RTLEventCreate: PRTLEvent; external name 'ps_event_create';
procedure RTLEventDestroy(Event: PRTLEvent); external name 'ps_event_destroy';
procedure RTLEventSetEvent(Event: PRTLEvent); external name 'ps_event_set';
procedure RTLEventResetEvent(Event: PRTLEvent); external name 'ps_event_reset';
procedure RTLEventWaitFor(Event: PRTLEvent); overload;
function RTLEventWaitFor(Event: PRTLEvent; Timeout: LongInt): Boolean; overload; external name 'ps_event_wait';

function HexStr(Value: Int64; Count: Byte): ShortString; overload;
function HexStr(Value: Pointer): ShortString; overload;
function OctStr(Value: Int64; Count: Byte): ShortString;
function BinStr(Value: Int64; Count: Byte): ShortString;
function StrPas(P: PAnsiChar): ShortString;
function Space(Count: Byte): ShortString;

function Swap(X: Word): Word; overload; inline;
function Swap(X: SmallInt): SmallInt; overload; inline;
function Swap(X: LongWord): LongWord; overload; inline;
function Swap(X: LongInt): LongInt; overload; inline;
function Swap(X: QWord): QWord; overload; inline;
function Swap(X: Int64): Int64; overload; inline;
function SwapEndian(X: Word): Word; overload; inline;
function SwapEndian(X: SmallInt): SmallInt; overload; inline;
function SwapEndian(X: LongWord): LongWord; overload; inline;
function SwapEndian(X: LongInt): LongInt; overload; inline;
function SwapEndian(X: QWord): QWord; overload; inline;
function SwapEndian(X: Int64): Int64; overload; inline;
function BEtoN(X: Word): Word; overload; inline;
function BEtoN(X: SmallInt): SmallInt; overload; inline;
function BEtoN(X: LongWord): LongWord; overload; inline;
function BEtoN(X: LongInt): LongInt; overload; inline;
function BEtoN(X: QWord): QWord; overload; inline;
function BEtoN(X: Int64): Int64; overload; inline;
function NtoBE(X: Word): Word; overload; inline;
function NtoBE(X: SmallInt): SmallInt; overload; inline;
function NtoBE(X: LongWord): LongWord; overload; inline;
function NtoBE(X: LongInt): LongInt; overload; inline;
function NtoBE(X: QWord): QWord; overload; inline;
function NtoBE(X: Int64): Int64; overload; inline;
function RolByte(X: Byte; Count: Byte = 1): Byte; inline;
function RorByte(X: Byte; Count: Byte = 1): Byte; inline;
function RolWord(X: Word; Count: Byte = 1): Word; inline;
function RorWord(X: Word; Count: Byte = 1): Word; inline;
function RolDWord(X: LongWord; Count: Byte = 1): LongWord; inline;
function RorDWord(X: LongWord; Count: Byte = 1): LongWord; inline;
function RolQWord(X: QWord; Count: Byte = 1): QWord; inline;
function RorQWord(X: QWord; Count: Byte = 1): QWord; inline;
function PopCnt(X: Byte): Byte; overload; external name 'ps_popcount';
function PopCnt(X: Word): Word; overload; external name 'ps_popcount';
function PopCnt(X: LongWord): LongWord; overload; external name 'ps_popcount';
function PopCnt(X: QWord): QWord; overload; external name 'ps_popcount';

function InterlockedExchange(var Target: LongInt; Value: LongInt): LongInt; overload; external name 'ps_exchange';
function InterlockedExchange(var Target: LongWord; Value: LongWord): LongWord; overload; external name 'ps_exchange';
function InterlockedExchange(var Target: Pointer; Value: Pointer): Pointer; overload; external name 'ps_exchange';
function InterlockedExchangeAdd(var Target: LongInt; Value: LongInt): LongInt; overload; external name 'ps_exchange_add';
function InterlockedExchangeAdd(var Target: LongWord; Value: LongWord): LongWord; overload; external name 'ps_exchange_add';
function InterlockedIncrement64(var Target: Int64): Int64; overload;
function InterlockedIncrement64(var Target: QWord): QWord; overload;
function InterlockedDecrement64(var Target: Int64): Int64; overload;
function InterlockedDecrement64(var Target: QWord): QWord; overload;
function InterlockedExchange64(var Target: Int64; Value: Int64): Int64; overload; external name 'ps_exchange';
function InterlockedExchange64(var Target: QWord; Value: QWord): QWord; overload; external name 'ps_exchange';
function InterlockedExchangeAdd64(var Target: Int64; Value: Int64): Int64; overload; external name 'ps_exchange_add';
function InterlockedExchangeAdd64(var Target: QWord; Value: QWord): QWord; overload; external name 'ps_exchange_add';
function InterlockedCompareExchange64(var Target: Int64; NewValue, Comparand: Int64): Int64; overload; external name 'ps_compare_exchange';
function InterlockedCompareExchange64(var Target: QWord; NewValue, Comparand: QWord): QWord; overload; external name 'ps_compare_exchange';
function InterlockedCompareExchangePointer(var Target: Pointer; NewValue, Comparand: Pointer): Pointer; external name 'ps_compare_exchange';
procedure ReadBarrier; external name 'ps_memory_barrier';
procedure ReadDependencyBarrier; external name 'ps_memory_barrier';
procedure WriteBarrier; external name 'ps_memory_barrier';
procedure ReadWriteBarrier; external name 'ps_memory_barrier';
procedure MemoryBarrier; external name 'ps_memory_barrier';

procedure DynArrayAssign(var Dest: Pointer; Src, TypeInfo: Pointer); external name 'ps_dynarray_assign';
procedure DynArrayClear(var A: Pointer; TypeInfo: Pointer); external name 'ps_dynarray_clear';
function DynArraySize(A: Pointer): TDynArrayIndex; external name 'ps_dynarray_size';
function DynArrayRefCount(A: Pointer): SizeInt; external name 'ps_dynarray_ref_count';
procedure DynArraySetLength(var A: Pointer; TypeInfo: Pointer; DimCnt: SizeInt; LengthVec: PSizeInt); external name 'ps_dynarray_set_length';

function GetMemory(Size: PtrUInt): Pointer;
function ReallocMemory(P: Pointer; Size: PtrUInt): Pointer;
function FreeMemory(P: Pointer): PtrUInt;
function StringElementSize(const S: AnsiString): Word; overload;
function StringElementSize(const S: UnicodeString): Word; overload;
function StringRefCount(const S: AnsiString): SizeInt; overload;
function StringRefCount(const S: UnicodeString): SizeInt; overload;
procedure MoveChar0(const Source; var Dest; Count: SizeInt);
function IndexChar0(const Buffer; Count: SizeInt; C: AnsiChar): SizeInt;
function CompareChar0(const A, B; Count: SizeInt): SizeInt;

function LowerCase(const S: AnsiString): AnsiString; overload; external name 'ps_lower_case';
function LowerCase(C: AnsiChar): AnsiChar; overload;
function LowerCase(C: WideChar): WideChar; overload; external name 'ps_wide_lower_char';
function ShortCompareText(const A, B: ShortString): SizeInt;
function LowerCase(const S: UnicodeString): UnicodeString; overload; external name 'ps_wide_lower';
function Utf8CodePointLen(P: PAnsiChar; MaxLookAhead: SizeInt; IncludeCombiningDiacriticalMarks: Boolean): SizeInt;
function UTF8ToString(const S: AnsiString): UnicodeString;
function UTF8ToAnsi(const S: AnsiString): AnsiString;
function AnsiToUtf8(const S: AnsiString): AnsiString;
function UnicodeToUtf8(Dest: PAnsiChar; Size: SizeUInt; Source: PWideChar; Count: SizeUInt): SizeUInt; overload;
function UnicodeToUtf8(Dest: PAnsiChar; Source: PWideChar; Size: SizeInt): SizeInt; overload;
function Utf8ToUnicode(Dest: PWideChar; Size: SizeUInt; Source: PAnsiChar; Count: SizeUInt): SizeUInt; overload;
function Utf8ToUnicode(Dest: PWideChar; Source: PAnsiChar; Size: SizeInt): SizeInt; overload;
function StringToWideChar(const S: AnsiString; Dest: PWideChar; Size: SizeInt): PWideChar;
function WideCharLenToString(S: PWideChar; Count: SizeInt): UnicodeString;

function AcquireExceptionObject: Pointer; external name 'ps_acquire_exception';
procedure ReleaseExceptionObject; external name 'ps_release_exception';
function Get_Caller_Addr(Frame: Pointer; Addr: CodePointer = nil): CodePointer;
function Get_Caller_Frame(Frame: Pointer; Addr: CodePointer = nil): Pointer;
function CaptureBacktrace(SkipFrames, Count: SizeInt; Frames: PCodePointer): SizeInt; external name 'ps_capture_backtrace';
procedure Error(Reason: TRuntimeError); noreturn;
procedure RunError(Code: Word); overload; noreturn;
procedure RunError; overload; noreturn;
procedure Assign(out F: Text; const Name: AnsiString); overload;
procedure Assign(out F: File; const Name: AnsiString); overload; external name 'ps_assign';
procedure AssignFile(out F: Text; const Name: AnsiString); overload; inline;
procedure AssignFile(out F: File; const Name: AnsiString); overload; external name 'ps_assign';
procedure SetMultiByteFileSystemCodePage(Page: TSystemCodePage); inline;
procedure SetMultiByteRTLFileSystemCodePage(Page: TSystemCodePage); inline;
function ToSingleByteFileSystemEncodedFileName(const S: RawByteString): RawByteString; overload;
function ToSingleByteFileSystemEncodedFileName(const S: UnicodeString): RawByteString; overload;
function GetTextCodePage(var F: Text): TSystemCodePage; inline;
procedure SetTextCodePage(var F: Text; Page: TSystemCodePage);
procedure SetTextLineEnding(var F: Text; Ending: ShortString);
{ With $I+, the caller checks I/O status after each call. }
procedure Erase(var F: Text); overload; iocheck; external name 'ps_erase';
procedure Erase(var F: file); overload; iocheck; external name 'ps_erase';
procedure Rename(var F: Text; const Name: AnsiString); overload; iocheck; external name 'ps_rename';
procedure Rename(var F: file; const Name: AnsiString); overload; iocheck; external name 'ps_rename';
procedure Truncate(var F: file); iocheck; external name 'ps_truncate';
procedure MkDir(const Path: AnsiString); iocheck; external name 'ps_mkdir';
procedure RmDir(const Path: AnsiString); iocheck; external name 'ps_rmdir';
procedure ChDir(const Path: AnsiString); iocheck; external name 'ps_chdir';
procedure GetDir(Drive: Byte; var Path: RawByteString); overload;
procedure GetDir(Drive: Byte; var Path: AnsiString); overload;
procedure GetDir(Drive: Byte; var Path: UTF8String); overload;
procedure GetDir(Drive: Byte; var Path: UnicodeString); overload;
procedure GetDir(Drive: Byte; var Path: ShortString); overload;

type
  TFPResourceHandle = PtrUInt;
  TFPResourceHGLOBAL = PtrUInt;
function FindResource(Module: TFPResourceHMODULE; Name, Kind: PAnsiChar): TFPResourceHandle; overload;
function FindResource(Module: TFPResourceHMODULE; const Name, Kind: AnsiString): TFPResourceHandle; overload;
function FindResource(Module: TFPResourceHMODULE; const Name: AnsiString; Kind: PAnsiChar): TFPResourceHandle; overload;
function FindResource(Module: TFPResourceHMODULE; Name: PAnsiChar; const Kind: AnsiString): TFPResourceHandle; overload;
function LoadResource(Module: TFPResourceHMODULE; Handle: TFPResourceHandle): TFPResourceHGLOBAL;
function SizeOfResource(Module: TFPResourceHMODULE; Handle: TFPResourceHandle): LongWord;
function LockResource(Data: TFPResourceHGLOBAL): Pointer;

type
  TResStringRec = AnsiString;
  PResStringRec = ^TResStringRec;
  TResourceIterator = function(Name, Value: AnsiString; Hash: LongInt; Arg: Pointer): AnsiString;
function LoadResString(P: PResStringRec): AnsiString;
function Hash(S: AnsiString): LongWord;
procedure ResetResourceTables;
procedure SetResourceStrings(Translate: TResourceIterator; Arg: Pointer);
procedure SetUnitResourceStrings(const UnitName: AnsiString; Translate: TResourceIterator; Arg: Pointer);

implementation
class function TGUID.FromString(const S: ShortString; out Id: TGUID): Boolean;
var I: Integer; Valid: Boolean;
  function Field(Start, Count: Integer): LongWord;
  var J: Integer; C: AnsiChar; Digit: LongWord;
  begin
    Result := 0;
    for J := Start to Start+Count-1 do begin
      C := S[J];
      case C of
        '0'..'9': Digit := Ord(C)-Ord('0');
        'a'..'f': Digit := Ord(C)-Ord('a')+10;
        'A'..'F': Digit := Ord(C)-Ord('A')+10
      else
        Valid := False;
        Exit
      end;
      Result := (Result shl 4) or Digit
    end
  end;
begin
  Id := Default(TGUID);
  if (Length(S) <> 38) or (S[1] <> '{') or (S[38] <> '}') or
     (S[10] <> '-') or (S[15] <> '-') or (S[20] <> '-') or (S[25] <> '-') then Exit(False);
  Valid := True;
  Id.D1 := Field(2,8);
  Id.D2 := Field(11,4);
  Id.D3 := Field(16,4);
  for I := 0 to 7 do Id.D4[I] := Field(21+2*I+Ord(I > 1),2);
  Result := Valid
end;

function Align(Addr, Alignment: PtrUInt): PtrUInt;
begin
  if Alignment = 0 then Exit(0);
  Result := ((Addr + Alignment - 1) div Alignment) * Alignment
end;
function Align(Addr: Pointer; Alignment: PtrUInt): Pointer;
begin Result := Pointer(Align(PtrUInt(Addr), Alignment)) end;

function InitMultiThreading: Boolean;
begin
  Result := IsMultiThread;
  if not Result then IsMultiThread := True
end;
function StartThread(Func: TThreadFunc; Param: Pointer; StackSize: SizeUInt;
  Suspended: Boolean): TThreadHandle; external name 'ps_begin_thread';
function BeginThread(Func: TThreadFunc; Param: Pointer; var ID: TThreadID; Suspended: Boolean;
  const StackSize: SizeUInt): TThreadHandle;
begin
  InitMultiThreading;
  ID := StartThread(Func, Param, StackSize, Suspended);
  Result := ID
end;
function BeginThread(Func: TThreadFunc; Param: Pointer): TThreadHandle;
var ID: TThreadID;
begin Result := BeginThread(Func, Param, ID, False) end;
function BeginThread(Func: TThreadFunc; Param: Pointer; var ID: TThreadID): TThreadHandle;
begin Result := BeginThread(Func, Param, ID, False) end;
function BeginThread(Func: TThreadFunc; Param: Pointer; var ID: TThreadID; const StackSize: SizeUInt): TThreadHandle;
begin Result := BeginThread(Func, Param, ID, False, StackSize) end;
function BeginThread(SA: Pointer; StackSize: SizeUInt; Func: TThreadFunc; Param: Pointer;
  CreationFlags: DWord; var ID: TThreadID): TThreadHandle;
begin Result := BeginThread(Func, Param, ID, CreationFlags and CREATE_SUSPENDED <> 0, StackSize) end;
function CloseThread(Handle: TThreadHandle): DWord;
begin
  { On Unix, WaitForThreadTerminate joins the thread and releases the handle. }
  Result := 0
end;
procedure RTLEventWaitFor(Event: PRTLEvent);
begin RTLEventWaitFor(Event, -1) end;

type
  PResourceEntry = ^TResourceEntry;
  TResourceEntry = record
    Name: PAnsiChar;
    Value: PResStringRec;
    Original: AnsiString
  end;
function LookupResource(const Kind, Name: AnsiString): TFPResourceHandle; external name 'ps_find_resource';
function ResourceData(Handle: TFPResourceHandle; out N: Int64): Pointer; external name 'ps_resource_data';
function ResourceID(ID: PtrUInt): AnsiString;
begin Str(ID,Result); Result := '#' + Result end;
function ResourceName(P: PAnsiChar): AnsiString;
begin
  if PtrUInt(P) < 65536 then Exit(ResourceID(PtrUInt(P)));
  Result := P
end;
function ResourceKey(const Name: AnsiString): AnsiString;
var ID, Code: Integer;
begin
  if (Length(Name) > 0) and (Name[1] = '#') then begin
    Val(Copy(Name,2,Length(Name)), ID, Code);
    if (Code = 0) and (ID >= 0) and (ID < 65536) then Exit(ResourceID(ID));
    Exit('#' + LowerCase(Name))
  end;
  Result := LowerCase(Name)
end;
function FindResource(Module: TFPResourceHMODULE; const Name, Kind: AnsiString): TFPResourceHandle;
begin
  if Module <> HInstance then Exit(0);
  Result := LookupResource(ResourceKey(Kind),ResourceKey(Name))
end;
function FindResource(Module: TFPResourceHMODULE; Name, Kind: PAnsiChar): TFPResourceHandle;
begin Result := FindResource(Module,ResourceName(Name),ResourceName(Kind)) end;
function FindResource(Module: TFPResourceHMODULE; const Name: AnsiString; Kind: PAnsiChar): TFPResourceHandle;
begin Result := FindResource(Module,Name,ResourceName(Kind)) end;
function FindResource(Module: TFPResourceHMODULE; Name: PAnsiChar; const Kind: AnsiString): TFPResourceHandle;
begin Result := FindResource(Module,ResourceName(Name),Kind) end;
function LoadResource(Module: TFPResourceHMODULE; Handle: TFPResourceHandle): TFPResourceHGLOBAL;
var N: Int64;
begin
  if Module <> HInstance then Exit(0);
  Result := PtrUInt(ResourceData(Handle,N))
end;
function SizeOfResource(Module: TFPResourceHMODULE; Handle: TFPResourceHandle): LongWord;
var N: Int64;
begin
  if Module <> HInstance then Exit(0);
  ResourceData(Handle,N);
  Result := N
end;
function LockResource(Data: TFPResourceHGLOBAL): Pointer;
begin Result := Pointer(Data) end;

function ResourceEntries: Pointer; external name 'ps_resource_strings';

function LoadResString(P: PResStringRec): AnsiString;
begin Result := P^ end;

function Hash(S: AnsiString): LongWord;
var I: SizeInt; Top: LongWord;
begin
  Result := 0;
  for I := 1 to Length(S) do begin
    Result := (Result shl 4) + Ord(S[I]);
    Top := Result and $F0000000;
    Result := (Result xor (Top shr 24)) and $0FFFFFFF
  end;
  if Result = 0 then Result := High(LongWord)
end;

procedure SetUnitResourceStrings(const UnitName: AnsiString; Translate: TResourceIterator; Arg: Pointer);
var Entry: PResourceEntry; Prefix, Name, Text: AnsiString;
begin
  Prefix := UpCase(UnitName) + '.';
  Entry := ResourceEntries;
  while (Entry <> nil) and (Entry^.Name <> nil) do begin
    Name := Entry^.Name;
    if (UnitName = '') or (UpCase(Copy(Name,1,Length(Prefix))) = Prefix) then begin
      if Assigned(Translate) then begin
        Text := Translate(Name, Entry^.Original, LongInt(Hash(Entry^.Original)), Arg);
        if Text <> '' then Entry^.Value^ := Text
      end else Entry^.Value^ := Entry^.Original
    end;
    Inc(Entry)
  end
end;
procedure SetResourceStrings(Translate: TResourceIterator; Arg: Pointer);
begin SetUnitResourceStrings('', Translate, Arg) end;
procedure ResetResourceTables;
begin SetResourceStrings(nil, nil) end;

procedure TObject.DefaultHandler(var Message);
begin end;
procedure TObject.DefaultHandlerStr(var Message);
begin end;
function TObject.Equals(Obj: TObject): Boolean;
begin Result := Obj = Self end;
function TObject.GetHashCode: PtrInt;
begin Result := PtrInt(Pointer(Self)) end;
function TObject.ToString: AnsiString;
begin Result := ClassName end;
class function TObject.ClassNameIs(const Name: AnsiString): Boolean;
begin Result := UpCase(ClassName) = UpCase(Name) end;
constructor TAggregatedObject.Create(const AController: IInterface);
begin
  inherited Create;
  FController := Pointer(AController)
end;
function TAggregatedObject.GetController: IInterface;
begin Result := IInterface(FController) end;
function TAggregatedObject.QueryInterface(constref IID: TGUID; out Obj): LongInt; cdecl;
begin Result := IInterface(FController).QueryInterface(IID,Obj) end;
function TAggregatedObject._AddRef: LongInt; cdecl;
begin Result := IInterface(FController)._AddRef end;
function TAggregatedObject._Release: LongInt; cdecl;
begin Result := IInterface(FController)._Release end;
function TContainedObject.QueryInterface(constref IID: TGUID; out Obj): LongInt; cdecl;
begin if GetInterface(IID,Obj) then Result := S_OK else Result := E_NOINTERFACE end;

function NativeDir: RawByteString; external name 'ps_current_dir';
procedure Terminate(Code: Word); external name 'ps_run_error'; noreturn;

const
  HexDigits: array[0..15] of AnsiChar = '0123456789ABCDEF';

{ Extract the low Count digits in base 2^Bits. }
function Digits(Value: QWord; Count: Byte; Bits: Integer): ShortString;
var I: Integer;
begin
  SetLength(Result, Count);
  for I := Count downto 1 do begin
    Result[I] := HexDigits[Value and ((1 shl Bits) - 1)];
    Value := Value shr Bits
  end
end;
function HexStr(Value: Int64; Count: Byte): ShortString;
begin Result := Digits(QWord(Value), Count, 4) end;
function HexStr(Value: Pointer): ShortString;
begin Result := Digits(PtrUInt(Value), SizeOf(Pointer) * 2, 4) end;
function OctStr(Value: Int64; Count: Byte): ShortString;
begin Result := Digits(QWord(Value), Count, 3) end;
function BinStr(Value: Int64; Count: Byte): ShortString;
begin Result := Digits(QWord(Value), Count, 1) end;
function StrPas(P: PAnsiChar): ShortString;
var Count: SizeInt;
begin
  Count := 0;
  if P <> nil then while (Count < 255) and (P[Count] <> #0) do Inc(Count);
  SetLength(Result,Count);
  if Count > 0 then Move(P^,Result[1],Count)
end;
function Space(Count: Byte): ShortString;
begin
  SetLength(Result, Count);
  FillChar(Result[1], Count, ' ')
end;

function RolByte(X: Byte; Count: Byte): Byte;
begin Result := Byte((LongWord(X) shl (Count and 7)) or (LongWord(X) shr (-Count and 7))) end;
function RorByte(X: Byte; Count: Byte): Byte;
begin Result := Byte((LongWord(X) shr (Count and 7)) or (LongWord(X) shl (-Count and 7))) end;
function RolWord(X: Word; Count: Byte): Word;
begin Result := Word((LongWord(X) shl (Count and 15)) or (LongWord(X) shr (-Count and 15))) end;
function RorWord(X: Word; Count: Byte): Word;
begin Result := Word((LongWord(X) shr (Count and 15)) or (LongWord(X) shl (-Count and 15))) end;
function RolDWord(X: LongWord; Count: Byte): LongWord;
begin Result := (X shl (Count and 31)) or (X shr (-Count and 31)) end;
function RorDWord(X: LongWord; Count: Byte): LongWord;
begin Result := (X shr (Count and 31)) or (X shl (-Count and 31)) end;
function RolQWord(X: QWord; Count: Byte): QWord;
begin Result := (X shl (Count and 63)) or (X shr (-Count and 63)) end;
function RorQWord(X: QWord; Count: Byte): QWord;
begin Result := (X shr (Count and 63)) or (X shl (-Count and 63)) end;
function Swap(X: Word): Word; begin Result := RolWord(X, 8) end;
function Swap(X: SmallInt): SmallInt; begin Result := SmallInt(RolWord(Word(X), 8)) end;
function Swap(X: LongWord): LongWord; begin Result := RolDWord(X, 16) end;
function Swap(X: LongInt): LongInt; begin Result := LongInt(RolDWord(LongWord(X), 16)) end;
function Swap(X: QWord): QWord; begin Result := RolQWord(X, 32) end;
function Swap(X: Int64): Int64; begin Result := Int64(RolQWord(QWord(X), 32)) end;
function SwapEndian(X: Word): Word; begin Result := RolWord(X, 8) end;
function SwapEndian(X: SmallInt): SmallInt; begin Result := SmallInt(RolWord(Word(X), 8)) end;
function SwapEndian(X: LongWord): LongWord;
begin Result := (RolDWord(X, 8) and $00FF00FF) or (RorDWord(X, 8) and LongWord($FF00FF00)) end;
function SwapEndian(X: LongInt): LongInt; begin Result := LongInt(SwapEndian(LongWord(X))) end;
function SwapEndian(X: QWord): QWord;
begin Result := (QWord(SwapEndian(LongWord(X))) shl 32) or SwapEndian(LongWord(X shr 32)) end;
function SwapEndian(X: Int64): Int64; begin Result := Int64(SwapEndian(QWord(X))) end;
function BEtoN(X: Word): Word; begin Result := SwapEndian(X) end;
function BEtoN(X: SmallInt): SmallInt; begin Result := SwapEndian(X) end;
function BEtoN(X: LongWord): LongWord; begin Result := SwapEndian(X) end;
function BEtoN(X: LongInt): LongInt; begin Result := SwapEndian(X) end;
function BEtoN(X: QWord): QWord; begin Result := SwapEndian(X) end;
function BEtoN(X: Int64): Int64; begin Result := SwapEndian(X) end;
function NtoBE(X: Word): Word; begin Result := SwapEndian(X) end;
function NtoBE(X: SmallInt): SmallInt; begin Result := SwapEndian(X) end;
function NtoBE(X: LongWord): LongWord; begin Result := SwapEndian(X) end;
function NtoBE(X: LongInt): LongInt; begin Result := SwapEndian(X) end;
function NtoBE(X: QWord): QWord; begin Result := SwapEndian(X) end;
function NtoBE(X: Int64): Int64; begin Result := SwapEndian(X) end;

function InterlockedIncrement64(var Target: Int64): Int64;
begin Result := InterlockedExchangeAdd64(Target, 1) + 1 end;
function InterlockedDecrement64(var Target: Int64): Int64;
begin Result := InterlockedExchangeAdd64(Target, -1) - 1 end;
function InterlockedIncrement64(var Target: QWord): QWord;
begin Result := InterlockedExchangeAdd64(Target, 1) + 1 end;
function InterlockedDecrement64(var Target: QWord): QWord;
begin Result := InterlockedExchangeAdd64(Target, High(QWord)) - 1 end;

function GetMemory(Size: PtrUInt): Pointer;
begin GetMem(Result, Size) end;
function ReallocMemory(P: Pointer; Size: PtrUInt): Pointer;
begin
  ReallocMem(P, Size);
  Result := P
end;
function FreeMemory(P: Pointer): PtrUInt;
begin Result := FreeMem(P) end;
type
  { Managed string header immediately preceding the character data. }
  PStringHeader = ^TStringHeader;
  TStringHeader = record
    CodePage, ElementSize: Word;
    RefCount: LongInt;
    Length: SizeInt;
  end;
function StringRefCount(const S: AnsiString): SizeInt;
begin
  if Pointer(S) = nil then Result := 0
  else Result := PStringHeader(PtrUInt(Pointer(S)) - SizeOf(TStringHeader))^.RefCount
end;
function StringRefCount(const S: UnicodeString): SizeInt;
begin
  if Pointer(S) = nil then Result := 0
  else Result := PStringHeader(PtrUInt(Pointer(S)) - SizeOf(TStringHeader))^.RefCount
end;
function StringElementSize(const S: AnsiString): Word;
begin Result := 1 end;
function StringElementSize(const S: UnicodeString): Word;
begin Result := 2 end;

function IndexChar0(const Buffer; Count: SizeInt; C: AnsiChar): SizeInt;
var P: PAnsiChar; I: SizeInt;
begin
  P := @Buffer;
  for I := 0 to Count - 1 do begin
    if P[I] = C then Exit(I);
    if P[I] = #0 then Break
  end;
  Result := -1
end;
procedure MoveChar0(const Source; var Dest; Count: SizeInt);
var N: SizeInt;
begin
  if Count = 0 then Exit;
  N := IndexByte(Source, Count, 0);
  if N < 0 then N := Count;
  Move(Source, Dest, N)
end;
function CompareChar0(const A, B; Count: SizeInt): SizeInt;
var I: SizeInt; P, Q: PAnsiChar;
begin
  P := @A;
  Q := @B;
  for I := 0 to Count - 1 do begin
    if P[I] <> Q[I] then Exit(Ord(P[I]) - Ord(Q[I]));
    if P[I] = #0 then Break
  end;
  Result := 0
end;

function LowerCase(C: AnsiChar): AnsiChar;
begin
  Result := C;
  if (C >= 'A') and (C <= 'Z') then Result := AnsiChar(Ord(C) + 32)
end;
function ShortCompareText(const A, B: ShortString): SizeInt;
var I, N: SizeInt;
begin
  N := Length(A);
  if Length(B) < N then N := Length(B);
  for I := 1 to N do
    if A[I] <> B[I] then begin
      Result := Ord(UpCase(A[I])) - Ord(UpCase(B[I]));
      if Result <> 0 then Exit
    end;
  Result := Length(A) - Length(B)
end;
function Utf8CodePointLen(P: PAnsiChar; MaxLookAhead: SizeInt; IncludeCombiningDiacriticalMarks: Boolean): SizeInt;
const
  { Alternating start and end offsets of Unicode 16.0.0 Mark ranges (Mn, Mc, Me). }
  MarkEdges: array[0..641] of Cardinal = (
    $300,$370,$483,$48A,$591,$5BE,$5BF,$5C0,$5C1,$5C3,$5C4,$5C6,
    $5C7,$5C8,$610,$61B,$64B,$660,$670,$671,$6D6,$6DD,$6DF,$6E5,
    $6E7,$6E9,$6EA,$6EE,$711,$712,$730,$74B,$7A6,$7B1,$7EB,$7F4,
    $7FD,$7FE,$816,$81A,$81B,$824,$825,$828,$829,$82E,$859,$85C,
    $897,$8A0,$8CA,$8E2,$8E3,$904,$93A,$93D,$93E,$950,$951,$958,
    $962,$964,$981,$984,$9BC,$9BD,$9BE,$9C5,$9C7,$9C9,$9CB,$9CE,
    $9D7,$9D8,$9E2,$9E4,$9FE,$9FF,$A01,$A04,$A3C,$A3D,$A3E,$A43,
    $A47,$A49,$A4B,$A4E,$A51,$A52,$A70,$A72,$A75,$A76,$A81,$A84,
    $ABC,$ABD,$ABE,$AC6,$AC7,$ACA,$ACB,$ACE,$AE2,$AE4,$AFA,$B00,
    $B01,$B04,$B3C,$B3D,$B3E,$B45,$B47,$B49,$B4B,$B4E,$B55,$B58,
    $B62,$B64,$B82,$B83,$BBE,$BC3,$BC6,$BC9,$BCA,$BCE,$BD7,$BD8,
    $C00,$C05,$C3C,$C3D,$C3E,$C45,$C46,$C49,$C4A,$C4E,$C55,$C57,
    $C62,$C64,$C81,$C84,$CBC,$CBD,$CBE,$CC5,$CC6,$CC9,$CCA,$CCE,
    $CD5,$CD7,$CE2,$CE4,$CF3,$CF4,$D00,$D04,$D3B,$D3D,$D3E,$D45,
    $D46,$D49,$D4A,$D4E,$D57,$D58,$D62,$D64,$D81,$D84,$DCA,$DCB,
    $DCF,$DD5,$DD6,$DD7,$DD8,$DE0,$DF2,$DF4,$E31,$E32,$E34,$E3B,
    $E47,$E4F,$EB1,$EB2,$EB4,$EBD,$EC8,$ECF,$F18,$F1A,$F35,$F36,
    $F37,$F38,$F39,$F3A,$F3E,$F40,$F71,$F85,$F86,$F88,$F8D,$F98,
    $F99,$FBD,$FC6,$FC7,$102B,$103F,$1056,$105A,$105E,$1061,$1062,$1065,
    $1067,$106E,$1071,$1075,$1082,$108E,$108F,$1090,$109A,$109E,$135D,$1360,
    $1712,$1716,$1732,$1735,$1752,$1754,$1772,$1774,$17B4,$17D4,$17DD,$17DE,
    $180B,$180E,$180F,$1810,$1885,$1887,$18A9,$18AA,$1920,$192C,$1930,$193C,
    $1A17,$1A1C,$1A55,$1A5F,$1A60,$1A7D,$1A7F,$1A80,$1AB0,$1ACF,$1B00,$1B05,
    $1B34,$1B45,$1B6B,$1B74,$1B80,$1B83,$1BA1,$1BAE,$1BE6,$1BF4,$1C24,$1C38,
    $1CD0,$1CD3,$1CD4,$1CE9,$1CED,$1CEE,$1CF4,$1CF5,$1CF7,$1CFA,$1DC0,$1E00,
    $20D0,$20F1,$2CEF,$2CF2,$2D7F,$2D80,$2DE0,$2E00,$302A,$3030,$3099,$309B,
    $A66F,$A673,$A674,$A67E,$A69E,$A6A0,$A6F0,$A6F2,$A802,$A803,$A806,$A807,
    $A80B,$A80C,$A823,$A828,$A82C,$A82D,$A880,$A882,$A8B4,$A8C6,$A8E0,$A8F2,
    $A8FF,$A900,$A926,$A92E,$A947,$A954,$A980,$A984,$A9B3,$A9C1,$A9E5,$A9E6,
    $AA29,$AA37,$AA43,$AA44,$AA4C,$AA4E,$AA7B,$AA7E,$AAB0,$AAB1,$AAB2,$AAB5,
    $AAB7,$AAB9,$AABE,$AAC0,$AAC1,$AAC2,$AAEB,$AAF0,$AAF5,$AAF7,$ABE3,$ABEB,
    $ABEC,$ABEE,$FB1E,$FB1F,$FE00,$FE10,$FE20,$FE30,$101FD,$101FE,$102E0,$102E1,
    $10376,$1037B,$10A01,$10A04,$10A05,$10A07,$10A0C,$10A10,$10A38,$10A3B,$10A3F,$10A40,
    $10AE5,$10AE7,$10D24,$10D28,$10D69,$10D6E,$10EAB,$10EAD,$10EFC,$10F00,$10F46,$10F51,
    $10F82,$10F86,$11000,$11003,$11038,$11047,$11070,$11071,$11073,$11075,$1107F,$11083,
    $110B0,$110BB,$110C2,$110C3,$11100,$11103,$11127,$11135,$11145,$11147,$11173,$11174,
    $11180,$11183,$111B3,$111C1,$111C9,$111CD,$111CE,$111D0,$1122C,$11238,$1123E,$1123F,
    $11241,$11242,$112DF,$112EB,$11300,$11304,$1133B,$1133D,$1133E,$11345,$11347,$11349,
    $1134B,$1134E,$11357,$11358,$11362,$11364,$11366,$1136D,$11370,$11375,$113B8,$113C1,
    $113C2,$113C3,$113C5,$113C6,$113C7,$113CB,$113CC,$113D1,$113D2,$113D3,$113E1,$113E3,
    $11435,$11447,$1145E,$1145F,$114B0,$114C4,$115AF,$115B6,$115B8,$115C1,$115DC,$115DE,
    $11630,$11641,$116AB,$116B8,$1171D,$1172C,$1182C,$1183B,$11930,$11936,$11937,$11939,
    $1193B,$1193F,$11940,$11941,$11942,$11944,$119D1,$119D8,$119DA,$119E1,$119E4,$119E5,
    $11A01,$11A0B,$11A33,$11A3A,$11A3B,$11A3F,$11A47,$11A48,$11A51,$11A5C,$11A8A,$11A9A,
    $11C2F,$11C37,$11C38,$11C40,$11C92,$11CA8,$11CA9,$11CB7,$11D31,$11D37,$11D3A,$11D3B,
    $11D3C,$11D3E,$11D3F,$11D46,$11D47,$11D48,$11D8A,$11D8F,$11D90,$11D92,$11D93,$11D98,
    $11EF3,$11EF7,$11F00,$11F02,$11F03,$11F04,$11F34,$11F3B,$11F3E,$11F43,$11F5A,$11F5B,
    $13440,$13441,$13447,$13456,$1611E,$16130,$16AF0,$16AF5,$16B30,$16B37,$16F4F,$16F50,
    $16F51,$16F88,$16F8F,$16F93,$16FE4,$16FE5,$16FF0,$16FF2,$1BC9D,$1BC9F,$1CF00,$1CF2E,
    $1CF30,$1CF47,$1D165,$1D16A,$1D16D,$1D173,$1D17B,$1D183,$1D185,$1D18C,$1D1AA,$1D1AE,
    $1D242,$1D245,$1DA00,$1DA37,$1DA3B,$1DA6D,$1DA75,$1DA76,$1DA84,$1DA85,$1DA9B,$1DAA0,
    $1DAA1,$1DAB0,$1E000,$1E007,$1E008,$1E019,$1E01B,$1E022,$1E023,$1E025,$1E026,$1E02B,
    $1E08F,$1E090,$1E130,$1E137,$1E2AE,$1E2AF,$1E2EC,$1E2F0,$1E4EC,$1E4F0,$1E5EE,$1E5F0,
    $1E8D0,$1E8D7,$1E944,$1E94B,$E0100,$E01F0
  );
var Code, Lead, B: Cardinal; Size, I, L, R, Mid: SizeInt;
begin
  Result := 0;
  while Result < MaxLookAhead do begin
    Lead := Ord(P[Result]);
    if Lead < $80 then begin
      if Result <> 0 then Exit;
      Size := 1
    end else if (Lead < $C2) or (Lead > $F4) then begin
      if Result = 0 then Result := -1;
      Exit
    end else begin
      if Lead < $E0 then Size := 2
      else if Lead < $F0 then Size := 3
      else Size := 4;
      Code := Lead and ($7F shr Size);
      for I := 1 to Size-1 do begin
        if I >= MaxLookAhead-Result then Exit(0);
        B := Ord(P[Result+I]);
        if B and $C0 <> $80 then begin
          if Result = 0 then Result := -I-1;
          Exit
        end;
        Code := (Code shl 6) or (B and $3F)
      end;
      if ((Size = 3) and (Code < $800)) or
         ((Size = 4) and ((Code < $10000) or (Code > $10FFFF))) then begin
        if Result = 0 then Result := -Size;
        Exit
      end;
      if Result > 0 then begin
        L := 0;
        R := Length(MarkEdges);
        while L < R do begin
          Mid := (L+R) shr 1;
          if MarkEdges[Mid] <= Code then L := Mid+1 else R := Mid
        end;
        if not Odd(L) then Exit
      end
    end;
    Inc(Result,Size);
    if not IncludeCombiningDiacriticalMarks then Exit
  end
end;
function UTF8ToString(const S: AnsiString): UnicodeString; begin Result := UTF8Decode(S) end;
function UTF8ToAnsi(const S: AnsiString): AnsiString; begin Result := S end;
function AnsiToUtf8(const S: AnsiString): AnsiString; begin Result := S end;
function UnicodeToUtf8(Dest: PAnsiChar; Size: SizeUInt; Source: PWideChar; Count: SizeUInt): SizeUInt;
var U: UnicodeString; S: AnsiString; N: SizeUInt;
begin
  if Source = nil then Exit(0);
  SetString(U, Source, Count);
  S := UTF8Encode(U);
  N := Length(S);
  if Dest = nil then Exit(N + 1);
  if Size = 0 then Exit(0);
  { Truncate at a UTF-8 code point boundary. }
  if N >= Size then begin
    N := Size - 1;
    while (N > 0) and (Ord(S[N + 1]) and $C0 = $80) do Dec(N)
  end;
  if N > 0 then Move(S[1], Dest^, N);
  Dest[N] := #0;
  Result := N + 1
end;
function Utf8ToUnicode(Dest: PWideChar; Size: SizeUInt; Source: PAnsiChar; Count: SizeUInt): SizeUInt;
var U: UnicodeString; S: AnsiString; N: SizeUInt;
begin
  if Source = nil then Exit(0);
  SetString(S, Source, Count);
  U := UTF8Decode(S);
  N := Length(U);
  if Dest = nil then Exit(N + 1);
  if Size = 0 then Exit(0);
  if N >= Size then N := Size - 1;
  if N > 0 then Move(U[1], Dest^, N * 2);
  Dest[N] := #0;
  Result := N + 1
end;
function Utf8ToUnicode(Dest: PWideChar; Source: PAnsiChar; Size: SizeInt): SizeInt;
begin
  Result := Utf8ToUnicode(Dest, Size, Source, Length(Source))
end;
function UnicodeToUtf8(Dest: PAnsiChar; Source: PWideChar; Size: SizeInt): SizeInt;
begin
  Result := UnicodeToUtf8(Dest, Size, Source, Length(Source))
end;
function StringToWideChar(const S: AnsiString; Dest: PWideChar; Size: SizeInt): PWideChar;
begin
  Utf8ToUnicode(Dest, Size, PAnsiChar(S), Length(S));
  Result := Dest
end;
function WideCharLenToString(S: PWideChar; Count: SizeInt): UnicodeString;
begin SetString(Result, S, Count) end;

function Get_Caller_Frame(Frame: Pointer; Addr: CodePointer): Pointer;
begin
  if Frame = nil then Exit(nil);
  Result := PPointer(Frame)^
end;
function Get_Caller_Addr(Frame: Pointer; Addr: CodePointer): CodePointer;
begin
  if Frame = nil then Exit(nil);
  Result := PPointer(PtrUInt(Frame)+SizeOf(Pointer))^
end;
procedure Error(Reason: TRuntimeError);
begin RunError(RuntimeErrorExitCodes[Reason]) end;
procedure RunError(Code: Word);
begin
  ErrorCode := Code;
  Terminate(Code)
end;
procedure RunError; begin RunError(0) end;

procedure SetMultiByteFileSystemCodePage(Page: TSystemCodePage);
begin DefaultFileSystemCodePage := Page end;
procedure SetMultiByteRTLFileSystemCodePage(Page: TSystemCodePage);
begin DefaultRTLFileSystemCodePage := Page end;
function ToSingleByteFileSystemEncodedFileName(const S: RawByteString): RawByteString;
begin
  Result := S;
  SetCodePage(Result,DefaultFileSystemCodePage)
end;
function ToSingleByteFileSystemEncodedFileName(const S: UnicodeString): RawByteString;
begin Result := ToSingleByteFileSystemEncodedFileName(UTF8Encode(S)) end;

procedure InitText(out F: Text; const Name: AnsiString); external name 'ps_assign';
procedure Assign(out F: Text; const Name: AnsiString);
begin
  InitText(F,Name);
  case DefaultTextLineBreakStyle of
    tlbsCRLF: TextRec(F).LineEnd := #13#10;
    tlbsCR: TextRec(F).LineEnd := #13
  end
end;
procedure AssignFile(out F: Text; const Name: AnsiString);
begin Assign(F,Name) end;
procedure SetTextLineEnding(var F: Text; Ending: ShortString);
begin TextRec(F).LineEnd := Ending end;
function GetTextCodePage(var F: Text): TSystemCodePage;
begin Result := TextRec(F).CodePage end;
procedure SetTextCodePage(var F: Text; Page: TSystemCodePage);
begin
  if Page = CP_ACP then Page := DefaultSystemCodePage;
  TextRec(F).CodePage := Page;
  TextRec(F).UTF16Rest[0] := 0
end;

function CurrentDir: RawByteString;
begin
  Result := NativeDir;
  SetCodePage(Result,DefaultFileSystemCodePage,False)
end;

{ GetDir uses the RTL filename encoding for every byte string destination. }
procedure GetDir(Drive: Byte; var Path: RawByteString);
begin
  Path := CurrentDir;
  SetCodePage(Path,DefaultRTLFileSystemCodePage)
end;
procedure GetDir(Drive: Byte; var Path: AnsiString);
begin GetDir(Drive,RawByteString(Path)) end;
procedure GetDir(Drive: Byte; var Path: UTF8String);
begin GetDir(Drive,RawByteString(Path)) end;
procedure GetDir(Drive: Byte; var Path: UnicodeString);
begin Path := UnicodeString(CurrentDir) end;
procedure GetDir(Drive: Byte; var Path: ShortString);
var S: RawByteString;
begin
  GetDir(Drive,S);
  Path := S
end;
end.
