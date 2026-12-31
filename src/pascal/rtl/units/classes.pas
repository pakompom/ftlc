unit Classes;
interface
uses Types, SysUtils;
const
  fmCreate = $FF00;
  fmOpenRead = SysUtils.fmOpenRead;
  fmOpenWrite = SysUtils.fmOpenWrite;
  fmOpenReadWrite = SysUtils.fmOpenReadWrite;
  soFromBeginning = 0;
  soFromCurrent = 1;
  soFromEnd = 2;
  dupIgnore = Types.dupIgnore;
  dupAccept = Types.dupAccept;
  dupError = Types.dupError;
type
  TPoint = Types.TPoint;
  TRect = Types.TRect;
  TSize = Types.TSize;
  {$push}{$packenum 4}
  TAlignment = (taLeftJustify, taRightJustify, taCenter);
  TLeftRight = taLeftJustify..taRightJustify;
  TVerticalAlignment = (taAlignTop, taAlignBottom, taVerticalCenter);
  TTopBottom = taAlignTop..taAlignBottom;
  TBiDiMode = (bdLeftToRight, bdRightToLeft, bdRightToLeftNoAlign, bdRightToLeftReadingOnly);
  TShiftStateEnum = (ssShift, ssAlt, ssCtrl, ssLeft, ssRight, ssMiddle, ssDouble,
    ssMeta, ssSuper, ssHyper, ssAltGr, ssCaps, ssNum, ssScroll, ssTriple, ssQuad,
    ssExtra1, ssExtra2, ssTouch, ssPen, ssHorizontal);
  {$packset 1}
  TShiftState = set of TShiftStateEnum;
  {$packset default}
  THelpContext = -2147483647..2147483647;
  THelpType = (htKeyword,htContext);
  TShortCut = 0..65535;
  TDuplicates = Types.TDuplicates;
  TOperation = (opInsert, opRemove);
  TComponentState = set of (csLoading, csReading, csWriting, csDestroying,
    csDesigning, csAncestor, csUpdating, csFixups, csFreeNotification, csInline, csDesignInstance);
  TComponentStyle = set of (csInheritable, csCheckPropAvail, csSubComponent, csTransient);
  {$pop}
const
  ssCommand = ssMeta;
type
  THintEvent = procedure(var HintStr: string; var CanShow: Boolean) of object;
  THelpEvent = function(Command: Word; Data: Longint; var CallHelp: Boolean): Boolean of object;
  TGetStrProc = procedure(const S: string) of object;
  TExceptionClass = class of Exception;
  EInvalidOperation = class(Exception) end;
  EOutOfResources = class(EOutOfMemory) end;
  EBitsError = class(Exception) end;
  EParserError = class(Exception) end;
  TNotifyEvent = procedure(Sender: TObject) of object;
  TThreadMethod = procedure of object;
  EListError = SysUtils.EListError;
  TListAssignOp = (laCopy, laAnd, laOr, laXor, laSrcUnique, laDestUnique);
  TPointerList = array[0..268435454] of Pointer;
  PPointerList = ^TPointerList;
  TListCallback = Types.TListCallback;
  TListStaticCallback = Types.TListStaticCallback;
  TListSortCompare = function(Item1,Item2: Pointer): Integer;
  TListNotification = (lnAdded, lnExtracted, lnDeleted);
  TListEnumerator = class;
  TList = class(TObject)
  private
    FItems: array of Pointer;
    FCount: Integer;
    procedure Take(Index: Integer; Action: TListNotification);
  protected
    procedure Notify(Item: Pointer; Action: TListNotification); virtual;
    function Get(Index: Integer): Pointer; inline;
    procedure Put(Index: Integer; Item: Pointer); inline;
    function GetCapacity: Integer;
    procedure SetCapacity(V: Integer);
    procedure SetCount(V: Integer);
    function GetList: PPointerList; inline;
  public
    destructor Destroy; override;
    function Add(Item: Pointer): Integer;
    function Expand: TList;
    procedure Insert(Index: Integer; Item: Pointer);
    procedure Delete(Index: Integer);
    function IndexOf(Item: Pointer): Integer;
    function Contains(Item: Pointer): Boolean;
    function Remove(Item: Pointer): Integer;
    function Extract(Item: Pointer): Pointer;
    procedure Clear; virtual;
    procedure Move(CurIndex,NewIndex: Integer);
    procedure Pack;
    procedure Sort(Compare: TListSortCompare);
    procedure ForEachCall(Callback: TListCallback; Arg: Pointer); overload;
    procedure ForEachCall(Callback: TListStaticCallback; Arg: Pointer); overload;
    class procedure Error(const Msg: string; Data: PtrInt); static;
    procedure Exchange(A,B: Integer);
    function First: Pointer;
    function Last: Pointer;
    procedure Assign(ListA: TList; AOperator: TListAssignOp = laCopy; ListB: TList = nil);
    function GetEnumerator: TListEnumerator;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property Count: Integer read FCount write SetCount;
    property List: PPointerList read GetList;
    property Items[Index: Integer]: Pointer read Get write Put; default;
  end;
  TFPList = TList;
  TThreadList = class
  private
    FList: TList;
    FLock: TRTLCriticalSection;
  public
    Duplicates: TDuplicates;
    constructor Create;
    destructor Destroy; override;
    function LockList: TList;
    procedure UnlockList;
    procedure Add(Item: Pointer);
    procedure Remove(Item: Pointer);
    procedure Clear;
  end;
  TListEnumerator = class
    Items: TList;
    Index: Integer;
    function MoveNext: Boolean;
    function Current: Pointer;
  end;
  {$push}{$M+}
  TPersistent = class(TObject)
  private
    procedure AssignError(Source: TPersistent);
  protected
    procedure AssignTo(Dest: TPersistent); virtual;
    function GetOwner: TPersistent; virtual;
  public
    procedure Assign(Source: TPersistent); virtual;
    function GetNamePath: string; virtual;
  end;
  {$pop}
  TPersistentClass = class of TPersistent;
  TCollection = class;
  TCollectionItem = class(TPersistent)
  private
    FCollection: TCollection;
    FID: Integer;
    function GetIndex: Integer;
  protected
    function GetOwner: TPersistent; override;
    procedure SetCollection(Value: TCollection); virtual;
    procedure SetIndex(Value: Integer); virtual;
    function GetDisplayName: string; virtual;
    procedure SetDisplayName(const Value: string); virtual;
    procedure Changed(AllItems: Boolean);
  public
    constructor Create(ACollection: TCollection); virtual;
    destructor Destroy; override;
    function GetNamePath: string; override;
    property ID: Integer read FID;
    property Collection: TCollection read FCollection write SetCollection;
    property Index: Integer read GetIndex write SetIndex;
    property DisplayName: string read GetDisplayName write SetDisplayName;
  end;
  TCollectionItemClass = class of TCollectionItem;
  TCollectionNotification = (cnAdded, cnExtracting, cnDeleting);
  TCollectionEnumerator = class
  private
    FItems: TCollection;
    FIndex: Integer;
  public
    constructor Create(ACollection: TCollection);
    function MoveNext: Boolean;
    function GetCurrent: TCollectionItem;
    property Current: TCollectionItem read GetCurrent;
  end;
  TCollection = class(TPersistent)
  private
    FItems: TFPList;
    FItemClass: TCollectionItemClass;
    FNextID, FUpdateCount: Integer;
    FPropName: string;
    function GetPropName: string;
    procedure FreeItems;
    function GetCount: Integer;
  protected
    function GetItem(Index: Integer): TCollectionItem;
    procedure SetItem(Index: Integer; Value: TCollectionItem);
    procedure SetItemName(Item: TCollectionItem); virtual;
    procedure Notify(Item: TCollectionItem; Action: TCollectionNotification); virtual;
    procedure Update(Item: TCollectionItem); virtual;
    procedure Changed;
    property PropName: string read GetPropName write FPropName;
    property UpdateCount: Integer read FUpdateCount;
  public
    constructor Create(AItemClass: TCollectionItemClass);
    destructor Destroy; override;
    function Owner: TPersistent;
    function GetNamePath: string; override;
    function GetEnumerator: TCollectionEnumerator;
    function Add: TCollectionItem;
    function Insert(Index: Integer): TCollectionItem;
    function FindItemID(ID: Integer): TCollectionItem;
    procedure Assign(Source: TPersistent); override;
    procedure BeginUpdate; virtual;
    procedure EndUpdate; virtual;
    procedure Exchange(const Index1,Index2: Integer);
    procedure Move(const Index1,Index2: Integer);
    procedure Delete(Index: Integer);
    procedure Clear;
    property Count: Integer read GetCount;
    property ItemClass: TCollectionItemClass read FItemClass;
    property Items[Index: Integer]: TCollectionItem read GetItem write SetItem;
  end;
  TOwnedCollection = class(TCollection)
  private
    FOwner: TPersistent;
  protected
    function GetOwner: TPersistent; override;
  public
    constructor Create(AOwner: TPersistent; AItemClass: TCollectionItemClass);
  end;
  TRecall = class(TObject)
  private
    FStorage, FReference: TPersistent;
  public
    constructor Create(AStorage,AReference: TPersistent);
    destructor Destroy; override;
    procedure Store;
    procedure Forget;
    property Reference: TPersistent read FReference;
  end;
  EComponentError = class(Exception) end;
  TComponentName = type string;
  TComponent = class;
  TGetChildProc = procedure(Child: TComponent) of object;
  TComponentEnumerator = class;
  TComponent = class(TPersistent, IUnknown)
  private
    FOwner: TComponent;
    FChildren, FFreeNotifies: TList;
    FName: TComponentName;
    FTag: PtrInt;
    FComponentState: TComponentState;
    function GetComponent(Index: Integer): TComponent;
    function GetComponentCount: Integer;
    function GetComponentIndex: Integer;
    procedure SetComponentIndex(Value: Integer);
    procedure Detach(Child: TComponent);
  protected
    FComponentStyle: TComponentStyle;
    function QueryInterface(constref IID: TGUID; out Obj): HRESULT; virtual; cdecl;
    function _AddRef: LongInt; cdecl;
    function _Release: LongInt; cdecl;
    function GetOwner: TPersistent; override;
    procedure ChangeName(const NewName: TComponentName);
    procedure SetName(const NewName: TComponentName); virtual;
    procedure ValidateRename(Child: TComponent; const CurName,NewName: string); virtual;
    procedure Notification(Child: TComponent; Operation: TOperation); virtual;
    procedure RemoveFreeNotifications;
    procedure GetChildren(Proc: TGetChildProc; Root: TComponent); virtual;
    procedure Loading; virtual;
    procedure Loaded; virtual;
    procedure Updating; virtual;
    procedure Updated; virtual;
  public
    constructor Create(AOwner: TComponent); virtual;
    destructor Destroy; override;
    procedure BeforeDestruction; override;
    procedure Destroying;
    procedure DestroyComponents;
    procedure FreeNotification(Observer: TComponent);
    procedure RemoveFreeNotification(Observer: TComponent);
    procedure SetSubComponent(Value: Boolean);
    function GetNamePath: string; override;
    function FindComponent(const AName: string): TComponent;
    function GetEnumerator: TComponentEnumerator;
    procedure InsertComponent(Child: TComponent);
    procedure RemoveComponent(Child: TComponent);
    property Owner: TComponent read FOwner;
    property ComponentCount: Integer read GetComponentCount;
    property ComponentIndex: Integer read GetComponentIndex write SetComponentIndex;
    property ComponentState: TComponentState read FComponentState;
    property ComponentStyle: TComponentStyle read FComponentStyle;
    property Components[Index: Integer]: TComponent read GetComponent;
  published
    property Name: TComponentName read FName write SetName;
    property Tag: PtrInt read FTag write FTag;
  end;
  TComponentClass = class of TComponent;
  TComponentEnumerator = class
  private
    FComponent: TComponent;
    FIndex: Integer;
  public
    constructor Create(AComponent: TComponent);
    function MoveNext: Boolean;
    function GetCurrent: TComponent;
    property Current: TComponent read GetCurrent;
  end;
  EResNotFound = class(Exception) end;
  EStreamError = class(Exception) end;
  EReadError = class(EStreamError) end;
  EWriteError = class(EStreamError) end;
  EFOpenError = class(EStreamError) end;
  EFCreateError = class(EStreamError) end;
  TSeekOrigin = (soBeginning, soCurrent, soEnd);
  TStream = class(TObject)
  private
    FRedirectingSeek: Boolean;
  protected
    procedure InvalidSeek; virtual;
    procedure Discard(const Count: Int64);
    procedure FakeSeekForward(Offset: Int64; const Origin: TSeekOrigin; const Pos: Int64);
    function GetPosition: Int64; virtual;
    procedure SetPosition(const V: Int64); virtual;
    function GetSize: Int64; virtual;
    procedure SetSize64(const NewSize: Int64); virtual;
    procedure SetSize(NewSize: LongInt); overload; virtual;
    procedure SetSize(const NewSize: Int64); overload; virtual;
  public
    function Read(var Buffer; Count: Integer): Integer; virtual; overload;
    function Read(var Buffer: TBytes; Count: Integer): Integer; overload;
    function Read(Buffer: TBytes; Offset, Count: Integer): Integer; overload;
    function Write(const Buffer; Count: Integer): Integer; virtual; overload;
    function Write(const Buffer: TBytes; Count: Integer): Integer; overload;
    function Write(const Buffer: TBytes; Offset, Count: Integer): Integer; overload;
    function Seek(Offset: LongInt; Origin: Word): LongInt; virtual; overload;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; virtual; overload;
    procedure ReadBuffer(var Buffer; Count: NativeInt); overload;
    procedure ReadBuffer(var Buffer: TBytes; Count: NativeInt); overload;
    procedure ReadBuffer(var Buffer: TBytes; Offset, Count: NativeInt); overload;
    procedure WriteBuffer(const Buffer; Count: NativeInt); overload;
    procedure WriteBuffer(const Buffer: TBytes; Count: NativeInt); overload;
    procedure WriteBuffer(const Buffer: TBytes; Offset, Count: NativeInt); overload;
    function ReadByte: Byte;
    function ReadWord: Word;
    function ReadDWord: DWord;
    function ReadQWord: QWord;
    procedure WriteByte(B: Byte);
    procedure WriteWord(V: Word);
    procedure WriteDWord(V: DWord);
    procedure WriteQWord(V: QWord);
    function ReadAnsiString: AnsiString; overload;
    procedure WriteAnsiString(const S: AnsiString); virtual;
    function CopyFrom(Source: TStream; Count: Int64): Int64;
    property Position: Int64 read GetPosition write SetPosition;
    property Size: Int64 read GetSize write SetSize64;
  end;
  TProxyAggregateStream = class(TStream)
  private type
    TPart = record
      Stream: TStream;
      Limit: Int64;
      Owned: Boolean;
    end;
  private
    FParts: array of TPart;
    FIndex: Integer;
    FPosition: Int64;
    function GetCount: Integer;
    function GetStream(Index: Integer): TStream;
    function GetOwned(Index: Integer): Boolean;
    procedure SetOwned(Index: Integer; const Value: Boolean);
  protected
    procedure SyncPosition;
    function GetPosition: Int64; override;
    function GetSize: Int64; override;
  public
    destructor Destroy; override;
    function Read(var Buffer; Count: LongInt): LongInt; override; overload;
    function Write(const Buffer; Count: LongInt): LongInt; override; overload;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override; overload;
    function AddStream(AStream: TStream; AOwnsStream: Boolean = False): Integer;
    procedure RemoveStream(AStream: TStream); overload;
    procedure RemoveStream(Index: Integer); overload;
    procedure Clear;
    property Count: Integer read GetCount;
    property Streams[Index: Integer]: TStream read GetStream;
    property OwnsStream[Index: Integer]: Boolean read GetOwned write SetOwned;
  end;
  TOwnerStream = class(TStream)
  protected
    FSource: TStream;
    FOwner: Boolean;
  public
    constructor Create(ASource: TStream);
    destructor Destroy; override;
    property Source: TStream read FSource;
    property SourceOwner: Boolean read FOwner write FOwner;
  end;
  THandleStream = class(TStream)
  protected
    FHandle: THandle;
    procedure SetSize(const NewSize: Int64); override;
  public
    constructor Create(AHandle: THandle);
    function Read(var Buffer; Count: Integer): Integer; override; overload;
    function Write(const Buffer; Count: Integer): Integer; override; overload;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override; overload;
    property Handle: THandle read FHandle;
  end;
  TFileStream = class(THandleStream)
  public
    constructor Create(const FileName: string; Mode: Integer; Rights: Cardinal = &666);
    destructor Destroy; override;
    function Flush: Boolean;
  end;
  TCustomMemoryStream = class(TStream)
  private
    FMemory: Pointer;
    FSize, FPosition: Int64;
    FSizeBoundsSeek: Boolean;
  protected
    function GetPosition: Int64; override;
    function GetSize: Int64; override;
    procedure SetPointer(P: Pointer; ASize: PtrInt);
  public
    function Read(var Buffer; Count: Integer): Integer; override; overload;
    function Seek(const Offset: Int64; Origin: TSeekOrigin): Int64; override; overload;
    procedure SaveToStream(Stream: TStream);
    procedure SaveToFile(const FileName: string);
    property Memory: Pointer read FMemory;
    property SizeBoundsSeek: Boolean read FSizeBoundsSeek write FSizeBoundsSeek;
  end;
  TResourceStream = class(TCustomMemoryStream)
  private
    procedure Initialize(Instance: TFPResourceHMODULE; const AName, AType: string; Numeric: Boolean);
  public
    constructor Create(Instance: TFPResourceHMODULE; const ResName: string; ResType: PAnsiChar); overload;
    constructor Create(Instance: TFPResourceHMODULE; const ResName: string; ResType: PWideChar); overload;
    constructor CreateFromID(Instance: TFPResourceHMODULE; ResID: Integer; ResType: PAnsiChar); overload;
    constructor CreateFromID(Instance: TFPResourceHMODULE; ResID: Integer; ResType: PWideChar); overload;
    function Write(const Buffer; Count: Integer): Integer; override; overload;
    procedure SetSize(const NewSize: Int64); override;
  end;
  TMemoryStream = class(TCustomMemoryStream)
  private
    FData: TBytes;
    procedure Resize(NewSize: Int64);
  public
    function Write(const Buffer; Count: Integer): Integer; override; overload;
    procedure SetSize(const NewSize: Int64); override;
    procedure Clear;
    procedure LoadFromStream(Stream: TStream);
    procedure LoadFromFile(const FileName: string);
  end;
  TBytesStream = class(TMemoryStream)
  public
    constructor Create(const ABytes: TBytes); virtual; overload;
    property Bytes: TBytes read FData;
  end;
  TStringStream = class(TBytesStream)
  private
    FEncoding: TEncoding;
    FOwnsEncoding: Boolean;
    function GetDataString: AnsiString;
    function GetUnicodeDataString: UnicodeString;
    function Available(Count: Integer): Integer;
  public
    constructor Create; overload;
    constructor Create(const ABytes: TBytes); override; overload;
    constructor Create(const S: AnsiString); overload;
    constructor Create(const S: UnicodeString); overload;
    constructor Create(const S: AnsiString; AEncoding: TEncoding; AOwnsEncoding: Boolean = True); overload;
    constructor Create(const S: UnicodeString; AEncoding: TEncoding; AOwnsEncoding: Boolean = True); overload;
    constructor Create(const S: AnsiString; ACodePage: Integer); overload;
    constructor Create(const S: UnicodeString; ACodePage: Integer); overload;
    constructor CreateRaw(const S: RawByteString);
    destructor Destroy; override;
    function ReadString(Count: Integer): string;
    function ReadAnsiString(Count: Integer): AnsiString; overload;
    function ReadUnicodeString(Count: Integer): UnicodeString;
    procedure WriteString(const S: string);
    procedure WriteAnsiString(const S: AnsiString); override;
    procedure WriteUnicodeString(const S: UnicodeString);
    property DataString: string read GetDataString;
    property AnsiDataString: AnsiString read GetDataString;
    property UnicodeDataString: UnicodeString read GetUnicodeDataString;
    property Encoding: TEncoding read FEncoding;
    property OwnsEncoding: Boolean read FOwnsEncoding;
  end;
  EStringListError = class(Exception) end;
  TMissingNameValueSeparatorAction = (mnvaValue, mnvaName, mnvaEmpty, mnvaError);
  TStringsSortStyle = (sslNone, sslUser, sslAuto);
  TStringsEnumerator = class;
  TStringsOption = (soStrictDelimiter,soWriteBOM,soTrailingLineBreak,soUseLocale,soPreserveBOM);
  TStringsOptions = set of TStringsOption;
  TStrings = class(TPersistent)
  private
    FNameValueSeparator, FDelimiter, FQuoteChar: Char;
    FAlwaysQuote: Boolean;
    FOptions: TStringsOptions;
    FLineBreak: string;
    FLineBreakStyle: TTextLineBreakStyle;
    FMissingSeparator: TMissingNameValueSeparatorAction;
    FDefaultEncoding, FEncoding: TEncoding;
    function GetOption(Option: TStringsOption): Boolean; inline;
    procedure SetOption(Option: TStringsOption; Value: Boolean); inline;
    function GetDefaultEncoding: TEncoding;
    procedure SetDefaultEncoding(Value: TEncoding);
    procedure DecodeText(var S: string; AEncoding: TEncoding);
    function GetName(Index: Integer): string;
    function GetValue(const Name: string): string;
    procedure SetValue(const Name, Value: string);
    function GetValueFromIndex(Index: Integer): string;
    procedure SetValueFromIndex(Index: Integer; const Value: string);
    function GetSkipLastLineBreak: Boolean;
    procedure SetSkipLastLineBreak(Value: Boolean);
    function GetTextStr: string;
    procedure SetTextStr(const Value: string);
    procedure ReadLines(const Value: string; Replace: Boolean);
    function Join(const Sep: string; Quote: Char; Strict,Trailing: Boolean): string;
    procedure ReadDelimited(const Value: string; Sep, Quote: Char; Strict, Replace: Boolean);
    function GetDelimitedText: string;
    procedure SetDelimitedText(const Value: string);
    function GetCommaText: string;
    procedure SetCommaText(const Value: string);
  protected
    FUpdateCount: Integer;
    function Get(Index: Integer): string; virtual; abstract;
    procedure Put(Index: Integer; const Value: string); virtual; abstract;
    function GetObject(Index: Integer): TObject; virtual; abstract;
    procedure PutObject(Index: Integer; Obj: TObject); virtual; abstract;
    function GetCount: Integer; virtual; abstract;
    function GetCapacity: Integer; virtual; abstract;
    procedure SetCapacity(Value: Integer); virtual; abstract;
    procedure SetUpdateState(Updating: Boolean); virtual; abstract;
    function DoCompareText(const A,B: string): PtrInt; virtual;
    function DoAddObject(const Value: string; Obj: TObject): Integer; virtual; abstract;
  public
    constructor Create;
    destructor Destroy; override;
    procedure BeginUpdate;
    procedure EndUpdate;
    function Add(const Value: string): Integer; overload; virtual;
    function Add(const Fmt: string; const Args: array of const): Integer; overload;
    function AddObject(const Value: string; Obj: TObject): Integer; overload; virtual;
    function AddObject(const Fmt: string; const Args: array of const; Obj: TObject): Integer; overload;
    function AddPair(const Name, Value: string; Obj: TObject = nil): TStrings;
    procedure AddStrings(Source: TStrings; ClearFirst: Boolean = False); overload;
    procedure AddStrings(const Source: array of string; ClearFirst: Boolean = False); overload;
    procedure SetStrings(Source: TStrings); overload;
    procedure SetStrings(const Source: array of string); overload;
    procedure Append(const Value: string);
    procedure Assign(Source: TPersistent); override;
    function Equals(Other: TStrings): Boolean;
    procedure Insert(Index: Integer; const Value: string); virtual; abstract;
    procedure InsertObject(Index: Integer; const Value: string; Obj: TObject); virtual;
    procedure Delete(Index: Integer); virtual; abstract;
    procedure Exchange(A,B: Integer); virtual; abstract;
    procedure Move(CurIndex,NewIndex: Integer); virtual;
    function Pop: string;
    function Shift: string;
    function IndexOf(const Value: string): Integer; overload; virtual;
    function IndexOf(const Value: string; Start: Integer): Integer; overload; virtual;
    function LastIndexOf(const Value: string; Start: Integer = -1): Integer;
    function IndexOfName(const Name: string): Integer; virtual;
    function IndexOfObject(Obj: TObject): Integer; virtual;
    function Contains(const Value: string): Boolean;
    function ContainsName(const Name: string): Boolean;
    function ContainsObject(Obj: TObject): Boolean;
    function ExtractName(const Value: string): string;
    procedure GetNameValue(Index: Integer; out Name,Value: string);
    function ToStringArray: TStringDynArray; overload;
    function ToStringArray(First,Last: Integer): TStringDynArray; overload;
    function ToObjectArray: TObjectDynArray; overload;
    function ToObjectArray(First,Last: Integer): TObjectDynArray; overload;
    function GetEnumerator: TStringsEnumerator;
    procedure Clear; virtual; abstract;
    procedure AddText(const Value: string);
    procedure AddCommaText(const Value: string);
    procedure AddDelimitedText(const Value: string); overload;
    procedure AddDelimitedText(const Value: string; Sep: Char; Strict: Boolean); overload;
    procedure LoadFromStream(Stream: TStream); overload; virtual;
    procedure LoadFromStream(Stream: TStream; AEncoding: TEncoding); overload; virtual;
    procedure SaveToStream(Stream: TStream); overload; virtual;
    procedure SaveToStream(Stream: TStream; AEncoding: TEncoding); overload; virtual;
    procedure LoadFromFile(const FileName: string); overload; virtual;
    procedure LoadFromFile(const FileName: string; AEncoding: TEncoding); overload; virtual;
    procedure SaveToFile(const FileName: string); overload; virtual;
    procedure SaveToFile(const FileName: string; AEncoding: TEncoding); overload; virtual;
    property DefaultEncoding: TEncoding read GetDefaultEncoding write SetDefaultEncoding;
    property Encoding: TEncoding read FEncoding;
    property WriteBOM: Boolean index soWriteBOM read GetOption write SetOption;
    property UseLocale: Boolean index soUseLocale read GetOption write SetOption;
    property Options: TStringsOptions read FOptions write FOptions;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property Count: Integer read GetCount;
    property Objects[Index: Integer]: TObject read GetObject write PutObject;
    property NameValueSeparator: Char read FNameValueSeparator write FNameValueSeparator;
    property MissingNameValueSeparatorAction: TMissingNameValueSeparatorAction read FMissingSeparator write FMissingSeparator;
    property Names[Index: Integer]: string read GetName;
    property Values[const Name: string]: string read GetValue write SetValue;
    property ValueFromIndex[Index: Integer]: string read GetValueFromIndex write SetValueFromIndex;
    property LineBreak: string read FLineBreak write FLineBreak;
    property TextLineBreakStyle: TTextLineBreakStyle read FLineBreakStyle write FLineBreakStyle;
    property TrailingLineBreak: Boolean index soTrailingLineBreak read GetOption write SetOption;
    property SkipLastLineBreak: Boolean read GetSkipLastLineBreak write SetSkipLastLineBreak;
    property Delimiter: Char read FDelimiter write FDelimiter;
    property QuoteChar: Char read FQuoteChar write FQuoteChar;
    property StrictDelimiter: Boolean index soStrictDelimiter read GetOption write SetOption;
    property AlwaysQuote: Boolean read FAlwaysQuote write FAlwaysQuote;
    property CommaText: string read GetCommaText write SetCommaText;
    property DelimitedText: string read GetDelimitedText write SetDelimitedText;
    property Text: string read GetTextStr write SetTextStr;
    property Strings[Index: Integer]: string read Get write Put; default;
  end;
  TStringsClass = class of TStrings;
  TStringList = class;
  TStringListSortCompare = function(List: TStringList; Index1,Index2: Integer): Integer;
  TStringItem = record
    FString: string;
    FObject: TObject;
  end;
  TStringList = class(TStrings)
  private
    FItems: array of TStringItem;
    FCount: Integer;
    FOwnsObjects, FCaseSensitive: Boolean;
    FDuplicates: TDuplicates;
    FSortStyle: TStringsSortStyle;
    FOnChange, FOnChanging: TNotifyEvent;
    procedure CheckIndex(Index: Integer);
    procedure ReleaseItem(Index: Integer);
    procedure Truncate(NewCount: Integer);
    procedure InsertItem(Index: Integer; const Value: string; Obj: TObject);
    procedure SetCaseSensitive(Value: Boolean);
    function GetSorted: Boolean;
    procedure SetSorted(Value: Boolean);
    procedure SetSortStyle(Value: TStringsSortStyle);
    procedure QuickSort(Left,Right: Integer; CompareFn: TStringListSortCompare);
    procedure SortItems(CompareFn: TStringListSortCompare);
  protected
    function Get(Index: Integer): string; override;
    procedure Put(Index: Integer; const Value: string); override;
    function GetObject(Index: Integer): TObject; override;
    procedure PutObject(Index: Integer; Obj: TObject); override;
    function GetCount: Integer; override;
    function GetCapacity: Integer; override;
    procedure SetCapacity(Value: Integer); override;
    procedure SetUpdateState(Updating: Boolean); override;
    procedure Changing; virtual;
    procedure Changed; virtual;
    procedure ExchangeItems(A,B: Integer); virtual;
    function DoCompareText(const A,B: string): PtrInt; override;
    function DoAddObject(const Value: string; Obj: TObject): Integer; override;
  public
    constructor Create; overload;
    constructor Create(AOwnsObjects: Boolean); overload;
    destructor Destroy; override;
    procedure Insert(Index: Integer; const Value: string); override;
    procedure Delete(Index: Integer); override;
    procedure Exchange(A,B: Integer); override;
    procedure Clear; override;
    function Find(const Value: string; out Index: Integer): Boolean; virtual;
    function IndexOf(const Value: string): Integer; overload; override;
    function IndexOf(const Value: string; Start: Integer): Integer; overload; override;
    procedure Sort; virtual;
    procedure CustomSort(CompareFn: TStringListSortCompare); virtual;
    property Sorted: Boolean read GetSorted write SetSorted;
    property SortStyle: TStringsSortStyle read FSortStyle write SetSortStyle;
    property Duplicates: TDuplicates read FDuplicates write FDuplicates;
    property CaseSensitive: Boolean read FCaseSensitive write SetCaseSensitive;
    property OwnsObjects: Boolean read FOwnsObjects write FOwnsObjects;
    property OnChange: TNotifyEvent read FOnChange write FOnChange;
    property OnChanging: TNotifyEvent read FOnChanging write FOnChanging;
  end;
  TStringsEnumerator = class
    Items: TStrings;
    Index: Integer;
    function MoveNext: Boolean;
    function Current: string;
  end;
  TThreadPriority = (tpIdle, tpLowest, tpLower, tpNormal, tpHigher, tpHighest, tpTimeCritical);
  EThread = class(Exception) end;
  TThread = class(TObject)
  private
    FNative: Pointer;
    FConstructed, FStartOnCreate: Boolean;
    FPriority: TThreadPriority;
    constructor CreateCurrent;
    procedure Run;
    function GetTerminated: Boolean;
    function GetFinished: Boolean;
    function GetThreadID: PtrUInt;
    function GetFatalException: TObject;
    function GetFreeOnTerminate: Boolean;
    procedure SetFreeOnTerminate(Value: Boolean);
    procedure SetPriority(Value: TThreadPriority);
  protected
    procedure Execute; virtual; abstract;
    ReturnValue: Integer;
    property Terminated: Boolean read GetTerminated;
  public
    constructor Create(CreateSuspended: Boolean);
    destructor Destroy; override;
    procedure AfterConstruction; override;
    procedure Start;
    procedure Terminate;
    function WaitFor: Integer;
    class function CurrentThread: TThread;
    class procedure Sleep(Milliseconds: Cardinal);
    class function GetTickCount64: QWord;
    property Priority: TThreadPriority read FPriority write SetPriority;
    property ThreadID: PtrUInt read GetThreadID;
    property Finished: Boolean read GetFinished;
    property FreeOnTerminate: Boolean read GetFreeOnTerminate write SetFreeOnTerminate;
    property FatalException: TObject read GetFatalException;
  end;
var
  MainThreadID: PtrUInt;
  RegisterComponentsProc: procedure(const Page: string; ComponentClasses: array of TComponentClass);
procedure RegisterClass(AClass: TPersistentClass);
procedure UnregisterClass(AClass: TPersistentClass);
function GetClass(const Name: string): TPersistentClass;
procedure RegisterComponents(const Page: string; ComponentClasses: array of TComponentClass);
function Bounds(X,Y,W,H: Integer): TRect;
function Point(X,Y: Integer): TPoint;
function Rect(L,T,R,B: Integer): TRect;
implementation
uses RtlConsts, TypInfo;
var RegisteredClasses: TStringList;
threadvar
  ActiveThread: TThread;
procedure MoveItems(Items: Pointer; Size, Source, Dest, Count: NativeInt); external name 'ps_move_items';
function NewThread: Pointer; external name 'ps_thread_new';
procedure AttachThread(State: Pointer; Obj: TObject); external name 'ps_thread_attach';
procedure DisposeThread(State: Pointer); external name 'ps_thread_dispose';
function StartThread(State: Pointer; RunMethod: TThreadMethod; Priority: Integer): Boolean; external name 'ps_thread_start';
function ThreadAutoFree(State: Pointer): Boolean; external name 'ps_thread_auto_free';
procedure SetThreadAutoFree(State: Pointer; Value: Boolean); external name 'ps_thread_set_auto_free';
procedure StopThread(State: Pointer); external name 'ps_thread_stop';
function ThreadStopped(State: Pointer): Boolean; external name 'ps_thread_stopped';
function ThreadFinished(State: Pointer): Boolean; external name 'ps_thread_finished';
function ThreadFailure(State: Pointer): TObject; external name 'ps_thread_failure';
function NativeThreadID(State: Pointer): PtrUInt; external name 'ps_thread_id';
function WaitThread(State: Pointer): Boolean; external name 'ps_thread_wait';
procedure SetNativePriority(State: Pointer; Value: Integer); external name 'ps_thread_priority';
constructor TThread.CreateCurrent;
begin
  inherited Create;
  FNative := NewThread;
  FPriority := tpNormal
end;
constructor TThread.Create(CreateSuspended: Boolean);
begin
  CreateCurrent;
  InitMultiThreading;
  FStartOnCreate := not CreateSuspended
end;
procedure TThread.AfterConstruction;
begin
  inherited AfterConstruction;
  FConstructed := True;
  if FStartOnCreate then Start
end;
destructor TThread.Destroy;
begin
  if ActiveThread = Self then ActiveThread := nil;
  DisposeThread(FNative);
  inherited Destroy
end;
procedure TThread.Run;
begin
  ActiveThread := Self;
  Execute
end;
procedure TThread.Start;
var Pri: Integer;
begin
  if not FConstructed then
  begin
    FStartOnCreate := True;
    Exit
  end;
  Pri := -1;
  if FPriority <> tpNormal then Pri := Ord(FPriority);
  if not StartThread(FNative,Run,Pri) then raise EThread.Create('Cannot start thread')
end;
function TThread.GetFreeOnTerminate: Boolean;
begin Result := ThreadAutoFree(FNative) end;
procedure TThread.SetFreeOnTerminate(Value: Boolean);
begin SetThreadAutoFree(FNative,Value) end;
procedure TThread.Terminate;
begin StopThread(FNative) end;
function TThread.WaitFor: Integer;
begin
  if not WaitThread(FNative) then raise EThread.Create('Cannot join thread');
  Result := ReturnValue
end;
function TThread.GetTerminated: Boolean;
begin Result := ThreadStopped(FNative) end;
function TThread.GetFinished: Boolean;
begin Result := ThreadFinished(FNative) end;
function TThread.GetFatalException: TObject;
begin Result := ThreadFailure(FNative) end;
function TThread.GetThreadID: PtrUInt;
begin
  Result := NativeThreadID(FNative)
end;
procedure TThread.SetPriority(Value: TThreadPriority);
begin FPriority := Value; SetNativePriority(FNative,Ord(Value)) end;
class function TThread.CurrentThread: TThread;
begin
  if ActiveThread = nil then begin
    ActiveThread := TThread.CreateCurrent;
    AttachThread(ActiveThread.FNative,ActiveThread)
  end;
  Result := ActiveThread
end;
class procedure TThread.Sleep(Milliseconds: Cardinal);
begin SysUtils.Sleep(Milliseconds) end;
class function TThread.GetTickCount64: QWord;
begin Result := SysUtils.GetTickCount64 end;
function GetClass(const Name: string): TPersistentClass;
var I: Integer;
begin
  if (RegisteredClasses <> nil) and RegisteredClasses.Find(Name,I) then
    Result := TPersistentClass(Pointer(RegisteredClasses.Objects[I]))
  else Result := nil
end;
procedure RegisterClass(AClass: TPersistentClass);
var Known: TPersistentClass;
begin
  if RegisteredClasses = nil then begin
    RegisteredClasses := TStringList.Create;
    RegisteredClasses.Sorted := True
  end;
  while (AClass <> nil) and AClass.InheritsFrom(TPersistent) do begin
    Known := GetClass(AClass.ClassName);
    if Known = AClass then Exit;
    if Known <> nil then raise EComponentError.CreateFmt('Class "%s" already registered',[AClass.ClassName]);
    RegisteredClasses.AddObject(AClass.ClassName,TObject(Pointer(AClass)));
    AClass := TPersistentClass(AClass.ClassParent)
  end
end;
procedure UnregisterClass(AClass: TPersistentClass);
var I: Integer;
begin
  if (RegisteredClasses <> nil) and RegisteredClasses.Find(AClass.ClassName,I) and
     (Pointer(RegisteredClasses.Objects[I]) = Pointer(AClass)) then RegisteredClasses.Delete(I)
end;
procedure RegisterComponents(const Page: string; ComponentClasses: array of TComponentClass);
begin
  if Assigned(RegisterComponentsProc) then RegisterComponentsProc(Page,ComponentClasses)
end;
function Bounds(X,Y,W,H: Integer): TRect;
begin Result := Types.Bounds(X,Y,W,H) end;
function Point(X,Y: Integer): TPoint;
begin Result := Types.Point(X,Y) end;
function Rect(L,T,R,B: Integer): TRect;
begin Result := Types.Rect(L,T,R,B) end;
procedure ListIndexError;
begin
  raise EListError.Create('List index out of bounds')
end;
destructor TList.Destroy;
begin Clear; inherited Destroy end;
procedure TList.Notify(Item: Pointer; Action: TListNotification);
begin end;
function TList.Get(Index: Integer): Pointer;
begin
  // FCount is nonnegative, so negative indices fail this comparison too.
  if Cardinal(Index) >= Cardinal(FCount) then ListIndexError;
  Result := FItems[Index]
end;
procedure TList.Put(Index: Integer; Item: Pointer);
var Old: Pointer;
begin
  Old := Get(Index);
  FItems[Index] := Item;
  if Old = Item then Exit;
  if Old <> nil then Notify(Old,lnDeleted);
  if Item <> nil then Notify(Item,lnAdded)
end;
function TList.GetCapacity: Integer;
begin Result := Length(FItems) end;
procedure TList.SetCapacity(V: Integer);
begin
  if V < FCount then raise EListError.Create('List capacity too small');
  SetLength(FItems,V)
end;
procedure TList.SetCount(V: Integer);
begin
  if V < 0 then raise EListError.Create('Invalid list count');
  if V > Length(FItems) then SetCapacity(V);
  { Only descendants can observe removals. A plain list can shrink in constant time. }
  if ClassType <> TList then
    while FCount > V do Delete(FCount-1);
  while FCount < V do begin FItems[FCount] := nil; Inc(FCount) end;
  FCount := V
end;
function TList.GetList: PPointerList;
begin
  if Length(FItems)=0 then Exit(nil);
  Result := PPointerList(@FItems[0])
end;
function TList.Expand: TList;
begin
  if FCount = Length(FItems) then SetCapacity(FCount + FCount div 2 + 4);
  Result := Self
end;
function TList.Add(Item: Pointer): Integer;
begin
  Expand;
  Result := FCount;
  FItems[FCount] := Item;
  Inc(FCount);
  if Item <> nil then Notify(Item,lnAdded)
end;
procedure TList.Insert(Index: Integer; Item: Pointer);
begin
  if (Index < 0) or (Index > FCount) then ListIndexError;
  Add(nil);
  MoveItems(Pointer(FItems),SizeOf(Pointer),FCount-1,Index,1);
  FItems[Index] := Item;
  if Item <> nil then Notify(Item,lnAdded)
end;
procedure TList.Take(Index: Integer; Action: TListNotification);
var Item: Pointer;
begin
  Item := Get(Index);
  Dec(FCount);
  MoveItems(Pointer(FItems),SizeOf(Pointer),Index,FCount,1);
  FItems[FCount] := nil;
  if (Item <> nil) or (Action = lnExtracted) then Notify(Item,Action)
end;
procedure TList.Delete(Index: Integer);
begin Take(Index,lnDeleted) end;
function TList.IndexOf(Item: Pointer): Integer;
var I: Integer;
begin
  for I := 0 to FCount-1 do if FItems[I] = Item then Exit(I);
  Result := -1
end;
function TList.Contains(Item: Pointer): Boolean;
begin Result := IndexOf(Item) >= 0 end;
function TList.Extract(Item: Pointer): Pointer;
var I: Integer;
begin
  I := IndexOf(Item);
  if I < 0 then Exit(nil);
  Take(I,lnExtracted);
  Result := Item
end;
function TList.Remove(Item: Pointer): Integer;
begin
  Result := IndexOf(Item);
  if Result >= 0 then Delete(Result)
end;
procedure TList.Clear;
begin SetCount(0); SetLength(FItems,0) end;
procedure TList.Exchange(A,B: Integer);
var Temp: Pointer;
begin
  Temp := Get(A);
  FItems[A] := Get(B);
  FItems[B] := Temp
end;
procedure TList.Move(CurIndex,NewIndex: Integer);
begin
  if (Cardinal(CurIndex) >= Cardinal(FCount)) or (Cardinal(NewIndex) >= Cardinal(FCount)) then ListIndexError;
  MoveItems(Pointer(FItems),SizeOf(Pointer),CurIndex,NewIndex,1)
end;
procedure TList.Pack;
var I,N: Integer;
begin
  N := 0;
  for I := 0 to FCount-1 do
    if FItems[I] <> nil then begin
      FItems[N] := FItems[I];
      Inc(N)
    end;
  FCount := N
end;
class procedure TList.Error(const Msg: string; Data: PtrInt);
begin raise EListError.CreateFmt(Msg,[Data]) at Get_Caller_Addr(Get_Frame), Get_Caller_Frame(Get_Frame) end;
procedure TList.ForEachCall(Callback: TListCallback; Arg: Pointer);
var I: Integer;
begin
  for I := 0 to FCount-1 do
    if FItems[I] <> nil then Callback(FItems[I],Arg)
end;
procedure TList.ForEachCall(Callback: TListStaticCallback; Arg: Pointer);
var I: Integer;
begin
  for I := 0 to FCount-1 do
    if FItems[I] <> nil then Callback(FItems[I],Arg)
end;
procedure TList.Sort(Compare: TListSortCompare);
var I: Integer;
  procedure SiftDown(Root,Limit: Integer);
  var Child: Integer;
  begin
    while Root < Limit div 2 do begin
      Child := Root*2 + 1;
      if (Child+1 < Limit) and (Compare(FItems[Child],FItems[Child+1]) < 0) then Inc(Child);
      if Compare(FItems[Root],FItems[Child]) >= 0 then Break;
      Exchange(Root,Child);
      Root := Child
    end
  end;
begin
  for I := FCount div 2 - 1 downto 0 do SiftDown(I,FCount);
  for I := FCount - 1 downto 1 do begin
    Exchange(0,I);
    SiftDown(0,I)
  end
end;
function TList.First: Pointer;
begin if FCount=0 then Result := nil else Result := FItems[0] end;
function TList.Last: Pointer;
begin if FCount=0 then Result := nil else Result := FItems[FCount-1] end;
procedure TList.Assign(ListA: TList; AOperator: TListAssignOp; ListB: TList);
var I,N: Integer; Extra: array of Pointer;
  procedure SelectItems(Source,Other: TList; Present: Boolean);
  var J: Integer;
  begin
    for J := 0 to Source.Count-1 do
      if Other.Contains(Source[J]) = Present then Add(Source[J])
  end;
begin
  if ListB <> nil then begin
    // Clear first, even when an input is Self. An owning list can free
    // its objects here, so no old pointers may be saved for reinsertion.
    case AOperator of
      laCopy: Assign(ListB);
      laOr: begin Assign(ListA); Assign(ListB,laOr) end;
      else begin
        Clear;
        if AOperator <> laDestUnique then SelectItems(ListA,ListB,AOperator = laAnd);
        if AOperator in [laXor,laDestUnique] then SelectItems(ListB,ListA,False)
      end
    end;
    Exit
  end;
  case AOperator of
    laCopy: begin
      Clear;
      Capacity := ListA.Count;
      for I := 0 to ListA.Count-1 do Add(ListA[I])
    end;
    laOr:
      for I := 0 to ListA.Count-1 do
        if IndexOf(ListA[I]) < 0 then Add(ListA[I]);
    laAnd,laSrcUnique:
      for I := Count-1 downto 0 do
        if (ListA.IndexOf(FItems[I]) < 0) = (AOperator = laAnd) then Delete(I);
    laXor,laDestUnique: begin
      // Test membership before deleting any old items. Keep source duplicates.
      SetLength(Extra,ListA.Count);
      N := 0;
      for I := 0 to ListA.Count-1 do
        if IndexOf(ListA[I]) < 0 then begin Extra[N] := ListA[I]; Inc(N) end;
      if AOperator = laXor then Assign(ListA,laSrcUnique) else Clear;
      for I := 0 to N-1 do Add(Extra[I])
    end
  end
end;
function TList.GetEnumerator: TListEnumerator;
begin
  Result := TListEnumerator.Create;
  Result.Items := Self;
  Result.Index := -1
end;
function TListEnumerator.MoveNext: Boolean;
begin Inc(Index); Result := Index < Items.Count end;
function TListEnumerator.Current: Pointer;
begin Result := Items[Index] end;
procedure TPersistent.AssignError(Source: TPersistent);
var SourceName: string;
begin
  if Source = nil then SourceName := 'Nil' else SourceName := Source.ClassName;
  raise EConvertError.Create('Cannot assign a ' + SourceName + ' to a ' + ClassName)
end;
procedure TPersistent.AssignTo(Dest: TPersistent);
begin Dest.AssignError(Self) end;
procedure TPersistent.Assign(Source: TPersistent);
begin
  { Delegate unsupported conversions to the source's AssignTo method. }
  if Source = nil then AssignError(nil)
  else Source.AssignTo(Self)
end;
function TPersistent.GetOwner: TPersistent;
begin Result := nil end;
function TPersistent.GetNamePath: string;
var Parent: TPersistent; Prefix: string;
begin
  Result := ClassName;
  Parent := GetOwner;
  if Parent <> nil then begin
    Prefix := Parent.GetNamePath;
    if Prefix <> '' then Result := Prefix + '.' + Result
  end
end;
constructor TCollectionItem.Create(ACollection: TCollection);
begin
  inherited Create;
  SetCollection(ACollection)
end;
destructor TCollectionItem.Destroy;
begin
  SetCollection(nil);
  inherited Destroy
end;
function TCollectionItem.GetOwner: TPersistent;
begin Result := FCollection end;
procedure TCollectionItem.SetCollection(Value: TCollection);
var Old: TCollection;
begin
  Old := FCollection;
  if Value = Old then Exit;
  if Old <> nil then begin
    Old.Notify(Self,cnExtracting);
    if Old.FItems.Last = Self then Old.FItems.Delete(Old.Count-1)
    else Old.FItems.Remove(Self);
    FCollection := nil;
    Old.Changed
  end;
  if (Value = nil) or not InheritsFrom(Value.ItemClass) then Exit;
  Value.FItems.Add(Self);
  FCollection := Value;
  FID := Value.FNextID;
  Inc(Value.FNextID);
  Value.SetItemName(Self);
  Value.Notify(Self,cnAdded);
  Value.Changed
end;
function TCollectionItem.GetIndex: Integer;
begin
  if FCollection = nil then Exit(-1);
  Result := FCollection.FItems.IndexOf(Self)
end;
procedure TCollectionItem.SetIndex(Value: Integer);
begin
  if FCollection <> nil then FCollection.Move(Index,Value)
end;
function TCollectionItem.GetNamePath: string;
begin
  if FCollection = nil then Exit(ClassName);
  Result := FCollection.GetNamePath + '[' + IntToStr(Index) + ']'
end;
function TCollectionItem.GetDisplayName: string;
begin Result := ClassName end;
procedure TCollectionItem.SetDisplayName(const Value: string);
begin Changed(False) end;
procedure TCollectionItem.Changed(AllItems: Boolean);
begin
  if (FCollection = nil) or (FCollection.UpdateCount <> 0) then Exit;
  if AllItems then FCollection.Update(nil) else FCollection.Update(Self)
end;
constructor TCollectionEnumerator.Create(ACollection: TCollection);
begin
  inherited Create;
  FItems := ACollection;
  FIndex := -1
end;
function TCollectionEnumerator.MoveNext: Boolean;
begin Inc(FIndex); Result := FIndex < FItems.Count end;
function TCollectionEnumerator.GetCurrent: TCollectionItem;
begin Result := FItems.Items[FIndex] end;
constructor TCollection.Create(AItemClass: TCollectionItemClass);
begin
  inherited Create;
  FItemClass := AItemClass;
  FItems := TFPList.Create
end;
destructor TCollection.Destroy;
begin
  if FItems <> nil then begin
    Inc(FUpdateCount);
    FreeItems;
    FItems.Free
  end;
  inherited Destroy
end;
function TCollection.Owner: TPersistent;
begin Result := GetOwner end;
function TCollection.GetPropName: string;
var Parent: TPersistent; Props: PPropList; I,Count: Integer; Info: PPropInfo;
begin
  if FPropName <> '' then Exit(FPropName);
  Parent := GetOwner;
  if Parent = nil then Exit('');
  Count := GetPropList(Parent,Props);
  try
    for I := 0 to Count-1 do begin
      Info := Props^[I];
      if (Info^.PropType^.Kind = tkClass) and
         InheritsFrom(GetTypeData(Info^.PropType)^.ClassType) and
         (GetObjectProp(Parent,Info) = Self) then begin
        FPropName := Info^.Name;
        Break
      end
    end
  finally FreeMem(Props) end;
  Result := FPropName
end;
function TCollection.GetNamePath: string;
var Parent: TPersistent;
begin
  Parent := GetOwner;
  if (Parent <> nil) and (PropName <> '') then Result := Parent.GetNamePath + '.' + PropName
  else Result := ClassName
end;
function TCollection.GetCount: Integer;
begin Result := FItems.Count end;
function TCollection.GetItem(Index: Integer): TCollectionItem;
begin Result := TCollectionItem(FItems[Index]) end;
procedure TCollection.SetItem(Index: Integer; Value: TCollectionItem);
begin GetItem(Index).Assign(Value) end;
function TCollection.GetEnumerator: TCollectionEnumerator;
begin Result := TCollectionEnumerator.Create(Self) end;
function TCollection.Add: TCollectionItem;
begin Result := FItemClass.Create(Self) end;
function TCollection.Insert(Index: Integer): TCollectionItem;
begin Result := Add; Result.Index := Index end;
function TCollection.FindItemID(ID: Integer): TCollectionItem;
var I: Integer;
begin
  for I := 0 to Count-1 do begin
    Result := GetItem(I);
    if Result.ID = ID then Exit
  end;
  Result := nil
end;
procedure TCollection.BeginUpdate;
begin Inc(FUpdateCount) end;
procedure TCollection.EndUpdate;
begin
  if FUpdateCount > 0 then Dec(FUpdateCount);
  Changed
end;
procedure TCollection.Changed;
begin if FUpdateCount = 0 then Update(nil) end;
procedure TCollection.SetItemName(Item: TCollectionItem);
begin end;
procedure TCollection.Notify(Item: TCollectionItem; Action: TCollectionNotification);
begin end;
procedure TCollection.Update(Item: TCollectionItem);
begin end;
procedure TCollection.Assign(Source: TPersistent);
var I: Integer;
begin
  if not (Source is TCollection) then begin inherited Assign(Source); Exit end;
  BeginUpdate;
  try
    Clear;
    for I := 0 to TCollection(Source).Count-1 do Add.Assign(TCollection(Source).Items[I])
  finally
    EndUpdate
  end
end;
procedure TCollection.Exchange(const Index1,Index2: Integer);
begin FItems.Exchange(Index1,Index2) end;
procedure TCollection.Move(const Index1,Index2: Integer);
begin
  if Index1 = Index2 then Exit;
  FItems.Move(Index1,Index2);
  Changed
end;
procedure TCollection.Delete(Index: Integer);
var Item: TCollectionItem;
begin
  Item := GetItem(Index);
  Notify(Item,cnDeleting);
  Item.Free
end;
procedure TCollection.FreeItems;
begin while Count > 0 do TCollectionItem(FItems.Last).Free end;
procedure TCollection.Clear;
begin
  if Count = 0 then Exit;
  BeginUpdate;
  try
    FreeItems
  finally
    EndUpdate
  end
end;
constructor TOwnedCollection.Create(AOwner: TPersistent; AItemClass: TCollectionItemClass);
begin
  inherited Create(AItemClass);
  FOwner := AOwner
end;
function TOwnedCollection.GetOwner: TPersistent;
begin Result := FOwner end;
constructor TRecall.Create(AStorage,AReference: TPersistent);
begin
  inherited Create;
  FStorage := AStorage;
  FReference := AReference;
  Store
end;
destructor TRecall.Destroy;
begin
  if FReference <> nil then FReference.Assign(FStorage);
  Forget;
  inherited Destroy
end;
procedure TRecall.Store;
begin
  if (FStorage <> nil) and (FReference <> nil) then FStorage.Assign(FReference)
end;
procedure TRecall.Forget;
begin
  FReference := nil;
  FreeAndNil(FStorage)
end;
function TComponent.QueryInterface(constref IID: TGUID; out Obj): HRESULT; cdecl;
begin if GetInterface(IID, Obj) then Result := S_OK else Result := E_NOINTERFACE end;

{ Components use owner-managed lifetimes even when accessed through an interface. }
function TComponent._AddRef: LongInt; cdecl;
begin Result := -1 end;
function TComponent._Release: LongInt; cdecl;
begin Result := -1 end;

constructor TComponent.Create(AOwner: TComponent);
begin
  inherited Create;
  FComponentStyle := [csInheritable];
  if AOwner <> nil then AOwner.InsertComponent(Self)
end;
procedure TComponent.BeforeDestruction;
begin Destroying end;
procedure TComponent.Destroying;
var I: Integer;
begin
  if csDestroying in FComponentState then Exit;
  Include(FComponentState,csDestroying);
  for I := 0 to ComponentCount-1 do Components[I].Destroying
end;
destructor TComponent.Destroy;
begin
  Destroying;
  RemoveFreeNotifications;
  DestroyComponents;
  if FOwner <> nil then FOwner.RemoveComponent(Self);
  FChildren.Free;
  FFreeNotifies.Free;
  inherited Destroy
end;
procedure TComponent.DestroyComponents;
var Child: TComponent;
begin
  while ComponentCount > 0 do begin
    Child := TComponent(FChildren.Last);
    Detach(Child);
    Child.Free
  end
end;
function TComponent.GetOwner: TPersistent;
begin Result := FOwner end;
function TComponent.GetNamePath: string;
begin Result := FName end;
function TComponent.FindComponent(const AName: string): TComponent;
var I: Integer; Child: TComponent;
begin
  Result := nil;
  if AName = '' then Exit;
  for I := 0 to ComponentCount-1 do begin
    Child := GetComponent(I);
    if SameText(Child.Name,AName) then Exit(Child)
  end
end;
procedure TComponent.ChangeName(const NewName: TComponentName);
begin FName := NewName end;
procedure TComponent.ValidateRename(Child: TComponent; const CurName,NewName: string);
begin
  if (Child <> nil) and (Child.Owner = Self) and not SameText(CurName,NewName)
    and (FindComponent(NewName) <> nil) then
    raise EComponentError.Create('Duplicate name: A component named "'+NewName+'" already exists')
end;
procedure TComponent.SetName(const NewName: TComponentName);
var I: SizeInt;
begin
  if FName = NewName then Exit;
  for I := 1 to Length(NewName) do
    if not (NewName[I] in ['A'..'Z','a'..'z','_']) and
       ((I = 1) or not (NewName[I] in ['0'..'9'])) then
      raise EComponentError.Create('"'+NewName+'" is not a valid component name');
  if FOwner <> nil then FOwner.ValidateRename(Self,FName,NewName)
  else ValidateRename(nil,FName,NewName);
  ChangeName(NewName)
end;
function TComponent.GetComponentIndex: Integer;
begin
  if FOwner = nil then Result := -1 else Result := FOwner.FChildren.IndexOf(Self)
end;
procedure TComponent.SetComponentIndex(Value: Integer);
var I: Integer;
begin
  I := GetComponentIndex;
  if I < 0 then Exit;
  if Value < 0 then Value := 0;
  if Value >= FOwner.ComponentCount then Value := FOwner.ComponentCount-1;
  if Value = I then Exit;
  FOwner.FChildren.Delete(I);
  FOwner.FChildren.Insert(Value,Self)
end;
procedure TComponent.GetChildren(Proc: TGetChildProc; Root: TComponent);
begin
  { Descendants choose which owned components to stream. }
end;
procedure TComponent.Loading;
begin Include(FComponentState,csLoading) end;
procedure TComponent.Loaded;
begin Exclude(FComponentState,csLoading) end;
procedure TComponent.Updating;
begin Include(FComponentState,csUpdating) end;
procedure TComponent.Updated;
begin Exclude(FComponentState,csUpdating) end;
procedure TComponent.SetSubComponent(Value: Boolean);
begin
  if Value then Include(FComponentStyle,csSubComponent)
  else Exclude(FComponentStyle,csSubComponent)
end;
procedure TComponent.FreeNotification(Observer: TComponent);
begin
  if (Observer = nil) or (Observer = FOwner) then Exit;
  if FFreeNotifies = nil then FFreeNotifies := TList.Create;
  if FFreeNotifies.IndexOf(Observer) >= 0 then Exit;
  FFreeNotifies.Add(Observer);
  Observer.FreeNotification(Self)
end;
procedure TComponent.RemoveFreeNotification(Observer: TComponent);
begin
  if FFreeNotifies <> nil then FFreeNotifies.Remove(Observer);
  if (Observer <> nil) and (Observer.FFreeNotifies <> nil) then Observer.FFreeNotifies.Remove(Self)
end;
procedure TComponent.RemoveFreeNotifications;
var Observer: TComponent;
begin
  if FFreeNotifies = nil then Exit;
  while FFreeNotifies.Count > 0 do begin
    Observer := TComponent(FFreeNotifies.Last);
    { Break the weak link before user code can free another observer. }
    RemoveFreeNotification(Observer);
    Observer.Notification(Self,opRemove)
  end
end;
procedure TComponent.Notification(Child: TComponent; Operation: TOperation);
var I: Integer;
begin
  if Operation = opRemove then RemoveFreeNotification(Child);
  I := ComponentCount;
  while I > 0 do begin
    Dec(I);
    Components[I].Notification(Child,Operation);
    if I > ComponentCount then I := ComponentCount
  end
end;
procedure TComponent.InsertComponent(Child: TComponent);
var P: TComponent;
begin
  if Child = nil then raise EComponentError.Create('Missing component');
  P := Self;
  while P <> nil do begin
    if P = Child then raise EComponentError.Create('Circular component ownership');
    P := P.Owner
  end;
  ValidateRename(Child,'',Child.Name);
  if Child.FOwner <> nil then Child.FOwner.Detach(Child);
  if FChildren = nil then FChildren := TList.Create;
  FChildren.Add(Child);
  Child.FOwner := Self;
  Notification(Child,opInsert)
end;
procedure TComponent.Detach(Child: TComponent);
begin
  FChildren.Remove(Child);
  Child.FOwner := nil
end;
procedure TComponent.RemoveComponent(Child: TComponent);
begin
  if (Child = nil) or (Child.FOwner <> Self) then Exit;
  Notification(Child,opRemove);
  Detach(Child);
  ValidateRename(Child,Child.Name,'')
end;
constructor TComponentEnumerator.Create(AComponent: TComponent);
begin
  inherited Create;
  FComponent := AComponent;
  FIndex := -1
end;
function TComponent.GetEnumerator: TComponentEnumerator;
begin Result := TComponentEnumerator.Create(Self) end;
function TComponentEnumerator.MoveNext: Boolean;
begin Inc(FIndex); Result := FIndex < FComponent.ComponentCount end;
function TComponentEnumerator.GetCurrent: TComponent;
begin Result := FComponent.Components[FIndex] end;
function TComponent.GetComponent(Index: Integer): TComponent;
begin
  if FChildren = nil then raise EListError.Create('Component index out of bounds');
  Result := TComponent(FChildren[Index])
end;
function TComponent.GetComponentCount: Integer;
begin
  if FChildren = nil then Result := 0 else Result := FChildren.Count
end;
constructor TThreadList.Create;
begin
  inherited Create;
  InitCriticalSection(FLock);
  FList := TList.Create
end;
destructor TThreadList.Destroy;
begin
  FList.Free;
  DoneCriticalSection(FLock);
  inherited Destroy
end;
function TThreadList.LockList: TList;
begin EnterCriticalSection(FLock); Result := FList end;
procedure TThreadList.UnlockList;
begin LeaveCriticalSection(FLock) end;
procedure TThreadList.Add(Item: Pointer);
begin
  LockList;
  try
    if (Duplicates=dupAccept) or (FList.IndexOf(Item)<0) then FList.Add(Item)
    else if Duplicates=dupError then raise EListError.Create('Duplicate item')
  finally UnlockList end
end;
procedure TThreadList.Remove(Item: Pointer);
begin LockList; try FList.Remove(Item) finally UnlockList end end;
procedure TThreadList.Clear;
begin LockList; try FList.Clear finally UnlockList end end;
procedure TStream.InvalidSeek;
begin raise EStreamError.Create('Invalid seek on ' + ClassName) end;
procedure TStream.Discard(const Count: Int64);
var Buffer: array[0..4095] of Byte; Left: Int64;
begin
  Left := Count;
  while Left >= SizeOf(Buffer) do begin
    ReadBuffer(Buffer,SizeOf(Buffer));
    Dec(Left,SizeOf(Buffer))
  end;
  if Left > 0 then ReadBuffer(Buffer,Left)
end;
procedure TStream.FakeSeekForward(Offset: Int64; const Origin: TSeekOrigin; const Pos: Int64);
begin
  if (Origin = soEnd) or (Offset < 0) or ((Origin = soBeginning) and (Offset < Pos)) then
    InvalidSeek
  else if Origin = soBeginning then Discard(Offset-Pos)
  else Discard(Offset)
end;
function TStream.GetPosition: Int64;
begin Result := Seek(0,soCurrent) end;
procedure TStream.SetPosition(const V: Int64);
begin Seek(V,soBeginning) end;
function TStream.GetSize: Int64;
var Old: Int64;
begin
  Old := GetPosition;
  Result := Seek(0,soEnd);
  SetPosition(Old)
end;
procedure TStream.SetSize64(const NewSize: Int64);
begin SetSize(NewSize) end;
procedure TStream.SetSize(const NewSize: Int64);
begin
  if (NewSize < Low(LongInt)) or (NewSize > High(LongInt)) then
    raise ERangeError.Create('Stream size out of range');
  SetSize(LongInt(NewSize))
end;
{ FPC ignores size changes on streams without a resize implementation. }
procedure TStream.SetSize(NewSize: LongInt);
begin end;

{ Descendants may implement either Seek signature. Break the fallback
  cycle when neither is implemented. }
function TStream.Seek(Offset: LongInt; Origin: Word): LongInt;
begin
  if FRedirectingSeek then raise EStreamError.Create('Cannot seek stream');
  FRedirectingSeek := True;
  try Result := Seek(Int64(Offset),TSeekOrigin(Origin))
  finally FRedirectingSeek := False end
end;
function TStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
begin
  if (Offset < Low(LongInt)) or (Offset > High(LongInt)) then raise ERangeError.Create('Seek offset out of range');
  Result := Seek(LongInt(Offset),Word(Origin))
end;
function TStream.Read(var Buffer; Count: Integer): Integer;
begin raise EReadError.Create('Cannot read stream') end;
function TStream.Write(const Buffer; Count: Integer): Integer;
begin raise EWriteError.Create('Cannot write stream') end;

procedure CheckBuffer(const Buffer: TBytes; Offset, Count: NativeInt);
begin
  if (Offset < 0) or (Count < 0) or (Offset > Length(Buffer)) or (Count > Length(Buffer)-Offset) then
    raise EStreamError.Create('Invalid stream buffer range')
end;
function TStream.Read(var Buffer: TBytes; Count: Integer): Integer;
begin Result := Read(Buffer,0,Count) end;
function TStream.Read(Buffer: TBytes; Offset, Count: Integer): Integer;
begin
  CheckBuffer(Buffer,Offset,Count);
  if Count = 0 then Exit(0);
  Result := Read(Buffer[Offset],Count)
end;
function TStream.Write(const Buffer: TBytes; Count: Integer): Integer;
begin Result := Write(Buffer,0,Count) end;
function TStream.Write(const Buffer: TBytes; Offset, Count: Integer): Integer;
begin
  CheckBuffer(Buffer,Offset,Count);
  if Count = 0 then Exit(0);
  Result := Write(Buffer[Offset],Count)
end;
procedure TStream.ReadBuffer(var Buffer; Count: NativeInt);
var P: PByte; Chunk, N: Integer;
begin
  P := @Buffer;
  while Count > 0 do begin
    Chunk := High(Integer);
    if Count < Chunk then Chunk := Count;
    N := Read(P^,Chunk);
    if N <= 0 then raise EReadError.Create('Stream read error');
    Inc(P,N);
    Dec(Count,N)
  end
end;
procedure TStream.ReadBuffer(var Buffer: TBytes; Count: NativeInt);
begin ReadBuffer(Buffer,0,Count) end;
procedure TStream.ReadBuffer(var Buffer: TBytes; Offset, Count: NativeInt);
begin
  CheckBuffer(Buffer,Offset,Count);
  if Count > 0 then ReadBuffer(Buffer[Offset],Count)
end;
procedure TStream.WriteBuffer(const Buffer; Count: NativeInt);
var P: PByte; Chunk, N: Integer;
begin
  P := @Buffer;
  while Count > 0 do begin
    Chunk := High(Integer);
    if Count < Chunk then Chunk := Count;
    N := Write(P^,Chunk);
    if N <= 0 then raise EWriteError.Create('Stream write error');
    Inc(P,N);
    Dec(Count,N)
  end
end;
procedure TStream.WriteBuffer(const Buffer: TBytes; Count: NativeInt);
begin WriteBuffer(Buffer,0,Count) end;
procedure TStream.WriteBuffer(const Buffer: TBytes; Offset, Count: NativeInt);
begin
  CheckBuffer(Buffer,Offset,Count);
  if Count > 0 then WriteBuffer(Buffer[Offset],Count)
end;
function TStream.ReadAnsiString: AnsiString;
var N: Integer;
begin
  ReadBuffer(N,SizeOf(N));
  if N < 0 then raise EReadError.Create('Invalid string length');
  SetLength(Result,N);
  if N > 0 then ReadBuffer(Result[1],N)
end;
procedure TStream.WriteAnsiString(const S: AnsiString);
var N: Integer;
begin
  if Length(S) > High(Integer) then raise EWriteError.Create('String too large');
  N := Length(S);
  WriteBuffer(N,SizeOf(N));
  if N > 0 then WriteBuffer(S[1],N)
end;
function TStream.ReadByte: Byte;
begin ReadBuffer(Result,1) end;
function TStream.ReadWord: Word;
begin ReadBuffer(Result,SizeOf(Result)) end;
function TStream.ReadDWord: DWord;
begin ReadBuffer(Result,SizeOf(Result)) end;
function TStream.ReadQWord: QWord;
begin ReadBuffer(Result,SizeOf(Result)) end;
procedure TStream.WriteByte(B: Byte);
begin WriteBuffer(B,1) end;
procedure TStream.WriteWord(V: Word);
begin WriteBuffer(V,SizeOf(V)) end;
procedure TStream.WriteDWord(V: DWord);
begin WriteBuffer(V,SizeOf(V)) end;
procedure TStream.WriteQWord(V: QWord);
begin WriteBuffer(V,SizeOf(V)) end;
function TStream.CopyFrom(Source: TStream; Count: Int64): Int64;
var Buffer: array[0..8191] of Byte; Chunk: Integer;
begin
  if Count = 0 then begin Source.Position := 0; Count := Source.Size end;
  Result := 0;
  while Count > 0 do begin
    Chunk := SizeOf(Buffer);
    if Count < Chunk then Chunk := Count;
    Source.ReadBuffer(Buffer,Chunk);
    WriteBuffer(Buffer,Chunk);
    Inc(Result,Chunk);
    Dec(Count,Chunk)
  end
end;
destructor TProxyAggregateStream.Destroy;
begin Clear; inherited Destroy end;
function TProxyAggregateStream.GetCount: Integer;
begin Result := Length(FParts) end;
function TProxyAggregateStream.GetPosition: Int64;
begin Result := FPosition end;
function TProxyAggregateStream.GetSize: Int64;
begin if Count = 0 then Result := 0 else Result := FParts[High(FParts)].Limit end;
function TProxyAggregateStream.GetStream(Index: Integer): TStream;
begin
  if Cardinal(Index) >= Cardinal(Count) then ListIndexError;
  Result := FParts[Index].Stream
end;
function TProxyAggregateStream.GetOwned(Index: Integer): Boolean;
begin
  if Cardinal(Index) >= Cardinal(Count) then ListIndexError;
  Result := FParts[Index].Owned
end;
procedure TProxyAggregateStream.SetOwned(Index: Integer; const Value: Boolean);
begin
  if Cardinal(Index) >= Cardinal(Count) then ListIndexError;
  FParts[Index].Owned := Value
end;
function TProxyAggregateStream.AddStream(AStream: TStream; AOwnsStream: Boolean): Integer;
var N: Int64;
begin
  N := AStream.Size;
  if (N < 0) or (N > High(Int64)-Size) then raise EStreamError.Create('Invalid aggregate stream size');
  Inc(N,Size);
  AStream.Position := 0;
  Result := Count;
  SetLength(FParts,Result+1);
  FParts[Result].Limit := N;
  FParts[Result].Stream := AStream;
  FParts[Result].Owned := AOwnsStream
end;
procedure TProxyAggregateStream.RemoveStream(AStream: TStream);
var I: Integer;
begin
  for I := 0 to Count-1 do
    if FParts[I].Stream = AStream then begin RemoveStream(I); Exit end
end;
procedure TProxyAggregateStream.RemoveStream(Index: Integer);
var Part: TPart; N: Int64; I: Integer;
begin
  if Cardinal(Index) >= Cardinal(Count) then ListIndexError;
  Part := FParts[Index];
  N := Part.Limit;
  if Index > 0 then Dec(N,FParts[Index-1].Limit);
  Delete(FParts,Index,1);
  for I := Index to Count-1 do Dec(FParts[I].Limit,N);
  FPosition := 0;
  FIndex := -1;
  if Part.Owned then Part.Stream.Free
end;
procedure TProxyAggregateStream.Clear;
var I: Integer;
begin
  for I := High(FParts) downto 0 do
    if FParts[I].Owned then FParts[I].Stream.Free;
  FParts := nil;
  FPosition := 0;
  FIndex := 0
end;
function TProxyAggregateStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
var Base: Int64;
begin
  case Origin of
    soCurrent: Base := FPosition;
    soEnd: Base := Size
  else Base := 0 end;
  if Offset < -Base then Result := 0
  else if Offset >= Size-Base then Result := Size
  else Result := Base+Offset;
  if Result <> FPosition then FIndex := -1;
  FPosition := Result
end;
procedure TProxyAggregateStream.SyncPosition;
var L,H,M: Integer; Offset: Int64;
begin
  // Each limit is the first position after a part. Equal limits skip empty streams.
  L := 0;
  H := Count;
  while L < H do begin
    M := L+(H-L) div 2;
    if FParts[M].Limit <= FPosition then L := M+1 else H := M
  end;
  if L < Count then begin
    Offset := FPosition;
    if L > 0 then Dec(Offset,FParts[L-1].Limit);
    FParts[L].Stream.Position := Offset
  end;
  FIndex := L
end;
function TProxyAggregateStream.Read(var Buffer; Count: LongInt): LongInt;
var N: LongInt; Left: Int64; Data: PByte;
begin
  Data := @Buffer;
  Result := 0;
  while (Result < Count) and (FPosition < Size) do begin
    if (FIndex < 0) or (FParts[FIndex].Limit <= FPosition) then SyncPosition;
    Left := FParts[FIndex].Limit-FPosition;
    N := Count-Result;
    if Left < N then N := Left;
    N := FParts[FIndex].Stream.Read(Data[Result],N);
    if N <= 0 then Break;
    Inc(Result,N);
    Inc(FPosition,N)
  end
end;
function TProxyAggregateStream.Write(const Buffer; Count: LongInt): LongInt;
begin raise EStreamError.Create('Cannot write to a read-only aggregate stream') end;

constructor TOwnerStream.Create(ASource: TStream);
begin inherited Create; FSource := ASource end;
destructor TOwnerStream.Destroy;
begin if FOwner then FreeAndNil(FSource); inherited Destroy end;
constructor THandleStream.Create(AHandle: THandle);
begin inherited Create; FHandle := AHandle end;
procedure THandleStream.SetSize(const NewSize: Int64);
begin
  if not FileTruncate(FHandle,NewSize) then raise EInOutError.Create('Cannot resize file');
  Position := NewSize
end;
function THandleStream.Read(var Buffer; Count: Integer): Integer;
begin
  Result := FileRead(FHandle,Buffer,Count);
  if Result < 0 then Result := 0
end;
function THandleStream.Write(const Buffer; Count: Integer): Integer;
begin
  Result := FileWrite(FHandle,Buffer,Count);
  if Result < 0 then Result := 0
end;
function THandleStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
begin Result := FileSeek(FHandle,Offset,Ord(Origin)) end;
constructor TFileStream.Create(const FileName: string; Mode: Integer; Rights: Cardinal);
begin
  inherited Create(-1);
  if (Mode and fmCreate) = fmCreate then begin
    FHandle := FileCreate(FileName,Mode and $70,Rights);
    if FHandle < 0 then raise EFCreateError.CreateFmt(SFCreateError,[FileName])
  end else begin
    FHandle := FileOpen(FileName,Mode);
    if FHandle < 0 then raise EFOpenError.CreateFmt(SFOpenError,[FileName])
  end
end;
function TFileStream.Flush: Boolean;
begin Result := FileFlush(FHandle) end;
destructor TFileStream.Destroy;
begin
  if FHandle >= 0 then FileClose(FHandle);
  inherited Destroy
end;
function TCustomMemoryStream.GetPosition: Int64;
begin Result := FPosition end;
function TCustomMemoryStream.GetSize: Int64;
begin Result := FSize end;
procedure TCustomMemoryStream.SetPointer(P: Pointer; ASize: PtrInt);
begin FMemory := P; FSize := ASize end;
function TCustomMemoryStream.Read(var Buffer; Count: Integer): Integer;
begin
  if (Count <= 0) or (FPosition < 0) or (FPosition >= FSize) then Exit(0);
  if Count > FSize-FPosition then Count := FSize-FPosition;
  Move(PByte(FMemory)[FPosition],Buffer,Count);
  Inc(FPosition,Count);
  Result := Count
end;
function TCustomMemoryStream.Seek(const Offset: Int64; Origin: TSeekOrigin): Int64;
begin
  case Origin of
    soBeginning: FPosition := Offset;
    soCurrent: Inc(FPosition,Offset);
    soEnd: FPosition := FSize + Offset
  end;
  if FSizeBoundsSeek and (FPosition > FSize) then FPosition := FSize;
  Result := FPosition
end;
procedure TCustomMemoryStream.SaveToStream(Stream: TStream);
begin if FSize > 0 then Stream.WriteBuffer(FMemory^,FSize) end;
procedure TCustomMemoryStream.SaveToFile(const FileName: string);
var F: TFileStream;
begin
  F := TFileStream.Create(FileName,fmCreate);
  try SaveToStream(F) finally F.Free end
end;
function ResourceType(Kind: PAnsiChar): string; overload;
begin
  if PtrUInt(Kind) < 65536 then Result := '#' + IntToStr(PtrUInt(Kind))
  else Result := Kind
end;
function ResourceType(Kind: PWideChar): string; overload;
begin
  if PtrUInt(Kind) < 65536 then Result := '#' + IntToStr(PtrUInt(Kind))
  else Result := Kind
end;
procedure TResourceStream.Initialize(Instance: TFPResourceHMODULE; const AName, AType: string; Numeric: Boolean);
var Handle: TFPResourceHandle;
begin
  if Numeric then Handle := FindResource(Instance,'#' + AName,AType)
  else Handle := FindResource(Instance,AName,AType);
  if Handle = 0 then raise EResNotFound.CreateFmt('Resource "%s" not found',[AName]);
  SetPointer(LockResource(LoadResource(Instance,Handle)),SizeOfResource(Instance,Handle))
end;
constructor TResourceStream.Create(Instance: TFPResourceHMODULE; const ResName: string; ResType: PAnsiChar);
begin inherited Create; Initialize(Instance,ResName,ResourceType(ResType),False) end;
constructor TResourceStream.Create(Instance: TFPResourceHMODULE; const ResName: string; ResType: PWideChar);
begin inherited Create; Initialize(Instance,ResName,ResourceType(ResType),False) end;
constructor TResourceStream.CreateFromID(Instance: TFPResourceHMODULE; ResID: Integer; ResType: PAnsiChar);
begin inherited Create; Initialize(Instance,IntToStr(ResID),ResourceType(ResType),True) end;
constructor TResourceStream.CreateFromID(Instance: TFPResourceHMODULE; ResID: Integer; ResType: PWideChar);
begin inherited Create; Initialize(Instance,IntToStr(ResID),ResourceType(ResType),True) end;
function TResourceStream.Write(const Buffer; Count: Integer): Integer;
begin raise EStreamError.Create('Writing to TResourceStream is not supported') end;
procedure TResourceStream.SetSize(const NewSize: Int64);
begin
  { Read-only streams keep their original size. }
  if (NewSize < Low(LongInt)) or (NewSize > High(LongInt)) then raise ERangeError.Create('Range check error')
end;
procedure TMemoryStream.Resize(NewSize: Int64);
var Capacity, Growth: PtrInt;
begin
  if (NewSize < 0) or (NewSize > High(PtrInt)-4095) then raise EStreamError.Create('Invalid stream size');
  Capacity := NewSize;
  Growth := Length(FData) div 4;
  if (NewSize > Length(FData)) and (NewSize-Length(FData) < Growth) and
     (Length(FData) <= High(PtrInt)-4095-Growth) then Capacity := Length(FData)+Growth;
  Capacity := (Capacity+4095) and not PtrInt(4095);
  if Capacity <> Length(FData) then SetLength(FData,Capacity);
  SetPointer(Pointer(FData),NewSize)
end;
procedure TMemoryStream.SetSize(const NewSize: Int64);
begin
  Resize(NewSize);
  if FPosition > FSize then FPosition := FSize
end;
function TMemoryStream.Write(const Buffer; Count: Integer): Integer;
var KeepAlive: TBytes;
begin
  if (Count <= 0) or (FPosition < 0) then Exit(0);
  if FPosition > High(PtrInt)-Count then raise EWriteError.Create('Stream too large');
  if FPosition+Count > Length(FData) then begin
    { Buffer may point into the storage replaced during growth. }
    KeepAlive := FData;
    Resize(FPosition+Count)
  end else if FPosition+Count > FSize then FSize := FPosition+Count;
  Move(Buffer,FData[FPosition],Count);
  Inc(FPosition,Count);
  Result := Count
end;
procedure TMemoryStream.Clear;
begin Resize(0); FPosition := 0 end;
procedure TMemoryStream.LoadFromStream(Stream: TStream);
begin
  Stream.Position := 0;
  SetSize(Stream.Size);
  if FSize > 0 then Stream.ReadBuffer(FData[0],FSize)
end;
procedure TMemoryStream.LoadFromFile(const FileName: string);
var F: TFileStream;
begin
  F := TFileStream.Create(FileName,fmOpenRead or fmShareDenyWrite);
  try LoadFromStream(F) finally F.Free end
end;
constructor TBytesStream.Create(const ABytes: TBytes);
begin
  inherited Create;
  FData := ABytes;
  SetPointer(Pointer(FData),Length(FData))
end;
constructor TStringStream.Create;
begin inherited Create; FEncoding := TEncoding.Default end;
constructor TStringStream.Create(const ABytes: TBytes);
begin inherited Create(ABytes); FEncoding := TEncoding.Default end;
constructor TStringStream.Create(const S: AnsiString);
begin Create(S,TEncoding.Default,False) end;
constructor TStringStream.Create(const S: UnicodeString);
begin Create(S,TEncoding.Unicode,False) end;
constructor TStringStream.Create(const S: AnsiString; AEncoding: TEncoding; AOwnsEncoding: Boolean);
begin
  if AEncoding = nil then raise EEncodingError.Create('Missing encoding');
  FEncoding := AEncoding;
  FOwnsEncoding := AOwnsEncoding and not TEncoding.IsStandardEncoding(AEncoding);
  inherited Create(AEncoding.GetAnsiBytes(S))
end;
constructor TStringStream.Create(const S: UnicodeString; AEncoding: TEncoding; AOwnsEncoding: Boolean);
begin
  if AEncoding = nil then raise EEncodingError.Create('Missing encoding');
  FEncoding := AEncoding;
  FOwnsEncoding := AOwnsEncoding and not TEncoding.IsStandardEncoding(AEncoding);
  inherited Create(AEncoding.GetBytes(S))
end;
constructor TStringStream.Create(const S: AnsiString; ACodePage: Integer);
begin Create(S,TEncoding.GetEncoding(ACodePage),True) end;
constructor TStringStream.Create(const S: UnicodeString; ACodePage: Integer);
begin Create(S,TEncoding.GetEncoding(ACodePage),True) end;
constructor TStringStream.CreateRaw(const S: RawByteString);
var Data: TBytes;
begin
  if (StringCodePage(S)=0) or (StringCodePage(S)=DefaultSystemCodePage) then FEncoding := TEncoding.Default
  else begin FEncoding := TEncoding.GetEncoding(StringCodePage(S)); FOwnsEncoding := True end;
  SetLength(Data,Length(S));
  if Length(S) > 0 then Move(S[1],Data[0],Length(S));
  inherited Create(Data)
end;
destructor TStringStream.Destroy;
begin if FOwnsEncoding then FEncoding.Free; inherited Destroy end;
function TStringStream.GetDataString: AnsiString;
begin Result := FEncoding.GetAnsiString(FData,0,FSize) end;
function TStringStream.GetUnicodeDataString: UnicodeString;
begin Result := FEncoding.GetString(FData,0,FSize) end;
function TStringStream.Available(Count: Integer): Integer;
begin
  if (Count <= 0) or (FPosition < 0) or (FPosition >= FSize) then Exit(0);
  if Count > FSize-FPosition then Count := FSize-FPosition;
  Result := Count
end;
function TStringStream.ReadString(Count: Integer): string;
begin Result := ReadAnsiString(Count) end;
function TStringStream.ReadAnsiString(Count: Integer): AnsiString;
begin
  Count := Available(Count);
  if Count = 0 then Exit('');
  Result := FEncoding.GetAnsiString(FData,FPosition,Count);
  Inc(FPosition,Count)
end;
function TStringStream.ReadUnicodeString(Count: Integer): UnicodeString;
begin
  Count := Available(Count);
  if Count = 0 then Exit('');
  Result := FEncoding.GetString(FData,FPosition,Count);
  Inc(FPosition,Count)
end;
procedure TStringStream.WriteString(const S: string);
begin WriteAnsiString(S) end;
procedure TStringStream.WriteAnsiString(const S: AnsiString);
var B: TBytes;
begin B := FEncoding.GetAnsiBytes(S); WriteBuffer(B,Length(B)) end;
procedure TStringStream.WriteUnicodeString(const S: UnicodeString);
var B: TBytes;
begin B := FEncoding.GetBytes(S); WriteBuffer(B,Length(B)) end;
constructor TStrings.Create;
begin
  inherited Create;
  FNameValueSeparator := '=';
  FDelimiter := ',';
  FQuoteChar := '"';
  FLineBreak := LineEnding;
  FLineBreakStyle := DefaultTextLineBreakStyle;
  FOptions := [soTrailingLineBreak,soUseLocale,soPreserveBOM]
end;
function TStrings.GetOption(Option: TStringsOption): Boolean;
begin Result := Option in FOptions end;
procedure TStrings.SetOption(Option: TStringsOption; Value: Boolean);
begin
  if Value then Include(FOptions,Option) else Exclude(FOptions,Option)
end;
{ Standard encodings are shared. Keep our own copy of any caller-owned
  encoding so a string list can outlive the stream or caller. }
procedure StoreEncoding(var Dest: TEncoding; Source: TEncoding);
begin
  if Dest = Source then Exit;
  if (Source <> nil) and not TEncoding.IsStandardEncoding(Source) then Source := Source.Clone;
  if (Dest <> nil) and not TEncoding.IsStandardEncoding(Dest) then Dest.Free;
  Dest := Source
end;
destructor TStrings.Destroy;
begin
  StoreEncoding(FEncoding,nil);
  StoreEncoding(FDefaultEncoding,nil);
  inherited Destroy
end;
function TStrings.GetDefaultEncoding: TEncoding;
begin
  if FDefaultEncoding = nil then Result := TEncoding.Default else Result := FDefaultEncoding
end;
procedure TStrings.SetDefaultEncoding(Value: TEncoding);
begin StoreEncoding(FDefaultEncoding,Value) end;
function TStrings.GetEnumerator: TStringsEnumerator;
begin
  Result := TStringsEnumerator.Create;
  Result.Items := Self;
  Result.Index := -1
end;
function TStringsEnumerator.MoveNext: Boolean;
begin Inc(Index); Result := Index < Items.Count end;
function TStringsEnumerator.Current: string;
begin Result := Items[Index] end;
procedure TStrings.BeginUpdate;
begin
  if FUpdateCount = 0 then SetUpdateState(True);
  Inc(FUpdateCount)
end;
procedure TStrings.EndUpdate;
begin
  if FUpdateCount > 0 then Dec(FUpdateCount);
  if FUpdateCount = 0 then SetUpdateState(False)
end;
function TStrings.Add(const Value: string): Integer;
begin Result := DoAddObject(Value,nil) end;
function TStrings.Add(const Fmt: string; const Args: array of const): Integer;
begin Result := Add(Format(Fmt,Args)) end;
function TStrings.AddObject(const Value: string; Obj: TObject): Integer;
begin Result := DoAddObject(Value,Obj) end;
function TStrings.AddObject(const Fmt: string; const Args: array of const; Obj: TObject): Integer;
begin Result := AddObject(Format(Fmt,Args),Obj) end;
function TStrings.AddPair(const Name, Value: string; Obj: TObject): TStrings;
begin
  AddObject(Name+FNameValueSeparator+Value,Obj);
  Result := Self
end;
procedure TStrings.AddStrings(Source: TStrings; ClearFirst: Boolean);
var I,N: Integer;
begin
  BeginUpdate;
  try
    if ClearFirst then Clear;
    N := Source.Count;
    if Count+N > Capacity then Capacity := Count+N;
    for I := 0 to N-1 do AddObject(Source[I],Source.Objects[I])
  finally EndUpdate end
end;
procedure TStrings.AddStrings(const Source: array of string; ClearFirst: Boolean);
var I: Integer;
begin
  BeginUpdate;
  try
    if ClearFirst then Clear;
    if Count+Length(Source) > Capacity then Capacity := Count+Length(Source);
    for I := 0 to High(Source) do Add(Source[I])
  finally EndUpdate end
end;
procedure TStrings.SetStrings(Source: TStrings);
begin AddStrings(Source,True) end;
procedure TStrings.SetStrings(const Source: array of string);
begin AddStrings(Source,True) end;
procedure TStrings.Append(const Value: string);
begin Add(Value) end;
procedure TStrings.Assign(Source: TPersistent);
var Items: TStrings;
begin
  if not (Source is TStrings) then begin
    inherited Assign(Source);
    Exit
  end;
  Items := TStrings(Source);
  BeginUpdate;
  try
    Clear;
    FNameValueSeparator := Items.FNameValueSeparator;
    FDelimiter := Items.FDelimiter;
    FQuoteChar := Items.FQuoteChar;
    StrictDelimiter := Items.StrictDelimiter;
    FLineBreak := Items.FLineBreak;
    FLineBreakStyle := Items.FLineBreakStyle;
    TrailingLineBreak := Items.TrailingLineBreak;
    AddStrings(Items)
  finally EndUpdate end
end;
function TStrings.Equals(Other: TStrings): Boolean;
var I: Integer;
begin
  if (Other = nil) or (Count <> Other.Count) then Exit(False);
  for I := 0 to Count-1 do if Get(I) <> Other[I] then Exit(False);
  Result := True
end;
procedure TStrings.InsertObject(Index: Integer; const Value: string; Obj: TObject);
begin
  BeginUpdate;
  try
    Insert(Index,Value);
    PutObject(Index,Obj)
  finally EndUpdate end
end;
procedure TStrings.Move(CurIndex,NewIndex: Integer);
var S: string; Obj: TObject;
begin
  if CurIndex = NewIndex then Exit;
  BeginUpdate;
  try
    Obj := GetObject(CurIndex);
    S := Get(CurIndex);
    PutObject(CurIndex,nil);
    Delete(CurIndex);
    InsertObject(NewIndex,S,Obj)
  finally EndUpdate end
end;
function TStrings.Pop: string;
begin
  if Count = 0 then Exit('');
  Result := Get(Count-1);
  Delete(Count-1)
end;
function TStrings.Shift: string;
begin
  if Count = 0 then Exit('');
  Result := Get(0);
  Delete(0)
end;
function TStrings.DoCompareText(const A,B: string): PtrInt;
begin
  if UseLocale then Result := AnsiCompareText(A,B) else Result := CompareText(A,B)
end;
function TStrings.IndexOf(const Value: string): Integer;
begin Result := IndexOf(Value,0) end;
function TStrings.IndexOf(const Value: string; Start: Integer): Integer;
var I: Integer;
begin
  if Start < 0 then Inc(Start,Count);
  if Start < 0 then Start := 0;
  for I := Start to Count-1 do if DoCompareText(Get(I),Value) = 0 then Exit(I);
  Result := -1
end;
function TStrings.LastIndexOf(const Value: string; Start: Integer): Integer;
var I: Integer;
begin
  if Start < 0 then Inc(Start,Count);
  if Start < 0 then Start := 0;
  if Start >= Count then Start := Count-1;
  for I := Start downto 0 do if DoCompareText(Get(I),Value) = 0 then Exit(I);
  Result := -1
end;
function TStrings.IndexOfName(const Name: string): Integer;
var I,P: Integer; S: string;
begin
  for I := 0 to Count-1 do begin
    S := Get(I);
    P := Pos(FNameValueSeparator,S);
    if (P > 0) and (DoCompareText(Name,Copy(S,1,P-1)) = 0) then Exit(I)
  end;
  Result := -1
end;
function TStrings.IndexOfObject(Obj: TObject): Integer;
var I: Integer;
begin
  for I := 0 to Count-1 do if GetObject(I) = Obj then Exit(I);
  Result := -1
end;
function TStrings.Contains(const Value: string): Boolean;
begin Result := IndexOf(Value) >= 0 end;
function TStrings.ContainsName(const Name: string): Boolean;
begin Result := IndexOfName(Name) >= 0 end;
function TStrings.ContainsObject(Obj: TObject): Boolean;
begin Result := IndexOfObject(Obj) >= 0 end;
function TStrings.ExtractName(const Value: string): string;
begin Result := Copy(Value,1,Pos(FNameValueSeparator,Value)-1) end;
procedure TStrings.GetNameValue(Index: Integer; out Name,Value: string);
var P: SizeInt;
begin
  Value := Get(Index);
  P := Pos(FNameValueSeparator,Value);
  if P > 0 then begin
    Name := Copy(Value,1,P-1);
    Value := Copy(Value,P+1,Length(Value))
  end else begin
    Name := '';
    case FMissingSeparator of
      mnvaName: begin Name := Value; Value := '' end;
      mnvaEmpty: Value := '';
      mnvaError: raise EStringListError.Create('No name=value pair at position '+IntToStr(Index))
    end
  end
end;
function TStrings.GetName(Index: Integer): string;
var Value: string;
begin GetNameValue(Index,Result,Value) end;
function TStrings.GetValueFromIndex(Index: Integer): string;
var Name: string;
begin GetNameValue(Index,Name,Result) end;
procedure TStrings.SetValueFromIndex(Index: Integer; const Value: string);
begin
  if Value = '' then Delete(Index)
  else begin
    if Index < 0 then Index := Add('');
    Put(Index,GetName(Index)+FNameValueSeparator+Value)
  end
end;
function TStrings.GetValue(const Name: string): string;
var I: Integer;
begin
  I := IndexOfName(Name);
  if I < 0 then Exit('');
  Result := GetValueFromIndex(I)
end;
procedure TStrings.SetValue(const Name, Value: string);
var I: Integer;
begin
  I := IndexOfName(Name);
  if Value = '' then begin
    if I >= 0 then Delete(I)
  end else if I >= 0 then Put(I,Name+FNameValueSeparator+Value)
  else Add(Name+FNameValueSeparator+Value)
end;
function TStrings.ToStringArray: TStringDynArray;
begin Result := ToStringArray(0,Count-1) end;
function TStrings.ToStringArray(First,Last: Integer): TStringDynArray;
var I: Integer;
begin
  if First > Last then Exit(nil);
  SetLength(Result,Last-First+1);
  for I := First to Last do Result[I-First] := Get(I)
end;
function TStrings.ToObjectArray: TObjectDynArray;
begin Result := ToObjectArray(0,Count-1) end;
function TStrings.ToObjectArray(First,Last: Integer): TObjectDynArray;
var I: Integer;
begin
  if First > Last then Exit(nil);
  SetLength(Result,Last-First+1);
  for I := First to Last do Result[I-First] := GetObject(I)
end;
function TStrings.GetSkipLastLineBreak: Boolean;
begin Result := not TrailingLineBreak end;
procedure TStrings.SetSkipLastLineBreak(Value: Boolean);
begin TrailingLineBreak := not Value end;
function TStrings.Join(const Sep: string; Quote: Char; Strict,Trailing: Boolean): string;
var I,N: Integer; S: string; J,P,Total: SizeInt; Quoted: array of Boolean; Items: TStringDynArray;
begin
  N := Count;
  if N = 0 then Exit('');
  { Snapshot each virtual getter once. Both passes must use the same bytes. }
  Items := ToStringArray(0,N-1);
  Total := (N-1)*Length(Sep);
  if Trailing then Inc(Total,Length(Sep));
  if Quote <> #0 then SetLength(Quoted,N);
  for I := 0 to N-1 do begin
    S := Items[I];
    Inc(Total,Length(S));
    if Quote <> #0 then begin
      Quoted[I] := FAlwaysQuote or ((N = 1) and (S = ''));
      for J := 1 to Length(S) do
        if S[J] = Quote then begin Quoted[I] := True; Inc(Total) end
        else if (S[J] = Sep[1]) or (not Strict and (Ord(S[J]) <= 32)) then Quoted[I] := True;
      if Quoted[I] then Inc(Total,2)
    end
  end;
  SetLength(Result,Total);
  P := 1;
  for I := 0 to N-1 do begin
    S := Items[I];
    if (Quote <> #0) and Quoted[I] then begin
      Result[P] := Quote; Inc(P);
      for J := 1 to Length(S) do begin
        Result[P] := S[J]; Inc(P);
        if S[J] = Quote then begin Result[P] := Quote; Inc(P) end
      end;
      Result[P] := Quote; Inc(P)
    end else if S <> '' then begin
      System.Move(S[1],Result[P],Length(S));
      Inc(P,Length(S))
    end;
    if ((I < N-1) or Trailing) and (Sep <> '') then begin
      System.Move(Sep[1],Result[P],Length(Sep));
      Inc(P,Length(Sep))
    end
  end
end;
function TStrings.GetTextStr: string;
var Sep: string;
begin
  Sep := FLineBreak;
  if Sep = LineEnding then
    case FLineBreakStyle of
      tlbsLF: Sep := #10;
      tlbsCRLF: Sep := #13#10;
      tlbsCR: Sep := #13
    end;
  Result := Join(Sep,#0,True,TrailingLineBreak)
end;
procedure TStrings.SetTextStr(const Value: string);
begin ReadLines(Value,True) end;
procedure TStrings.AddText(const Value: string);
begin ReadLines(Value,False) end;
procedure TStrings.ReadLines(const Value: string; Replace: Boolean);
var I,Start,N: SizeInt;
begin
  BeginUpdate;
  try
    if Replace then Clear;
    I := 1;
    N := Length(Value);
    while I <= N do begin
      Start := I;
      if FLineBreak = LineEnding then begin
        while (I <= N) and (Value[I] <> #10) and (Value[I] <> #13) do Inc(I);
        Add(Copy(Value,Start,I-Start));
        if (I <= N) and (Value[I] = #13) then Inc(I);
        if (I <= N) and (Value[I] = #10) then Inc(I)
      end else begin
        I := Pos(FLineBreak,Value,Start);
        if I = 0 then begin Add(Copy(Value,Start,N)); Break end;
        Add(Copy(Value,Start,I-Start));
        Inc(I,Length(FLineBreak))
      end
    end
  finally EndUpdate end
end;
function TStrings.GetDelimitedText: string;
begin Result := Join(FDelimiter,FQuoteChar,StrictDelimiter,False) end;
procedure TStrings.SetDelimitedText(const Value: string);
begin ReadDelimited(Value,FDelimiter,FQuoteChar,StrictDelimiter,True) end;
procedure TStrings.AddDelimitedText(const Value: string);
begin ReadDelimited(Value,FDelimiter,FQuoteChar,StrictDelimiter,False) end;
procedure TStrings.AddDelimitedText(const Value: string; Sep: Char; Strict: Boolean);
begin ReadDelimited(Value,Sep,FQuoteChar,Strict,False) end;
function TStrings.GetCommaText: string;
begin Result := Join(',','"',False,False) end;
procedure TStrings.SetCommaText(const Value: string);
begin ReadDelimited(Value,',','"',StrictDelimiter,True) end;
procedure TStrings.AddCommaText(const Value: string);
begin ReadDelimited(Value,',','"',StrictDelimiter,False) end;
procedure TStrings.ReadDelimited(const Value: string; Sep, Quote: Char; Strict, Replace: Boolean);
var I,N,Start,J,K,Escapes: SizeInt; First: Boolean; S: string;
begin
  BeginUpdate;
  try
    if Replace then Clear;
    I := 1;
    N := Length(Value);
    First := True;
    while I <= N do begin
      if not First and (Value[I] = Sep) then Inc(I);
      if not Strict then while (I <= N) and (Ord(Value[I]) <= 32) do Inc(I);
      if I > N then begin
        if not First then Add('');
        Break
      end;
      if (Quote <> #0) and (Value[I] = Quote) then begin
        Inc(I);
        Start := I;
        Escapes := 0;
        while I <= N do begin
          if Value[I] = Quote then begin
            if (I = N) or (Value[I+1] <> Quote) then Break;
            Inc(Escapes);
            Inc(I)
          end;
          Inc(I)
        end;
        if Escapes = 0 then Add(Copy(Value,Start,I-Start))
        else begin
          SetLength(S,I-Start-Escapes);
          J := Start;
          for K := 1 to Length(S) do begin
            S[K] := Value[J];
            if Value[J] = Quote then Inc(J);
            Inc(J)
          end;
          Add(S)
        end;
        Inc(I)
      end else begin
        Start := I;
        while (I <= N) and (Value[I] <> Sep) and (Strict or (Ord(Value[I]) > 32)) do Inc(I);
        Add(Copy(Value,Start,I-Start))
      end;
      if not Strict then while (I <= N) and (Ord(Value[I]) <= 32) do Inc(I);
      First := False
    end
  finally EndUpdate end
end;
constructor TStringList.Create;
begin inherited Create end;
constructor TStringList.Create(AOwnsObjects: Boolean);
begin inherited Create; FOwnsObjects := AOwnsObjects end;
destructor TStringList.Destroy;
begin Truncate(0); inherited Destroy end;
procedure TStringList.Changing;
begin
  if (FUpdateCount = 0) and Assigned(FOnChanging) then FOnChanging(Self)
end;
procedure TStringList.Changed;
begin
  if (FUpdateCount = 0) and Assigned(FOnChange) then FOnChange(Self)
end;
procedure TStringList.SetUpdateState(Updating: Boolean);
begin if Updating then Changing else Changed end;
procedure TStringList.CheckIndex(Index: Integer);
begin
  if (Index < 0) or (Index >= FCount) then
    raise EStringListError.Create('List index ('+IntToStr(Index)+') out of bounds')
end;
function TStringList.Get(Index: Integer): string;
begin CheckIndex(Index); Result := FItems[Index].FString end;
procedure TStringList.Put(Index: Integer; const Value: string);
begin
  if Sorted then raise EStringListError.Create('Operation not allowed on sorted list');
  CheckIndex(Index);
  Changing;
  FItems[Index].FString := Value;
  Changed
end;
function TStringList.GetObject(Index: Integer): TObject;
begin CheckIndex(Index); Result := FItems[Index].FObject end;
procedure TStringList.PutObject(Index: Integer; Obj: TObject);
begin
  CheckIndex(Index);
  Changing;
  FItems[Index].FObject := Obj;
  Changed
end;
function TStringList.GetCount: Integer;
begin Result := FCount end;
function TStringList.GetCapacity: Integer;
begin Result := Length(FItems) end;
procedure TStringList.ReleaseItem(Index: Integer);
var Obj: TObject;
begin
  Obj := FItems[Index].FObject;
  FItems[Index].FObject := nil;
  FItems[Index].FString := '';
  if FOwnsObjects then Obj.Free
end;
procedure TStringList.Truncate(NewCount: Integer);
var I: Integer;
begin
  for I := NewCount to FCount-1 do ReleaseItem(I);
  FCount := NewCount
end;
procedure TStringList.SetCapacity(Value: Integer);
begin
  if Value < 0 then raise EStringListError.Create('List capacity ('+IntToStr(Value)+') exceeded');
  if Value < FCount then Truncate(Value);
  SetLength(FItems,Value)
end;
procedure TStringList.Clear;
begin
  if FCount = 0 then Exit;
  Changing;
  SetCapacity(0);
  Changed
end;
procedure TStringList.InsertItem(Index: Integer; const Value: string; Obj: TObject);
begin
  Changing;
  if FCount = Length(FItems) then begin
    if FCount = 0 then SetCapacity(4)
    else if FCount < 256 then SetCapacity(FCount*4)
    else SetCapacity(FCount+FCount div 4)
  end;
  MoveItems(Pointer(FItems),SizeOf(TStringItem),FCount,Index,1);
  FItems[Index].FString := Value;
  FItems[Index].FObject := Obj;
  Inc(FCount);
  Changed
end;
procedure TStringList.Insert(Index: Integer; const Value: string);
begin
  if FSortStyle = sslAuto then raise EStringListError.Create('Operation not allowed on sorted list');
  if Index <> FCount then CheckIndex(Index);
  InsertItem(Index,Value,nil)
end;
function TStringList.DoAddObject(const Value: string; Obj: TObject): Integer;
begin
  Result := FCount;
  if (FSortStyle = sslAuto) and Find(Value,Result) then
    case FDuplicates of
      dupIgnore: Exit;
      dupError: raise EStringListError.Create('String list does not allow duplicates')
    end;
  InsertItem(Result,Value,Obj)
end;
procedure TStringList.Delete(Index: Integer);
begin
  CheckIndex(Index);
  Changing;
  ReleaseItem(Index);
  Dec(FCount);
  MoveItems(Pointer(FItems),SizeOf(TStringItem),Index,FCount,1);
  FItems[FCount].FString := '';
  FItems[FCount].FObject := nil;
  Changed
end;
procedure TStringList.ExchangeItems(A,B: Integer);
var Tmp: TStringItem;
begin Tmp := FItems[A]; FItems[A] := FItems[B]; FItems[B] := Tmp end;
procedure TStringList.Exchange(A,B: Integer);
begin
  CheckIndex(A);
  CheckIndex(B);
  Changing;
  ExchangeItems(A,B);
  Changed
end;
function TStringList.DoCompareText(const A,B: string): PtrInt;
begin
  if FCaseSensitive then Result := CompareStr(A,B)
  else Result := inherited DoCompareText(A,B)
end;
function TStringList.GetSorted: Boolean;
begin Result := FSortStyle <> sslNone end;
procedure TStringList.SetSorted(Value: Boolean);
begin if Value then SetSortStyle(sslAuto) else SetSortStyle(sslNone) end;
procedure TStringList.SetSortStyle(Value: TStringsSortStyle);
begin
  if Value = FSortStyle then Exit;
  if Value = sslAuto then Sort;
  FSortStyle := Value
end;
procedure TStringList.SetCaseSensitive(Value: Boolean);
begin
  if Value = FCaseSensitive then Exit;
  FCaseSensitive := Value;
  if FSortStyle = sslAuto then SortItems(nil)
end;
function TStringList.Find(const Value: string; out Index: Integer): Boolean;
var L,R,M: Integer; C: PtrInt;
begin
  Index := -1;
  if not Sorted then raise EListError.Create('Cannot use method "Find" on unsorted list');
  Result := False;
  L := 0;
  R := FCount-1;
  while L <= R do begin
    M := L+(R-L) div 2;
    C := DoCompareText(Value,FItems[M].FString);
    if C > 0 then L := M+1
    else begin
      if C = 0 then begin
        Result := True;
        if FDuplicates <> dupAccept then begin Index := M; Exit end
      end;
      R := M-1
    end
  end;
  Index := L
end;
function TStringList.IndexOf(const Value: string): Integer;
begin
  if not Sorted then Result := inherited IndexOf(Value,0)
  else if not Find(Value,Result) then Result := -1
end;
function TStringList.IndexOf(const Value: string; Start: Integer): Integer;
begin
  if not Sorted then Exit(inherited IndexOf(Value,Start));
  if Start < 0 then Inc(Start,FCount);
  if Start < 0 then Start := 0;
  if not Find(Value,Result) then Exit(-1);
  if Result < Start then begin
    if (Start >= FCount) or (DoCompareText(Value,FItems[Start].FString) <> 0) then Exit(-1);
    Result := Start
  end else
    while (Result > Start) and (DoCompareText(Value,FItems[Result-1].FString) = 0) do Dec(Result)
end;
procedure TStringList.QuickSort(Left,Right: Integer; CompareFn: TStringListSortCompare);
var I,J,Pivot: Integer;
begin
  while Left < Right do begin
    I := Left;
    J := Right;
    Pivot := Left+(Right-Left) div 2;
    repeat
      if Assigned(CompareFn) then begin
        while CompareFn(Self,I,Pivot) < 0 do Inc(I);
        while CompareFn(Self,J,Pivot) > 0 do Dec(J)
      end else begin
        while DoCompareText(FItems[I].FString,FItems[Pivot].FString) < 0 do Inc(I);
        while DoCompareText(FItems[J].FString,FItems[Pivot].FString) > 0 do Dec(J)
      end;
      if I <= J then begin
        if I <> J then begin
          ExchangeItems(I,J);
          if Pivot = I then Pivot := J else if Pivot = J then Pivot := I
        end;
        Inc(I);
        Dec(J)
      end
    until I > J;
    { Recurse only into the smaller partition to bound stack depth. }
    if J-Left < Right-I then begin
      if Left < J then QuickSort(Left,J,CompareFn);
      Left := I
    end else begin
      if I < Right then QuickSort(I,Right,CompareFn);
      Right := J
    end
  end
end;
procedure TStringList.SortItems(CompareFn: TStringListSortCompare);
begin
  if FCount < 2 then Exit;
  Changing;
  QuickSort(0,FCount-1,CompareFn);
  Changed
end;
procedure TStringList.CustomSort(CompareFn: TStringListSortCompare);
begin if FSortStyle <> sslAuto then SortItems(CompareFn) end;
procedure TStringList.Sort;
begin CustomSort(nil) end;
procedure TStrings.DecodeText(var S: string; AEncoding: TEncoding);
var BOM: TEncoding; Skip,N: Integer; Bytes: TBytes;
begin
  BOM := nil;
  if (Length(S) >= 3) and (Ord(S[1]) = $EF) and (Ord(S[2]) = $BB) and (Ord(S[3]) = $BF) then
    BOM := TEncoding.UTF8
  else if Length(S) >= 2 then begin
    if (Ord(S[1]) = $FF) and (Ord(S[2]) = $FE) then BOM := TEncoding.Unicode
    else if (Ord(S[1]) = $FE) and (Ord(S[2]) = $FF) then BOM := TEncoding.BigEndianUnicode
  end;
  if AEncoding = nil then AEncoding := BOM;
  if AEncoding = nil then AEncoding := DefaultEncoding;
  StoreEncoding(FEncoding,AEncoding);
  Skip := 0;
  if (BOM <> nil) and (FEncoding.CodePage = BOM.CodePage) then
    if BOM.CodePage = 65001 then Skip := 3 else Skip := 2;
  if soPreserveBOM in FOptions then WriteBOM := Skip > 0;
  if (Encoding.CodePage = 0) or (Encoding.CodePage = DefaultSystemCodePage) then begin
    if Skip > 0 then System.Delete(S,1,Skip);
    Exit
  end;
  N := Length(S)-Skip;
  SetLength(Bytes,N);
  if N > 0 then System.Move(S[Skip+1],Bytes[0],N);
  S := Encoding.GetAnsiString(Bytes)
end;

procedure TStrings.LoadFromStream(Stream: TStream);
begin LoadFromStream(Stream,nil) end;

procedure TStrings.LoadFromStream(Stream: TStream; AEncoding: TEncoding);
var S: string; Remaining,Used: Int64; N: Integer;
begin
  try Remaining := Stream.Size - Stream.Position
  except on EStreamError do Remaining := -1 end;
  if Remaining > High(Integer) then raise EStreamError.Create('String data too large');
  if Remaining < 0 then begin
    Used := 0;
    repeat
      if Used = Length(S) then begin
        if Used > (High(Integer)-4096) div 2 then raise EStreamError.Create('String data too large');
        SetLength(S,Used*2+4096)
      end;
      N := Stream.Read(S[Used+1],Length(S)-Used);
      if N < 0 then raise EReadError.Create('Stream read error');
      Inc(Used,N)
    until N = 0;
    SetLength(S,Used)
  end else if Remaining > 0 then begin
    SetLength(S,Remaining);
    Stream.ReadBuffer(S[1],Length(S))
  end;
  DecodeText(S,AEncoding);
  SetTextStr(S)
end;
procedure TStrings.SaveToStream(Stream: TStream);
begin SaveToStream(Stream,nil) end;
procedure TStrings.SaveToStream(Stream: TStream; AEncoding: TEncoding);
var S: string; Bytes: TBytes;
begin
  if AEncoding = nil then AEncoding := FEncoding;
  if AEncoding = nil then AEncoding := DefaultEncoding;
  if WriteBOM then begin
    Bytes := AEncoding.GetPreamble;
    Stream.WriteBuffer(Bytes,Length(Bytes))
  end;
  S := GetTextStr;
  if S = '' then Exit;
  if AEncoding.CodePage = StringCodePage(S) then Stream.WriteBuffer(S[1],Length(S))
  else begin
    Bytes := AEncoding.GetAnsiBytes(S);
    Stream.WriteBuffer(Bytes,Length(Bytes))
  end
end;
procedure TStrings.LoadFromFile(const FileName: string);
begin LoadFromFile(FileName,nil) end;
procedure TStrings.LoadFromFile(const FileName: string; AEncoding: TEncoding);
var Stream: TFileStream;
begin
  Stream := TFileStream.Create(FileName,fmOpenRead or fmShareDenyNone);
  try LoadFromStream(Stream,AEncoding) finally Stream.Free end
end;
procedure TStrings.SaveToFile(const FileName: string);
begin SaveToFile(FileName,nil) end;
procedure TStrings.SaveToFile(const FileName: string; AEncoding: TEncoding);
var Stream: TFileStream;
begin
  Stream := TFileStream.Create(FileName,fmCreate);
  try SaveToStream(Stream,AEncoding) finally Stream.Free end
end;
initialization
  MainThreadID := GetCurrentThreadID;
finalization
  RegisteredClasses.Free;
end.
