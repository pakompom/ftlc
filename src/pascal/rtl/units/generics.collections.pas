unit Generics.Collections;
interface
uses SysUtils, Generics.Defaults;
type
  EListError = class(Exception) end;
  TCollectionNotification = (cnAdded, cnRemoved, cnExtracted);
  TCollectionNotifyEvent<T> = procedure(Sender: TObject; const Item: T; Action: TCollectionNotification) of object;

  TArray = class
  public
    class procedure Sort<T>(var Values: array of T); overload; static;
    class procedure Sort<T>(var Values: array of T; const Comparer: IComparer<T>); overload; static;
    class procedure Sort<T>(var Values: array of T; const Comparer: IComparer<T>; Index, Count: SizeInt); overload; static;
    class function BinarySearch<T>(const Values: array of T; const Item: T; out FoundIndex: Integer): Boolean; overload; static;
    class function BinarySearch<T>(const Values: array of T; const Item: T; out FoundIndex: Integer;
      const Comparer: IComparer<T>): Boolean; overload; static;
  end;

  TArrayHelper<T> = class
  public
    class procedure Sort(var Values: array of T); overload; static;
    class procedure Sort(var Values: array of T; const Comparer: IComparer<T>); overload; static;
    class procedure Sort(var Values: array of T; const Comparer: IComparer<T>; Index, Count: SizeInt); overload; static;
  end;

  TEnumerator<T> = class
  protected
    function DoGetCurrent: T; virtual; abstract;
    function DoMoveNext: Boolean; virtual; abstract;
  public
    function MoveNext: Boolean;
    property Current: T read DoGetCurrent;
  end;
  TEnumerable<T> = class
  protected
    function DoGetEnumerator: TEnumerator<T>; virtual; abstract;
  public
    function GetEnumerator: TEnumerator<T>;
    function ToArray: TArray<T>; virtual;
  end;

  // Shared storage for array-backed containers.
  TItems<T> = class(TEnumerable<T>)
  private
    FItems: TArray<T>;
    FHead, FCount: Integer; // circular buffer for queues
    FOwnsObjects: Boolean; // only the object containers expose this flag
    FOnNotify: TCollectionNotifyEvent<T>;
    function GetCapacity: Integer;
    procedure SetCapacity(Value: Integer);
    procedure Grow(Needed: Integer);
    function Slot(Index: Integer): Integer; inline;
  protected
    function DoGetEnumerator: TEnumerator<T>; override;
    procedure Notify(const Item: T; Action: TCollectionNotification); virtual;
  public
    constructor Create; overload;
    constructor Create(Collection: TEnumerable<T>); overload;
    function ToArray: TArray<T>; override;
    destructor Destroy; override;
    procedure Clear; virtual;
    procedure TrimExcess;
    property Count: Integer read FCount;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property OnNotify: TCollectionNotifyEvent<T> read FOnNotify write FOnNotify;
  end;
  TItemEnumerator<T> = class(TEnumerator<T>)
  private
    FOwner: TItems<T>;
    FIndex: Integer;
  protected
    function DoGetCurrent: T; override;
    function DoMoveNext: Boolean; override;
  public
    constructor Create(AOwner: TItems<T>);
  end;

  TList<T> = class(TItems<T>)
  private
    FComparer: IComparer<T>;
    function GetItem(Index: Integer): T; inline;
    procedure SetItem(Index: Integer; const Value: T);
    procedure SetCount(Value: Integer);
    procedure CheckIndex(Index: Integer); inline;
    procedure Take(Index: Integer; Action: TCollectionNotification);
  public
    constructor Create; overload;
    constructor Create(const AComparer: IComparer<T>); overload;
    constructor Create(Collection: TEnumerable<T>); overload;
    function Add(const Value: T): Integer;
    procedure AddRange(const Values: array of T); overload;
    procedure AddRange(Collection: TEnumerable<T>); overload;
    procedure Insert(Index: Integer; const Value: T);
    procedure InsertRange(Index: Integer; const Values: array of T);
    procedure Delete(Index: Integer);
    procedure DeleteRange(Index, ACount: Integer);
    function Remove(const Value: T): Integer;
    function Extract(const Value: T): T;
    procedure Exchange(Index1, Index2: Integer);
    procedure Move(CurIndex, NewIndex: Integer);
    function First: T;
    function Last: T;
    function Contains(const Value: T): Boolean;
    function IndexOf(const Value: T): Integer;
    function LastIndexOf(const Value: T): Integer;
    procedure Reverse;
    procedure Sort; overload;
    procedure Sort(const AComparer: IComparer<T>); overload;
    function BinarySearch(const Item: T; out FoundIndex: Integer): Boolean; overload;
    function BinarySearch(const Item: T; out FoundIndex: Integer; const AComparer: IComparer<T>): Boolean; overload;
    property Count: Integer read FCount write SetCount;
    property Items[Index: Integer]: T read GetItem write SetItem; default;
    property List: TArray<T> read FItems;
  end;
  TObjectList<T: class> = class(TList<T>)
  public
    constructor Create(AOwnsObjects: Boolean = True); overload;
    constructor Create(const AComparer: IComparer<T>; AOwnsObjects: Boolean = True); overload;
    constructor Create(Collection: TEnumerable<T>; AOwnsObjects: Boolean = True); overload;
    property OwnsObjects: Boolean read FOwnsObjects write FOwnsObjects;
  end;

  TQueue<T> = class(TItems<T>)
  private
    function Take(Action: TCollectionNotification): T;
  public
    procedure Enqueue(const Value: T);
    function Dequeue: T;
    function Extract: T;
    function Peek: T;
  end;
  TObjectQueue<T: class> = class(TQueue<T>)
  public
    constructor Create(AOwnsObjects: Boolean = True); overload;
    constructor Create(Collection: TEnumerable<T>; AOwnsObjects: Boolean = True); overload;
    procedure Dequeue;
    property OwnsObjects: Boolean read FOwnsObjects write FOwnsObjects;
  end;
  TStack<T> = class(TItems<T>)
  private
    function Take(Action: TCollectionNotification): T;
  public
    procedure Clear; override;
    procedure Push(const Value: T);
    function Pop: T;
    function Extract: T;
    function Peek: T;
  end;
  TObjectStack<T: class> = class(TStack<T>)
  public
    constructor Create(AOwnsObjects: Boolean = True); overload;
    constructor Create(Collection: TEnumerable<T>; AOwnsObjects: Boolean = True); overload;
    property OwnsObjects: Boolean read FOwnsObjects write FOwnsObjects;
  end;

  TEmptyRecord = record end;
  TPair<TKey, TValue> = record
    Key: TKey;
    Value: TValue;
    constructor Create(const AKey: TKey; const AValue: TValue);
  end;
  TDictionaryOwnership = (doOwnsKeys, doOwnsValues);
  TDictionaryOwnerships = set of TDictionaryOwnership;

  // Preserve insertion order until deletion. Store 32-bit entry indices
  // to limit the cost of empty hash slots.
  TDictionary<TKey, TValue> = class(TEnumerable<TPair<TKey, TValue>>)
  private type
    TEntry = record
      Pair: TPair<TKey, TValue>;
      Hash: Integer;
    end;
  public type
    TDictionaryPair = TPair<TKey, TValue>;
    TPairEnumerator = class(TEnumerator<TDictionaryPair>)
    private
      FOwner: TDictionary<TKey, TValue>;
      FIndex: Integer;
    protected
      function DoGetCurrent: TPair<TKey, TValue>; override;
      function DoMoveNext: Boolean; override;
    end;
    TKeyEnumerator = class(TEnumerator<TKey>)
    private
      FOwner: TDictionary<TKey, TValue>;
      FIndex: Integer;
    protected
      function DoGetCurrent: TKey; override;
      function DoMoveNext: Boolean; override;
    end;
    TValueEnumerator = class(TEnumerator<TValue>)
    private
      FOwner: TDictionary<TKey, TValue>;
      FIndex: Integer;
    protected
      function DoGetCurrent: TValue; override;
      function DoMoveNext: Boolean; override;
    end;
    TKeyCollection = class(TEnumerable<TKey>)
    private
      FOwner: TDictionary<TKey, TValue>;
      function GetCount: Integer;
    protected
      function DoGetEnumerator: TEnumerator<TKey>; override;
    public
      property Count: Integer read GetCount;
    end;
    TValueCollection = class(TEnumerable<TValue>)
    private
      FOwner: TDictionary<TKey, TValue>;
      function GetCount: Integer;
    protected
      function DoGetEnumerator: TEnumerator<TValue>; override;
    public
      property Count: Integer read GetCount;
    end;
  private
    FEntries: array of TEntry;
    FIndex: array of Integer; // one-based entry index, zero for empty
    FCount: Integer;
    FComparer: IEqualityComparer<TKey>;
    FKeys: TKeyCollection;
    FValues: TValueCollection;
    FOnKeyNotify: TCollectionNotifyEvent<TKey>;
    FOnValueNotify: TCollectionNotifyEvent<TValue>;
    function HashOf(const Key: TKey): Integer;
    function Find(const Key: TKey; Hash: Integer; out Slot: Integer): Integer;
    function GetCapacity: Integer;
    procedure Resize(Size: Integer);
    function DeleteKey(const Key: TKey): Boolean;
    procedure Append(const Key: TKey; const Value: TValue; Hash, Slot: Integer);
    procedure Take(Entry, Slot: Integer; Action: TCollectionNotification);
    procedure Replace(Entry: Integer; const Value: TValue);
    function GetItem(const Key: TKey): TValue;
    procedure SetItem(const Key: TKey; const Value: TValue);
    function GetKeys: TKeyCollection;
    function GetValues: TValueCollection;
  protected
    function DoGetEnumerator: TEnumerator<TPair<TKey, TValue>>; override;
    procedure KeyNotify(const Key: TKey; Action: TCollectionNotification); virtual;
    procedure ValueNotify(const Value: TValue; Action: TCollectionNotification); virtual;
  public
    constructor Create(ACapacity: Integer = 0); overload;
    constructor Create(const AComparer: IEqualityComparer<TKey>); overload;
    constructor Create(ACapacity: Integer; const AComparer: IEqualityComparer<TKey>); overload;
    destructor Destroy; override;
    procedure Add(const Key: TKey; const Value: TValue);
    function TryAdd(const Key: TKey; const Value: TValue): Boolean;
    procedure AddOrSetValue(const Key: TKey; const Value: TValue);
    procedure Remove(const Key: TKey);
    function ExtractPair(const Key: TKey): TPair<TKey, TValue>;
    procedure Clear;
    procedure TrimExcess;
    function TryGetValue(const Key: TKey; out Value: TValue): Boolean;
    function ContainsKey(const Key: TKey): Boolean;
    function ContainsValue(const Value: TValue): Boolean;
    property Items[const Key: TKey]: TValue read GetItem write SetItem; default;
    property Count: Integer read FCount;
    property Capacity: Integer read GetCapacity write Resize;
    property Keys: TKeyCollection read GetKeys;
    property Values: TValueCollection read GetValues;
    property OnKeyNotify: TCollectionNotifyEvent<TKey> read FOnKeyNotify write FOnKeyNotify;
    property OnValueNotify: TCollectionNotifyEvent<TValue> read FOnValueNotify write FOnValueNotify;
  end;
  TObjectDictionary<TKey, TValue> = class(TDictionary<TKey, TValue>)
  private
    FOwnerships: TDictionaryOwnerships;
  protected
    procedure KeyNotify(const Key: TKey; Action: TCollectionNotification); override;
    procedure ValueNotify(const Value: TValue; Action: TCollectionNotification); override;
  public
    constructor Create(AOwnerships: TDictionaryOwnerships; ACapacity: Integer = 0); overload;
  end;

  THashSet<T> = class(TEnumerable<T>)
  private
    FItems: TDictionary<T, TEmptyRecord>;
    function GetCapacity: Integer;
    procedure SetCapacity(Value: Integer);
    function GetCount: Integer;
  protected
    function DoGetEnumerator: TEnumerator<T>; override;
  public
    constructor Create; overload;
    constructor Create(const AComparer: IEqualityComparer<T>); overload;
    constructor Create(Collection: TEnumerable<T>); overload;
    destructor Destroy; override;
    function Add(const Value: T): Boolean;
    function AddRange(const Values: array of T): Boolean; overload;
    function AddRange(Collection: TEnumerable<T>): Boolean; overload;
    function Remove(const Value: T): Boolean;
    function Extract(const Value: T): T;
    procedure Clear;
    procedure TrimExcess;
    function Contains(const Value: T): Boolean;
    procedure UnionWith(Other: THashSet<T>);
    procedure ExceptWith(Other: THashSet<T>);
    procedure IntersectWith(Other: THashSet<T>);
    procedure SymmetricExceptWith(Other: THashSet<T>);
    property Count: Integer read GetCount;
    property Capacity: Integer read GetCapacity write SetCapacity;
  end;

implementation

procedure MoveItems(Items: Pointer; Size, Source, Dest, Count: NativeInt); external name 'ps_move_items';
procedure IndexError;
begin raise EArgumentOutOfRangeException.Create('Argument out of range') end;
procedure DuplicateError;
begin raise EListError.Create('Duplicates not allowed') end;
procedure MissingError;
begin raise EListError.Create('Item not found') end;
procedure FreeItem(const Item);
begin TObject(Item).Free end;

class procedure TArray.Sort<T>(var Values: array of T; const Comparer: IComparer<T>; Index, Count: SizeInt);
var I, J, Low, High: SizeInt; Pivot, Item: T;
begin
  if (Index < 0) or (Index > Length(Values)) or (Count < 0) or (Count > Length(Values)-Index) then IndexError;
  Low := Index;
  High := Index + Count - 1;
  // Recurse on the smaller partition to bound stack depth.
  while High - Low > 12 do begin
    Pivot := Values[Low + (High - Low) div 2];
    I := Low;
    J := High;
    repeat
      while Comparer.Compare(Values[I], Pivot) < 0 do Inc(I);
      while Comparer.Compare(Values[J], Pivot) > 0 do Dec(J);
      if I <= J then begin
        if I <> J then begin
          Item := Values[I];
          Values[I] := Values[J];
          Values[J] := Item
        end;
        Inc(I);
        Dec(J)
      end
    until I > J;
    if J - Low < High - I then begin
      Sort<T>(Values, Comparer, Low, J - Low + 1);
      Low := I
    end else begin
      Sort<T>(Values, Comparer, I, High - I + 1);
      High := J
    end
  end;
  for I := Low + 1 to High do begin
    Item := Values[I];
    J := I - 1;
    while (J >= Low) and (Comparer.Compare(Values[J], Item) > 0) do begin
      Values[J + 1] := Values[J];
      Dec(J)
    end;
    Values[J + 1] := Item
  end
end;
class procedure TArray.Sort<T>(var Values: array of T; const Comparer: IComparer<T>);
begin Sort<T>(Values, Comparer, 0, Length(Values)) end;
class procedure TArray.Sort<T>(var Values: array of T);
begin Sort<T>(Values, TComparer<T>.Default, 0, Length(Values)) end;

class procedure TArrayHelper<T>.Sort(var Values: array of T);
begin TArray.Sort<T>(Values) end;
class procedure TArrayHelper<T>.Sort(var Values: array of T; const Comparer: IComparer<T>);
begin TArray.Sort<T>(Values,Comparer) end;
class procedure TArrayHelper<T>.Sort(var Values: array of T; const Comparer: IComparer<T>; Index, Count: SizeInt);
begin TArray.Sort<T>(Values,Comparer,Index,Count) end;

function Search<T>(const Values: array of T; Count: Integer; const Item: T; out FoundIndex: Integer; const Comparer: IComparer<T>): Boolean;
var Low, High, Middle, Order: Integer;
begin
  Result := False;
  Low := 0;
  High := Count - 1;
  while Low <= High do begin
    Middle := Low + (High - Low) div 2;
    Order := Comparer.Compare(Values[Middle], Item);
    if Order < 0 then Low := Middle + 1
    else begin
      High := Middle - 1;
      if Order = 0 then Result := True
    end
  end;
  FoundIndex := Low
end;
class function TArray.BinarySearch<T>(const Values: array of T; const Item: T; out FoundIndex: Integer; const Comparer: IComparer<T>): Boolean;
begin Result := Search<T>(Values, Length(Values), Item, FoundIndex, Comparer) end;
class function TArray.BinarySearch<T>(const Values: array of T; const Item: T; out FoundIndex: Integer): Boolean;
begin Result := Search<T>(Values, Length(Values), Item, FoundIndex, TComparer<T>.Default) end;

function TEnumerator<T>.MoveNext: Boolean;
begin Result := DoMoveNext end;
function TEnumerable<T>.GetEnumerator: TEnumerator<T>;
begin Result := DoGetEnumerator end;
function TEnumerable<T>.ToArray: TArray<T>;
var Item: T; Used: Integer;
begin
  Used := 0;
  for Item in Self do begin
    if Used = Length(Result) then SetLength(Result, Used * 2 + 4);
    Result[Used] := Item;
    Inc(Used)
  end;
  SetLength(Result, Used)
end;

constructor TItems<T>.Create;
begin inherited Create end;
constructor TItems<T>.Create(Collection: TEnumerable<T>);
begin
  inherited Create;
  FItems := Collection.ToArray;
  FCount := Length(FItems)
end;
function TItems<T>.ToArray: TArray<T>;
var I: Integer;
begin
  if FHead = 0 then Exit(Copy(FItems, 0, FCount));
  SetLength(Result, FCount);
  for I := 0 to FCount - 1 do Result[I] := FItems[Slot(I)]
end;
destructor TItems<T>.Destroy;
begin
  Clear;
  inherited
end;
function TItems<T>.Slot(Index: Integer): Integer;
begin
  Result := FHead + Index;
  if Result >= Length(FItems) then Dec(Result, Length(FItems))
end;
function TItems<T>.GetCapacity: Integer;
begin Result := Length(FItems) end;
procedure TItems<T>.SetCapacity(Value: Integer);
var Moved: TArray<T>; I: Integer;
begin
  if Value < FCount then IndexError;
  if FHead = 0 then SetLength(FItems, Value)
  else begin
    SetLength(Moved, Value);
    for I := 0 to FCount - 1 do Moved[I] := FItems[Slot(I)];
    FItems := Moved;
    FHead := 0
  end
end;
procedure TItems<T>.Grow(Needed: Integer);
var Size: Integer;
begin
  Size := Length(FItems);
  if Size < 4 then Size := 4;
  while Size < Needed do Size := Size + Size div 2 + 2;
  SetCapacity(Size)
end;
procedure TItems<T>.Notify(const Item: T; Action: TCollectionNotification);
begin
  if Assigned(FOnNotify) then FOnNotify(Self, Item, Action);
  if (Action = cnRemoved) and FOwnsObjects then FreeItem(Item)
end;
procedure TItems<T>.Clear;
var Old: TArray<T>; I, Next, Total: Integer;
begin
  Old := FItems;
  Next := FHead;
  Total := FCount;
  FItems := nil;
  FHead := 0;
  FCount := 0;
  for I := 1 to Total do begin
    Notify(Old[Next], cnRemoved);
    Inc(Next);
    if Next = Length(Old) then Next := 0
  end
end;
procedure TItems<T>.TrimExcess;
begin SetCapacity(FCount) end;
function TItems<T>.DoGetEnumerator: TEnumerator<T>;
begin Result := TItemEnumerator<T>.Create(Self) end;
constructor TItemEnumerator<T>.Create(AOwner: TItems<T>);
begin
  inherited Create;
  FOwner := AOwner;
  FIndex := -1
end;
function TItemEnumerator<T>.DoGetCurrent: T;
begin Result := FOwner.FItems[FOwner.Slot(FIndex)] end;
function TItemEnumerator<T>.DoMoveNext: Boolean;
begin
  Inc(FIndex);
  Result := FIndex < FOwner.FCount
end;

constructor TList<T>.Create;
begin inherited Create end;
constructor TList<T>.Create(const AComparer: IComparer<T>);
begin
  inherited Create;
  FComparer := AComparer
end;
constructor TList<T>.Create(Collection: TEnumerable<T>);
begin inherited Create(Collection) end;
procedure TList<T>.CheckIndex(Index: Integer);
begin
  if (Index < 0) or (Index >= FCount) then IndexError
end;
function TList<T>.GetItem(Index: Integer): T;
begin
  CheckIndex(Index);
  Result := FItems[Index]
end;
procedure TList<T>.SetItem(Index: Integer; const Value: T);
var Old: T;
begin
  CheckIndex(Index);
  Old := FItems[Index];
  FItems[Index] := Value;
  Notify(Old, cnRemoved);
  Notify(Value, cnAdded)
end;
procedure TList<T>.SetCount(Value: Integer);
begin
  if Value < 0 then IndexError;
  if Value < FCount then DeleteRange(Value, FCount - Value)
  else begin
    if Value > Length(FItems) then SetCapacity(Value);
    FCount := Value
  end
end;
function TList<T>.Add(const Value: T): Integer;
begin
  if FCount = Length(FItems) then Grow(FCount + 1);
  Result := FCount;
  FItems[Result] := Value;
  Inc(FCount);
  Notify(Value, cnAdded)
end;
procedure TList<T>.AddRange(const Values: array of T);
begin InsertRange(FCount, Values) end;
procedure TList<T>.AddRange(Collection: TEnumerable<T>);
begin AddRange(Collection.ToArray) end;
procedure TList<T>.Insert(Index: Integer; const Value: T);
var Item: T;
begin
  if (Index < 0) or (Index > FCount) then IndexError;
  Item := Value; // Value may alias an element moved during insertion
  if FCount = Length(FItems) then Grow(FCount + 1);
  MoveItems(Pointer(FItems), SizeOf(T), FCount, Index, 1);
  FItems[Index] := Item;
  Inc(FCount);
  Notify(Item, cnAdded)
end;
procedure TList<T>.InsertRange(Index: Integer; const Values: array of T);
var I, N: Integer;
begin
  if (Index < 0) or (Index > FCount) then IndexError;
  N := Length(Values);
  if FCount + N > Length(FItems) then Grow(FCount + N);
  MoveItems(Pointer(FItems), SizeOf(T), FCount, Index, N);
  for I := 0 to N - 1 do FItems[Index + I] := Values[I];
  Inc(FCount, N);
  for I := 0 to N - 1 do Notify(Values[I], cnAdded)
end;
procedure TList<T>.Take(Index: Integer; Action: TCollectionNotification);
var Item: T;
begin
  CheckIndex(Index);
  Item := FItems[Index];
  Dec(FCount);
  MoveItems(Pointer(FItems), SizeOf(T), Index, FCount, 1);
  FItems[FCount] := Default(T);
  Notify(Item, Action)
end;
procedure TList<T>.Delete(Index: Integer);
begin Take(Index, cnRemoved) end;
procedure TList<T>.DeleteRange(Index, ACount: Integer);
var Removed: TArray<T>; I: Integer;
begin
  if (Index < 0) or (ACount < 0) or (Index + ACount > FCount) then IndexError;
  Removed := Copy(FItems, Index, ACount);
  MoveItems(Pointer(FItems), SizeOf(T), Index, FCount - ACount, ACount);
  for I := FCount - ACount to FCount - 1 do FItems[I] := Default(T);
  Dec(FCount, ACount);
  for I := 0 to ACount - 1 do Notify(Removed[I], cnRemoved)
end;
function TList<T>.Remove(const Value: T): Integer;
begin
  Result := IndexOf(Value);
  if Result >= 0 then Delete(Result)
end;
function TList<T>.Extract(const Value: T): T;
var Index: Integer;
begin
  Index := IndexOf(Value);
  if Index < 0 then Exit(Default(T));
  Result := FItems[Index];
  Take(Index, cnExtracted)
end;
procedure TList<T>.Exchange(Index1, Index2: Integer);
var Item: T;
begin
  CheckIndex(Index1);
  CheckIndex(Index2);
  Item := FItems[Index1];
  FItems[Index1] := FItems[Index2];
  FItems[Index2] := Item
end;
procedure TList<T>.Move(CurIndex, NewIndex: Integer);
begin
  CheckIndex(CurIndex);
  CheckIndex(NewIndex);
  MoveItems(Pointer(FItems), SizeOf(T), CurIndex, NewIndex, 1)
end;
function TList<T>.First: T;
begin Result := GetItem(0) end;
function TList<T>.Last: T;
begin Result := GetItem(FCount - 1) end;
function TList<T>.Contains(const Value: T): Boolean;
begin Result := IndexOf(Value) >= 0 end;
function TList<T>.IndexOf(const Value: T): Integer;
var I: Integer;
begin
  if Assigned(FComparer) then begin
    for I := 0 to FCount - 1 do if FComparer.Compare(FItems[I], Value) = 0 then Exit(I)
  end else for I := 0 to FCount - 1 do if EqualValues<T>(FItems[I], Value) then Exit(I);
  Result := -1
end;
function TList<T>.LastIndexOf(const Value: T): Integer;
var I: Integer;
begin
  if Assigned(FComparer) then begin
    for I := FCount - 1 downto 0 do if FComparer.Compare(FItems[I], Value) = 0 then Exit(I)
  end else for I := FCount - 1 downto 0 do if EqualValues<T>(FItems[I], Value) then Exit(I);
  Result := -1
end;
procedure TList<T>.Reverse;
var I: Integer;
begin
  for I := 0 to FCount div 2 - 1 do Exchange(I, FCount - 1 - I)
end;
procedure TList<T>.Sort;
begin
  if not Assigned(FComparer) then FComparer := TComparer<T>.Default;
  Sort(FComparer)
end;
procedure TList<T>.Sort(const AComparer: IComparer<T>);
begin TArray.Sort<T>(FItems, AComparer, 0, FCount) end;
function TList<T>.BinarySearch(const Item: T; out FoundIndex: Integer): Boolean;
begin
  if not Assigned(FComparer) then FComparer := TComparer<T>.Default;
  Result := BinarySearch(Item, FoundIndex, FComparer)
end;
function TList<T>.BinarySearch(const Item: T; out FoundIndex: Integer; const AComparer: IComparer<T>): Boolean;
begin Result := Search<T>(FItems, FCount, Item, FoundIndex, AComparer) end;

constructor TObjectList<T>.Create(AOwnsObjects: Boolean);
begin
  inherited Create;
  FOwnsObjects := AOwnsObjects
end;
constructor TObjectList<T>.Create(const AComparer: IComparer<T>; AOwnsObjects: Boolean);
begin
  inherited Create(AComparer);
  FOwnsObjects := AOwnsObjects
end;
constructor TObjectList<T>.Create(Collection: TEnumerable<T>; AOwnsObjects: Boolean);
begin
  inherited Create(Collection);
  FOwnsObjects := AOwnsObjects
end;

constructor TObjectQueue<T>.Create(AOwnsObjects: Boolean);
begin
  inherited Create;
  FOwnsObjects := AOwnsObjects
end;
constructor TObjectQueue<T>.Create(Collection: TEnumerable<T>; AOwnsObjects: Boolean);
begin
  inherited Create(Collection);
  FOwnsObjects := AOwnsObjects
end;

procedure TObjectQueue<T>.Dequeue;
begin inherited Dequeue end;

procedure TQueue<T>.Enqueue(const Value: T);
begin
  if FCount = Length(FItems) then Grow(FCount + 1);
  FItems[Slot(FCount)] := Value;
  Inc(FCount);
  Notify(Value, cnAdded)
end;
function TQueue<T>.Take(Action: TCollectionNotification): T;
begin
  Result := Peek;
  FItems[FHead] := Default(T);
  FHead := Slot(1);
  Dec(FCount);
  Notify(Result, Action)
end;
function TQueue<T>.Dequeue: T;
begin Result := Take(cnRemoved) end;
function TQueue<T>.Extract: T;
begin Result := Take(cnExtracted) end;
function TQueue<T>.Peek: T;
begin
  if FCount = 0 then IndexError;
  Result := FItems[FHead]
end;
constructor TObjectStack<T>.Create(AOwnsObjects: Boolean);
begin
  inherited Create;
  FOwnsObjects := AOwnsObjects
end;
constructor TObjectStack<T>.Create(Collection: TEnumerable<T>; AOwnsObjects: Boolean);
begin
  inherited Create(Collection);
  FOwnsObjects := AOwnsObjects
end;

procedure TStack<T>.Clear;
var Old: TArray<T>; I: Integer;
begin
  Old := FItems;
  FItems := nil;
  I := FCount;
  FCount := 0;
  while I > 0 do begin
    Dec(I);
    Notify(Old[I], cnRemoved)
  end
end;
procedure TStack<T>.Push(const Value: T);
begin
  if FCount = Length(FItems) then Grow(FCount + 1);
  FItems[FCount] := Value;
  Inc(FCount);
  Notify(Value, cnAdded)
end;
function TStack<T>.Take(Action: TCollectionNotification): T;
begin
  Result := Peek;
  Dec(FCount);
  FItems[FCount] := Default(T);
  Notify(Result, Action)
end;
function TStack<T>.Pop: T;
begin Result := Take(cnRemoved) end;
function TStack<T>.Extract: T;
begin Result := Take(cnExtracted) end;
function TStack<T>.Peek: T;
begin
  if FCount = 0 then IndexError;
  Result := FItems[FCount - 1]
end;

constructor TPair<TKey, TValue>.Create(const AKey: TKey; const AValue: TValue);
begin
  Key := AKey;
  Value := AValue
end;

constructor TDictionary<TKey, TValue>.Create(ACapacity: Integer);
begin
  inherited Create;
  if ACapacity > 0 then Resize(ACapacity)
end;
constructor TDictionary<TKey, TValue>.Create(const AComparer: IEqualityComparer<TKey>);
begin
  inherited Create;
  FComparer := AComparer
end;
constructor TDictionary<TKey, TValue>.Create(ACapacity: Integer; const AComparer: IEqualityComparer<TKey>);
begin
  Create(ACapacity);
  FComparer := AComparer
end;
destructor TDictionary<TKey, TValue>.Destroy;
begin
  Clear;
  FKeys.Free;
  FValues.Free;
  inherited
end;
function TDictionary<TKey, TValue>.HashOf(const Key: TKey): Integer;
begin
  if Assigned(FComparer) then Result := FComparer.GetHashCode(Key)
  else Result := HashValue<TKey>(Key)
end;
// Return the entry index or -1 with the insertion slot.
function TDictionary<TKey, TValue>.Find(const Key: TKey; Hash: Integer; out Slot: Integer): Integer;
var Mask: Integer;
begin
  Slot := 0;
  if FIndex = nil then Exit(-1);
  Mask := High(FIndex);
  Slot := Hash and Mask;
  repeat
    Result := FIndex[Slot] - 1;
    if Result < 0 then Exit;
    if FEntries[Result].Hash = Hash then
      if Assigned(FComparer) then begin
        if FComparer.Equals(FEntries[Result].Pair.Key, Key) then Exit
      end else if EqualValues<TKey>(FEntries[Result].Pair.Key, Key) then Exit;
    Slot := (Slot + 1) and Mask
  until False
end;
function TDictionary<TKey, TValue>.GetCapacity: Integer;
begin Result := Length(FEntries) end;
procedure TDictionary<TKey, TValue>.Resize(Size: Integer);
var Slots, I, Slot: Integer;
begin
  if Size < FCount then IndexError;
  SetLength(FEntries, Size);
  Slots := 8;
  while Slots * 3 < Size * 4 do Slots := Slots * 2;
  if Slots = Length(FIndex) then Exit;
  FIndex := nil;
  SetLength(FIndex, Slots);
  for I := 0 to FCount - 1 do begin
    Slot := FEntries[I].Hash and (Slots - 1);
    while FIndex[Slot] <> 0 do Slot := (Slot + 1) and (Slots - 1);
    FIndex[Slot] := I + 1
  end
end;
// Find has already located the insertion slot.
procedure TDictionary<TKey, TValue>.Append(const Key: TKey; const Value: TValue; Hash, Slot: Integer);
begin
  if FCount = Length(FEntries) then begin
    Resize(FCount * 2 + 6);
    Find(Key, Hash, Slot)
  end;
  FEntries[FCount].Pair.Key := Key;
  FEntries[FCount].Pair.Value := Value;
  FEntries[FCount].Hash := Hash;
  Inc(FCount);
  FIndex[Slot] := FCount;
  KeyNotify(Key, cnAdded);
  ValueNotify(Value, cnAdded)
end;
// Repair the probe chain and fill the gap with the last entry.
procedure TDictionary<TKey, TValue>.Take(Entry, Slot: Integer; Action: TCollectionNotification);
var Pair: TPair<TKey, TValue>; Mask, Next, Home, Last: Integer;
begin
  Pair := FEntries[Entry].Pair;
  Mask := High(FIndex);
  Next := Slot;
  repeat
    Next := (Next + 1) and Mask;
    if FIndex[Next] = 0 then Break;
    Home := FEntries[FIndex[Next] - 1].Hash and Mask;
    if ((Next - Home) and Mask) >= ((Next - Slot) and Mask) then begin
      FIndex[Slot] := FIndex[Next];
      Slot := Next
    end
  until False;
  FIndex[Slot] := 0;
  Last := FCount - 1;
  if Entry <> Last then begin
    Next := FEntries[Last].Hash and Mask;
    while FIndex[Next] <> Last + 1 do Next := (Next + 1) and Mask;
    FIndex[Next] := Entry + 1;
    FEntries[Entry] := FEntries[Last]
  end;
  FEntries[Last] := Default(TEntry);
  FCount := Last;
  KeyNotify(Pair.Key, Action);
  ValueNotify(Pair.Value, Action)
end;
procedure TDictionary<TKey, TValue>.Replace(Entry: Integer; const Value: TValue);
var Old: TValue;
begin
  Old := FEntries[Entry].Pair.Value;
  FEntries[Entry].Pair.Value := Value;
  ValueNotify(Old, cnRemoved);
  ValueNotify(Value, cnAdded)
end;
procedure TDictionary<TKey, TValue>.KeyNotify(const Key: TKey; Action: TCollectionNotification);
begin
  if Assigned(FOnKeyNotify) then FOnKeyNotify(Self, Key, Action)
end;
procedure TDictionary<TKey, TValue>.ValueNotify(const Value: TValue; Action: TCollectionNotification);
begin
  if Assigned(FOnValueNotify) then FOnValueNotify(Self, Value, Action)
end;
function TDictionary<TKey, TValue>.GetItem(const Key: TKey): TValue;
var Entry, Slot: Integer;
begin
  Entry := Find(Key, HashOf(Key), Slot);
  if Entry < 0 then MissingError;
  Result := FEntries[Entry].Pair.Value
end;
procedure TDictionary<TKey, TValue>.SetItem(const Key: TKey; const Value: TValue);
var Entry, Slot: Integer;
begin
  Entry := Find(Key, HashOf(Key), Slot);
  if Entry < 0 then MissingError;
  Replace(Entry, Value)
end;
procedure TDictionary<TKey, TValue>.Add(const Key: TKey; const Value: TValue);
begin
  if not TryAdd(Key, Value) then DuplicateError
end;
function TDictionary<TKey, TValue>.TryAdd(const Key: TKey; const Value: TValue): Boolean;
var Hash, Slot: Integer;
begin
  Hash := HashOf(Key);
  Result := Find(Key, Hash, Slot) < 0;
  if Result then Append(Key, Value, Hash, Slot)
end;
procedure TDictionary<TKey, TValue>.AddOrSetValue(const Key: TKey; const Value: TValue);
var Hash, Entry, Slot: Integer;
begin
  Hash := HashOf(Key);
  Entry := Find(Key, Hash, Slot);
  if Entry < 0 then Append(Key, Value, Hash, Slot)
  else Replace(Entry, Value)
end;
function TDictionary<TKey, TValue>.DeleteKey(const Key: TKey): Boolean;
var Entry, Slot: Integer;
begin
  Entry := Find(Key, HashOf(Key), Slot);
  Result := Entry >= 0;
  if Result then Take(Entry, Slot, cnRemoved)
end;
procedure TDictionary<TKey, TValue>.Remove(const Key: TKey);
begin DeleteKey(Key) end;
function TDictionary<TKey, TValue>.ExtractPair(const Key: TKey): TPair<TKey, TValue>;
var Entry, Slot: Integer;
begin
  Result.Key := Key;
  Result.Value := Default(TValue);
  Entry := Find(Key, HashOf(Key), Slot);
  if Entry < 0 then Exit;
  Result := FEntries[Entry].Pair;
  Take(Entry, Slot, cnExtracted)
end;
procedure TDictionary<TKey, TValue>.Clear;
var Old: array of TEntry; I, N: Integer;
begin
  Old := FEntries;
  N := FCount;
  FEntries := nil;
  FIndex := nil;
  FCount := 0;
  for I := 0 to N - 1 do begin
    KeyNotify(Old[I].Pair.Key, cnRemoved);
    ValueNotify(Old[I].Pair.Value, cnRemoved)
  end
end;
procedure TDictionary<TKey, TValue>.TrimExcess;
begin Resize(FCount) end;
function TDictionary<TKey, TValue>.TryGetValue(const Key: TKey; out Value: TValue): Boolean;
var Entry, Slot: Integer;
begin
  Entry := Find(Key, HashOf(Key), Slot);
  Result := Entry >= 0;
  if Result then Value := FEntries[Entry].Pair.Value
  else Value := Default(TValue)
end;
function TDictionary<TKey, TValue>.ContainsKey(const Key: TKey): Boolean;
var Slot: Integer;
begin Result := Find(Key, HashOf(Key), Slot) >= 0 end;
function TDictionary<TKey, TValue>.ContainsValue(const Value: TValue): Boolean;
var I: Integer;
begin
  for I := 0 to FCount - 1 do
    if EqualValues<TValue>(FEntries[I].Pair.Value, Value) then Exit(True);
  Result := False
end;
function TDictionary<TKey, TValue>.DoGetEnumerator: TEnumerator<TPair<TKey, TValue>>;
var Cursor: TPairEnumerator;
begin
  Cursor := TPairEnumerator.Create;
  Cursor.FOwner := Self;
  Result := Cursor
end;
function TDictionary<TKey, TValue>.GetKeys: TKeyCollection;
begin
  if FKeys = nil then begin
    FKeys := TKeyCollection.Create;
    FKeys.FOwner := Self
  end;
  Result := FKeys
end;
function TDictionary<TKey, TValue>.GetValues: TValueCollection;
begin
  if FValues = nil then begin
    FValues := TValueCollection.Create;
    FValues.FOwner := Self
  end;
  Result := FValues
end;
// Enumerator indices count visited entries.
function TDictionary<TKey, TValue>.TPairEnumerator.DoMoveNext: Boolean;
begin
  Inc(FIndex);
  Result := FIndex <= FOwner.FCount
end;
function TDictionary<TKey, TValue>.TPairEnumerator.DoGetCurrent: TPair<TKey, TValue>;
begin Result := FOwner.FEntries[FIndex - 1].Pair end;
function TDictionary<TKey, TValue>.TKeyEnumerator.DoMoveNext: Boolean;
begin
  Inc(FIndex);
  Result := FIndex <= FOwner.FCount
end;
function TDictionary<TKey, TValue>.TKeyEnumerator.DoGetCurrent: TKey;
begin Result := FOwner.FEntries[FIndex - 1].Pair.Key end;
function TDictionary<TKey, TValue>.TValueEnumerator.DoMoveNext: Boolean;
begin
  Inc(FIndex);
  Result := FIndex <= FOwner.FCount
end;
function TDictionary<TKey, TValue>.TValueEnumerator.DoGetCurrent: TValue;
begin Result := FOwner.FEntries[FIndex - 1].Pair.Value end;
function TDictionary<TKey, TValue>.TKeyCollection.GetCount: Integer;
begin Result := FOwner.FCount end;
function TDictionary<TKey, TValue>.TKeyCollection.DoGetEnumerator: TEnumerator<TKey>;
var Cursor: TKeyEnumerator;
begin
  Cursor := TKeyEnumerator.Create;
  Cursor.FOwner := FOwner;
  Result := Cursor
end;
function TDictionary<TKey, TValue>.TValueCollection.GetCount: Integer;
begin Result := FOwner.FCount end;
function TDictionary<TKey, TValue>.TValueCollection.DoGetEnumerator: TEnumerator<TValue>;
var Cursor: TValueEnumerator;
begin
  Cursor := TValueEnumerator.Create;
  Cursor.FOwner := FOwner;
  Result := Cursor
end;

constructor TObjectDictionary<TKey, TValue>.Create(AOwnerships: TDictionaryOwnerships; ACapacity: Integer);
begin
  inherited Create(ACapacity);
  FOwnerships := AOwnerships
end;
procedure TObjectDictionary<TKey, TValue>.KeyNotify(const Key: TKey; Action: TCollectionNotification);
begin
  inherited KeyNotify(Key, Action);
  if (Action = cnRemoved) and (doOwnsKeys in FOwnerships) then FreeItem(Key)
end;
procedure TObjectDictionary<TKey, TValue>.ValueNotify(const Value: TValue; Action: TCollectionNotification);
begin
  inherited ValueNotify(Value, Action);
  if (Action = cnRemoved) and (doOwnsValues in FOwnerships) then FreeItem(Value)
end;

constructor THashSet<T>.Create;
begin
  inherited Create;
  FItems := TDictionary<T, TEmptyRecord>.Create
end;
constructor THashSet<T>.Create(const AComparer: IEqualityComparer<T>);
begin
  inherited Create;
  FItems := TDictionary<T, TEmptyRecord>.Create(AComparer)
end;
constructor THashSet<T>.Create(Collection: TEnumerable<T>);
begin
  Create;
  AddRange(Collection)
end;
destructor THashSet<T>.Destroy;
begin
  FItems.Free;
  inherited
end;
function THashSet<T>.GetCount: Integer;
begin Result := FItems.Count end;
function THashSet<T>.DoGetEnumerator: TEnumerator<T>;
begin Result := FItems.Keys.GetEnumerator end;
function THashSet<T>.GetCapacity: Integer;
begin Result := FItems.Capacity end;
procedure THashSet<T>.SetCapacity(Value: Integer);
begin FItems.Capacity := Value end;
function THashSet<T>.Add(const Value: T): Boolean;
begin Result := FItems.TryAdd(Value, Default(TEmptyRecord)) end;
function THashSet<T>.AddRange(const Values: array of T): Boolean;
var Item: T;
begin
  Result := True;
  for Item in Values do
    if not Add(Item) then Result := False
end;
function THashSet<T>.AddRange(Collection: TEnumerable<T>): Boolean;
var Item: T;
begin
  Result := True;
  for Item in Collection do
    if not Add(Item) then Result := False
end;
function THashSet<T>.Remove(const Value: T): Boolean;
begin Result := FItems.DeleteKey(Value) end;
function THashSet<T>.Extract(const Value: T): T;
var Entry, Slot: Integer;
begin
  Entry := FItems.Find(Value, FItems.HashOf(Value), Slot);
  if Entry < 0 then Exit(Default(T));
  Result := FItems.FEntries[Entry].Pair.Key;
  FItems.Take(Entry, Slot, cnExtracted)
end;
procedure THashSet<T>.Clear;
begin FItems.Clear end;
procedure THashSet<T>.TrimExcess;
begin FItems.TrimExcess end;
function THashSet<T>.Contains(const Value: T): Boolean;
begin Result := FItems.ContainsKey(Value) end;
procedure THashSet<T>.UnionWith(Other: THashSet<T>);
begin
  if Other <> Self then AddRange(Other)
end;
procedure THashSet<T>.ExceptWith(Other: THashSet<T>);
var Item: T;
begin
  if Other = Self then Clear
  else for Item in Other do Remove(Item)
end;
procedure THashSet<T>.IntersectWith(Other: THashSet<T>);
var I: Integer;
begin
  if Other = Self then Exit;
  // Removal replaces the entry with the last one. Visit that one first.
  for I := Count - 1 downto 0 do
    if not Other.Contains(FItems.FEntries[I].Pair.Key) then
      Remove(FItems.FEntries[I].Pair.Key)
end;
procedure THashSet<T>.SymmetricExceptWith(Other: THashSet<T>);
var Item: T;
begin
  if Other = Self then Clear
  else for Item in Other do
    if not Remove(Item) then Add(Item)
end;
end.
