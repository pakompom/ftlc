unit FGL;
{ Generic lists and maps. A list keeps its items in a typed dynamic array, so
  managed items need no help. Lists that own or count objects only add what
  happens when an item is taken or dropped. A map is a list of keys next to a
  list of data. }
{$mode objfpc}{$H+}
interface
uses SysUtils, Types;
const MaxListSize = MaxInt div 4;
type
  EListError = class(Exception) end;
  { What a list offers without knowing the type of its items. }
  TFPSList = class
  protected
    FCount: Integer;
    procedure CheckIndex(Index: Integer);
    function AddressOf(Index: Integer): Pointer; virtual; abstract;
    function GetItem(Index: Integer): Pointer;
    function GetCapacity: Integer; virtual; abstract;
    procedure SetCapacity(Value: Integer); virtual; abstract;
    procedure SetCount(Value: Integer); virtual; abstract;
  public
    destructor Destroy; override;
    class procedure Error(const Msg: string; Data: PtrInt);
    procedure Clear;
    procedure Delete(Index: Integer); virtual; abstract;
    procedure Exchange(A, B: Integer); virtual; abstract;
    procedure Move(CurIndex, NewIndex: Integer); virtual; abstract;
    property Count: Integer read FCount write SetCount;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property Items[Index: Integer]: Pointer read GetItem; default;
  end;
  generic TFPGListEnumerator<T> = class
  private
    type PItem = ^T;
  private
    FList: TFPSList;
    FPosition: Integer;
    function GetCurrent: T;
  public
    constructor Create(AList: TFPSList);
    function MoveNext: Boolean;
    property Current: T read GetCurrent;
  end;
  generic TFPGCustomList<T> = class(TFPSList)
  public
    type
      TCompareFunc = function(const Item1, Item2: T): Integer;
      TTypeList = ^T;
      PTypeList = ^TTypeList;
      TEnumerator = specialize TFPGListEnumerator<T>;
  private
    FItems: array of T;
    FCompare: TCompareFunc;
    function CompareAt(A, B: Integer): Integer;
    function Get(Index: Integer): T;
    procedure Put(Index: Integer; const Item: T);
    function GetList: PTypeList;
    function GetFirst: T;
    function GetLast: T;
    procedure SetFirst(const Item: T);
    procedure SetLast(const Item: T);
  protected
    { Called once for every item that the list starts or stops holding. }
    procedure Taken(const Item: T); virtual;
    procedure Dropped(const Item: T); virtual;
    function AddressOf(Index: Integer): Pointer; override;
    function GetCapacity: Integer; override;
    procedure SetCapacity(Value: Integer); override;
    procedure SetCount(Value: Integer); override;
    { Take the item out without dropping it. }
    function Release(Index: Integer): T;
    { Item I becomes the one that was at First+Order[I]. }
    procedure Rearrange(First: Integer; const Order: array of Integer);
  public
    function Add(const Item: T): Integer;
    procedure AddList(Source: TFPGCustomList);
    procedure Assign(Source: TFPGCustomList);
    procedure Insert(Index: Integer; const Item: T);
    procedure Delete(Index: Integer); override;
    procedure Exchange(A, B: Integer); override;
    procedure Move(CurIndex, NewIndex: Integer); override;
    function Extract(const Item: T): T;
    function IndexOf(const Item: T): Integer;
    function Remove(const Item: T): Integer;
    { Drop the items that are all zero, such as nil. }
    procedure Pack;
    { Stable, so equal items keep their order. }
    procedure Sort(Compare: TCompareFunc);
    procedure SortRange(First, Last: Integer; Compare: TCompareFunc);
    function GetEnumerator: TEnumerator;
    property Items[Index: Integer]: T read Get write Put; default;
    property First: T read GetFirst write SetFirst;
    property Last: T read GetLast write SetLast;
    property List: PTypeList read GetList;
  end;
  generic TFPGList<T> = class(specialize TFPGCustomList<T>)
  end;
  { Frees its objects unless FreeObjects is off. }
  generic TFPGObjectList<T: TObject> = class(specialize TFPGCustomList<T>)
  private
    FFreeObjects: Boolean;
  protected
    procedure Dropped(const Item: T); override;
  public
    constructor Create(AFreeObjects: Boolean = True);
    property FreeObjects: Boolean read FFreeObjects write FFreeObjects;
  end;
  { Holds a reference to each item, which can also be a class instance. }
  generic TFPGInterfacedObjectList<T> = class(specialize TFPGCustomList<T>)
  protected
    procedure Taken(const Item: T); override;
    procedure Dropped(const Item: T); override;
  end;

  generic TFPGCustomMap<TKey, TData> = class
  public
    type
      TKeyCompareFunc = function(const Key1, Key2: TKey): Integer;
      TDataCompareFunc = function(const Data1, Data2: TData): Integer;
  protected
    type
      TKeys = specialize TFPGList<TKey>;
      TValues = specialize TFPGCustomList<TData>;
  private
    FKeys: TKeys;
    FValues: TValues;
    FSorted: Boolean;
    FDuplicates: TDuplicates;
    FOnKeyCompare: TKeyCompareFunc;
    FOnDataCompare: TDataCompareFunc;
    function CompareKeys(const A, B: TKey): Integer;
    function CompareAt(A, B: Integer): Integer;
    procedure CheckUnsorted;
    function GetCount: Integer;
    procedure SetCount(Value: Integer);
    function GetCapacity: Integer;
    procedure SetCapacity(Value: Integer);
    procedure SetSorted(Value: Boolean);
    function GetKey(Index: Integer): TKey;
    procedure PutKey(Index: Integer; const Key: TKey);
    function GetData(Index: Integer): TData;
    procedure PutData(Index: Integer; const Data: TData);
    function GetKeyData(const Key: TKey): TData;
    procedure PutKeyData(const Key: TKey; const Data: TData);
  public
    { The map owns the list that stores its data. }
    constructor Create(AValues: TValues);
    destructor Destroy; override;
    function Add(const Key: TKey; const Data: TData): Integer; overload;
    function Add(const Key: TKey): Integer; overload;
    procedure AddOrSetData(const Key: TKey; const Data: TData);
    procedure InsertKey(Index: Integer; const Key: TKey);
    procedure InsertKeyData(Index: Integer; const Key: TKey; const Data: TData);
    procedure Clear;
    procedure Delete(Index: Integer);
    procedure Exchange(A, B: Integer);
    procedure Move(CurIndex, NewIndex: Integer);
    function Remove(const Key: TKey): Integer;
    { In a sorted map, the first position whose key is not smaller. }
    function Find(const Key: TKey; out Index: Integer): Boolean;
    function IndexOf(const Key: TKey): Integer;
    function IndexOfData(const Data: TData): Integer;
    function TryGetData(const Key: TKey; out Data: TData): Boolean;
    procedure Sort;
    property Count: Integer read GetCount write SetCount;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property Duplicates: TDuplicates read FDuplicates write FDuplicates;
    property Sorted: Boolean read FSorted write SetSorted;
    property Keys[Index: Integer]: TKey read GetKey write PutKey;
    property Data[Index: Integer]: TData read GetData write PutData;
    property KeyData[const Key: TKey]: TData read GetKeyData write PutKeyData; default;
    property OnCompare: TKeyCompareFunc read FOnKeyCompare write FOnKeyCompare;
    property OnKeyCompare: TKeyCompareFunc read FOnKeyCompare write FOnKeyCompare;
    property OnDataCompare: TDataCompareFunc read FOnDataCompare write FOnDataCompare;
  end;
  generic TFPGMap<TKey, TData> = class(specialize TFPGCustomMap<TKey, TData>)
  public
    constructor Create;
  end;
  generic TFPGMapObject<TKey; TData: TObject> = class(specialize TFPGCustomMap<TKey, TData>)
  public
    constructor Create(AFreeObjects: Boolean = True);
  end;
  generic TFPGMapInterfacedObjectData<TKey, TData> = class(specialize TFPGCustomMap<TKey, TData>)
  public
    constructor Create;
  end;

{ For the generic bodies. }
type
  TFPGOrder = array of Integer;
  TFPGOrderCompare = function(A, B: Integer): Integer of object;
function SortedOrder(First, Count: Integer; Compare: TFPGOrderCompare): TFPGOrder;

implementation

{ Merge neighbouring runs of 1, 2, 4... positions, swapping two buffers. }
function SortedOrder(First, Count: Integer; Compare: TFPGOrderCompare): TFPGOrder;
var Source: TFPGOrder; Width, Start, Middle, Stop, I, J, K: Integer;
begin
  SetLength(Result,Count);
  for I := 0 to Count-1 do Result[I] := I;
  Width := 1;
  while Width < Count do begin
    Source := Result;
    Result := nil;
    SetLength(Result,Count);
    Start := 0;
    while Start < Count do begin
      Middle := Start+Width;
      if Middle > Count then Middle := Count;
      Stop := Middle+Width;
      if Stop > Count then Stop := Count;
      I := Start;
      J := Middle;
      for K := Start to Stop-1 do
        if (I < Middle) and ((J >= Stop) or (Compare(First+Source[I],First+Source[J]) <= 0)) then begin
          Result[K] := Source[I];
          Inc(I)
        end else begin
          Result[K] := Source[J];
          Inc(J)
        end;
      Start := Stop
    end;
    Width := Width*2
  end
end;

class procedure TFPSList.Error(const Msg: string; Data: PtrInt);
begin raise EListError.CreateFmt(Msg,[Data]) end;
procedure TFPSList.CheckIndex(Index: Integer);
begin if (Index < 0) or (Index >= FCount) then Error('There is no list item %d',Index) end;
function TFPSList.GetItem(Index: Integer): Pointer;
begin
  CheckIndex(Index);
  Result := AddressOf(Index)
end;
procedure TFPSList.Clear;
begin
  SetCount(0);
  SetCapacity(0)
end;
destructor TFPSList.Destroy;
begin
  Clear;
  inherited Destroy
end;

constructor TFPGListEnumerator.Create(AList: TFPSList);
begin
  FList := AList;
  FPosition := -1
end;
function TFPGListEnumerator.MoveNext: Boolean;
begin
  Inc(FPosition);
  Result := FPosition < FList.Count
end;
function TFPGListEnumerator.GetCurrent: T;
begin Result := PItem(FList.Items[FPosition])^ end;

procedure TFPGCustomList.Taken(const Item: T);
begin end;
procedure TFPGCustomList.Dropped(const Item: T);
begin end;
function TFPGCustomList.AddressOf(Index: Integer): Pointer;
begin Result := @FItems[Index] end;
function TFPGCustomList.GetCapacity: Integer;
begin Result := Length(FItems) end;
procedure TFPGCustomList.SetCapacity(Value: Integer);
begin
  if (Value < FCount) or (Value > MaxListSize) then Error('A list cannot have the capacity %d',Value);
  SetLength(FItems,Value)
end;
procedure TFPGCustomList.SetCount(Value: Integer);
var I, Old: Integer; Item: T;
begin
  if (Value < 0) or (Value > MaxListSize) then Error('A list cannot have %d items',Value);
  if Value > Length(FItems) then SetLength(FItems,Value);
  Old := FCount;
  FCount := Value;
  for I := Value to Old-1 do begin
    Item := FItems[I];
    FItems[I] := Default(T);
    Dropped(Item)
  end
end;
function TFPGCustomList.Get(Index: Integer): T;
begin
  CheckIndex(Index);
  Result := FItems[Index]
end;
procedure TFPGCustomList.Put(Index: Integer; const Item: T);
var Old: T;
begin
  CheckIndex(Index);
  Old := FItems[Index];
  FItems[Index] := Item;
  Taken(FItems[Index]);
  Dropped(Old)
end;
function TFPGCustomList.GetList: PTypeList;
begin Result := PTypeList(@FItems) end;
function TFPGCustomList.GetFirst: T;
begin if FCount > 0 then Result := FItems[0] else Result := Default(T) end;
function TFPGCustomList.GetLast: T;
begin if FCount > 0 then Result := FItems[FCount-1] else Result := Default(T) end;
procedure TFPGCustomList.SetFirst(const Item: T);
begin Put(0,Item) end;
procedure TFPGCustomList.SetLast(const Item: T);
begin Put(FCount-1,Item) end;
procedure TFPGCustomList.Insert(Index: Integer; const Item: T);
var I, Room: Integer; Value: T;
begin
  if (Index < 0) or (Index > FCount) then Error('There is no list item %d',Index);
  Value := Item; { which can be inside the array that moves }
  if FCount = Length(FItems) then begin
    Room := FCount + FCount div 2 + 4;
    if (Room > MaxListSize) and (FCount < MaxListSize) then Room := MaxListSize;
    SetCapacity(Room)
  end;
  for I := FCount downto Index+1 do FItems[I] := FItems[I-1];
  FItems[Index] := Value;
  Inc(FCount);
  Taken(Value)
end;
function TFPGCustomList.Add(const Item: T): Integer;
begin
  Result := FCount;
  Insert(Result,Item)
end;
procedure TFPGCustomList.AddList(Source: TFPGCustomList);
var I: Integer;
begin
  if FCount+Source.FCount > Length(FItems) then SetCapacity(FCount+Source.FCount);
  for I := 0 to Source.FCount-1 do Add(Source.FItems[I])
end;
procedure TFPGCustomList.Assign(Source: TFPGCustomList);
begin
  if Source = Self then Exit;
  Clear;
  AddList(Source)
end;
function TFPGCustomList.Release(Index: Integer): T;
var I: Integer;
begin
  CheckIndex(Index);
  Result := FItems[Index];
  Dec(FCount);
  for I := Index to FCount-1 do FItems[I] := FItems[I+1];
  FItems[FCount] := Default(T)
end;
procedure TFPGCustomList.Delete(Index: Integer);
begin Dropped(Release(Index)) end;
procedure TFPGCustomList.Exchange(A, B: Integer);
var Item: T;
begin
  CheckIndex(A);
  CheckIndex(B);
  Item := FItems[A];
  FItems[A] := FItems[B];
  FItems[B] := Item
end;
procedure TFPGCustomList.Move(CurIndex, NewIndex: Integer);
var Item: T; Step: Integer;
begin
  CheckIndex(CurIndex);
  CheckIndex(NewIndex);
  Item := FItems[CurIndex];
  if NewIndex > CurIndex then Step := 1 else Step := -1;
  while CurIndex <> NewIndex do begin
    FItems[CurIndex] := FItems[CurIndex+Step];
    Inc(CurIndex,Step)
  end;
  FItems[NewIndex] := Item
end;
function TFPGCustomList.IndexOf(const Item: T): Integer;
var I: Integer;
begin
  { Records only need to define <>. }
  for I := 0 to FCount-1 do if not (FItems[I] <> Item) then Exit(I);
  Result := -1
end;
function TFPGCustomList.Remove(const Item: T): Integer;
begin
  Result := IndexOf(Item);
  if Result <> -1 then Delete(Result)
end;
procedure TFPGCustomList.Pack;
var I, Kept: Integer; Empty: T;
begin
  Empty := Default(T);
  Kept := 0;
  for I := 0 to FCount-1 do
    if not CompareMem(@FItems[I],@Empty,SizeOf(T)) then begin
      if I > Kept then FItems[Kept] := FItems[I];
      Inc(Kept)
    end;
  for I := Kept to FCount-1 do FItems[I] := Empty;
  FCount := Kept
end;
{ Compares the stored bytes, unlike IndexOf. }
function TFPGCustomList.Extract(const Item: T): T;
var I: Integer;
begin
  for I := 0 to FCount-1 do
    if CompareMem(@FItems[I],@Item,SizeOf(T)) then Exit(Release(I));
  Result := Default(T)
end;
function TFPGCustomList.CompareAt(A, B: Integer): Integer;
begin Result := FCompare(FItems[A],FItems[B]) end;
procedure TFPGCustomList.Rearrange(First: Integer; const Order: array of Integer);
var Before: array of T; I: Integer;
begin
  SetLength(Before,Length(Order));
  for I := 0 to High(Order) do Before[I] := FItems[First+I];
  for I := 0 to High(Order) do FItems[First+I] := Before[Order[I]]
end;
procedure TFPGCustomList.SortRange(First, Last: Integer; Compare: TCompareFunc);
begin
  if Last <= First then Exit;
  CheckIndex(First);
  CheckIndex(Last);
  FCompare := Compare;
  Rearrange(First,SortedOrder(First,Last-First+1,@CompareAt))
end;
procedure TFPGCustomList.Sort(Compare: TCompareFunc);
begin SortRange(0,FCount-1,Compare) end;
function TFPGCustomList.GetEnumerator: TEnumerator;
begin Result := TEnumerator.Create(Self) end;

constructor TFPGObjectList.Create(AFreeObjects: Boolean);
begin FFreeObjects := AFreeObjects end;
procedure TFPGObjectList.Dropped(const Item: T);
begin if FFreeObjects then Item.Free end;
procedure TFPGInterfacedObjectList.Taken(const Item: T);
begin
  { The list's storage already counts an interface. }
  if not IsManagedType(T) and Assigned(Item) then Item._AddRef
end;
procedure TFPGInterfacedObjectList.Dropped(const Item: T);
begin if not IsManagedType(T) and Assigned(Item) then Item._Release end;

constructor TFPGCustomMap.Create(AValues: TValues);
begin
  FKeys := TKeys.Create;
  FValues := AValues
end;
destructor TFPGCustomMap.Destroy;
begin
  FKeys.Free;
  FValues.Free;
  inherited Destroy
end;
procedure TFPGCustomMap.CheckUnsorted;
begin if FSorted then raise EListError.Create('A sorted map places its keys itself') end;
function TFPGCustomMap.GetCount: Integer;
begin Result := FKeys.Count end;
procedure TFPGCustomMap.SetCount(Value: Integer);
begin
  FKeys.Count := Value;
  FValues.Count := Value
end;
function TFPGCustomMap.GetCapacity: Integer;
begin Result := FKeys.Capacity end;
procedure TFPGCustomMap.SetCapacity(Value: Integer);
begin
  FKeys.Capacity := Value;
  FValues.Capacity := Value
end;
procedure TFPGCustomMap.Clear;
begin
  FKeys.Clear;
  FValues.Clear
end;
function TFPGCustomMap.CompareKeys(const A, B: TKey): Integer;
begin
  if Assigned(FOnKeyCompare) then Result := FOnKeyCompare(A,B)
  else Result := Ord(A > B) - Ord(A < B)
end;
function TFPGCustomMap.CompareAt(A, B: Integer): Integer;
begin Result := CompareKeys(FKeys.FItems[A],FKeys.FItems[B]) end;
function TFPGCustomMap.Find(const Key: TKey; out Index: Integer): Boolean;
var Limit, Middle: Integer;
begin
  Index := 0;
  Limit := FKeys.Count;
  while Index < Limit do begin
    Middle := (Index+Limit) div 2;
    if CompareKeys(FKeys.FItems[Middle],Key) < 0 then Index := Middle+1 else Limit := Middle
  end;
  Result := (Index < FKeys.Count) and (CompareKeys(FKeys.FItems[Index],Key) = 0)
end;
function TFPGCustomMap.IndexOf(const Key: TKey): Integer;
begin
  if FSorted then begin
    if Find(Key,Result) then Exit
  end else
    for Result := 0 to FKeys.Count-1 do
      if CompareKeys(FKeys.FItems[Result],Key) = 0 then Exit;
  Result := -1
end;
function TFPGCustomMap.IndexOfData(const Data: TData): Integer;
var I: Integer;
begin
  for I := 0 to FValues.Count-1 do
    if Assigned(FOnDataCompare) then begin
      if FOnDataCompare(FValues.FItems[I],Data) = 0 then Exit(I)
    end else if CompareMem(@FValues.FItems[I],@Data,SizeOf(TData)) then Exit(I);
  Result := -1
end;
function TFPGCustomMap.GetKey(Index: Integer): TKey;
begin Result := FKeys[Index] end;
function TFPGCustomMap.GetData(Index: Integer): TData;
begin Result := FValues[Index] end;
procedure TFPGCustomMap.PutKey(Index: Integer; const Key: TKey);
begin
  CheckUnsorted;
  FKeys[Index] := Key
end;
procedure TFPGCustomMap.PutData(Index: Integer; const Data: TData);
begin FValues[Index] := Data end;
function TFPGCustomMap.GetKeyData(const Key: TKey): TData;
begin if not TryGetData(Key,Result) then raise EListError.Create('The map does not have this key') end;
function TFPGCustomMap.TryGetData(const Key: TKey; out Data: TData): Boolean;
var I: Integer;
begin
  I := IndexOf(Key);
  Result := I <> -1;
  if Result then Data := FValues[I] else Data := Default(TData)
end;
procedure TFPGCustomMap.AddOrSetData(const Key: TKey; const Data: TData);
var I: Integer;
begin
  I := IndexOf(Key);
  if I = -1 then Add(Key,Data) else FValues[I] := Data
end;
procedure TFPGCustomMap.PutKeyData(const Key: TKey; const Data: TData);
begin AddOrSetData(Key,Data) end;
{ A sorted map can refuse a key that it already has. }
function TFPGCustomMap.Add(const Key: TKey; const Data: TData): Integer;
begin
  Result := Add(Key);
  FValues[Result] := Data
end;
function TFPGCustomMap.Add(const Key: TKey): Integer;
begin
  Result := FKeys.Count;
  if FSorted and Find(Key,Result) and (FDuplicates <> dupAccept) then begin
    if FDuplicates = dupError then raise EListError.Create('The map already has this key');
    Exit
  end;
  FKeys.Insert(Result,Key);
  FValues.Insert(Result,Default(TData))
end;
procedure TFPGCustomMap.InsertKeyData(Index: Integer; const Key: TKey; const Data: TData);
begin
  CheckUnsorted;
  FKeys.Insert(Index,Key);
  FValues.Insert(Index,Data)
end;
procedure TFPGCustomMap.InsertKey(Index: Integer; const Key: TKey);
begin InsertKeyData(Index,Key,Default(TData)) end;
procedure TFPGCustomMap.Delete(Index: Integer);
begin
  FKeys.Delete(Index);
  FValues.Delete(Index)
end;
procedure TFPGCustomMap.Exchange(A, B: Integer);
begin
  FKeys.Exchange(A,B);
  FValues.Exchange(A,B)
end;
procedure TFPGCustomMap.Move(CurIndex, NewIndex: Integer);
begin
  FKeys.Move(CurIndex,NewIndex);
  FValues.Move(CurIndex,NewIndex)
end;
function TFPGCustomMap.Remove(const Key: TKey): Integer;
begin
  Result := IndexOf(Key);
  if Result <> -1 then Delete(Result)
end;
procedure TFPGCustomMap.Sort;
var Order: TFPGOrder;
begin
  Order := SortedOrder(0,FKeys.Count,@CompareAt);
  FKeys.Rearrange(0,Order);
  FValues.Rearrange(0,Order)
end;
procedure TFPGCustomMap.SetSorted(Value: Boolean);
begin
  if Value and not FSorted then Sort;
  FSorted := Value
end;

constructor TFPGMap.Create;
begin inherited Create(specialize TFPGList<TData>.Create) end;
constructor TFPGMapObject.Create(AFreeObjects: Boolean);
begin inherited Create(specialize TFPGObjectList<TData>.Create(AFreeObjects)) end;
constructor TFPGMapInterfacedObjectData.Create;
begin inherited Create(specialize TFPGInterfacedObjectList<TData>.Create) end;
end.
