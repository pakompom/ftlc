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
    function First: TObject;
    function Last: TObject;
    property Count: Integer read GetCount write SetCount;
    property Capacity: Integer read GetCapacity write SetCapacity;
    property Items[Index: Integer]: TObject read GetItem write SetItem; default;
    property OwnsObjects: Boolean read FOwnsObjects write FOwnsObjects;
    property List: TFPList read FList;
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

end.
