unit Contnrs;
interface
uses Classes;

type
  TObjectList = class(TList)
  private
    FOwnsObjects: Boolean;
  protected
    procedure Notify(Item: Pointer; Action: TListNotification); override;
    function GetItem(Index: Integer): TObject;
    procedure SetItem(Index: Integer; Value: TObject);
  public
    constructor Create(FreeObjects: Boolean = True);
    function Add(Item: TObject): Integer;
    function IndexOf(Item: TObject): Integer;
    function Extract(Item: TObject): TObject;
    function Remove(Item: TObject): Integer;
    procedure Insert(Index: Integer; Item: TObject);
    function First: TObject;
    function Last: TObject;
    property Items[Index: Integer]: TObject read GetItem write SetItem; default;
    property OwnsObjects: Boolean read FOwnsObjects write FOwnsObjects;
  end;

  { Unlike TObjectList, clients can update List directly without freeing objects. }
  TFPObjectList = class
  private
    FList: TFPList;
    FOwnsObjects: Boolean;
    function GetCount: Integer;
    procedure SetCount(Value: Integer);
  protected
    function GetCapacity: Integer;
    procedure SetCapacity(Value: Integer);
    function GetItem(Index: Integer): TObject;
    procedure SetItem(Index: Integer; Value: TObject);
  public
    constructor Create(FreeObjects: Boolean = True);
    destructor Destroy; override;
    function Add(Item: TObject): Integer;
    function Expand: TFPObjectList;
    function IndexOf(Item: TObject): Integer;
    function Extract(Item: TObject): TObject;
    function Remove(Item: TObject): Integer;
    procedure Insert(Index: Integer; Item: TObject);
    procedure Delete(Index: Integer);
    procedure Clear;
    procedure Exchange(A,B: Integer);
    procedure Move(CurIndex,NewIndex: Integer);
    procedure Pack;
    procedure Sort(Compare: TListSortCompare);
    function First: TObject;
    function Last: TObject;
    property Count: Integer read GetCount write SetCount;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property Items[Index: Integer]: TObject read GetItem write SetItem; default;
    property OwnsObjects: Boolean read FOwnsObjects write FOwnsObjects;
    property List: TFPList read FList;
  end;

  TFPHashObjectList = class
  private type
    TEntry = record
      Name: RawByteString;
      Value: TObject;
      Next: Integer;
    end;
  private
    FEntries: array of TEntry;
    FBuckets: array of Integer;
    FCount: Integer;
    FOwnsObjects: Boolean;
    procedure CheckIndex(Index: Integer);
    procedure Link(Index: Integer);
    procedure Rebuild;
    function GetCapacity: Integer;
    procedure SetCapacity(Value: Integer);
    function GetItem(Index: Integer): TObject;
    procedure SetItem(Index: Integer; Value: TObject);
  public
    constructor Create(FreeObjects: Boolean = True);
    destructor Destroy; override;
    function Add(const Name: RawByteString; Item: TObject): Integer;
    function NameOfIndex(Index: Integer): RawByteString;
    function IndexOf(Item: TObject): Integer;
    function FindIndexOf(const Name: RawByteString): Integer;
    function Find(const Name: RawByteString): TObject;
    function Extract(Item: TObject): TObject;
    function Remove(Item: TObject): Integer;
    procedure Delete(Index: Integer);
    procedure Clear;
    property Count: Integer read FCount;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property Items[Index: Integer]: TObject read GetItem write SetItem; default;
    property OwnsObjects: Boolean read FOwnsObjects write FOwnsObjects;
  end;

  TOrderedList = class
  private
    FList: TList;
  protected
    property List: TList read FList;
    procedure PushItem(Item: Pointer); virtual; abstract;
    function PeekItem: Pointer; virtual;
    function PopItem: Pointer; virtual;
  public
    constructor Create;
    destructor Destroy; override;
    function Count: Integer;
    function AtLeast(ACount: Integer): Boolean;
    function Push(Item: Pointer): Pointer;
    function Peek: Pointer;
    function Pop: Pointer;
  end;

  TStack = class(TOrderedList)
  protected
    procedure PushItem(Item: Pointer); override;
  end;
  TObjectStack = class(TStack)
  public
    function Push(Item: TObject): TObject;
    function Peek: TObject;
    function Pop: TObject;
  end;

  TQueue = class(TOrderedList)
  protected
    procedure PushItem(Item: Pointer); override;
  end;
  TObjectQueue = class(TQueue)
  public
    function Push(Item: TObject): TObject;
    function Peek: TObject;
    function Pop: TObject;
  end;

implementation

constructor TObjectList.Create(FreeObjects: Boolean);
begin
  inherited Create;
  FOwnsObjects := FreeObjects
end;
procedure TObjectList.Notify(Item: Pointer; Action: TListNotification);
begin
  if FOwnsObjects and (Action = lnDeleted) then TObject(Item).Free
end;
function TObjectList.GetItem(Index: Integer): TObject;
begin Result := TObject(Get(Index)) end;
procedure TObjectList.SetItem(Index: Integer; Value: TObject);
begin Put(Index,Value) end;
function TObjectList.Add(Item: TObject): Integer;
begin Result := inherited Add(Item) end;
function TObjectList.IndexOf(Item: TObject): Integer;
begin Result := inherited IndexOf(Item) end;
function TObjectList.Extract(Item: TObject): TObject;
begin Result := TObject(inherited Extract(Item)) end;
function TObjectList.Remove(Item: TObject): Integer;
begin Result := inherited Remove(Item) end;
procedure TObjectList.Insert(Index: Integer; Item: TObject);
begin inherited Insert(Index,Item) end;
function TObjectList.First: TObject;
begin Result := TObject(inherited First) end;
function TObjectList.Last: TObject;
begin Result := TObject(inherited Last) end;

constructor TFPObjectList.Create(FreeObjects: Boolean);
begin
  inherited Create;
  FList := TFPList.Create;
  FOwnsObjects := FreeObjects
end;
destructor TFPObjectList.Destroy;
begin
  if FList <> nil then begin
    Clear;
    FList.Free
  end;
  inherited Destroy
end;
function TFPObjectList.GetCount: Integer;
begin Result := FList.Count end;
procedure TFPObjectList.SetCount(Value: Integer);
begin FList.Count := Value end;
function TFPObjectList.GetCapacity: Integer;
begin Result := FList.Capacity end;
procedure TFPObjectList.SetCapacity(Value: Integer);
begin FList.Capacity := Value end;
function TFPObjectList.GetItem(Index: Integer): TObject;
begin Result := TObject(FList[Index]) end;
procedure TFPObjectList.SetItem(Index: Integer; Value: TObject);
var Old: TObject;
begin
  Old := GetItem(Index);
  if FOwnsObjects and (Old <> Value) then Old.Free;
  FList[Index] := Value
end;
function TFPObjectList.Add(Item: TObject): Integer;
begin Result := FList.Add(Item) end;
function TFPObjectList.Expand: TFPObjectList;
begin FList.Expand; Result := Self end;
function TFPObjectList.IndexOf(Item: TObject): Integer;
begin Result := FList.IndexOf(Item) end;
function TFPObjectList.Extract(Item: TObject): TObject;
begin Result := TObject(FList.Extract(Item)) end;
function TFPObjectList.Remove(Item: TObject): Integer;
begin
  Result := IndexOf(Item);
  if Result >= 0 then Delete(Result)
end;
procedure TFPObjectList.Insert(Index: Integer; Item: TObject);
begin FList.Insert(Index,Item) end;
procedure TFPObjectList.Delete(Index: Integer);
begin
  if FOwnsObjects then GetItem(Index).Free;
  FList.Delete(Index)
end;
procedure TFPObjectList.Clear;
var I: Integer;
begin
  if FOwnsObjects then
    for I := Count-1 downto 0 do GetItem(I).Free;
  FList.Clear
end;
procedure TFPObjectList.Exchange(A,B: Integer);
begin FList.Exchange(A,B) end;
procedure TFPObjectList.Move(CurIndex,NewIndex: Integer);
begin FList.Move(CurIndex,NewIndex) end;
procedure TFPObjectList.Pack;
begin FList.Pack end;
function TFPObjectList.First: TObject;
begin Result := TObject(FList.First) end;
function TFPObjectList.Last: TObject;
begin Result := TObject(FList.Last) end;

procedure TFPObjectList.Sort(Compare: TListSortCompare);
begin FList.Sort(Compare) end;

function NameHash(const Name: RawByteString): Integer; external name 'ps_hash_value';

constructor TFPHashObjectList.Create(FreeObjects: Boolean);
begin inherited Create; FOwnsObjects := FreeObjects end;
destructor TFPHashObjectList.Destroy;
begin Clear; inherited Destroy end;
procedure TFPHashObjectList.CheckIndex(Index: Integer);
begin
  if (Index < 0) or (Index >= FCount) then raise EListError.Create('List index out of bounds')
end;
function TFPHashObjectList.GetCapacity: Integer;
begin Result := Length(FEntries) end;
procedure TFPHashObjectList.SetCapacity(Value: Integer);
var N: SizeInt;
begin
  if Value < FCount then raise EListError.Create('List capacity too small');
  SetLength(FEntries,Value);
  N := 1;
  while N < Value do N := N * 2;
  SetLength(FBuckets,N);
  Rebuild
end;
{ Buckets link entries from newest to oldest. Deletion shifts the ordered
  entries, so their indices need to be rebuilt. }
procedure TFPHashObjectList.Link(Index: Integer);
var Slot: Integer;
begin
  Slot := NameHash(FEntries[Index].Name) and High(FBuckets);
  FEntries[Index].Next := FBuckets[Slot];
  FBuckets[Slot] := Index
end;
procedure TFPHashObjectList.Rebuild;
var I: Integer;
begin
  for I := 0 to High(FBuckets) do FBuckets[I] := -1;
  for I := 0 to FCount-1 do Link(I)
end;
function TFPHashObjectList.Add(const Name: RawByteString; Item: TObject): Integer;
begin
  if FCount = Capacity then begin
    if FCount = 0 then SetCapacity(4) else SetCapacity(FCount*2)
  end;
  Result := FCount;
  Inc(FCount);
  FEntries[Result].Name := Name;
  FEntries[Result].Value := Item;
  Link(Result)
end;
function TFPHashObjectList.GetItem(Index: Integer): TObject;
begin CheckIndex(Index); Result := FEntries[Index].Value end;
procedure TFPHashObjectList.SetItem(Index: Integer; Value: TObject);
var Old: TObject;
begin
  Old := GetItem(Index);
  FEntries[Index].Value := Value;
  if FOwnsObjects and (Old <> Value) then Old.Free
end;
function TFPHashObjectList.NameOfIndex(Index: Integer): RawByteString;
begin CheckIndex(Index); Result := FEntries[Index].Name end;
function TFPHashObjectList.IndexOf(Item: TObject): Integer;
var I: Integer;
begin
  for I := 0 to FCount-1 do if FEntries[I].Value = Item then Exit(I);
  Result := -1
end;
function TFPHashObjectList.FindIndexOf(const Name: RawByteString): Integer;
begin
  if FCount = 0 then Exit(-1);
  Result := FBuckets[NameHash(Name) and High(FBuckets)];
  while Result >= 0 do begin
    if (FEntries[Result].Value <> nil) and (FEntries[Result].Name = Name) then Exit;
    Result := FEntries[Result].Next
  end
end;
function TFPHashObjectList.Find(const Name: RawByteString): TObject;
var I: Integer;
begin
  I := FindIndexOf(Name);
  if I < 0 then Result := nil else Result := FEntries[I].Value
end;
procedure TFPHashObjectList.Delete(Index: Integer);
var I: Integer; Old: TObject;
begin
  Old := GetItem(Index);
  Dec(FCount);
  for I := Index to FCount-1 do FEntries[I] := FEntries[I+1];
  FEntries[FCount].Name := '';
  FEntries[FCount].Value := nil;
  Rebuild;
  if FOwnsObjects then Old.Free
end;
function TFPHashObjectList.Extract(Item: TObject): TObject;
var I: Integer;
begin
  I := IndexOf(Item);
  if I < 0 then Exit(nil);
  FEntries[I].Value := nil;
  Delete(I);
  Result := Item
end;
function TFPHashObjectList.Remove(Item: TObject): Integer;
begin
  Result := IndexOf(Item);
  if Result >= 0 then Delete(Result)
end;
procedure TFPHashObjectList.Clear;
var I: Integer;
begin
  if FOwnsObjects then for I := FCount-1 downto 0 do FEntries[I].Value.Free;
  FCount := 0;
  FEntries := nil;
  FBuckets := nil
end;

constructor TOrderedList.Create;
begin inherited Create; FList := TList.Create end;
destructor TOrderedList.Destroy;
begin FList.Free; inherited Destroy end;
function TOrderedList.Count: Integer;
begin Result := FList.Count end;
function TOrderedList.AtLeast(ACount: Integer): Boolean;
begin Result := Count >= ACount end;
function TOrderedList.Push(Item: Pointer): Pointer;
begin PushItem(Item); Result := Item end;
function TOrderedList.Peek: Pointer;
begin if Count = 0 then Result := nil else Result := PeekItem end;
function TOrderedList.Pop: Pointer;
begin if Count = 0 then Result := nil else Result := PopItem end;
function TOrderedList.PeekItem: Pointer;
begin Result := FList.Last end;
function TOrderedList.PopItem: Pointer;
begin Result := FList.Last; FList.Delete(Count-1) end;

procedure TStack.PushItem(Item: Pointer);
begin List.Add(Item) end;
function TObjectStack.Push(Item: TObject): TObject;
begin Result := TObject(inherited Push(Item)) end;
function TObjectStack.Peek: TObject;
begin Result := TObject(inherited Peek) end;
function TObjectStack.Pop: TObject;
begin Result := TObject(inherited Pop) end;

procedure TQueue.PushItem(Item: Pointer);
begin List.Insert(0,Item) end;
function TObjectQueue.Push(Item: TObject): TObject;
begin Result := TObject(inherited Push(Item)) end;
function TObjectQueue.Peek: TObject;
begin Result := TObject(inherited Peek) end;
function TObjectQueue.Pop: TObject;
begin Result := TObject(inherited Pop) end;

end.
